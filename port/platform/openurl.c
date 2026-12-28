/* openurl.c: the host's browser at an address, by SDL. It belongs beside Exhume's platform/sdl3, whose plat.h
   has no call for it; the other ports' is u6-runtime's plat_open_url.

   On Linux and the BSDs it runs xdg-open itself. SDL 3.4's SDL_OpenURL asks the desktop portal first, which
   for a file puts up a window of its own to choose a program in, and says that all is well whether one opens
   or not. xdg-open goes to the browser, and its exit status says when there is none. SDL's way is left for
   where there is no xdg-open. */
#include <stdio.h>
#include <SDL3/SDL.h>
#include "port.h"
#include "cartographer.h"

#define PATIENCE 1000       /* ms: xdg-open is done well before, or it has become the browser */

#if defined(__unix__) && !defined(__ANDROID__) && !defined(__EMSCRIPTEN__)
/* 1 if xdg-open took URL, 0 if it could not, -1 if there is none */
static int xdg_open(const char *url)
{
    const char *args[] = { "xdg-open", url, NULL };
    SDL_Process *p = SDL_CreateProcess(args, false);
    int status = 0, ms;
    if (!p) return -1;
    for (ms = 0; !SDL_WaitProcess(p, false, &status) && ms < PATIENCE; ms += 10) SDL_Delay(10);
    SDL_DestroyProcess(p);      /* this does not end it */
    if (status) fprintf(stderr, PORT_NAME ": no browser opened: xdg-open ended with %d\n", status);
    return status == 0;
}
#else
static int xdg_open(const char *url) { (void)url; return -1; }
#endif

int plat_open_url(const char *url)
{
    int r;
    fprintf(stderr, PORT_NAME ": opening %s\n", url);
    r = xdg_open(url);
    if (r >= 0) return r ? 0 : -1;
    if (SDL_OpenURL(url)) return 0;
    fprintf(stderr, PORT_NAME ": no browser opened: %s\n", SDL_GetError());
    return -1;
}
