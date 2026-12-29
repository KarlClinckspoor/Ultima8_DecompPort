/* console.c: where the program's words go on Windows. It is linked as a windowed program, so that a
   player who double-clicks it gets no console window. Such a program has no output of its own: one that
   was started from a terminal takes that terminal's, and one whose output goes to a file or a pipe
   (u8edit's log, the tests) keeps it. */
#include <stdio.h>
#include <windows.h>
#include "console.h"

static int goes_somewhere(DWORD which)
{
    HANDLE h = GetStdHandle(which);
    return h && h != INVALID_HANDLE_VALUE && GetFileType(h) != FILE_TYPE_UNKNOWN;
}

void windows_console(void)
{
    int out = goes_somewhere(STD_OUTPUT_HANDLE), err = goes_somewhere(STD_ERROR_HANDLE);
    if ((out && err) || !AttachConsole(ATTACH_PARENT_PROCESS)) return;
    if (!out) freopen("CONOUT$", "w", stdout);
    if (!err) {
        freopen("CONOUT$", "w", stderr);
        setvbuf(stderr, NULL, _IONBF, 0);
    }
}
