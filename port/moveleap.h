/* moveleap.h: the leap of faith while the Avatar walks or runs, a setting of the port's (docs/ENHANCEMENTS.md). In
   the original he walks on air only from standing: both buttons do nothing on the walk, and make the ordinary
   running leap on the run. */
#ifndef U8_MOVELEAP_H
#define U8_MOVELEAP_H
#ifdef __cplusplus
extern "C" {
#endif

#define MOVELEAP_KEY "moving-leap-of-faith"     /* the settings file's */
enum { MOVELEAP_DEFAULT = 1 };                  /* in a window */

int moving_leap(void);
/* Set at the start, and by the settings screen while the game runs. */
void moving_leap_set(int on);

#ifdef __cplusplus
}
#endif
#endif
