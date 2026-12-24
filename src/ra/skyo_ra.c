/* skyo_ra: the launcher's RetroAchievements helper (B164, stage S0). A small program of its own: the game is not involved.
 *
 * It READS: logs in, identifies the game by the hash of the player's own disc image, fetches the set and what the player has
 * earned. It never awards anything: hardcore is off, spectator mode is on, no memory is read from a game, no frame is
 * processed, and the only server requests it can send are login2, achievementsets and unlocks (checked in server_call).
 *
 * Uses rcheevos (MIT, Copyright (c) 2018 RetroAchievements.org), fetched and checked at build time; see THIRD_PARTY_NOTICES.md.
 *
 *   skyo_ra status    --root <install>                      is a login stored? (no network)
 *   skyo_ra login     --root <install>                      user name and password as two lines on standard input
 *   skyo_ra list      --root <install> --iso <disc.iso>     writes <install>\ra\list.json and the icons in <install>\ra\badges
 *   skyo_ra logout    --root <install>                      deletes the stored token and the list
 *   skyo_ra hash      --iso <disc.iso>                      prints the disc's hash (no network)
 *   skyo_ra addresses --root <install> --iso <disc.iso>     developer: every memory address the set reads -> <install>\ra\addresses.txt
 *
 * Every command prints one line of JSON. The password is only ever read from standard input. Nothing secret is printed or
 * written, except the token, DPAPI-encrypted for the current Windows user, in <install>\ra\login.bin.
 *
 * SKYO_RA_TEST (compile switch, NOT in the build the player gets): the environment variable SKYO_RA_TEST_HOST can then point
 * the program at a pretend server, which must be http://127.0.0.1:<port>.
 */
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>

#include "rc_client.h"
#include "rc_hash.h"
#include "rc_api_runtime.h"
#include "rc_api_user.h"
#include "rc_internal.h"   /* the memory references of a parsed achievement (the developer's address list) */

#include "ra_version.h"    /* written by build_ra.ps1: SKYO_RA_VERSION, numbers only */

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#define BODY_MAX (16u * 1024u * 1024u)
#define BADGE_MAX (1024u * 1024u)
#define WARNING_ID 101000000u   /* the server's own notices ("Unknown Emulator") come as achievements above this number */

static wchar_t g_agent[256];
static char g_test_host[64];     /* "" = the real server */
#ifdef SKYO_RA_DEV
static int g_dev_quiet;          /* saveset: the answer line names nobody and the stored login is never deleted */
#endif
static char* g_sets_body;        /* the server's answer for the set, kept for the parser */
static size_t g_sets_len;
static int g_sets_status;

/* ------------------------------------------------------------------ strings and files */
typedef struct { char* p; size_t len, cap; } str_t;
static void str_add(str_t* s, const char* data, size_t n)
{
  if (s->len + n + 1 > s->cap) {
    size_t cap = (s->len + n + 1) * 2 + 256;
    char* p = (char*)realloc(s->p, cap);
    if (!p) exit(3);
    s->p = p; s->cap = cap;
  }
  memcpy(s->p + s->len, data, n);
  s->len += n;
  s->p[s->len] = 0;
}
static void str_puts(str_t* s, const char* t) { str_add(s, t, strlen(t)); }
static void str_printf(str_t* s, const char* fmt, ...)
{
  char buf[512];
  va_list a;
  va_start(a, fmt);
  vsnprintf(buf, sizeof(buf), fmt, a);
  va_end(a);
  str_puts(s, buf);
}
static void str_json(str_t* s, const char* t)
{
  str_puts(s, "\"");
  for (; t && *t; ++t) {
    unsigned char c = (unsigned char)*t;
    if (c == '"' || c == '\\') { char e[2] = { '\\', (char)c }; str_add(s, e, 2); }
    else if (c < 0x20) str_printf(s, "\\u%04x", c);
    else str_add(s, t, 1);
  }
  str_puts(s, "\"");
}

static wchar_t* to_wide(const char* s)
{
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  wchar_t* w = (wchar_t*)calloc((size_t)n + 1, sizeof(wchar_t));
  if (!w) exit(3);
  MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}
static char* to_utf8(const wchar_t* w)
{
  int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
  char* s = (char*)calloc((size_t)n + 1, 1);
  if (!s) exit(3);
  WideCharToMultiByte(CP_UTF8, 0, w, -1, s, n, NULL, NULL);
  return s;
}
static void data_path(wchar_t* out, size_t n, const wchar_t* root, const wchar_t* name)
{
  _snwprintf(out, n, L"%ls\\ra%ls%ls", root, *name ? L"\\" : L"", name);
  out[n - 1] = 0;
}
static int write_file(const wchar_t* path, const void* data, size_t len)   /* whole file or nothing */
{
  wchar_t tmp[1200];
  HANDLE h;
  DWORD done = 0;
  int ok;
  _snwprintf(tmp, 1200, L"%ls.tmp", path);
  tmp[1199] = 0;
  h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  if (h == INVALID_HANDLE_VALUE) return 0;
  ok = WriteFile(h, data, (DWORD)len, &done, NULL) && done == (DWORD)len;
  CloseHandle(h);
  if (ok) ok = MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING);
  if (!ok) DeleteFileW(tmp);
  return ok;
}

/* ------------------------------------------------------------------ the one line of output */
typedef struct {
  int ok, logged_in, count, earned;
  const char* code;
  char user[128];
  char message[300];
  char hash[33];
} result_t;
static result_t g_res = { 0, 0, 0, 0, "error", "", "", "" };

static int finish(int ok, const char* code, const char* message)
{
  str_t s = { 0 };
  g_res.ok = ok;
  g_res.code = code;
  if (message) snprintf(g_res.message, sizeof(g_res.message), "%s", message);
#ifdef SKYO_RA_DEV
  if (g_dev_quiet) { g_res.user[0] = 0; g_res.message[0] = 0; }
#endif
  str_printf(&s, "{\"ok\":%s,\"loggedIn\":%s,\"code\":\"%s\",\"count\":%d,\"earned\":%d,\"hash\":\"%s\",\"user\":",
             g_res.ok ? "true" : "false", g_res.logged_in ? "true" : "false", g_res.code, g_res.count, g_res.earned, g_res.hash);
  str_json(&s, g_res.user);
  str_puts(&s, ",\"message\":");
  str_json(&s, g_res.message);
  str_puts(&s, "}\n");
  fwrite(s.p, 1, s.len, stdout);
  fflush(stdout);
  free(s.p);
  return ok ? 0 : 1;
}

/* ------------------------------------------------------------------ https (WinHTTP) */
/* Where may a request go? Real program: https to retroachievements.org (and its media host for pictures). Test build with a
 * pretend server: http to 127.0.0.1 and nowhere else. */
static int url_allowed(const URL_COMPONENTS* u, const wchar_t* host, int is_post)
{
  if (g_test_host[0])
    return u->nScheme == INTERNET_SCHEME_HTTP && wcscmp(host, L"127.0.0.1") == 0;
  if (u->nScheme != INTERNET_SCHEME_HTTPS || u->nPort != 443) return 0;
  if (_wcsicmp(host, L"retroachievements.org") == 0) return 1;
  if (is_post) return 0;   /* the password and the token go to the one host only */
  {
    size_t n = wcslen(host), m = wcslen(L".retroachievements.org");
    return n > m && _wcsicmp(host + n - m, L".retroachievements.org") == 0;
  }
}

/* returns the HTTP status, or 0 when no answer came (then *why says what failed; it never holds the URL or the body) */
static int http_do(const char* url, const char* post, const char* content_type, str_t* out, size_t max, char* why, size_t why_n)
{
  URL_COMPONENTS u;
  wchar_t host[256] = L"", path[1024] = L"", extra[1024] = L"", full[2048];
  wchar_t* wurl = to_wide(url);
  HINTERNET ses = NULL, con = NULL, req = NULL;
  DWORD status = 0, size = sizeof(status), policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER;
  int result = 0;

  memset(&u, 0, sizeof(u));
  u.dwStructSize = sizeof(u);
  u.lpszHostName = host; u.dwHostNameLength = 256;
  u.lpszUrlPath = path; u.dwUrlPathLength = 1024;
  u.lpszExtraInfo = extra; u.dwExtraInfoLength = 1024;
  snprintf(why, why_n, "could not reach the server");
  if (!WinHttpCrackUrl(wurl, 0, 0, &u) || !url_allowed(&u, host, post != NULL)) {
    snprintf(why, why_n, "refused: that address is not the RetroAchievements server");
    goto done;
  }
  _snwprintf(full, 2048, L"%ls%ls", path, extra);
  full[2047] = 0;

  ses = WinHttpOpen(g_agent, g_test_host[0] ? WINHTTP_ACCESS_TYPE_NO_PROXY : WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!ses && !g_test_host[0])
    ses = WinHttpOpen(g_agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!ses) goto fail;
  WinHttpSetTimeouts(ses, 10000, 10000, 15000, 20000);
  con = WinHttpConnect(ses, host, u.nPort, 0);
  if (!con) goto fail;
  req = WinHttpOpenRequest(con, post ? L"POST" : L"GET", full, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
  if (!req) goto fail;
  WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy));
  if (post) {
    wchar_t header[256];
    wchar_t* ct = to_wide(content_type ? content_type : "application/x-www-form-urlencoded");
    _snwprintf(header, 256, L"Content-Type: %ls", ct);
    header[255] = 0;
    free(ct);
    if (!WinHttpSendRequest(req, header, (DWORD)-1L, (void*)post, (DWORD)strlen(post), (DWORD)strlen(post), 0)) goto fail;
  }
  else if (!WinHttpSendRequest(req, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)) goto fail;
  if (!WinHttpReceiveResponse(req, NULL)) goto fail;
  if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                           &status, &size, WINHTTP_NO_HEADER_INDEX)) goto fail;
  for (;;) {
    char buf[16384];
    DWORD got = 0;
    if (!WinHttpReadData(req, buf, sizeof(buf), &got)) goto fail;
    if (!got) break;
    if (out->len + got > max) { snprintf(why, why_n, "the server's answer was too large"); goto done; }
    str_add(out, buf, got);
  }
  result = (int)status;
  goto done;
fail:
  snprintf(why, why_n, "could not reach the server (Windows error %lu)", (unsigned long)GetLastError());
done:
  if (req) WinHttpCloseHandle(req);
  if (con) WinHttpCloseHandle(con);
  if (ses) WinHttpCloseHandle(ses);
  free(wurl);
  return result;
}

static int request_is(const char* post, const char* name)
{
  size_t n = strlen(name);
  return post && strncmp(post, "r=", 2) == 0 && strncmp(post + 2, name, n) == 0 && (post[2 + n] == '&' || !post[2 + n]);
}

static void RC_CCONV server_call(const rc_api_request_t* request, rc_client_server_callback_t callback, void* data, rc_client_t* client)
{
  rc_api_server_response_t response;
  str_t body = { 0 };
  char why[160];
  int status;
  (void)client;
  memset(&response, 0, sizeof(response));

  /* the last gate: nothing but these three may ever leave (no session, no ping, no unlock, no leaderboard entry) */
  if (!request_is(request->post_data, "login2") && !request_is(request->post_data, "achievementsets") && !request_is(request->post_data, "unlocks")) {
    response.body = "refused by skyo_ra: a request that only reads nothing was expected";
    response.body_length = strlen(response.body);
    response.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
    callback(&response, data);
    return;
  }

  status = http_do(request->url, request->post_data, request->content_type, &body, BODY_MAX, why, sizeof(why));
  if (!status) {
    response.body = why;
    response.body_length = strlen(why);
    response.http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
  }
  else {
    response.body = body.p ? body.p : "";
    response.body_length = body.len;
    response.http_status_code = status;
    if (request_is(request->post_data, "achievementsets") && body.p) {
      free(g_sets_body);
      g_sets_body = _strdup(body.p);
      g_sets_len = body.len;
      g_sets_status = status;
    }
  }
  callback(&response, data);
  if (body.p) { SecureZeroMemory(body.p, body.len); free(body.p); }   /* a login answer holds the token */
}

/* No game is running: every PS2 address "exists" and reads 0, so that nothing is marked unsupported. Nothing is evaluated
 * (rc_client_do_frame is never called). */
static uint32_t RC_CCONV read_memory(uint32_t address, uint8_t* buffer, uint32_t num_bytes, rc_client_t* client)
{
  (void)client;
  if (address >= 0x02004000u || num_bytes > 0x02004000u - address) return 0;
  memset(buffer, 0, num_bytes);
  return num_bytes;
}

/* ------------------------------------------------------------------ the stored login (DPAPI: this Windows user only) */
static const char ENTROPY[] = "SkyOdyssey-RetroAchievements-login";

static int store_login(const wchar_t* root, const char* user, const char* token)
{
  str_t s = { 0 };
  DATA_BLOB in, ent, out;
  wchar_t path[1024];
  int ok;
  str_printf(&s, "%s\n", g_test_host);
  str_puts(&s, user); str_puts(&s, "\n");
  str_puts(&s, token); str_puts(&s, "\n");
  in.pbData = (BYTE*)s.p; in.cbData = (DWORD)s.len;
  ent.pbData = (BYTE*)ENTROPY; ent.cbData = sizeof(ENTROPY);
  if (!CryptProtectData(&in, L"Sky Odyssey RetroAchievements login", &ent, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) { SecureZeroMemory(s.p, s.len); free(s.p); return 0; }
  data_path(path, 1024, root, L"login.bin");
  ok = write_file(path, out.pbData, out.cbData);
  LocalFree(out.pbData);
  SecureZeroMemory(s.p, s.len);
  free(s.p);
  return ok;
}

/* 1 = a login for THIS server is stored. A token stored for another server (a test) is never used. */
static int load_login(const wchar_t* root, char* user, size_t user_n, char* token, size_t token_n)
{
  wchar_t path[1024];
  BYTE buf[4096];
  DWORD got = 0;
  HANDLE h;
  DATA_BLOB in, ent, out;
  char *plain, *a, *b, *c;
  int ok = 0;
  data_path(path, 1024, root, L"login.bin");
  h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
  if (h == INVALID_HANDLE_VALUE) return 0;
  ReadFile(h, buf, sizeof(buf), &got, NULL);
  CloseHandle(h);
  if (!got) return 0;
  in.pbData = buf; in.cbData = got;
  ent.pbData = (BYTE*)ENTROPY; ent.cbData = sizeof(ENTROPY);
  if (!CryptUnprotectData(&in, NULL, &ent, NULL, NULL, CRYPTPROTECT_UI_FORBIDDEN, &out)) return 0;
  plain = (char*)calloc(out.cbData + 1, 1);
  if (plain) {
    memcpy(plain, out.pbData, out.cbData);
    a = strchr(plain, '\n');
    b = a ? strchr(a + 1, '\n') : NULL;
    c = b ? strchr(b + 1, '\n') : NULL;
    if (c) {
      *a = 0; *b = 0; *c = 0;
      if (strcmp(plain, g_test_host) == 0 && a[1] && b[1]) {
        snprintf(user, user_n, "%s", a + 1);
        snprintf(token, token_n, "%s", b + 1);
        ok = 1;
      }
    }
    SecureZeroMemory(plain, out.cbData);
    free(plain);
  }
  SecureZeroMemory(out.pbData, out.cbData);
  LocalFree(out.pbData);
  return ok;
}

static void forget(const wchar_t* root, int login_too)
{
  wchar_t path[1024];
#ifdef SKYO_RA_DEV
  if (g_dev_quiet) return;
#endif
  if (login_too) { data_path(path, 1024, root, L"login.bin"); DeleteFileW(path); }
  data_path(path, 1024, root, L"list.json"); DeleteFileW(path);
  data_path(path, 1024, root, L"addresses.txt"); if (login_too) DeleteFileW(path);
}

/* ------------------------------------------------------------------ rcheevos */
typedef struct { int done, result; char message[300]; } wait_t;
static void RC_CCONV done_cb(int result, const char* error_message, rc_client_t* client, void* userdata)
{
  wait_t* w = (wait_t*)userdata;
  (void)client;
  w->done = 1;
  w->result = result;
  snprintf(w->message, sizeof(w->message), "%s", error_message ? error_message : "");
}

static void hash_callbacks(struct rc_hash_callbacks* cb)
{
  memset(cb, 0, sizeof(*cb));
  rc_hash_get_default_cdreader(&cb->cdreader);
}

static rc_client_t* make_client(void)
{
  struct rc_hash_callbacks cb;
  rc_client_t* client = rc_client_create(read_memory, server_call);
  if (!client) return NULL;
  rc_client_set_hardcore_enabled(client, 0);          /* first thing, and never set to 1 */
  rc_client_set_spectator_mode_enabled(client, 1);    /* before any game is loaded: no session, no unlock */
  hash_callbacks(&cb);
  rc_client_set_hash_callbacks(client, &cb);
  if (g_test_host[0]) rc_client_set_host(client, g_test_host);
  return client;
}

/* what to tell the launcher about a failed server call */
static const char* failure_code(int result)
{
  switch (result) {
    case RC_INVALID_CREDENTIALS: return "bad_login";
    case RC_EXPIRED_TOKEN: return "expired";
    case RC_NO_RESPONSE: return "offline";
    default: return "server";
  }
}

/* ------------------------------------------------------------------ commands */
static int read_secret_line(char* out, size_t n)
{
  HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
  size_t len = 0;
  for (;;) {
    char c;
    DWORD got = 0;
    if (!ReadFile(in, &c, 1, &got, NULL) || !got) break;
    if (c == '\n') break;
    if (c != '\r' && len + 1 < n) out[len++] = c;
  }
  out[len] = 0;
  if (len >= 3 && memcmp(out, "\xEF\xBB\xBF", 3) == 0) memmove(out, out + 3, len - 2);   /* a byte order mark from the writer */
  return out[0] != 0;
}

static int cmd_login(const wchar_t* root)
{
  char user[128], password[256];
  rc_client_t* client;
  wait_t w = { 0 };
  const rc_client_user_t* info;
  int rc;
  if (!read_secret_line(user, sizeof(user)) || !read_secret_line(password, sizeof(password)))
    return finish(0, "bad_login", "Type your user name and your password.");
  client = make_client();
  if (!client) return finish(0, "error", "Out of memory.");
  rc_client_begin_login_with_password(client, user, password, done_cb, &w);
  SecureZeroMemory(password, sizeof(password));
  info = w.done && w.result == RC_OK ? rc_client_get_user_info(client) : NULL;
  if (!info) {
    rc = finish(0, failure_code(w.result), w.message);
  }
  else {
    forget(root, 1);   /* what another user had is not shown to this one */
    if (!store_login(root, info->username, info->token)) rc = finish(0, "error", "The login could not be saved on this PC.");
    else {
      g_res.logged_in = 1;
      snprintf(g_res.user, sizeof(g_res.user), "%s", info->display_name);
      rc = finish(1, "ok", NULL);
    }
  }
  rc_client_destroy(client);
  return rc;
}

/* logs in with the stored token and loads the set for the disc. NULL = it failed and the answer line is printed. */
static rc_client_t* open_set(const wchar_t* root, const wchar_t* iso, rc_api_fetch_game_sets_response_t* sets, char* user, size_t user_n, char* token, size_t token_n, int* rc)
{
  rc_client_t* client;
  wait_t w = { 0 }, g = { 0 };
  const rc_client_user_t* info;
  const rc_client_game_t* game;
  rc_api_server_response_t response;
  char* iso8;

  if (!load_login(root, user, user_n, token, token_n)) { *rc = finish(0, "logged_out", "Not logged in."); return NULL; }
  g_res.logged_in = 1;
  snprintf(g_res.user, sizeof(g_res.user), "%s", user);
  if (GetFileAttributesW(iso) == INVALID_FILE_ATTRIBUTES) { *rc = finish(0, "no_disc", "The disc image was not found."); return NULL; }
  client = make_client();
  if (!client) { *rc = finish(0, "error", "Out of memory."); return NULL; }

  rc_client_begin_login_with_token(client, user, token, done_cb, &w);
  info = w.done && w.result == RC_OK ? rc_client_get_user_info(client) : NULL;
  if (!info) {
    if (w.result == RC_INVALID_CREDENTIALS || w.result == RC_EXPIRED_TOKEN) {
      forget(root, 1);
      g_res.logged_in = 0; g_res.user[0] = 0;
      *rc = finish(0, "expired", "The saved login no longer works. Please log in again.");
    }
    else *rc = finish(0, failure_code(w.result), w.message);
    rc_client_destroy(client);
    return NULL;
  }
  snprintf(g_res.user, sizeof(g_res.user), "%s", info->display_name);
  snprintf(user, user_n, "%s", info->username);

  iso8 = to_utf8(iso);
  rc_client_begin_identify_and_load_game(client, RC_CONSOLE_PLAYSTATION_2, iso8, NULL, 0, done_cb, &g);
  free(iso8);
  game = g.done && g.result == RC_OK ? rc_client_get_game_info(client) : NULL;
  if (!game || !g_sets_body) {
    if (g.done && g.result == RC_NO_GAME_LOADED) *rc = finish(0, "unknown_game", "RetroAchievements does not know this disc image.");
    else *rc = finish(0, g.done ? failure_code(g.result) : "error", g.message);
    rc_client_destroy(client);
    return NULL;
  }
  snprintf(g_res.hash, sizeof(g_res.hash), "%s", game->hash ? game->hash : "");

  memset(&response, 0, sizeof(response));
  response.body = g_sets_body;
  response.body_length = g_sets_len;
  response.http_status_code = g_sets_status;
  if (rc_api_process_fetch_game_sets_server_response(sets, &response) != RC_OK || !sets->response.succeeded) {
    *rc = finish(0, "server", "The set could not be read.");
    rc_client_destroy(client);
    return NULL;
  }
  return client;
}

/* what the player has earned: rc_client does not ask in spectator mode (no session is started), so ask by itself. ids is grown. */
static int fetch_unlocks(const char* user, const char* token, uint32_t game_id, int hardcore, uint32_t** ids, uint32_t* count, int* result, char* why, size_t why_n)
{
  rc_api_fetch_user_unlocks_request_t params;
  rc_api_fetch_user_unlocks_response_t unlocks;
  rc_api_request_t request;
  rc_api_server_response_t response;
  rc_api_host_t host;
  str_t body = { 0 };
  int status, ok = 0;
  uint32_t* grown;

  memset(&params, 0, sizeof(params));
  params.username = user;
  params.api_token = token;
  params.game_id = game_id;
  params.hardcore = (uint32_t)hardcore;
  memset(&host, 0, sizeof(host));
  host.host = g_test_host[0] ? g_test_host : NULL;
  *result = RC_INVALID_STATE;
  if (rc_api_init_fetch_user_unlocks_request_hosted(&request, &params, &host) != RC_OK) return 0;
  if (!request_is(request.post_data, "unlocks")) { rc_api_destroy_request(&request); return 0; }
  status = http_do(request.url, request.post_data, request.content_type, &body, BODY_MAX, why, why_n);
  memset(&response, 0, sizeof(response));
  if (!status) {
    response.body = why;
    response.body_length = strlen(why);
    response.http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
  }
  else {
    response.body = body.p ? body.p : "";
    response.body_length = body.len;
    response.http_status_code = status;
  }
  *result = rc_api_process_fetch_user_unlocks_server_response(&unlocks, &response);
  if (*result == RC_OK && unlocks.response.succeeded && status == 200) {
    grown = (uint32_t*)realloc(*ids, (*count + unlocks.num_achievement_ids + 1) * sizeof(uint32_t));
    if (grown) {
      *ids = grown;
      memcpy(grown + *count, unlocks.achievement_ids, unlocks.num_achievement_ids * sizeof(uint32_t));
      *count += unlocks.num_achievement_ids;
      ok = 1;
    }
  }
  else {
    snprintf(why, why_n, "%s", unlocks.response.error_message ? unlocks.response.error_message : "The server gave no usable answer.");
    if (*result == RC_OK) *result = RC_API_FAILURE;
  }
  rc_api_destroy_fetch_user_unlocks_response(&unlocks);
  rc_api_destroy_request(&request);
  free(body.p);
  return ok;
}

static int has_id(const uint32_t* ids, uint32_t n, uint32_t id)
{
  uint32_t i;
  for (i = 0; i < n; ++i) if (ids[i] == id) return 1;
  return 0;
}

static void badge_file(const char* name, char* out, size_t n)   /* letters and digits only: it becomes a file name */
{
  size_t k = 0;
  for (; name && *name && k + 5 < n && k < 32; ++name)
    if ((*name >= '0' && *name <= '9') || (*name >= 'a' && *name <= 'z') || (*name >= 'A' && *name <= 'Z') || *name == '_') out[k++] = *name;
  out[k] = 0;
  if (k) strcat(out, ".png");
}

static void fetch_badge(const wchar_t* root, const char* name, const char* url)
{
  wchar_t rel[128], path[1024];
  wchar_t* wname;
  str_t body = { 0 };
  char why[160];
  if (!name[0] || !url || !url[0]) return;
  wname = to_wide(name);
  _snwprintf(rel, 128, L"badges\\%ls", wname);
  rel[127] = 0;
  free(wname);
  data_path(path, 1024, root, rel);
  if (GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES) return;   /* cached */
  if (http_do(url, NULL, NULL, &body, BADGE_MAX, why, sizeof(why)) == 200 && body.len > 8 && memcmp(body.p, "\x89PNG\r\n\x1a\n", 8) == 0)
    write_file(path, body.p, body.len);
  free(body.p);
}

static int cmd_list(const wchar_t* root, const wchar_t* iso)
{
  rc_api_fetch_game_sets_response_t sets;
  char user[128], token[128], why[300] = "";
  rc_client_t* client;
  uint32_t *soft = NULL, *hard = NULL, nsoft = 0, nhard = 0, s, i;
  str_t j = { 0 };
  wchar_t path[1024];
  char notice[400] = "";
  int rc = 1, result = RC_OK, first = 1;

  client = open_set(root, iso, &sets, user, sizeof(user), token, sizeof(token), &rc);
  if (!client) return rc;
  for (s = 0; s < sets.num_sets; ++s) {
    uint32_t id = sets.sets[s].game_id ? sets.sets[s].game_id : sets.id, k;
    for (k = 0; k < s; ++k) if (sets.sets[k].game_id == sets.sets[s].game_id) break;
    if (k < s) continue;
    if (!fetch_unlocks(user, token, id, 0, &soft, &nsoft, &result, why, sizeof(why)) ||
        !fetch_unlocks(user, token, id, 1, &hard, &nhard, &result, why, sizeof(why))) {
      /* without this every row would look unearned: keep the last list instead */
      return finish(0, failure_code(result), why);
    }
  }
  SecureZeroMemory(token, sizeof(token));

  str_printf(&j, "{\"gameId\":%u,\"hash\":\"%s\",\"fetched\":%lld,\"title\":", sets.id, g_res.hash, (long long)time(NULL));
  str_json(&j, sets.title);
  str_puts(&j, ",\"items\":[");
  for (s = 0; s < sets.num_sets; ++s) {
    for (i = 0; i < sets.sets[s].num_achievements; ++i) {
      const rc_api_achievement_definition_t* a = &sets.sets[s].achievements[i];
      char badge[48];
      int is_soft, is_hard;
      if (a->category != RC_ACHIEVEMENT_CATEGORY_CORE) continue;
      if (a->id >= WARNING_ID) {
        snprintf(notice, sizeof(notice), "%s: %s", a->title, a->description);
        continue;
      }
      is_soft = has_id(soft, nsoft, a->id);
      is_hard = has_id(hard, nhard, a->id);
      badge_file(a->badge_name, badge, sizeof(badge));
      str_printf(&j, "%s{\"id\":%u,\"points\":%u,\"softcore\":%s,\"hardcore\":%s,\"badge\":\"%s\",\"title\":",
                 first ? "" : ",", a->id, a->points, is_soft ? "true" : "false", is_hard ? "true" : "false", badge);
      str_json(&j, a->title);
      str_puts(&j, ",\"description\":");
      str_json(&j, a->description);
      str_puts(&j, "}");
      first = 0;
      g_res.count++;
      if (is_soft || is_hard) g_res.earned++;
    }
  }
  str_puts(&j, "],\"notice\":");
  str_json(&j, notice);
  str_puts(&j, "}\n");

  data_path(path, 1024, root, L"badges");
  CreateDirectoryW(path, NULL);
  for (s = 0; s < sets.num_sets; ++s) {
    for (i = 0; i < sets.sets[s].num_achievements; ++i) {
      const rc_api_achievement_definition_t* a = &sets.sets[s].achievements[i];
      char badge[48];
      if (a->category != RC_ACHIEVEMENT_CATEGORY_CORE || a->id >= WARNING_ID) continue;
      badge_file(a->badge_name, badge, sizeof(badge));
      fetch_badge(root, badge, a->badge_url);
    }
  }
  data_path(path, 1024, root, L"list.json");
  if (!write_file(path, j.p, j.len)) rc = finish(0, "error", "The list could not be saved on this PC.");
  else rc = finish(1, "ok", NULL);
  free(j.p); free(soft); free(hard);
  rc_api_destroy_fetch_game_sets_response(&sets);
  rc_client_destroy(client);
  return rc;
}

/* ------------------------------------------------------------------ the developer's list of addresses (stays on this PC) */
static const char* size_name(uint8_t size)
{
  static const char* names[] = { "8-bit", "16-bit", "24-bit", "32-bit", "low4", "high4", "bit0", "bit1", "bit2", "bit3", "bit4", "bit5", "bit6", "bit7",
                                 "bitcount", "16-bit-BE", "24-bit-BE", "32-bit-BE", "float", "MBF32", "MBF32-LE", "float-BE", "double32", "double32-BE", "variable" };
  return size < sizeof(names) / sizeof(names[0]) ? names[size] : "?";
}
static const char* oper_name(uint8_t oper)
{
  static const char* names[] = { "=", "<", "<=", ">", ">=", "!=", "none", "*", "/", "&", "^", "%", "+", "-", "sub-from", "+", "-", "indirect" };
  return oper < sizeof(names) / sizeof(names[0]) ? names[oper] : "?";
}
static void operand_text(str_t* s, const rc_operand_t* op, int depth)
{
  if (depth > 16) { str_puts(s, "..."); return; }
  if (!rc_operand_is_memref(op)) {
    if (op->type == RC_OPERAND_CONST) str_printf(s, "0x%X", op->value.num);
    else if (op->type == RC_OPERAND_FP) str_printf(s, "%g", op->value.dbl);
    else str_puts(s, "{recall}");
    return;
  }
  {
    const rc_memref_t* m = op->value.memref;
    if (m->value.memref_type == RC_MEMREF_TYPE_MEMREF) str_printf(s, "mem(0x%08X,%s)", m->address, size_name(m->value.size));
    else if (m->value.memref_type == RC_MEMREF_TYPE_MODIFIED_MEMREF) {
      const rc_modified_memref_t* mm = (const rc_modified_memref_t*)m;
      int indirect = mm->modifier_type == RC_OPERATOR_INDIRECT_READ;
      str_puts(s, indirect ? "mem([" : "(");
      operand_text(s, &mm->parent, depth + 1);
      str_printf(s, " %s ", indirect ? "+" : oper_name(mm->modifier_type));
      operand_text(s, &mm->modifier, depth + 1);
      if (indirect) str_printf(s, "],%s)", size_name(mm->memref.value.size));
      else str_puts(s, ")");
    }
    else str_puts(s, "{value}");
  }
}

typedef struct { uint32_t address; uint8_t size, pointer; char who[40]; } read_t;
typedef struct { read_t* p; size_t n, cap; } reads_t;
static void add_read(reads_t* r, uint32_t address, uint8_t size, int pointer, const char* who)
{
  if (r->n == r->cap) {
    r->cap = r->cap * 2 + 256;
    r->p = (read_t*)realloc(r->p, r->cap * sizeof(read_t));
    if (!r->p) exit(3);
  }
  r->p[r->n].address = address; r->p[r->n].size = size; r->p[r->n].pointer = (uint8_t)pointer;
  snprintf(r->p[r->n].who, sizeof(r->p[r->n].who), "%s", who);
  r->n++;
}
static int cmp_read(const void* a, const void* b)
{
  const read_t* x = (const read_t*)a;
  const read_t* y = (const read_t*)b;
  if (x->address != y->address) return x->address < y->address ? -1 : 1;
  if (x->size != y->size) return (int)x->size - (int)y->size;
  return strcmp(x->who, y->who);
}
static void mark_pointers(const rc_operand_t* op, reads_t* r, size_t from, int depth)
{
  if (depth > 16 || !rc_operand_is_memref(op)) return;
  if (op->value.memref->value.memref_type == RC_MEMREF_TYPE_MEMREF) {
    size_t i;
    for (i = from; i < r->n; ++i)
      if (r->p[i].address == op->value.memref->address && r->p[i].size == op->value.memref->value.size) r->p[i].pointer = 1;
  }
  else if (op->value.memref->value.memref_type == RC_MEMREF_TYPE_MODIFIED_MEMREF) {
    const rc_modified_memref_t* mm = (const rc_modified_memref_t*)op->value.memref;
    mark_pointers(&mm->parent, r, from, depth + 1);
    mark_pointers(&mm->modifier, r, from, depth + 1);
  }
}
static void dump_memrefs(str_t* out, const rc_memrefs_t* memrefs, reads_t* all, const char* who)
{
  const rc_memref_list_t* l;
  const rc_modified_memref_list_t* ml;
  size_t from = all->n;
  uint32_t i;
  if (!memrefs || (!rc_memrefs_count_memrefs(memrefs) && !rc_memrefs_count_modified_memrefs(memrefs))) { str_puts(out, "    (no memory is read)\n"); return; }
  for (l = &memrefs->memrefs; l; l = l->next) {
    for (i = 0; i < l->count; ++i) {
      add_read(all, l->items[i].address, l->items[i].value.size, 0, who);
      str_printf(out, "    0x%08X  %s\n", l->items[i].address, size_name(l->items[i].value.size));
    }
  }
  for (ml = &memrefs->modified_memrefs; ml; ml = ml->next) {
    for (i = 0; i < ml->count; ++i) {
      const rc_modified_memref_t* mm = &ml->items[i];
      str_t e = { 0 };
      rc_operand_t self;
      if (mm->modifier_type != RC_OPERATOR_INDIRECT_READ) continue;   /* sums of the reads above */
      memset(&self, 0, sizeof(self));
      self.type = RC_OPERAND_ADDRESS;
      self.value.memref = (rc_memref_t*)&mm->memref;
      operand_text(&e, &self, 0);
      str_printf(out, "    INDIRECT (AddAddress) depth %u: ", (unsigned)mm->depth);
      str_puts(out, e.p ? e.p : "?");
      str_puts(out, "\n");
      free(e.p);
      mark_pointers(&mm->parent, all, from, 0);
      mark_pointers(&mm->modifier, all, from, 0);
    }
  }
}

static int cmd_addresses(const wchar_t* root, const wchar_t* iso)
{
  rc_api_fetch_game_sets_response_t sets;
  char user[128], token[128], who[40];
  rc_client_t* client;
  str_t out = { 0 };
  reads_t all = { 0 };
  wchar_t path[1024];
  uint32_t s, i;
  size_t k;
  int rc = 1, size;

  client = open_set(root, iso, &sets, user, sizeof(user), token, sizeof(token), &rc);
  if (!client) return rc;
  SecureZeroMemory(token, sizeof(token));
  str_printf(&out, "Sky Odyssey: every memory address the RetroAchievements set reads. LOCAL FILE, for development: do not publish.\n"
                   "Game %u, hash %s. Addresses are PS2 main memory offsets (0x02000000 and up = scratchpad). Sizes are what is read\n"
                   "(bit and half-byte tests read the 8-bit byte). INDIRECT = the address is computed from a value in memory (AddAddress).\n",
             sets.id, g_res.hash);
  for (s = 0; s < sets.num_sets; ++s) {
    for (i = 0; i < sets.sets[s].num_achievements; ++i) {
      const rc_api_achievement_definition_t* a = &sets.sets[s].achievements[i];
      void* buffer;
      if (a->id >= WARNING_ID) continue;
      str_printf(&out, "\nACHIEVEMENT %u%s  %s\n", a->id, a->category == RC_ACHIEVEMENT_CATEGORY_CORE ? "" : " (unofficial)", a->title);
      snprintf(who, sizeof(who), "A%u", a->id);
      size = rc_trigger_size(a->definition);
      if (size < 0) { str_printf(&out, "    could not be parsed (%s)\n", rc_error_str(size)); continue; }
      buffer = malloc((size_t)size);
      if (!buffer) exit(3);
      {
        rc_trigger_t* t = rc_parse_trigger(buffer, a->definition, NULL, 0);
        dump_memrefs(&out, t ? rc_trigger_get_memrefs(t) : NULL, &all, who);
      }
      free(buffer);
    }
    for (i = 0; i < sets.sets[s].num_leaderboards; ++i) {
      const rc_api_leaderboard_definition_t* b = &sets.sets[s].leaderboards[i];
      void* buffer;
      str_printf(&out, "\nLEADERBOARD %u  %s\n", b->id, b->title);
      snprintf(who, sizeof(who), "L%u", b->id);
      size = rc_lboard_size(b->definition);
      if (size < 0) { str_printf(&out, "    could not be parsed (%s)\n", rc_error_str(size)); continue; }
      buffer = malloc((size_t)size);
      if (!buffer) exit(3);
      {
        rc_lboard_t* lb = rc_parse_lboard(buffer, b->definition, NULL, 0);
        dump_memrefs(&out, lb && lb->has_memrefs ? &((rc_lboard_with_memrefs_t*)lb)->memrefs : NULL, &all, who);
      }
      free(buffer);
    }
  }
  if (sets.rich_presence_script && sets.rich_presence_script[0]) {
    str_puts(&out, "\nRICH PRESENCE\n");
    size = rc_richpresence_size(sets.rich_presence_script);
    if (size < 0) str_printf(&out, "    could not be parsed (%s)\n", rc_error_str(size));
    else {
      void* buffer = malloc((size_t)size);
      rc_richpresence_t* rp;
      if (!buffer) exit(3);
      rp = rc_parse_richpresence(buffer, sets.rich_presence_script, NULL, 0);
      dump_memrefs(&out, rp ? rc_richpresence_get_memrefs(rp) : NULL, &all, "RP");
      free(buffer);
    }
  }

  str_puts(&out, "\nALL FIXED ADDRESSES (address, size, 'pointer' = also used to compute another address, who reads it)\n");
  if (all.n) qsort(all.p, all.n, sizeof(read_t), cmp_read);
  for (k = 0; k < all.n;) {
    size_t e = k;
    int pointer = 0;
    for (; e < all.n && all.p[e].address == all.p[k].address && all.p[e].size == all.p[k].size; ++e) pointer |= all.p[e].pointer;
    str_printf(&out, "0x%08X  %-10s %-8s", all.p[k].address, size_name(all.p[k].size), pointer ? "pointer" : "");
    for (; k < e; ++k) { str_puts(&out, " "); str_puts(&out, all.p[k].who); }
    str_puts(&out, "\n");
    g_res.count++;
  }

  data_path(path, 1024, root, L"addresses.txt");
  if (!write_file(path, out.p, out.len)) rc = finish(0, "error", "The address list could not be written.");
  else rc = finish(1, "ok", "Written to ra\\addresses.txt in the install folder.");
  free(out.p); free(all.p);
  rc_api_destroy_fetch_game_sets_response(&sets);
  rc_client_destroy(client);
  return rc;
}

#ifdef SKYO_RA_DEV
/* developer only (build_ra.ps1 -Dev, never in the player's build): the server's answer for the set, as received, into a local
 * file, so that a test build of the game can load it without talking to anyone. The stored login is only read. The user name
 * and the token are blanked if the answer should hold them. LOCAL FILE: never commit or ship it. */
static void blank_all(char* body, const char* what)
{
  size_t n = strlen(what);
  char* p = body;
  if (n < 2) return;
  while ((p = strstr(p, what)) != NULL) { memset(p, 'x', n); p += n; }
}
static int cmd_saveset(const wchar_t* root, const wchar_t* iso, const wchar_t* out)
{
  rc_api_fetch_game_sets_response_t sets;
  char user[128], token[128];
  rc_client_t* client;
  int rc = 1;
  uint32_t s;
  g_dev_quiet = 1;
  client = open_set(root, iso, &sets, user, sizeof(user), token, sizeof(token), &rc);
  if (!client) return rc;
  blank_all(g_sets_body, token);
  blank_all(g_sets_body, user);
  blank_all(g_sets_body, g_res.user);
  SecureZeroMemory(token, sizeof(token));
  for (s = 0; s < sets.num_sets; ++s) g_res.count += (int)sets.sets[s].num_achievements;
  if (!write_file(out, g_sets_body, strlen(g_sets_body))) rc = finish(0, "error", "");
  else rc = finish(1, "ok", NULL);
  rc_api_destroy_fetch_game_sets_response(&sets);
  rc_client_destroy(client);
  return rc;
}
#endif

static int cmd_hash(const wchar_t* iso)
{
  struct rc_hash_iterator it;
  struct rc_hash_callbacks cb;
  char* iso8 = to_utf8(iso);
  int ok;
  rc_hash_initialize_iterator(&it, iso8, NULL, 0);
  hash_callbacks(&cb);
  it.callbacks.cdreader = cb.cdreader;
  ok = rc_hash_generate(g_res.hash, RC_CONSOLE_PLAYSTATION_2, &it);
  rc_hash_destroy_iterator(&it);
  free(iso8);
  if (!ok) { g_res.hash[0] = 0; return finish(0, "no_disc", "No hash could be made from that file."); }
  return finish(1, "ok", NULL);
}

/* "<name>/<version> (Windows <n>) rcheevos/<version>", the same on every request */
static void make_agent(void)
{
  typedef LONG (WINAPI *version_t)(OSVERSIONINFOW*);
  OSVERSIONINFOW v;
  version_t get = (version_t)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
  unsigned n = 10;
  char clause[64] = "", agent[256];
  rc_client_t* client;
  wchar_t* w;
  memset(&v, 0, sizeof(v));
  v.dwOSVersionInfoSize = sizeof(v);
  if (get && get(&v) == 0) n = v.dwMajorVersion == 10 && v.dwBuildNumber >= 22000 ? 11 : v.dwMajorVersion;
  client = rc_client_create(read_memory, server_call);
  if (client) {
    rc_client_set_hardcore_enabled(client, 0);
    rc_client_get_user_agent_clause(client, clause, sizeof(clause));
    rc_client_destroy(client);
  }
  snprintf(agent, sizeof(agent), "Ultimate-Sky-Odyssey-recomp/%s (Windows %u) %s", SKYO_RA_VERSION, n, clause);
  w = to_wide(agent);
  wcsncpy(g_agent, w, 255);
  free(w);
}

int wmain(int argc, wchar_t** argv)
{
  const wchar_t *cmd = argc > 1 ? argv[1] : L"", *root = NULL, *iso = NULL;
  wchar_t dir[1024];
  int i;
#ifdef SKYO_RA_DEV
  const wchar_t* out = NULL;
  for (i = 2; i + 1 < argc; i += 2) if (!wcscmp(argv[i], L"--out")) out = argv[i + 1];
#endif
  for (i = 2; i + 1 < argc; i += 2) {
    if (!wcscmp(argv[i], L"--root")) root = argv[i + 1];
    else if (!wcscmp(argv[i], L"--iso")) iso = argv[i + 1];
  }
#ifdef SKYO_RA_TEST
  {
    const char* t = getenv("SKYO_RA_TEST_HOST");
    if (t && *t) {
      const char* p = t + strlen("http://127.0.0.1:");
      if (strncmp(t, "http://127.0.0.1:", strlen("http://127.0.0.1:")) != 0 || !*p || strlen(p) > 5 || strspn(p, "0123456789") != strlen(p))
        return finish(0, "test_host", "SKYO_RA_TEST_HOST must be http://127.0.0.1:<port>; nothing was sent.");
      snprintf(g_test_host, sizeof(g_test_host), "%s", t);
    }
  }
#endif
  if (!wcscmp(cmd, L"hash")) return iso ? cmd_hash(iso) : finish(0, "usage", "--iso is missing.");
  if (!root) return finish(0, "usage", "Commands: status, login, list, logout, hash, addresses; --root <install folder>.");
  data_path(dir, 1024, root, L"");
  if (!wcscmp(cmd, L"status")) {
    char token[128];
    g_res.logged_in = load_login(root, g_res.user, sizeof(g_res.user), token, sizeof(token));
    SecureZeroMemory(token, sizeof(token));
    return finish(1, "ok", NULL);
  }
  if (!wcscmp(cmd, L"logout")) {
    forget(root, 1);
    data_path(dir, 1024, root, L"login.bin");
    if (GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES) return finish(0, "error", "The saved login could not be deleted.");
    return finish(1, "ok", NULL);
  }
#ifdef SKYO_RA_DEV
  if (!wcscmp(cmd, L"saveset")) {
    if (!iso || !out) return finish(0, "usage", "--iso and --out are needed.");
    make_agent();
    return cmd_saveset(root, iso, out);
  }
#endif
  CreateDirectoryW(dir, NULL);
  make_agent();
  if (!wcscmp(cmd, L"login")) return cmd_login(root);
  if (!iso) return finish(0, "no_disc", "--iso is missing.");
  if (!wcscmp(cmd, L"list")) return cmd_list(root, iso);
  if (!wcscmp(cmd, L"addresses")) return cmd_addresses(root, iso);
  return finish(0, "usage", "Unknown command.");
}
