/* debug.h: the game's scripts stopped, looked into and stepped by an editor (port/debug.cpp; docs/LIVE-VIEW.md,
   "Stopping scripts"). Only with an editor there, and never while recording or replaying. */
#ifndef DEBUG_H
#define DEBUG_H
#ifdef __cplusplus
extern "C" {
#endif
/* an editor is there, and the game may be stopped */
void debug_start(void);
/* LINE of the link, if it is one of these commands: 1, and WHY the refusal, or an empty string; else 0 */
int debug_command(const char *line, char *why, int size);
/* the main loop has come round */
void debug_pass(void);
int debug_stopped(void);
/* the program ends (main's thread): a game that is stopped waits as a paused one does */
void debug_leave(void);
#ifdef __cplusplus
}
#endif
#endif
