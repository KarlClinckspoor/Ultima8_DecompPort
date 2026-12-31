/* live.c: the live view's messages (live.h, docs/LIVE-VIEW.md), over Exhume's link (runtime/port/sys/link.c).
   This part is C and never sees the game's structures, which port/livestate.cpp reads. */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port.h"
#include "plat.h"
#include "sys/link.h"
#include "sys/cheat.h"
#include "live.h"
#include "drive.h"
#include "debug.h"
#include "f11menu.h"

extern int16_t rp_request;              /* Exhume's replay.c: 1 when recording, 2 when replaying */

static int state_wanted, started;
/* What is told anew at each look, and sent only when it changed. */
struct Told { char now[8192], was[8192]; int n, had; };
static uint64_t last[3];

static const char *data_dir, *home_dir, *play_mode;

void live_init(const char *data, const char *home, const char *mode)
{
    data_dir = data;
    home_dir = home;
    play_mode = mode;
}

static int begin(int port, const char *token)
{
    char hello[4096];
    int n;
    if (link_start(port, token)) return -1;
    n = snprintf(hello, sizeof hello, "version 1\ngame u8\nmode %s\ndata %s\nhome %s\n%s", play_mode, data_dir, home_dir,
                 editor_joined ? "joined 1\n" : "");
    if (n >= (int)sizeof hello) n = (int)sizeof hello - 1;
    link_send('H', hello, (size_t)n);
    started = 1;
    debug_start();
    return 0;
}

int live_start(int port)
{
    const char *token = getenv("U8PORT_LINK_TOKEN");
    return begin(port, token ? token : "");
}

/* On the game's thread, which is the link's own end of it; another editor may have been here before. */
static struct Told scripts, speech;
int live_join(int port, const char *token)
{
    state_wanted = 0;
    live_fresh();
    scripts.had = speech.had = 0;
    editor_joined = 1;
    return begin(port, token);
}

int live_on(void) { return link_on(); }
int live_started(void) { return started; }

/* The host's clock, never the game's: a recording has the game's reads of that. */
int live_due(int what)
{
    uint64_t now = plat_counter();
    if (what != LIVE_WHERE && !state_wanted) return 0;
    if (last[what] && now - last[what] < plat_counter_hz() / (what == LIVE_STATE ? 4 : 15)) return 0;
    last[what] = now;
    return 1;
}

void live_fresh(void)
{
    memset(last, 0, sizeof last);
}

void live_where(const int v[LIVE_FIELDS])
{
    char line[160];
    int i, n = 0;
    for (i = 0; i < LIVE_FIELDS; i++) n += snprintf(line + n, sizeof line - (size_t)n, i ? " %d" : "%d", v[i]);
    link_send('W', line, (size_t)n);
}

void live_parts(char kind, const LivePart *parts, int count)
{
    LinkPart to[32];
    int i;
    for (i = 0; i < count && i < 32; i++) {
        to[i].data = parts[i].data;
        to[i].n = parts[i].n;
    }
    link_send_parts(kind, to, i);
}

void live_state(const LivePart *parts, int count) { live_parts('S', parts, count); }

void live_people(const unsigned short *v, int count)
{
    unsigned char out[256 * LIVE_PERSON * 2];
    int i, n = count * LIVE_PERSON;
    for (i = 0; i < n; i++) {
        out[i * 2] = (unsigned char)v[i];
        out[i * 2 + 1] = (unsigned char)(v[i] >> 8);
    }
    link_send('N', out, (size_t)n * 2);
}

static void tell(struct Told *t, const char *data, int n)
{
    if (n > 0 && t->n + n <= (int)sizeof t->now) {
        memcpy(t->now + t->n, data, (size_t)n);
        t->n += n;
    }
}

static void told(struct Told *t, char kind)
{
    if (t->had != t->n + 1 || memcmp(t->now, t->was, (size_t)t->n)) {
        link_send(kind, t->now, (size_t)t->n);
        memcpy(t->was, t->now, (size_t)t->n);
        t->had = t->n + 1;      /* 0: never sent */
    }
    t->n = 0;
}

void live_script(int unit, int offset, int item, int pid)
{
    char line[60];
    tell(&scripts, line, snprintf(line, sizeof line, "%d %d %d %d\n", unit, offset, item, pid));
}

/* "ITEM TEXT" and a zero byte: a text may have anything else in it */
void live_speech(int item, const char *text)
{
    char line[1024];
    int n = snprintf(line, sizeof line, "%d %s", item, text);
    tell(&speech, line, n >= (int)sizeof line ? (int)sizeof line : n + 1);
}

void live_told(void)
{
    told(&scripts, 'U');
    told(&speech, 'K');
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

/* "item ID VERB ...": 1 if the line is one, answered with its ID. */
static int item_command(const char *c)
{
    LiveItem it;
    const char *why;
    char verb[8];
    int id, at = 0, ok = 0;
    memset(&it, 0, sizeof it);
    if (sscanf(c, "item %d %7s %n", &id, verb, &at) != 2 || !at) return 0;
    c += at;
    if (!strcmp(verb, "move")) {
        it.what = LIVE_MOVE;
        ok = sscanf(c, "%d %d %d %d %d", &it.slot, &it.shape, &it.x, &it.y, &it.z) == 5;
    } else if (!strcmp(verb, "into")) {
        it.what = LIVE_INTO;
        ok = sscanf(c, "%d %d %d %d", &it.slot, &it.shape, &it.holder, &it.holder_shape) == 4;
    } else if (!strcmp(verb, "make")) {
        it.what = LIVE_MAKE;
        ok = sscanf(c, "%d %d %d %d %d %d %d %d %d", &it.shape, &it.frame, &it.status, &it.quality, &it.npc, &it.map,
                    &it.x, &it.y, &it.z) == 9;
    } else if (!strcmp(verb, "makein")) {
        it.what = LIVE_MAKEIN;
        ok = sscanf(c, "%d %d %d %d %d %d %d %d", &it.shape, &it.frame, &it.status, &it.quality, &it.npc, &it.map,
                    &it.holder, &it.holder_shape) == 8;
    } else if (!strcmp(verb, "remove")) {
        it.what = LIVE_REMOVE;
        ok = sscanf(c, "%d %d", &it.slot, &it.shape) == 2;
    }
    why = !ok ? "the line is not well formed" : rp_request ? "a session being recorded or replayed is not changed"
        : debug_stopped() ? "a script is stopped" : drive_nested ? "the game is busy" : live_item(&it);
    if (why) answer("item %d refused %s", id, why);
    else answer("item %d done %d", id, it.slot);
    return 1;
}

void live_commands(void)
{
    const char *c;
    char why[200];
    while ((c = link_command()) != NULL) {
        int map, x, y, z, on, npc, guarded;
        editor_heard();
        if (sscanf(c, "state %d", &on) == 1) {
            state_wanted = on != 0;
            last[LIVE_STATE] = last[LIVE_PEOPLE] = 0;
            scripts.had = speech.had = 0;
        } else if (sscanf(c, "goto %d %d %d %d", &map, &x, &y, &z) == 4) {
            const char *why = rp_request && !(rp_request == 1 && cheat_allowed()) ? "a session being recorded or replayed is not changed" : debug_stopped() ? "a script is stopped" : drive_nested ? "the game is busy" :
                rp_request ? live_goto_key(map, x, y, z) : live_goto(map, x, y, z);
            if (why) answer("refused goto %s", why);
            else answer("done goto");
        } else if (sscanf(c, "hits %d", &npc) == 1) {
            on = live_hits(npc, &guarded);
            if (on < 0) answer("refused hits no such person");
            else answer("hits %d %d %d", npc, on, guarded);
        } else if (item_command(c)) {
        } else if (!strcmp(c, "quit") && editor_joined) {
            answer("refused quit the player started this game");
        } else if (!strcmp(c, "quit") && !rp_request) {
            port_quit();
        } else if (debug_command(c, why, sizeof why)) {
            if (*why) answer("refused %.60s: %s", c, why);
        } else if (drive_command(c, why, sizeof why)) {
            answer("%s", why);
        } else
            answer("refused %.40s is no command", c);
    }
}
