/* journeylog.c: the Hero's journey's file (docs/JOURNEY.md): where the log goes, its header and its lines.
   port/journey.cpp makes the entries. This part is C and sees the host's files, not the game's DOS ones.

   A player's run logs to journeys/YYYYMMDD-HHMMSS.jsonl in the home directory. --journey FILE logs any
   run, a replay too. The format is the Underworld ports' and Ultima VI's; UltimaCartographer draws it. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include "port.h"
#include "journey.h"
#ifdef _WIN32
#include <direct.h>
#define mkdir(p, m) _mkdir(p)
#define realpath(p, to) _fullpath(to, p, 0)
#endif

static FILE *out;
static char later[1200];                /* a player's log: made at its first entry, once a game is on */
static char home_path[1100], log_path[1200];
static const char *self;
static int off;

const char *journey_home(void) { return home_path; }
const char *journey_file(void) { return off && later[0] ? "" : log_path; }
int journey_on(void) { return (out || later[0]) && !off; }
void journey_set(int on) { off = !on; }

/* which build this is: a hash (FNV-1a, 64 bits) of the program's own file, since a recording is only
   sure to replay exactly on the build that made it */
static const char *build_id(void)
{
    static char id[17];
    static unsigned char buf[65536];
    uint64_t h = 0xcbf29ce484222325ull;
    size_t n, i;
    FILE *f = NULL;
#ifdef __linux__
    f = fopen("/proc/self/exe", "rb");
#endif
    if (!f && self) f = fopen(self, "rb");
    if (!f) return "unknown";
    while ((n = fread(buf, 1, sizeof buf, f)) > 0)
        for (i = 0; i < n; i++) h = (h ^ buf[i]) * 0x100000001b3ull;
    fclose(f);
    snprintf(id, sizeof id, "%08lx%08lx", (unsigned long)(h >> 32), (unsigned long)(h & 0xffffffffu));
    return id;
}

static int make_log(const char *file)
{
    FILE *f = fopen(file, "rb");
    if (f) {                                    /* never over another log: it may be the only one */
        fclose(f);
        fprintf(stderr, PORT_NAME ": journey: %s exists already; not overwritten\n", file);
        return -1;
    }
    if (!(out = fopen(file, "wb"))) {
        fprintf(stderr, PORT_NAME ": journey: cannot write %s\n", file);
        return -1;
    }
    fprintf(stderr, PORT_NAME ": journey: logging to %s\n", file);
    fprintf(out, "{\"journey\":1,\"game\":\"u8\",\"build\":\"%s\"," JOURNEY_FIELDS "\n", build_id());
    return 0;
}

int journey_open(const char *file, const char *home, int player, const char *argv0)
{
    char dir[1100], stamp[16], *full;
    time_t t = time(NULL);
    self = argv0;
    if ((full = realpath(home, NULL)) != NULL) {    /* the working folder changes before the first entry */
        snprintf(home_path, sizeof home_path, "%s", full);
        free(full);
    }
    if (file) {
        if (make_log(file)) return -1;
        if ((full = realpath(file, NULL)) != NULL) {
            snprintf(log_path, sizeof log_path, "%s", full);
            free(full);
        }
        return 0;
    }
    if (!player || !home_path[0]) return 0;
    snprintf(dir, sizeof dir, "%s/journeys", home_path);
    mkdir(dir, 0755);
    strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", localtime(&t));
    snprintf(later, sizeof later, "%s/%s.jsonl", dir, stamp);
    snprintf(log_path, sizeof log_path, "%s", later);
    return 0;
}

/* written at once, so that a crash loses nothing */
void journey_entry(const char *event, const int v[8])
{
    if (later[0]) {
        make_log(later);
        later[0] = 0;
    }
    if (!out) return;
    fprintf(out, "[\"%s\",%d,%d,%d,%d,%d,%d,%d,%d]\n", event, v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7]);
    fflush(out);
}
