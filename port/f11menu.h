/* f11menu.h: what the settings screen's rows (port/portmain.c) do that is more than a setting: sessions recorded,
   u8edit joined, the game's own cheats (port/f11menu.c, port/cheats.cpp, port/platform/programs.c). */
#ifndef F11MENU_H
#define F11MENU_H
#ifdef __cplusplus
extern "C" {
#endif

/* ---- a session recorded (docs/RECORDING.md) ---- */
/* main's, before anything changes the working folder: the program's own arguments, for a start anew */
void menu_init(int argc, char **argv, const char *home, const char *data);
void record_row(int unused);
const char *record_says(void);
/* main's, last of all: starts the program again if a row asked for it, and does not return then */
void menu_restart(void);

/* ---- u8edit (docs/LIVE-VIEW.md, "A game that is on already") ---- */
void editor_row(int unused);
const char *editor_says(void);
void mods_row(int unused);
/* the game's thread, wherever it comes by: joins the editor if a row asked for it */
void editor_pass(void);
/* live.c's: the editor has answered */
void editor_heard(void);
extern int editor_joined;               /* the editor was joined: the player started this game, not it */
int live_join(int port, const char *token);     /* live.c's: 0, or -1 if nothing answers */

/* ---- the game's cheats (docs/CHEATS.md) ---- */
void cheats_row(int unused);
const char *cheats_says(void);
/* A row of the cheat menu's or a debug key's: closes the screen and presses the key */
#define CHEAT_KEYS(X) \
    X(menu, 0, 0x43) X(heal, 0x38, 0x3E) X(immortal, 0x2A, 0x3E) X(stats, 0, 0x3D) X(weapons, 0x2A, 0x3C) \
    X(armour, 0x2A, 0x3F) X(bombs, 0x2A, 0x3D) X(monster, 0x2A, 0x3B) X(fight, 0, 0x3E) X(walk, 0, 0x3F) \
    X(peace, 0x1D, 0x3E) X(counts, 0x1D, 0x3D) X(keys, 0x1D, 0x3B)
#define X(name, shift, key) void cheat_##name(int unused);
CHEAT_KEYS(X)
#undef X
/* cheats.cpp's */
int cheats_on(void);
void cheats_set(int on);
void cheats_pass(void);                 /* once a pass of the main loop */
const char *cheats_not_now(void);       /* 0, or why the game would not take the key */

/* ---- the host's (port/platform/programs.c) ---- */
void plat_ask_quit(void);               /* as the window's close box */
/* 1 and its path in BUF if a program that comes with this one is there: NAME without an ending */
int plat_find_beside(const char *name, char *buf, int size);
/* Starts ARGS, with NAME=VALUE added to its environment, and does not wait. 0, or -1 */
int plat_start_program(const char *const *args, const char *name, const char *value);
/* This program again with ARGS (its own name first), in this one's place. Returns only when it cannot */
void plat_start_again(const char *const *args);
#ifdef __cplusplus
}
#endif
#endif
