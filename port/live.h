/* live.h: what the port tells an editor over Exhume's link, and what it does for it (port/live.c,
   port/livestate.cpp; docs/LIVE-VIEW.md). */
#ifndef LIVE_H
#define LIVE_H

#ifdef __cplusplus
extern "C" {
#endif

/* main's: the link to the editor at PORT, with its first frame. -1 if there is none */
int live_start(int port, const char *data, const char *home, const char *mode);

/* live.c's, for the game's side */
int live_on(void);
int live_started(void);         /* there was an editor: what it said last may still wait, "quit" above all */
int live_due(int what);         /* is it time for the next LIVE_WHERE or LIVE_STATE? */
enum { LIVE_WHERE, LIVE_STATE };
enum { LIVE_FIELDS = 10 };      /* map, x, y, z, the camera's x, y, z, seconds played, 1 if the player has control,
                                   1 if the Avatar is dead */
void live_where(const int v[LIVE_FIELDS]);
/* n is 8 bytes so that the struct is the same in the packed C++ and in C */
typedef struct LivePart { const void *data; unsigned long long n; } LivePart;
void live_state(const LivePart *parts, int count);

/* the game's, for live.c, on the game's thread: 0 or why not */
const char *live_goto(int map, int x, int y, int z);

void live_commands(void);
void port_quit(void);           /* main's: the program ends */
#ifdef __cplusplus
}
void port_live_pass(void);      /* once a pass of the main loop */
#endif

#endif
