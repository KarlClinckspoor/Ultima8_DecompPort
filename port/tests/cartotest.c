/* cartotest.c: which logs, and which of their entries, "Open in Cartographer" sends (port/cartographer.c), and
   the page it opens. The browser is a stand-in: plat_open_url below. Run with an empty folder, by
   tools/porttest.py. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "cartographer.h"
#include "journey.h"

#define HEAD "{\"journey\":1,\"game\":\"u8\",\"build\":\"1\"," JOURNEY_FIELDS "\n"

static char dir[1000];
static char opened[4096];
static int opens, no_browser, failed, clock_now;

int plat_open_url(const char *url)
{
    opens++;
    snprintf(opened, sizeof opened, "%s", url);
    return no_browser ? -1 : 0;
}

static void check(int ok, const char *what)
{
    if (!ok) failed = 1, printf("cartotest: FAILED: %s\n", what);
}

static const char *path_of(const char *name)
{
    static char p[1100];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    return p;
}

static void put(const char *name, const char *text)
{
    FILE *f = fopen(path_of(name), "wb");
    if (!f || fputs(text, f) < 0 || fclose(f)) exit(2);
}

/* a session's log from words such as "new", "step@20", "save1@20": event, slot, clock (else one more second) */
static void session(const char *name, const char *words)
{
    char text[4000] = HEAD, copy[1000], event[16], *w;
    snprintf(copy, sizeof copy, "%s", words);
    for (w = strtok(copy, " "); w; w = strtok(NULL, " ")) {
        int slot = 0, n = 0;
        char *at = strchr(w, '@');
        clock_now = at ? atoi(at + 1) : clock_now + 1;
        sscanf(w, "%15[a-z]%n", event, &n);
        slot = atoi(w + n);
        snprintf(text + strlen(text), sizeof text - strlen(text), "[\"%s\",3,1,2,8,%d,30,%d,0]\n", event, clock_now, slot);
    }
    put(name, text);
}

static void clean(void)
{
    char cmd[1200];
    snprintf(cmd, sizeof cmd, "rm -f '%s'/*", dir);
    if (system(cmd)) exit(2);
    clock_now = 0;
}

/* what is sent, in the same words, without the clocks */
static const char *sent(const char *current)
{
    static char out[4000];
    char line[300], event[16];
    int slot, heads = 0;
    long n, lines = 0;
    FILE *f = tmpfile();
    n = cartographer_join(dir, current, f);
    rewind(f);
    out[0] = 0;
    while (fgets(line, sizeof line, f)) {
        if (line[0] == '{') {
            heads++;
            continue;
        }
        lines++;
        sscanf(line, "[\"%15[a-z]\",%*d,%*d,%*d,%*d,%*d,%*d,%d", event, &slot);
        snprintf(out + strlen(out), sizeof out - strlen(out), slot ? "%s%s%d" : "%s%s", *out ? " " : "", event, slot);
    }
    fclose(f);
    check(n == lines && heads == (n > 0), "the count, and one header");
    return out;
}

static void expect(const char *what, const char *want)
{
    const char *got = sent("");
    if (strcmp(got, want)) failed = 1, printf("cartotest: FAILED: %s\n  sent     %s\n  expected %s\n", what, got, want);
}

#define A "20260101-100000.jsonl"
#define B "20260102-100000.jsonl"
#define C "20260103-100000.jsonl"

static char *slurp(const char *path)
{
    static char text[20000];
    FILE *f = fopen(path, "rb");
    size_t n = f ? fread(text, 1, sizeof text - 1, f) : 0;
    if (f) fclose(f);
    text[n] = 0;
    return text;
}

int main(int argc, char **argv)
{
    const int v[8] = { 3, 113, 45, 8, 0, 30, 0, 0 };
    char page[1100], other[1100];
    if (argc != 2) return 2;
    snprintf(page, sizeof page, "%s/cartographer.html", argv[1]);

    snprintf(dir, sizeof dir, "%s/nowhere", argv[1]);
    expect("no folder", "");
    snprintf(dir, sizeof dir, "%s/journeys", argv[1]);
    mkdir(dir, 0755);
    expect("no logs", "");

    session(A, "new step save1");
    session(B, "start step");
    session(C, "start step step");
    expect("several sessions", "new step save1 start step start step step");
    session(B, "start step new step save2");
    expect("a new game in the middle", "new step save2 start step step");
    session(C, "start new step");
    expect("a new game in the newest", "new step");

    clean();
    session(A, "start step");
    session(B, "start step");
    expect("no new: back to the first", "start step start step");

    /* the slots: back to a game that another was begun after */
    clean();
    session(A, "new step save1@20 step");
    session(B, "new@0 step save2@9 step");
    session(C, "start@9 restore1@20 step");
    expect("a save of the game before is restored", "new step save1 step new step save2 step start restore1 step");
    session(C, "start@9 restore2@9 step");
    expect("a save of this game is restored", "new step save2 step start restore2 step");
    session(C, "start@9 restore5@400 step");
    expect("the save is in no log", "new step save2 step start restore5 step");
    session(C, "start@9 restore1@21 step");
    expect("the slot was saved again, unlogged", "new step save2 step start restore1 step");
    session(C, "save1@30 new@0 step restore1@30 step");
    expect("the slot used again, by this game", "new step save2 step save1 new step restore1 step");

    clean();
    session(A, "start step save1@20");
    session(B, "new@0 step");
    session(C, "restore1@20 step");
    expect("back to a game whose new is in no log", "start step save1 new step restore1 step");

    /* what is not a log, or a damaged one */
    clean();
    session(A, "new step");
    put(B, HEAD "[\"start\",3,1,2,8,5,30,0,0]\n\n[\"st\n[\"step\",3,1,2,8,6,30,0,0]\n[\"step\",3,1,2");
    put(C, "{\"journey\":1,\"game\":\"u6\",\"build\":\"1\"," JOURNEY_FIELDS "\n[\"new\",1,1,1,1,1,1,1,1]\n");
    put("20260104-100000.jsonl", "");
    put("20260105-100000.jsonl", HEAD "[\"step</script>\",3,1,2,8,6,30,0,0]\n");
    put("notes.jsonl", HEAD "[\"new\",3,1,2,8,6,30,0,0]\n");
    expect("damaged and other files", "new step start step");

    /* this run's log, --journey's elsewhere */
    clean();
    session(A, "new step");
    snprintf(other, sizeof other, "%s/mine.jsonl", argv[1]);
    rename(path_of(A), other);
    session(A, "new step save1");
    session("../mine.jsonl", "start step");
    check(!strcmp(sent(other), "new step save1 start step"), "--journey's file comes last");
    check(!strcmp(sent(path_of(A)), "new step save1"), "a log of the folder comes once");

    /* the page; a run that logs nothing first */
    clean();
    check(journey_open(NULL, argv[1], 0, "x") == 0, "journey_open");
    check(cartographer_open() == CARTO_NO_JOURNEY && opens == 1, "opened without a journey");
    check(strstr(slurp(page), "id=\"log\"></script>") != NULL, "an empty log in the page");
    check(!strncmp(opened, "file:///", 8) && strstr(opened, "/home%20%C3%A9/cartographer.html"), "the page's address");
    session(A, "new step save1");
    check(cartographer_open() == CARTO_OPENED, "without a log of its own: the logs there are");

    check(journey_open(NULL, argv[1], 1, "x") == 0 && journey_on(), "journey_open, a player's");
    check(cartographer_open() == CARTO_OPENED && !strstr(slurp(page), "[\"start\""), "before the first entry");
    journey_entry("start", v);
    journey_entry("step", v);
    check(cartographer_open() == CARTO_OPENED, "opened");
    check(strstr(slurp(page), "[\"save\",3,1,2,8,3,30,1,0]\n[\"start\",3,113,45,8,0,30,0,0]\n[\"step\",3,113,45,8,0,30,0,0]\n</script>") != NULL,
          "this session's entries so far are in the page");
    no_browser = 1;
    check(cartographer_open() == CARTO_NO_BROWSER, "no browser");
    unlink(page);
    mkdir(page, 0755);
    opens = 0;
    check(cartographer_open() == CARTO_NO_PAGE && !opens, "no page: nothing is opened");

    if (!failed) puts("cartotest: which journey is sent, and the page: good");
    return failed;
}
