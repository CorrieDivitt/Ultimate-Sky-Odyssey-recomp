/* RetroAchievements inside the game (B166, version 1). The launcher's "Earn achievements while playing" starts the game with
 * SKYO_RA=1; without it nothing here runs and nothing is logged.
 *
 *   SKYO_RA=1              on (default off)
 *   SKYO_RA_DIR=<folder>   the install's ra folder: login.bin (the launcher's saved login, DPAPI) and unsent.txt
 *   SKYO_RA_VERSION=<n.n>  our version number, for the User-Agent
 *
 * CASUAL MODE ONLY: hardcore is switched off right after the client is made and never switched on; no leaderboard entry can
 * leave (they are not processed, and the server_call below lets through only login, set, session, ping and award, none of
 * them in hardcore). The achievement conditions are evaluated by rcheevos from the server's set; nothing is re-implemented.
 *
 * Threads: every rc_client call is on the emulation thread. Two worker threads do the disc hash, the reading of the saved
 * login and the https requests; their answers are queued and handed to rcheevos at the next vblank. The game never waits for
 * them, except for at most about 3 seconds at exit when an unlock is not sent yet.
 *
 * Nothing secret (token, password, user name) is ever logged, shown on screen or written by this file.
 *
 * SKYO_RA_TEST (compile switch, NOT in the build a player gets): the build then talks to http://127.0.0.1:<port> named in
 * SKYO_RA_TEST_HOST and to nothing else (without it the feature stays off), and reads two test variables:
 *   SKYO_RA_TEST_ALLOW_HARNESS=1        hidden runs, recordings and test switches do not keep the feature off
 *   SKYO_RA_TEST_PAUSE=<from>-<to>:<special|unlock|demo|clock|guide|markers|oldsave|wind>[,...]   pause reasons for a range of fields
 *
 * Uses rcheevos (MIT, Copyright (c) 2018 RetroAchievements.org).
 */
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>

#include "rc_client.h"
#include "rc_hash.h"
#include "rc_version.h"
#include "rc_api_runtime.h"
#include "skyo_ra_game.h"

/* One constant each: 1 makes it pause the achievements. RetroAchievements approved leaving these three at 0 (2026-12-27). */
#define PAUSE_ON_CLOCK_CONTROL 0
#define PAUSE_ON_LANDING_GUIDE 0
#define PAUSE_ON_FAR_MARKERS   0
#define PAUSE_ON_WIND          1   /* B218, owner decision: the WIND display is an aid; paused until that mission ends */

#ifndef WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY
#define WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY 4
#endif
#define RAM_BYTES 0x02000000u
#define SPR_BYTES 0x00004000u
#define NOTICE_ID 101000000u   /* the server's own notices ("Unknown Emulator") come as "achievements" above this number */
#define BODY_MAX (16u * 1024u * 1024u)
#define EXIT_WAIT_MS 3000u

/* game words (US disc) */
#define W_DEMO 0x283F80u    /* not 0 = attract demo or replay (seen 1 in the attract demos, B165; replay: read from the game's code, I105) */
#define W_END 0x283FBCu     /* end-of-mission word; 0 again when a flight is set up */
#define W_TIMER 0x283F00u   /* mission timer, 1/60 s */

enum { R_SPECIAL = 1, R_UNLOCK = 2, R_DEMO = 4, R_CLOCK = 8, R_GUIDE = 16, R_MARKERS = 32, R_OLDSAVE = 64, R_WIND = 128 };

static int g_state;              /* 0 = not looked yet, 1 = on, -1 = off */
static rc_client_t* g_client;
static const uint8_t* g_ram_at;
static const uint8_t* g_spr_at;
static uint64_t g_field, g_last_field;
static wchar_t g_dir[1024];
static wchar_t g_agent[256];
static char g_disc[2048];
static char g_test_host[64];     /* "" = the real server */
static int g_loaded;             /* the set is loaded: achievements are tracked */
static int g_failed;             /* one message was given; nothing more happens */
static int g_reasons, g_announced;
static int g_latch_special, g_latch_unlock;
static int g_latch_wind;   /* B218 */
static int g_latch_oldsave, g_saw_setup;   /* a quick save without a note was loaded */

/* ------------------------------------------------------------------ log: one line, one write */
static void say(const char* fmt, ...)
{
  char line[512];
  int n;
  va_list a;
  n = snprintf(line, sizeof(line), "[skyo-ra] ");
  va_start(a, fmt);
  vsnprintf(line + n, sizeof(line) - (size_t)n - 1, fmt, a);
  va_end(a);
  line[sizeof(line) - 2] = 0;
  n = (int)strlen(line);
  line[n++] = '\n';
  fwrite(line, 1, (size_t)n, stderr);
  fflush(stderr);
}

/* ------------------------------------------------------------------ messages for the player */
#define POPUPS 32
typedef struct { char line1[64], line2[64]; int ms; } popup_t;
static popup_t g_popups[POPUPS];
static unsigned g_popup_head, g_popup_count;

static void screen_text(char* out, size_t n, const char* in)   /* plain ASCII, cut with "..." */
{
  size_t k = 0;
  const unsigned char* p = (const unsigned char*)(in ? in : "");
  for (; *p && k + 1 < n; ++p) {
    if (*p >= 0x80) { if ((*p & 0xC0) == 0x80) continue; out[k++] = '?'; }
    else out[k++] = *p < 32 || *p == 127 ? ' ' : (char)*p;
  }
  out[k] = 0;
  if (*p && k >= 3) memcpy(out + k - 3, "...", 3);
}

static void popup(int ms, const char* line1, const char* line2)
{
  popup_t* p;
  if (g_popup_count == POPUPS) { g_popup_head = (g_popup_head + 1) % POPUPS; --g_popup_count; say("message queue full: the oldest message was dropped"); }
  p = &g_popups[(g_popup_head + g_popup_count++) % POPUPS];
  screen_text(p->line1, 48, line1);
  screen_text(p->line2, 48, line2);
  p->ms = ms;
  say("message: \"%s\" / \"%s\"", p->line1, p->line2);
}

int skyo_ra_game_popup(char* line1, char* line2, size_t line_size, int* ms)
{
  const popup_t* p;
  if (g_state != 1 || !g_popup_count || !line_size) return 0;
  p = &g_popups[g_popup_head];
  snprintf(line1, line_size, "%s", p->line1);
  snprintf(line2, line_size, "%s", p->line2);
  *ms = p->ms;
  g_popup_head = (g_popup_head + 1) % POPUPS;
  --g_popup_count;
  return 1;
}

/* ------------------------------------------------------------------ B169: what the menu's ACHIEVEMENTS page shows */
static SRWLOCK g_menu_lock = SRWLOCK_INIT;
static volatile LONG g_menu_version = 1;
static skyo_ra_menu g_menu = { 0, "ACHIEVEMENTS ARE OFF", "To switch them on: the launcher's Achievements tab.", "", 0, 0, 0, 0, { { 0, 0, "", "" } } };
static skyo_ra_menu g_menu_next;   /* emulation thread only: built here, then copied under the lock */
static int g_menu_dirty;           /* the loaded set has to be listed again */

unsigned skyo_ra_game_menu_version(void) { return (unsigned)g_menu_version; }

unsigned skyo_ra_game_menu_copy(skyo_ra_menu* out)
{
  unsigned v;
  AcquireSRWLockShared(&g_menu_lock);
  *out = g_menu;
  v = (unsigned)g_menu_version;
  ReleaseSRWLockShared(&g_menu_lock);
  return v;
}

static void menu_publish(void)
{
  AcquireSRWLockExclusive(&g_menu_lock);
  g_menu = g_menu_next;
  InterlockedIncrement(&g_menu_version);
  ReleaseSRWLockExclusive(&g_menu_lock);
}

static void menu_state(const char* message, const char* hint)   /* no list, only why */
{
  memset(&g_menu_next, 0, sizeof(g_menu_next));
  snprintf(g_menu_next.message, sizeof(g_menu_next.message), "%s", message);
  snprintf(g_menu_next.hint, sizeof(g_menu_next.hint), "%s", hint);
  menu_publish();
}

static const char* reason_text(unsigned reasons);
static void menu_list(void);

/* ------------------------------------------------------------------ jobs for the workers, answers for the emulation thread */
enum { JOB_INIT = 1, JOB_HTTP };
typedef struct job {
  struct job* next;
  int kind;
  char *url, *post, *ctype;
  rc_client_server_callback_t callback;   /* NULL = a resend at exit: nobody is told */
  void* data;
  uint32_t award_id;                      /* 0 = not an unlock */
  char name[24];
  /* the answer */
  int status;                             /* 0 = no answer */
  char* body;
  size_t body_len;
  char why[96];
  /* JOB_INIT */
  char hash[33];
  char user[128], token[128];
  int have_login;
} job_t;

/* unlocks that the server has not answered yet (kept so that the exit can try once more; memory only) */
#define AWARDS 64
typedef struct { uint32_t id; char *url, *post, *ctype; int flying, done; } award_t;
static award_t g_awards[AWARDS];
static unsigned g_award_n;

static CRITICAL_SECTION g_cs;
static CONDITION_VARIABLE g_cv_jobs, g_cv_awards;
static job_t *g_jobs, *g_done;

static void wipe_free(char* s)
{
  if (!s) return;
  SecureZeroMemory(s, strlen(s));
  free(s);
}

static void job_free(job_t* j)
{
  wipe_free(j->url);
  wipe_free(j->post);
  wipe_free(j->ctype);
  if (j->body) { SecureZeroMemory(j->body, j->body_len); free(j->body); }
  SecureZeroMemory(j, sizeof(*j));
  free(j);
}

static void push_back(job_t** list, job_t* j)
{
  while (*list) list = &(*list)->next;
  j->next = NULL;
  *list = j;
}

static void queue_job(job_t* j)
{
  EnterCriticalSection(&g_cs);
  push_back(&g_jobs, j);
  LeaveCriticalSection(&g_cs);
  WakeConditionVariable(&g_cv_jobs);
}

/* ------------------------------------------------------------------ https (WinHTTP, worker threads) */
/* Real build: https://retroachievements.org, port 443, no redirects. Test build: http://127.0.0.1 and nothing else. */
static int url_allowed(const URL_COMPONENTS* u, const wchar_t* host)
{
#ifdef SKYO_RA_TEST
  return u->nScheme == INTERNET_SCHEME_HTTP && wcscmp(host, L"127.0.0.1") == 0;
#else
  return u->nScheme == INTERNET_SCHEME_HTTPS && u->nPort == 443 && _wcsicmp(host, L"retroachievements.org") == 0;
#endif
}

static wchar_t* to_wide(const char* s)
{
  int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, NULL, 0);
  wchar_t* w = (wchar_t*)calloc((size_t)n + 1, sizeof(wchar_t));
  if (w) MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n);
  return w;
}

static void http_do(job_t* j)
{
  URL_COMPONENTS u;
  wchar_t host[256] = L"", path[1024] = L"", extra[1024] = L"", full[2048], header[256];
  wchar_t *wurl = to_wide(j->url), *ct = to_wide(j->ctype ? j->ctype : "application/x-www-form-urlencoded");
  HINTERNET ses = NULL, con = NULL, req = NULL;
  DWORD status = 0, size = sizeof(status), policy = WINHTTP_OPTION_REDIRECT_POLICY_NEVER, post_len;
  size_t cap = 0, len = 0;

  memset(&u, 0, sizeof(u));
  u.dwStructSize = sizeof(u);
  u.lpszHostName = host; u.dwHostNameLength = 256;
  u.lpszUrlPath = path; u.dwUrlPathLength = 1024;
  u.lpszExtraInfo = extra; u.dwExtraInfoLength = 1024;
  snprintf(j->why, sizeof(j->why), "could not reach the server");
  if (!wurl || !ct || !WinHttpCrackUrl(wurl, 0, 0, &u) || !url_allowed(&u, host)) {
    snprintf(j->why, sizeof(j->why), "refused: not the RetroAchievements server");
    goto done;
  }
  _snwprintf(full, 2048, L"%ls%ls", path, extra);
  full[2047] = 0;
#ifdef SKYO_RA_TEST
  ses = WinHttpOpen(g_agent, WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
#else
  ses = WinHttpOpen(g_agent, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
  if (!ses) ses = WinHttpOpen(g_agent, WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
#endif
  if (!ses) goto fail;
  WinHttpSetTimeouts(ses, 10000, 10000, 15000, 20000);
  con = WinHttpConnect(ses, host, u.nPort, 0);
  if (!con) goto fail;
  req = WinHttpOpenRequest(con, j->post ? L"POST" : L"GET", full, NULL, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES,
                           u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0);
  if (!req) goto fail;
  if (!WinHttpSetOption(req, WINHTTP_OPTION_REDIRECT_POLICY, &policy, sizeof(policy))) goto fail;
  _snwprintf(header, 256, L"Content-Type: %ls", ct);
  header[255] = 0;
  post_len = j->post ? (DWORD)strlen(j->post) : 0;
  if (!WinHttpSendRequest(req, j->post ? header : WINHTTP_NO_ADDITIONAL_HEADERS, j->post ? (DWORD)-1L : 0,
                          j->post ? (void*)j->post : WINHTTP_NO_REQUEST_DATA, post_len, post_len, 0)) goto fail;
  if (!WinHttpReceiveResponse(req, NULL)) goto fail;
  if (!WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
                           &status, &size, WINHTTP_NO_HEADER_INDEX)) goto fail;
  for (;;) {
    char buf[16384];
    DWORD got = 0;
    if (!WinHttpReadData(req, buf, sizeof(buf), &got)) goto fail;
    if (!got) break;
    if (len + got > BODY_MAX) { snprintf(j->why, sizeof(j->why), "the server's answer was too large"); goto done; }
    if (len + got + 1 > cap) {
      char* grown = (char*)malloc((len + got) * 2 + 1);
      if (!grown) goto fail;
      if (j->body) { memcpy(grown, j->body, len); SecureZeroMemory(j->body, len); free(j->body); }
      j->body = grown;
      cap = (len + got) * 2 + 1;
    }
    memcpy(j->body + len, buf, got);
    len += got;
    j->body[len] = 0;
    j->body_len = len;
    SecureZeroMemory(buf, got);   /* a login answer holds the token */
  }
  j->status = (int)status;
  goto done;
fail:
  snprintf(j->why, sizeof(j->why), "could not reach the server (Windows error %lu)", (unsigned long)GetLastError());
done:
  if (req) WinHttpCloseHandle(req);
  if (con) WinHttpCloseHandle(con);
  if (ses) WinHttpCloseHandle(ses);
  free(wurl);
  free(ct);
}

/* ------------------------------------------------------------------ the start work (worker): disc hash and saved login */
static const char ENTROPY[] = "SkyOdyssey-RetroAchievements-login";   /* as the launcher's helper (skyo_ra.c) */

static int load_login(char* user, size_t user_n, char* token, size_t token_n)
{
  wchar_t path[1100];
  BYTE buf[4096];
  DWORD got = 0;
  HANDLE h;
  DATA_BLOB in, ent, out;
  char *plain, *a, *b, *c;
  int ok = 0;
  _snwprintf(path, 1100, L"%ls\\login.bin", g_dir);
  path[1099] = 0;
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
      if (strcmp(plain, g_test_host) == 0 && a[1] && b[1]) {   /* a token stored for another server is never used */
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

static void do_init(job_t* j)
{
  struct rc_hash_iterator it;
  struct rc_hash_callbacks cb;
  memset(&cb, 0, sizeof(cb));
  rc_hash_get_default_cdreader(&cb.cdreader);
  rc_hash_initialize_iterator(&it, g_disc, NULL, 0);
  it.callbacks.cdreader = cb.cdreader;
  if (!rc_hash_generate(j->hash, RC_CONSOLE_PLAYSTATION_2, &it)) j->hash[0] = 0;
  rc_hash_destroy_iterator(&it);
  j->have_login = load_login(j->user, sizeof(j->user), j->token, sizeof(j->token));
}

/* Is this unlock finished with (accepted, or refused for good)? The same test rcheevos makes: it tries again without an answer, on the
   server's "busy" statuses, and whenever the answer holds no message of the server's own (an empty 4xx, say). */
static int award_settled(const job_t* j)
{
  rc_api_server_response_t r;
  rc_api_award_achievement_response_t a;
  int result, settled;
  const int s = j->status;
  if (!s) return 0;
  memset(&r, 0, sizeof(r));
  r.body = j->body ? j->body : "";
  r.body_length = j->body_len;
  r.http_status_code = s;
  result = rc_api_process_award_achievement_server_response(&a, &r);
  settled = (result == RC_OK && a.response.succeeded) ||
            (a.response.error_message && s != 429 && !(s >= 502 && s <= 504) && !(s >= 521 && s <= 525));
  rc_api_destroy_award_achievement_response(&a);
  return settled;
}

/* an unlock's request has been answered (or not): called with g_cs held */
static void award_answered(uint32_t id, int settled)
{
  unsigned i;
  for (i = 0; i < g_award_n; ++i) {
    if (g_awards[i].id != id) continue;
    g_awards[i].flying = 0;
    if (settled) {
      g_awards[i].done = 1;
      wipe_free(g_awards[i].url); wipe_free(g_awards[i].post); wipe_free(g_awards[i].ctype);
      g_awards[i].url = g_awards[i].post = g_awards[i].ctype = NULL;
    }
  }
  WakeAllConditionVariable(&g_cv_awards);
}

static DWORD WINAPI worker(LPVOID arg)
{
  (void)arg;
  for (;;) {
    job_t* j;
    int settled;
    EnterCriticalSection(&g_cs);
    while (!g_jobs) SleepConditionVariableCS(&g_cv_jobs, &g_cs, INFINITE);
    j = g_jobs;
    g_jobs = j->next;
    LeaveCriticalSection(&g_cs);
    if (j->kind == JOB_INIT) do_init(j);
    else http_do(j);
    settled = j->award_id ? award_settled(j) : 0;
    EnterCriticalSection(&g_cs);
    if (j->award_id) award_answered(j->award_id, settled);
    push_back(&g_done, j);
    LeaveCriticalSection(&g_cs);
  }
  return 0;
}

/* ------------------------------------------------------------------ rcheevos' server */
static int request_is(const char* post, const char* name)
{
  size_t n = strlen(name);
  return post && strncmp(post, "r=", 2) == 0 && strncmp(post + 2, name, n) == 0 && (post[2 + n] == '&' || !post[2 + n]);
}

static const char* param(const char* post, const char* key)   /* key = "&x=" */
{
  const char* p = post ? strstr(post, key) : NULL;
  return p ? p + strlen(key) : NULL;
}

/* the last gate: casual mode, no leaderboard entry, no password, and nothing we have not decided on */
static const char* request_allowed(const char* post)
{
  const char* h = param(post, "&h=");
  if (param(post, "&p=")) return NULL;
  if (request_is(post, "login2")) return "login";
  if (request_is(post, "achievementsets")) return "set";
  if (h && *h == '1') return NULL;
  if (request_is(post, "startsession")) return "session";
  if (request_is(post, "ping")) return "ping";
  if (request_is(post, "awardachievement")) return h && *h == '0' ? "unlock" : NULL;
  return NULL;
}

static void RC_CCONV server_call(const rc_api_request_t* request, rc_client_server_callback_t callback, void* data, rc_client_t* client)
{
  const char* name = request_allowed(request->post_data);
  rc_api_server_response_t response;
  job_t* j;
  (void)client;
  j = name ? (job_t*)calloc(1, sizeof(*j)) : NULL;
  if (j) {
    j->kind = JOB_HTTP;
    j->url = _strdup(request->url);
    j->post = request->post_data ? _strdup(request->post_data) : NULL;
    j->ctype = request->content_type ? _strdup(request->content_type) : NULL;
    j->callback = callback;
    j->data = data;
    snprintf(j->name, sizeof(j->name), "%s", name);
  }
  if (!j || !j->url) {
    if (j) job_free(j);
    memset(&response, 0, sizeof(response));
    response.body = "refused by the game: not one of the requests it sends";
    response.body_length = strlen(response.body);
    response.http_status_code = RC_API_SERVER_RESPONSE_CLIENT_ERROR;
    say("a request was refused before it left this PC");
    callback(&response, data);
    return;
  }
  if (!strcmp(name, "unlock")) {
    const char* a = param(j->post, "&a=");
    unsigned i;
    j->award_id = a ? (uint32_t)strtoul(a, NULL, 10) : 0;
    EnterCriticalSection(&g_cs);
    for (i = 0; i < g_award_n && g_awards[i].id != j->award_id; ++i) {}
    if (j->award_id && i < AWARDS) {
      if (i == g_award_n) { memset(&g_awards[i], 0, sizeof(g_awards[i])); g_awards[i].id = j->award_id; ++g_award_n; }
      wipe_free(g_awards[i].url); wipe_free(g_awards[i].post); wipe_free(g_awards[i].ctype);
      g_awards[i].url = _strdup(j->url);
      g_awards[i].post = j->post ? _strdup(j->post) : NULL;
      g_awards[i].ctype = j->ctype ? _strdup(j->ctype) : NULL;
      g_awards[i].flying = 1;
      g_awards[i].done = 0;
    }
    LeaveCriticalSection(&g_cs);
    say("sending unlock %u (casual)", j->award_id);
  }
  else say("sending request: %s", name);
  queue_job(j);
}

/* RetroAchievements' PS2 map: main memory from 0, the scratchpad from 0x02000000 */
static uint32_t RC_CCONV read_memory(uint32_t address, uint8_t* buffer, uint32_t num_bytes, rc_client_t* client)
{
  (void)client;
  if (!g_ram_at) return 0;
  if (address < RAM_BYTES && num_bytes <= RAM_BYTES - address) { memcpy(buffer, g_ram_at + address, num_bytes); return num_bytes; }
  if (address >= RAM_BYTES && address < RAM_BYTES + SPR_BYTES && num_bytes <= RAM_BYTES + SPR_BYTES - address) {
    memcpy(buffer, g_spr_at + (address - RAM_BYTES), num_bytes);
    return num_bytes;
  }
  return 0;
}

static uint32_t peek32(uint32_t address)
{
  uint32_t v = 0;
  if (g_ram_at && address + 4 <= RAM_BYTES) memcpy(&v, g_ram_at + address, 4);
  return v;
}

static void RC_CCONV on_event(const rc_client_event_t* e, rc_client_t* client)
{
  char line[64];
  (void)client;
  switch (e->type) {
    case RC_CLIENT_EVENT_ACHIEVEMENT_TRIGGERED:
      g_menu_dirty = 1;
      if (e->achievement->id >= NOTICE_ID) {
        say("server notice (not an achievement): %u \"%s\"", e->achievement->id, e->achievement->title);
        popup(5000, "NOTICE FROM RETROACHIEVEMENTS", e->achievement->title);
      }
      else {
        say("field %llu achievement %u \"%s\" (%u points)", (unsigned long long)g_field, e->achievement->id, e->achievement->title, e->achievement->points);
        snprintf(line, sizeof(line), "ACHIEVEMENT UNLOCKED - %u POINTS", e->achievement->points);
        popup(5000, line, e->achievement->title);
      }
      break;
    case RC_CLIENT_EVENT_GAME_COMPLETED:
      popup(4000, "RETROACHIEVEMENTS", "ALL ACHIEVEMENTS EARNED");
      break;
    case RC_CLIENT_EVENT_DISCONNECTED:
      say("connection lost: an unlock is not sent yet (it is tried again)");
      popup(4000, "CONNECTION LOST", "UNLOCK NOT SENT YET - TRYING AGAIN");
      break;
    case RC_CLIENT_EVENT_RECONNECTED:
      say("connection back: the waiting unlocks are sent");
      popup(3000, "CONNECTION BACK", "UNLOCKS SENT");
      break;
    case RC_CLIENT_EVENT_SERVER_ERROR:
      say("server error: %s, result %d (%s)", e->server_error->api ? e->server_error->api : "?", e->server_error->result, rc_error_str(e->server_error->result));
      popup(4000, "RETROACHIEVEMENTS ERROR",
            e->server_error->api && !strcmp(e->server_error->api, "award_achievement") ? "AN UNLOCK WAS NOT ACCEPTED" : "THE SERVER GAVE AN ERROR");
      break;
    default: break;   /* progress and challenge indicators are not shown in this version; leaderboards are never processed */
  }
}

/* ------------------------------------------------------------------ login and set */
static void failed(int result, const char* what)
{
  const char* text;
  if (g_failed) return;
  g_failed = 1;
  switch (result) {
    case RC_INVALID_CREDENTIALS:
    case RC_EXPIRED_TOKEN: text = "LOGIN EXPIRED - LOG IN AGAIN IN THE LAUNCHER"; break;
    case RC_NO_RESPONSE: text = "CANNOT REACH THE SERVER"; break;
    case RC_NO_GAME_LOADED: text = "THIS DISC IS NOT RECOGNISED"; break;
    default: text = "THE SERVER GAVE AN ERROR"; break;
  }
  say("%s failed: result %d (%s); no achievements this time, the game goes on", what, result, rc_error_str(result));
  popup(5000, "NO ACHIEVEMENTS THIS TIME", text);
  menu_state("NO ACHIEVEMENTS THIS TIME", text);
}

static void RC_CCONV login_done(int result, const char* error_message, rc_client_t* client, void* userdata)
{
  (void)error_message; (void)client; (void)userdata;
  if (result != RC_OK) failed(result, "login");
  else say("logged in");
}

static void RC_CCONV load_done(int result, const char* error_message, rc_client_t* client, void* userdata)
{
  const rc_client_game_t* game;
  rc_client_user_game_summary_t sum;
  char line[64];
  (void)error_message; (void)userdata;
  game = result == RC_OK ? rc_client_get_game_info(client) : NULL;
  if (!game) { failed(result, "loading the set"); return; }
  rc_client_get_user_game_summary(client, &sum);
  g_loaded = 1;
  g_menu_dirty = 1;
  say("set loaded: game %u, hash %s, %u core achievements, %u already earned; hardcore %d, spectator %d", game->id,
      game->hash ? game->hash : "?", sum.num_core_achievements, sum.num_unlocked_achievements,
      rc_client_get_hardcore_enabled(client), rc_client_get_spectator_mode_enabled(client));
  snprintf(line, sizeof(line), "%u OF %u EARNED (CASUAL)", sum.num_unlocked_achievements, sum.num_core_achievements);
  popup(4000, "RETROACHIEVEMENTS: LOGGED IN", line);
}

static void deliver(void)
{
  job_t* list;
  EnterCriticalSection(&g_cs);
  list = g_done;
  g_done = NULL;
  LeaveCriticalSection(&g_cs);
  while (list) {
    job_t* j = list;
    list = j->next;
    if (j->kind == JOB_INIT) {
      if (!j->have_login) {
        g_failed = 1;
        say("no saved login: nothing is sent; log in on the launcher's Achievements tab");
        popup(5000, "NO ACHIEVEMENTS THIS TIME", "NOT LOGGED IN - LOG IN IN THE LAUNCHER");
        menu_state("NO ACHIEVEMENTS THIS TIME", "NOT LOGGED IN - LOG IN IN THE LAUNCHER");
      }
      else if (!j->hash[0]) {
        g_failed = 1;
        say("the disc could not be hashed: nothing is sent");
        popup(5000, "NO ACHIEVEMENTS THIS TIME", "THE DISC COULD NOT BE READ");
        menu_state("NO ACHIEVEMENTS THIS TIME", "THE DISC COULD NOT BE READ");
      }
      else {
        rc_client_begin_login_with_token(g_client, j->user, j->token, login_done, NULL);
        SecureZeroMemory(j->user, sizeof(j->user));
        SecureZeroMemory(j->token, sizeof(j->token));
        rc_client_begin_load_game(g_client, j->hash, load_done, NULL);
      }
    }
    else if (j->callback) {
      rc_api_server_response_t response;
      LARGE_INTEGER a, b, f;
      double ms;
      memset(&response, 0, sizeof(response));
      if (!j->status) {
        response.body = j->why;
        response.body_length = strlen(j->why);
        response.http_status_code = RC_API_SERVER_RESPONSE_RETRYABLE_CLIENT_ERROR;
      }
      else {
        response.body = j->body ? j->body : "";
        response.body_length = j->body_len;
        response.http_status_code = j->status;
      }
      say("answer to %s: %s%d", j->name, j->status ? "status " : "none, ", j->status);
      QueryPerformanceFrequency(&f);
      QueryPerformanceCounter(&a);
      j->callback(&response, j->data);
      QueryPerformanceCounter(&b);
      ms = (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)f.QuadPart;
      if (ms > 4.0) say("the answer to %s took %.1f ms of one field to work through", j->name, ms);
    }
    job_free(j);
  }
}

/* ------------------------------------------------------------------ start */
static int env_is_1(const char* name)
{
  const char* v = getenv(name);
  return v && v[0] == '1' && !v[1];
}

/* why this run is not a player's run (NULL = it is one). Developer and test runs never award.
 * Only name variables here that the port never sets itself: put_env writes its built-in defaults into the environment first
 * (SKYO_VR_GAME_NEAR is one of those; naming it here kept the feature off for every player). The hidden-run reason comes last,
 * so a hidden run of a player's build shows in its log that nothing else keeps the feature off. */
static const char* harness_reason(unsigned flags)
{
  static const char* const names[] = { "PS2_PAD_SCRIPT", "SKYO_VR_SMOOTH_SCRIPT" };
  static char why[140];
  const char* e;
  char* block;
  size_t i;
  why[0] = 0;
  for (i = 0; i < sizeof(names) / sizeof(names[0]) && !why[0]; i++)
    if (getenv(names[i])) snprintf(why, sizeof(why), "a test switch is set (%s)", names[i]);
  if (!why[0] && env_is_1("SKYO_SPORTS_FORCE")) snprintf(why, sizeof(why), "a test switch is set");
  block = GetEnvironmentStringsA();
  for (e = block; e && *e && !why[0]; e += strlen(e) + 1) {
    const char* eq = strchr(e, '=');
    char name[96];
    if (!eq || (size_t)(eq - e) >= sizeof(name) || !eq[1] || !strcmp(eq + 1, "0")) continue;
    memcpy(name, e, (size_t)(eq - e));
    name[eq - e] = 0;
    if ((!strncmp(name, "SKYO_", 5) || !strncmp(name, "PS2_", 4)) && strstr(name, "TEST") && strncmp(name, "SKYO_RA_TEST", 12))
      snprintf(why, sizeof(why), "a test switch is set (%s)", name);
  }
  if (block) FreeEnvironmentStringsA(block);
  if (why[0]) return why;
  if (flags & SKYO_RA_F_HARNESS) return "a recording or a press script drives this run";
  if (getenv("PS2_WINDOW_HIDDEN") || getenv("SKYO_VR_OFFSCREEN")) return "a hidden run (self-test)";
  return NULL;
}

static void make_agent(void)   /* the same User-Agent as the launcher's helper */
{
  typedef LONG (WINAPI *version_t)(OSVERSIONINFOW*);
  OSVERSIONINFOW v;
  version_t get = (version_t)(void*)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "RtlGetVersion");
  const char* ver = getenv("SKYO_RA_VERSION");
  unsigned n = 10;
  char clause[64] = "", agent[256];
  wchar_t* w;
  if (!ver || !*ver || strlen(ver) > 20 || strspn(ver, "0123456789.") != strlen(ver)) ver = "0.0.0";
  if (!strcmp(ver, "0.0.0")) say("the version of this PC port could not be read: it is sent as 0.0.0");
  memset(&v, 0, sizeof(v));
  v.dwOSVersionInfoSize = sizeof(v);
  if (get && get(&v) == 0) n = v.dwMajorVersion == 10 && v.dwBuildNumber >= 22000 ? 11 : v.dwMajorVersion;
  rc_client_get_user_agent_clause(g_client, clause, sizeof(clause));
  snprintf(agent, sizeof(agent), "Ultimate-Sky-Odyssey-recomp/%s (Windows %u) %s", ver, n, clause);
  w = to_wide(agent);
  if (w) { wcsncpy(g_agent, w, 255); free(w); }
  say("User-Agent: %s", agent);
}

static int start(const char* disc_path, unsigned flags)
{
  const char* harness = harness_reason(flags);
  DWORD n;
  job_t* j;
  int i;
  wchar_t path[1100];
#ifdef SKYO_RA_TEST
  {
    const char* t = getenv("SKYO_RA_TEST_HOST");
    const char* port = t && !strncmp(t, "http://127.0.0.1:", 17) ? t + 17 : NULL;
    if (!port || !*port || strlen(port) > 5 || strspn(port, "0123456789") != strlen(port)) {
      say("TEST BUILD: off, SKYO_RA_TEST_HOST is not http://127.0.0.1:<port>; nothing is sent");
      return 0;
    }
    snprintf(g_test_host, sizeof(g_test_host), "%s", t);
    say("TEST BUILD: talks to %s only", g_test_host);
    if (env_is_1("SKYO_RA_TEST_ALLOW_HARNESS")) harness = NULL;
  }
#endif
  menu_state("ACHIEVEMENTS ARE OFF FOR THIS RUN", "");   /* stays unless everything below works */
  if (harness) { say("off for this run: %s", harness); return 0; }
  n = GetEnvironmentVariableW(L"SKYO_RA_DIR", g_dir, 1024);
  if (!n || n >= 1024 || !disc_path || !*disc_path) { say("off: SKYO_RA_DIR or the disc is missing"); return 0; }
  snprintf(g_disc, sizeof(g_disc), "%s", disc_path);
  _snwprintf(path, 1100, L"%ls\\unsent.txt", g_dir);
  path[1099] = 0;
  DeleteFileW(path);   /* of an earlier run that the launcher did not see */
  InitializeCriticalSection(&g_cs);
  InitializeConditionVariable(&g_cv_jobs);
  InitializeConditionVariable(&g_cv_awards);
  g_client = rc_client_create(read_memory, server_call);
  if (!g_client) return 0;
  rc_client_set_hardcore_enabled(g_client, 0);   /* first thing, and never set to 1 */
  if (g_test_host[0]) rc_client_set_host(g_client, g_test_host);
  rc_client_set_event_handler(g_client, on_event);
  make_agent();
  for (i = 0; i < 2; ++i) {
    HANDLE h = CreateThread(NULL, 0, worker, NULL, 0, NULL);
    if (h) CloseHandle(h);
    else if (!i) return 0;
  }
  j = (job_t*)calloc(1, sizeof(*j));
  if (!j) return 0;
  j->kind = JOB_INIT;
  queue_job(j);
  say("on: casual mode, rcheevos %s", rc_version_string());
  menu_state("LOADING ACHIEVEMENTS...", "");
  return 1;
}

/* ------------------------------------------------------------------ pausing */
#ifdef SKYO_RA_TEST
static unsigned injected(uint64_t field)
{
  static const char* const names[] = { "special", "unlock", "demo", "clock", "guide", "markers", "oldsave", "wind" };
  const char* p = getenv("SKYO_RA_TEST_PAUSE");
  unsigned out = 0;
  while (p && *p) {
    unsigned long long from = 0, to = 0;
    char what[16] = "";
    int used = 0, i;
    if (sscanf(p, "%llu-%llu:%15[a-z]%n", &from, &to, what, &used) != 3) break;
    for (i = 0; i < 8; ++i) if (!strcmp(what, names[i]) && field >= from && field <= to) out |= 1u << i;
    p += used;
    if (*p == ',') ++p;
  }
  return out;
}
#endif

static unsigned pause_reasons(unsigned flags)
{
  unsigned test = 0, r = 0;
#ifdef SKYO_RA_TEST
  test = injected(g_field);
#endif
  if ((flags & SKYO_RA_F_UNLOCK) || (test & R_UNLOCK)) g_latch_unlock = 1;   /* the rest of the session */
  if ((flags & SKYO_RA_F_SPECIAL) || (test & R_SPECIAL)) g_latch_special = 1;
  else if (g_latch_special && !peek32(W_END) && !peek32(W_TIMER)) g_latch_special = 0;   /* a new flight is being set up */
  if (PAUSE_ON_WIND && ((flags & SKYO_RA_F_WIND) || (test & R_WIND))) g_latch_wind = 1;   /* as the game-changing option: until the mission ends */
  else if (g_latch_wind && !peek32(W_END) && !peek32(W_TIMER)) g_latch_wind = 0;
  if (test & R_OLDSAVE) { g_latch_oldsave = 1; g_saw_setup = 0; }
  else if (g_latch_oldsave) {   /* lifted when a flight is set up AFTER the load: end word and timer at 0, then the timer starting */
    const uint32_t end = peek32(W_END), timer = peek32(W_TIMER);
    if (!end && !timer) g_saw_setup = 1;
    else if (g_saw_setup && !end && timer <= 120u) g_latch_oldsave = 0;
  }
  if (g_latch_oldsave) r |= R_OLDSAVE;
  if (g_latch_special) r |= R_SPECIAL;
  if (g_latch_wind) r |= R_WIND;
  if (g_latch_unlock) r |= R_UNLOCK;
  if (peek32(W_DEMO) || (test & R_DEMO)) r |= R_DEMO;
  if (PAUSE_ON_CLOCK_CONTROL && ((flags & SKYO_RA_F_CLOCK) || (test & R_CLOCK))) r |= R_CLOCK;
  if (PAUSE_ON_LANDING_GUIDE && ((flags & SKYO_RA_F_GUIDE) || (test & R_GUIDE))) r |= R_GUIDE;
  if (PAUSE_ON_FAR_MARKERS && ((flags & SKYO_RA_F_MARKERS) || (test & R_MARKERS))) r |= R_MARKERS;
  return r;
}

static const char* reason_text(unsigned reasons)
{
  return reasons & R_UNLOCK ? "UNLOCK ALL PLANES - UNTIL YOU RESTART" :
         reasons & R_SPECIAL ? "GAME-CHANGING OPTION - UNTIL THE MISSION ENDS" :
         reasons & R_OLDSAVE ? "OLD QUICK SAVE - UNTIL THE NEXT FLIGHT" :
         reasons & R_WIND ? "WIND DISPLAY - UNTIL THE MISSION ENDS" :
         reasons & R_CLOCK ? "CLOCK CONTROL IS ON" :
         reasons & R_GUIDE ? "LANDING GUIDE IS ON" : "FAR MARKERS ARE ON";
}

/* the set's order: within one subset the list's pointers are into one array */
static int by_place(const void* a, const void* b)
{
  const uintptr_t x = (uintptr_t)*(const rc_client_achievement_t* const*)a, y = (uintptr_t)*(const rc_client_achievement_t* const*)b;
  return x < y ? -1 : x > y ? 1 : 0;
}

static void menu_list(void)   /* emulation thread, the set is loaded */
{
  const rc_client_achievement_t* all[SKYO_RA_MENU_MAX];
  rc_client_achievement_list_t* list;
  uint32_t b, i, n = 0;
  g_menu_dirty = 0;
  list = rc_client_create_achievement_list(g_client, RC_CLIENT_ACHIEVEMENT_CATEGORY_CORE, RC_CLIENT_ACHIEVEMENT_LIST_GROUPING_LOCK_STATE);
  if (!list) return;
  for (b = 0; b < list->num_buckets; ++b)
    for (i = 0; i < list->buckets[b].num_achievements; ++i) {
      const rc_client_achievement_t* a = list->buckets[b].achievements[i];
      if (a->id < NOTICE_ID && n < SKYO_RA_MENU_MAX) all[n++] = a;
    }
  qsort(all, n, sizeof(all[0]), by_place);
  memset(&g_menu_next, 0, sizeof(g_menu_next));
  g_menu_next.loaded = 1;
  g_menu_next.count = n;
  if ((unsigned)g_reasons & ~(unsigned)R_DEMO) snprintf(g_menu_next.paused, sizeof(g_menu_next.paused), "%s", reason_text((unsigned)g_reasons & ~(unsigned)R_DEMO));
  for (i = 0; i < n; ++i) {
    skyo_ra_menu_item* m = &g_menu_next.item[i];
    m->points = all[i]->points;
    m->earned = all[i]->unlocked != RC_CLIENT_ACHIEVEMENT_UNLOCKED_NONE || all[i]->state == RC_CLIENT_ACHIEVEMENT_STATE_UNLOCKED;
    screen_text(m->title, sizeof(m->title), all[i]->title);
    screen_text(m->desc, sizeof(m->desc), all[i]->description);
    g_menu_next.points_total += m->points;
    if (m->earned) { ++g_menu_next.earned; g_menu_next.points_earned += m->points; }
  }
  rc_client_destroy_achievement_list(list);
  menu_publish();
}

/* a short reason on screen for what the player chose; demos and replays are silent */
static void announce(unsigned reasons)
{
  const unsigned chosen = reasons & ~(unsigned)R_DEMO;
  const unsigned fresh = chosen & ~(unsigned)g_announced;
  if (fresh) {
    popup(4000, "ACHIEVEMENTS PAUSED", reason_text(fresh));
    g_announced |= (int)fresh;
  }
  if (!reasons && g_announced) {
    popup(3000, "ACHIEVEMENTS RESUMED", "");
    g_announced = 0;
  }
}

/* ------------------------------------------------------------------ the three calls of the program */
void skyo_ra_game_vblank(const uint8_t* ram, const uint8_t* spr, const char* disc_path, uint64_t field, unsigned flags)
{
  static LONGLONG qpf, sum, worst, n;
  static int slow_said;
  LARGE_INTEGER a, b, answers;
  ULONG64 cyc_a = 0, cyc_b = 0;
  unsigned reasons;
  if (g_state < 0) return;
  if (!g_state) {
    if (!env_is_1("SKYO_RA")) { g_state = -1; return; }
    g_state = start(disc_path, flags) ? 1 : -1;
    if (g_state < 0) return;
  }
  g_ram_at = ram;
  g_spr_at = spr;
  g_field = field;
  QueryThreadCycleTime(GetCurrentThread(), &cyc_a);
  QueryPerformanceCounter(&a);
  deliver();
  QueryPerformanceCounter(&answers);
  if (g_last_field && field != g_last_field + 1) skyo_ra_game_state_loaded();
  g_last_field = field;

  reasons = pause_reasons(flags);
  if (reasons != (unsigned)g_reasons) {
    say("field %llu pause reasons 0x%02X -> 0x%02X (1 game-changing option, 2 unlock all, 4 demo/replay, 8 clock, 16 guide, 32 markers, 64 quick save without a note, 128 wind display)",
        (unsigned long long)field, g_reasons, reasons);
    if (g_reasons && !reasons && g_loaded) {   /* what was counted before the pause is not carried over it */
      rc_client_reset(g_client);
      say("field %llu achievement state reset, tracking again", (unsigned long long)field);
    }
    g_reasons = (int)reasons;
    g_menu_dirty = 1;
  }
  if (g_loaded) announce(reasons);
  if (reasons) rc_client_idle(g_client);   /* session and unlock retries go on; nothing is evaluated */
  else rc_client_do_frame(g_client);
  if (g_loaded && g_menu_dirty) menu_list();
  QueryPerformanceCounter(&b);
  QueryThreadCycleTime(GetCurrentThread(), &cyc_b);
  if (!qpf) { LARGE_INTEGER q; QueryPerformanceFrequency(&q); qpf = q.QuadPart; }
  /* A long field, split: server answers / the rest, and the processor cycles this thread really got (few cycles for the time = Windows ran
     something else in between, not our work). At most 20 lines a run. */
  if ((b.QuadPart - a.QuadPart) * 1000 > qpf * 4 && slow_said < 20) {
    slow_said++;
    say("field %llu: slow, %.1f ms (server answers %.1f, tracking %.1f); %.1f million processor cycles", (unsigned long long)field,
        (double)(b.QuadPart - a.QuadPart) * 1000.0 / (double)qpf, (double)(answers.QuadPart - a.QuadPart) * 1000.0 / (double)qpf,
        (double)(b.QuadPart - answers.QuadPart) * 1000.0 / (double)qpf, (double)(cyc_b - cyc_a) / 1e6);
  }

  sum += b.QuadPart - a.QuadPart;
  if (b.QuadPart - a.QuadPart > worst) worst = b.QuadPart - a.QuadPart;
  if (++n == 3600) {
    say("field %llu: cost per field mean %.4f ms, max %.4f ms", (unsigned long long)field, (double)sum * 1000.0 / (double)qpf / 3600.0,
        (double)worst * 1000.0 / (double)qpf);
    n = 0;
    sum = worst = 0;
  }
}

void skyo_ra_game_state_loaded(void)
{
  if (g_state != 1) return;
  g_last_field = 0;
  if (!g_loaded) return;
  rc_client_reset(g_client);
  g_menu_dirty = 1;
  say("field %llu: memory was restored; achievement state reset", (unsigned long long)g_field);
}

/* ------------------------------------------------------------------ the note beside a quick save */
static uint64_t state_hash(const void* data, size_t size)
{
  const unsigned char* p = (const unsigned char*)data;
  uint64_t h = 0xcbf29ce484222325ull ^ (uint64_t)size, w;
  size_t i;
  for (i = 0; i + 8 <= size; i += 8) { memcpy(&w, p + i, 8); h = (h ^ w) * 0x100000001b3ull; }
  for (; i < size; ++i) h = (h ^ p[i]) * 0x100000001b3ull;
  return h;
}

static int note_path(wchar_t* out, size_t n, const char* state_path, const wchar_t* suffix)
{
  wchar_t* w = state_path ? to_wide(state_path) : NULL;
  if (!w) return 0;
  _snwprintf(out, n, L"%ls%ls", w, suffix);
  out[n - 1] = 0;
  free(w);
  return 1;
}

int skyo_ra_game_save_note(void)
{
  if (g_state != 1) return -1;
  return (g_latch_special ? 1 : 0) | (g_latch_unlock ? 2 : 0) | (g_latch_oldsave ? 4 : 0) | (g_latch_wind ? 8 : 0);
}

void skyo_ra_game_write_note(const char* state_path, const void* data, size_t size, int note)
{
  wchar_t path[1100], tmp[1100];
  char text[128];
  HANDLE h;
  DWORD done = 0;
  int len, ok;
  if (note < 0 || !note_path(path, 1100, state_path, L".ra") || !note_path(tmp, 1100, state_path, L".ra.tmp")) return;
  len = snprintf(text, sizeof(text), "skyo-ra-note 1\nstate %llu %016llx\npause %d\n", (unsigned long long)size,
                 (unsigned long long)state_hash(data, size), note);
  h = CreateFileW(tmp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
  ok = h != INVALID_HANDLE_VALUE && WriteFile(h, text, (DWORD)len, &done, NULL) && done == (DWORD)len;
  if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  if (!ok || !MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING)) say("the note beside a quick save was not written (it will load as paused)");
  else say("quick save note written (pause %d)", note);
}

void skyo_ra_game_read_note(const char* state_path, const void* data, size_t size)
{
  wchar_t path[1100];
  char text[128];
  HANDLE h;
  DWORD got = 0;
  unsigned long long n = 0, hash = 0;
  int note = -1;
  if (g_state < 0 || (!g_state && !env_is_1("SKYO_RA"))) return;   /* achievements off: nothing is read */
  memset(text, 0, sizeof(text));
  if (note_path(path, 1100, state_path, L".ra")) {
    h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h != INVALID_HANDLE_VALUE) {
      ReadFile(h, text, sizeof(text) - 1, &got, NULL);
      CloseHandle(h);
    }
  }
  if (sscanf(text, "skyo-ra-note 1\nstate %llu %llx\npause %d", &n, &hash, &note) != 3 || n != (unsigned long long)size ||
      note < 0 || note > 15 || hash != (unsigned long long)state_hash(data, size)) {
    g_latch_oldsave = 1;
    g_saw_setup = 0;
    say("loaded a state without a matching note: paused until the next flight is set up");
    return;
  }
  g_latch_special = note & 1;                 /* the memory is wholly that moment's: its own answer replaces ours */
  g_latch_wind = (note & 8) != 0;
  if (note & 2) g_latch_unlock = 1;           /* for the rest of this session; never cleared by a load */
  g_latch_oldsave = (note & 4) != 0;
  g_saw_setup = 0;
  say("loaded a state with its note (pause %d)", note);
}

static unsigned unsent(void)   /* with g_cs held */
{
  unsigned i, n = 0;
  for (i = 0; i < g_award_n; ++i) if (!g_awards[i].done) ++n;
  return n;
}

void skyo_ra_game_exit(void)
{
  ULONGLONG until;
  unsigned i, left;
  wchar_t path[1100];
  if (g_state != 1) return;
  g_state = -1;
  EnterCriticalSection(&g_cs);
  left = unsent();
  LeaveCriticalSection(&g_cs);
  if (!left) { say("end of the run: no unlock is waiting"); return; }
  say("end of the run: %u unlock(s) not sent yet; waiting up to %u s", left, EXIT_WAIT_MS / 1000u);
  until = GetTickCount64() + EXIT_WAIT_MS;
  for (i = 0; i < g_award_n; ++i) {   /* one more try for each that is not on its way */
    job_t* j = NULL;
    EnterCriticalSection(&g_cs);
    if (!g_awards[i].done && !g_awards[i].flying && g_awards[i].url && (j = (job_t*)calloc(1, sizeof(*j))) != NULL) {
      j->kind = JOB_HTTP;
      j->url = _strdup(g_awards[i].url);
      j->post = g_awards[i].post ? _strdup(g_awards[i].post) : NULL;
      j->ctype = g_awards[i].ctype ? _strdup(g_awards[i].ctype) : NULL;
      j->award_id = g_awards[i].id;
      snprintf(j->name, sizeof(j->name), "unlock");
      g_awards[i].flying = 1;
    }
    LeaveCriticalSection(&g_cs);
    if (j) queue_job(j);
  }
  EnterCriticalSection(&g_cs);
  while ((left = unsent()) != 0) {
    const ULONGLONG now = GetTickCount64();
    int flying = 0;
    for (i = 0; i < g_award_n; ++i) flying |= !g_awards[i].done && g_awards[i].flying;
    if (now >= until || !flying) break;
    SleepConditionVariableCS(&g_cv_awards, &g_cs, (DWORD)(until - now));
  }
  LeaveCriticalSection(&g_cs);
  if (!left) { say("end of the run: every unlock was sent"); return; }
  say("end of the run: %u unlock(s) could NOT be sent and are not kept; earn them again in a later session", left);
  _snwprintf(path, 1100, L"%ls\\unsent.txt", g_dir);
  path[1099] = 0;
  {
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h != INVALID_HANDLE_VALUE) {
      char text[16];
      DWORD done = 0;
      const int len = snprintf(text, sizeof(text), "%u\n", left);
      WriteFile(h, text, (DWORD)len, &done, NULL);
      CloseHandle(h);
    }
  }
}
