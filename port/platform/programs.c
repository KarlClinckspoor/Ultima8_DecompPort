/* programs.c: other programs started, and this one again (f11menu.h), by SDL. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <SDL3/SDL.h>
#if defined(__unix__) || defined(__APPLE__)
#include <unistd.h>
#endif
#include "port.h"
#include "f11menu.h"

#ifdef _WIN32
#define EXE ".exe"
#else
#define EXE ""
#endif

void plat_ask_quit(void)
{
    SDL_Event e;
    SDL_zero(e);
    e.type = SDL_EVENT_QUIT;
    SDL_PushEvent(&e);
}

static int is_program(const char *path)
{
    SDL_PathInfo info;
    if (!SDL_GetPathInfo(path, &info) || info.type != SDL_PATHTYPE_FILE) return 0;
#if defined(__unix__) || defined(__APPLE__)
    return access(path, X_OK) == 0;
#else
    return 1;
#endif
}

/* The packages': for Linux a script above bin/, which finds the libraries, and bin/ itself; for macOS an
   application beside this one, or this program is loose; for Windows the same folder. And where a build from
   source puts the editor. */
int plat_find_beside(const char *name, char *buf, int size)
{
    static const char *const places[] = {
#ifdef __APPLE__
        "%s../../../%s.app/Contents/MacOS/%s" EXE, "%s%s.app/Contents/MacOS/%s" EXE, "%seditor/%s.app/Contents/MacOS/%s" EXE,
#endif
        "%s../%s" EXE, "%s%s" EXE, "%seditor/%s" EXE
    };
    const char *base = SDL_GetBasePath();       /* ends with a separator; SDL's own */
    size_t i;
    if (!base) return 0;
    for (i = 0; i < SDL_arraysize(places); i++) {
        SDL_snprintf(buf, (size_t)size, places[i], base, name, name);
        if (is_program(buf)) return 1;
    }
    return 0;
}

int plat_start_program(const char *const *args, const char *name, const char *value)
{
    SDL_Environment *env = SDL_CreateEnvironment(true);
    SDL_PropertiesID how = SDL_CreateProperties();
    SDL_Process *p;
    if (name) SDL_SetEnvironmentVariable(env, name, value, true);
    SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ARGS_POINTER, (void *)(uintptr_t)args);
    SDL_SetPointerProperty(how, SDL_PROP_PROCESS_CREATE_ENVIRONMENT_POINTER, env);
    SDL_SetBooleanProperty(how, SDL_PROP_PROCESS_CREATE_BACKGROUND_BOOLEAN, true);
    p = SDL_CreateProcessWithProperties(how);
    if (!p) fprintf(stderr, PORT_NAME ": %s did not start: %s\n", args[0], SDL_GetError());
    SDL_DestroyProperties(how);
    SDL_DestroyEnvironment(env);
    if (!p) return -1;
    SDL_DestroyProcess(p);      /* this does not end it */
    return 0;
}

void plat_start_again(const char *const *args)
{
#if defined(__unix__) || defined(__APPLE__)
    char self[4096];
    ssize_t n = readlink("/proc/self/exe", self, sizeof self - 1);
    fflush(NULL);
    if (n > 0) {
        self[n] = 0;
        execv(self, (char *const *)(uintptr_t)args);
    }
    execvp(args[0], (char *const *)(uintptr_t)args);
    fprintf(stderr, PORT_NAME ": cannot start again; start it yourself\n");
#else
    SDL_Process *p;
    fflush(NULL);
    p = SDL_CreateProcess(args, false);
    if (p) exit(0);
    fprintf(stderr, PORT_NAME ": cannot start again: %s\n", SDL_GetError());
#endif
}
