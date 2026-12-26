/* reach.h: how far the Avatar reaches, a setting of the port's (docs/ENHANCEMENTS.md). The original uses,
   opens, takes and puts down things no more than 128 units away. */
#ifndef U8_REACH_H
#define U8_REACH_H
#ifdef __cplusplus
extern "C" {
#endif

#define REACH_KEY "reach"       /* the settings file's */
enum { REACH_MIN = 100, REACH_MAX = 300, REACH_STEP = 25, REACH_DEFAULT = 200 };     /* percent */

/* RANGE, the original's, as far as the Avatar reaches now. */
int reach_of(int range);
/* Set at the start, and by the settings screen while the game runs. */
void reach_set(int percent);
int reach_percent(void);

#ifdef __cplusplus
}
#endif
#endif
