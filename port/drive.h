/* drive.h: playing the game from outside, for tests (docs/LIVE-VIEW.md): the link's commands that press keys and
   the mouse, and that tell what is on the screen. The game gets only what a player's hands could give it.
   Refused unless the environment has EXHUME_TEST_CHEATS=1. */
#ifndef DRIVE_H
#define DRIVE_H
#ifdef __cplusplus
extern "C" {
#endif
/* LINE of the link, if it is one of these commands: 1, and WHY the answer; else 0 */
int drive_command(const char *line, char *why, int size);
/* live.c's: a frame of TEXT */
void live_text(char kind, const char *text, int n);
/* the main loop has come round */
void drive_pass(void);
/* at each read of the keyboard or the mouse: takes the commands where the main loop does not come (a question that
   holds the game still, a gump being dragged), the ones that change the game refused */
void port_drive_modal(void);
/* 1 in port_drive_modal */
extern int drive_nested;
#ifdef __cplusplus
}
#endif
#endif
