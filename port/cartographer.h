/* cartographer.h: the settings screen's "Open in Cartographer" (port/cartographer.c; docs/JOURNEY.md). */
#ifndef CARTOGRAPHER_H
#define CARTOGRAPHER_H
#include <stdio.h>

/* Writes the logs of the game being played to OUT as one: those in DIR, with CURRENT ("": none), this
   run's, last. The number of entries, 0 when there is nothing to show (then nothing is written). */
long cartographer_join(const char *dir, const char *current, FILE *out);

/* Opens the browser on the game's maps with that journey. */
enum { CARTO_OPENED, CARTO_NO_JOURNEY, CARTO_NO_BROWSER, CARTO_NO_PAGE };     /* opened, but without a journey;
                                                    no browser could be started; the page could not be written */
int cartographer_open(void);

/* port/platform/openurl.c: the host's browser at URL. -1 if it could not be started */
int plat_open_url(const char *url);

#endif
