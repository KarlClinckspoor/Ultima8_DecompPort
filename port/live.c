/* live.c: the live view's messages (live.h, docs/LIVE-VIEW.md), over Exhume's link (runtime/port/sys/link.c).
   This part is C and never sees the game's structures, which port/livestate.cpp reads. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port.h"
#include "plat.h"
#include "sys/link.h"
#include "live.h"
#include "drive.h"

extern int16_t rp_request;              /* Exhume's replay.c: 1 when recording, 2 when replaying */

static int state_wanted, started;
static uint64_t last[2];

int live_start(int port, const char *data, const char *home, const char *mode)
{
    const char *token = getenv("U8PORT_LINK_TOKEN");
    char hello[4096];
    int n;
    if (link_start(port, token ? token : "")) return -1;
    n = snprintf(hello, sizeof hello, "version 1\ngame u8\nmode %s\ndata %s\nhome %s\n", mode, data, home);
    if (n >= (int)sizeof hello) n = (int)sizeof hello - 1;
    link_send('H', hello, (size_t)n);
    started = 1;
    return 0;
}

int live_on(void) { return link_on(); }
int live_started(void) { return started; }

/* The host's clock, never the game's: a recording has the game's reads of that. */
int live_due(int what)
{
    uint64_t now = plat_counter();
    if (what == LIVE_STATE && !state_wanted) return 0;
    if (last[what] && now - last[what] < plat_counter_hz() / (what == LIVE_STATE ? 4 : 15)) return 0;
    last[what] = now;
    return 1;
}

void live_where(const int v[LIVE_FIELDS])
{
    char line[160];
    int i, n = 0;
    for (i = 0; i < LIVE_FIELDS; i++) n += snprintf(line + n, sizeof line - (size_t)n, i ? " %d" : "%d", v[i]);
    link_send('W', line, (size_t)n);
}

void live_state(const LivePart *parts, int count)
{
    LinkPart to[32];
    int i;
    for (i = 0; i < count && i < 32; i++) {
        to[i].data = parts[i].data;
        to[i].n = parts[i].n;
    }
    link_send_parts('S', to, i);
}

static void answer(const char *fmt, ...)
{
    char line[300];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    link_send('A', line, strlen(line));
}

void live_text(char kind, const char *text, int n) { link_send(kind, text, (size_t)n); }

void live_commands(void)
{
    const char *c;
    char why[200];
    while ((c = link_command()) != NULL) {
        int map, x, y, z, on;
        if (sscanf(c, "state %d", &on) == 1) {
            state_wanted = on != 0;
            last[LIVE_STATE] = 0;
        } else if (sscanf(c, "goto %d %d %d %d", &map, &x, &y, &z) == 4) {
            const char *why = rp_request ? "a session being recorded or replayed is not changed" : drive_nested ? "the game is busy" : live_goto(map, x, y, z);
            if (why) answer("refused goto %s", why);
            else answer("done goto");
        } else if (!strcmp(c, "quit") && !rp_request) {
            port_quit();
        } else if (drive_command(c, why, sizeof why)) {
            answer("%s", why);
        } else
            answer("refused %.40s is no command", c);
    }
}
