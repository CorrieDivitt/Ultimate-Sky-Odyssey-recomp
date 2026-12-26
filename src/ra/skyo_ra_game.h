/* RetroAchievements inside the game (B166). Compiled only with SKYO_RA_BUILD (tools/pnr_patches/skyo_ra_game.patch);
 * does nothing at all unless the launcher starts the game with SKYO_RA=1. See skyo_ra_game.c. */
#ifndef SKYO_RA_GAME_H
#define SKYO_RA_GAME_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* what the program knows and this module cannot see for itself; given with every vblank */
#define SKYO_RA_F_SPECIAL 0x01u   /* a game-changing option is in use (until the mission ends) */
#define SKYO_RA_F_UNLOCK  0x02u   /* UNLOCK ALL PLANES is on */
#define SKYO_RA_F_CLOCK   0x04u   /* the day / night clock control holds the time */
#define SKYO_RA_F_GUIDE   0x08u   /* the landing guide is on */
#define SKYO_RA_F_MARKERS 0x10u   /* far mission markers */
#define SKYO_RA_F_HARNESS 0x20u   /* the run is driven by a recording or a press script (developer use) */

#define SKYO_RA_F_WIND 0x40u      /* B218: the WIND display is on */

/* once per emulated vblank (field), after the runtime's patches are applied. ram = 32 MB guest RAM, spr = 16 KB scratchpad. */
void skyo_ra_game_vblank(const uint8_t* ram, const uint8_t* spr, const char* disc_path, uint64_t field, unsigned flags);
/* memory was restored (a quick load, a resume, a save state): hit counts and "was it true already" are started afresh */
void skyo_ra_game_state_loaded(void);
/* Pause reasons travel with a quick save, in <state>.ra, tied to the state's bytes. save_note: on the emulation thread when the state is
 * taken (-1 = achievements are off, write nothing); write_note: any thread, once the state file is written; read_note: after a state file
 * has been loaded (no note, or one for other bytes = paused until the next flight is set up). Paths are UTF-8. */
int skyo_ra_game_save_note(void);
void skyo_ra_game_write_note(const char* state_path, const void* data, size_t size, int note);
void skyo_ra_game_read_note(const char* state_path, const void* data, size_t size);
/* the game is ending: waits up to about 3 seconds for unlocks that are not sent yet */
void skyo_ra_game_exit(void);
/* the next message for the player, oldest first: 1 = line1 / line2 / ms are filled, 0 = none waiting */
int skyo_ra_game_popup(char* line1, char* line2, size_t line_size, int* ms);
/* B169, the ACHIEVEMENTS page of PC OPTIONS: a copy of what is known, made on the emulation thread when it changes (load, unlock, reset,
 * pause change) and read by any thread under a lock. Plain ASCII; no user name and no token in it. */
#define SKYO_RA_MENU_MAX 128
typedef struct { unsigned points; int earned; char title[64]; char desc[256]; } skyo_ra_menu_item;
typedef struct {
  int loaded;               /* 1 = the counts and items are the set; 0 = message / hint say why there is no list */
  char message[64], hint[64];
  char paused[64];          /* "" = earning is not paused, else why (the pop-up's words) */
  unsigned count, earned, points_earned, points_total;
  skyo_ra_menu_item item[SKYO_RA_MENU_MAX];
} skyo_ra_menu;
unsigned skyo_ra_game_menu_version(void);                 /* changes whenever the copy does; never 0 */
unsigned skyo_ra_game_menu_copy(skyo_ra_menu* out);       /* returns the version that was copied */
#ifdef __cplusplus
}
#endif
#endif
