/* f11menu.c: the settings screen's rows that do something (f11menu.h). A row is chosen on the platform's thread, with
   the game held still; what has to be done on the game's thread waits for editor_pass. */
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#define getcwd _getcwd
#define chdir _chdir
#else
#include <unistd.h>
#endif
#include "port.h"
#include "plat.h"
#include "ui/settings.h"
#include "journey.h"
#include "live.h"
#include "drive.h"
#include "f11menu.h"

extern int16_t rp_request;              /* Exhume's replay.c: 1 when recording, 2 when replaying */
void kbd_byte(uint8_t scancode);

static int arg_count;
static char **args;
static char started_in[2048];
static const char *own_home, *data_dir;

void menu_init(int argc, char **argv, const char *home, const char *data)
{
    arg_count = argc;
    args = argv;
    own_home = home;
    data_dir = data;
    if (!getcwd(started_in, sizeof started_in)) started_in[0] = 0;
}

static uint64_t since(uint64_t then) { return (plat_counter() - then) * 1000 / plat_counter_hz(); }

/* ---- a session recorded ---- */

enum { SURE_MS = 6000 };                /* for the second press */
static uint64_t asked;                  /* when the row was chosen once; 0: it was not */
static int again;                       /* the program starts again once this run has ended */

const char *record_says(void)
{
    if (asked && since(asked) < SURE_MS) return "Restarts the game: sure?";
    return rp_request ? "Stop" : "Start";
}

void record_row(int unused)
{
    (void)unused;
    if (!asked || since(asked) >= SURE_MS) {
        asked = plat_counter();
        return;
    }
    asked = 0;
    again = 1;
    plat_ask_quit();
}

/* What is not for the run after: a test's times and keys, and what says whether it records. */
static int left_out(const char *a, int *more)
{
    static const char *const with[] = { "--input-script", "--screenshot-after", "--screenshot", "--journey", NULL };
    int i;
    *more = 0;
    if (!strcmp(a, "--record") || !strcmp(a, "--record-session")) return 1;
    for (i = 0; with[i]; i++)
        if (!strcmp(a, with[i])) return *more = 1;
    return 0;
}

void menu_restart(void)
{
    const char **to;
    int i, n = 0, more;
    if (!again || !(to = calloc((size_t)arg_count + 2, sizeof *to))) return;
    for (i = 0; i < arg_count; i++)
        if (i && left_out(args[i], &more)) i += more;
        else to[n++] = args[i];
    if (!rp_request) to[n++] = "--record-session";
    if (started_in[0] && chdir(started_in)) fprintf(stderr, PORT_NAME ": %s is gone\n", started_in);
    fprintf(stderr, PORT_NAME ": starting again, %s\n", rp_request ? "without recording" : "to record the session");
    plat_start_again(to);
}

/* ---- u8edit ---- */

enum { NOTHING, LOOKING, JOINED, NO_EDITOR, NO_ANSWER, BUSY };
enum { WAIT_MS = 60000, ANSWER_MS = 5000, LOOK_MS = 250 };
static _Atomic int wanted, mods_wanted, heard, how = NOTHING;
int editor_joined;

const char *editor_says(void)
{
    static const char *const said[] = { "Connect", "Waiting for it", "Connect", "u8edit is not here", "No answer: again?", "It has another game" };
    return live_on() ? "Connected" : said[how];
}

/* What an editor that listens has written (LiveLink::offer): its port and the token it takes. */
static int offered(const char *home, char *line, size_t size)
{
    char path[2200];
    FILE *f;
    int ok;
    snprintf(path, sizeof path, "%s/u8edit.link", home);
    if (!home[0] || !(f = fopen(path, "rb"))) return 0;
    ok = fgets(line, (int)size, f) != NULL;
    fclose(f);
    return ok;
}

static int find_editor(char *buf, int size) { return plat_find_beside("u8edit", buf, size); }

static void want(void)
{
    char buf[2200];
    if (!live_on() && !offered(journey_home(), buf, sizeof buf) && !offered(own_home, buf, sizeof buf)
        && !find_editor(buf, sizeof buf)) {
        how = NO_EDITOR;
        return;
    }
    if (!live_on()) how = LOOKING;
    wanted = 1;
    settings_show(0);                   /* the game goes on, and with it editor_pass */
}

void editor_row(int unused)
{
    (void)unused;
    mods_wanted = 0;
    if (!live_on()) want();
}

void mods_row(int unused)
{
    (void)unused;
    mods_wanted = 1;
    want();
}

void editor_heard(void) { heard = 1; }

static void done(int now)
{
    if (now == NO_ANSWER) fprintf(stderr, PORT_NAME ": u8edit did not answer\n");
    if (now == BUSY) fprintf(stderr, PORT_NAME ": u8edit has another game\n");
    how = now;
    wanted = 0;
}

/* The port and token of LINE tried, unless they were already: 1 if somebody took them. */
static int try_line(const char *line, char tried[128])
{
    char token[100];
    int port;
    if (!strcmp(line, tried) || sscanf(line, "%d %99s", &port, token) != 2 || port < 1 || port > 65535) return 0;
    snprintf(tried, 128, "%s", line);
    return live_join(port, token) == 0;
}

void editor_pass(void)
{
    static char tried[2][128];
    static uint64_t began, last;
    static int step;                    /* 0 a look at who listens, 1 the editor was started, 2 joined and not answered */
    char line[128], program[2200];
    const char *run[4];

    if (!wanted) {
        step = 0;
        return;
    }
    if (last && since(last) < LOOK_MS) return;
    last = plat_counter();
    if (step == 0) {
        tried[0][0] = tried[1][0] = 0;
        began = last;
        heard = live_on();              /* it answered when it was joined */
        if (live_on()) step = 2;
    }
    if (step == 2) {
        if (live_on() && heard) {
            if (mods_wanted) live_text('M', "", 0);
            mods_wanted = 0;
            done(JOINED);
        } else if (!live_on()) done(BUSY);
        else if (since(began) > ANSWER_MS) done(NO_ANSWER);
        return;
    }
    if ((offered(journey_home(), line, sizeof line) && try_line(line, tried[0]))
        || (offered(own_home, line, sizeof line) && try_line(line, tried[1]))) {
        editor_joined = 1;
        began = last;
        step = 2;
        return;
    }
    if (step == 0) {
        if (!find_editor(program, sizeof program)) {
            done(NO_EDITOR);
            return;
        }
        run[0] = program;
        run[1] = "--data";
        run[2] = data_dir;
        run[3] = NULL;
        fprintf(stderr, PORT_NAME ": starting %s\n", program);
        if (plat_start_program(run, "U8_HOME", journey_home())) {
            done(NO_EDITOR);
            return;
        }
        step = 1;
    } else if (since(began) > WAIT_MS) done(NO_ANSWER);
}

/* ---- the game's cheats ---- */

void cheats_row(int unused) { (void)unused; cheats_set(!cheats_on()); }

const char *cheats_says(void)
{
    const char *why = cheats_on() ? cheats_not_now() : "Cheats are off";
    return why ? why : "Go";
}

/* The key goes the keyboard's way, and the game takes it once it goes on. What is held of Shift, Ctrl and Alt since
   before the screen opened is let go first: the platform says so only when the screen has closed. */
static void press(int shift, int key)
{
    static const uint8_t let_go[] = { 0xAA, 0xB6, 0x9D, 0xE0, 0x9D, 0xB8, 0xE0, 0xB8 };
    size_t i;
    if (!cheats_on() || cheats_not_now()) return;
    settings_show(0);
    for (i = 0; i < sizeof let_go; i++) kbd_byte(let_go[i]);
    if (shift) kbd_byte((uint8_t)shift);
    kbd_byte((uint8_t)key);
    kbd_byte((uint8_t)(key | 0x80));
    if (shift) kbd_byte((uint8_t)(shift | 0x80));
}

#define X(name, shift, key) void cheat_##name(int unused) { (void)unused; press(shift, key); }
CHEAT_KEYS(X)
#undef X
