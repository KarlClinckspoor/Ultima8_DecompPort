/* cartographer.c: opens Ultima Cartographer (https://karlclinckspoor.github.io/UltimaCartographer/) on this
   game's maps with the Hero's journey of the game being played: the settings screen's "Open in Cartographer".

   The way there is that of the Ultima VI, Savage Empire and Martian Dreams ports (u6-runtime's
   ui/cartographer.c, which the page below is from). The site is on the web and the logs on this computer,
   where a web page cannot read them. So the port writes a small page of its own that holds the journey, and
   opens that in the browser. It packs the journey (gzip, base64url) and goes on to the site with it after the
   address's #, a part that browsers do not send to the server: the journey stays on this computer. The site's
   side is its docs/journey.md, "A log in a link".

   A session is a log, and the game being played may be many. It began at a "new" entry, and the way back to
   that is not always the last one: a game has many save slots, and restoring one can take the player back to
   a game that another was begun after. So the entries are followed back from the newest: from a "restore" to
   the last "save" in its slot, when the clocks agree, as the site does it, else on to the entry before.
   Everything from that "new" on goes, with what was undone on the way, which the site draws in red. */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port.h"
#include "journey.h"
#include "cartographer.h"

#define SITE "https://karlclinckspoor.github.io/UltimaCartographer/"

/* ---- the logs ---- */

struct log {
    char *path;
    char *text;             /* the file, each line ended with a 0 where its line feed was */
    size_t size;
};

struct entry {
    char event[16];
    int clock, a;
};

/* A line that is an entry, whole and as the port writes it: the site takes no journey with another. */
static int read_entry(const char *line, struct entry *e)
{
    int v[7], end = 0;
    return sscanf(line, "[\"%15[a-z]\",%d,%d,%d,%d,%d,%d,%d,%d]%n", e->event, &v[0], &v[1], &v[2], &v[3], &e->clock,
                  &v[4], &e->a, &v[5], &end) == 9 && end && !line[end];
}

/* Its lines are ended; a last one that a crash cut short is dropped. 0 if it is no log of this game's. */
static int read_log(struct log *l)
{
    FILE *f = fopen(l->path, "rb");
    long size;
    char *p;
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) || (size = ftell(f)) < 0 || fseek(f, 0, SEEK_SET) || !(l->text = malloc((size_t)size + 1))) {
        fclose(f);
        return 0;
    }
    l->size = fread(l->text, 1, (size_t)size, f);
    fclose(f);
    while (l->size && l->text[l->size - 1] != '\n') l->size--;
    l->text[l->size] = 0;
    for (p = l->text; (p = memchr(p, '\n', l->size - (size_t)(p - l->text))) != NULL; p++) *p = 0;
    return !strncmp(l->text, "{\"journey\":1,\"game\":\"u8\",", 25) && strstr(l->text, JOURNEY_FIELDS) != NULL;
}

/* journeys/YYYYMMDD-HHMMSS.jsonl */
static int is_log_name(const char *s)
{
    int i;
    for (i = 0; i < 15; i++)
        if (i == 8 ? s[i] != '-' : s[i] < '0' || s[i] > '9') return 0;
    return !strcmp(s + 15, ".jsonl");
}

static int by_path(const void *a, const void *b)
{
    return strcmp(((const struct log *)a)->path, ((const struct log *)b)->path);
}

static int add_log(struct log **logs, int n, const char *dir, const char *name)
{
    size_t size = strlen(dir) + strlen(name) + 2;
    struct log *more = realloc(*logs, (size_t)(n + 1) * sizeof **logs);
    if (!more) return n;
    *logs = more;
    memset(&more[n], 0, sizeof *more);
    if (!(more[n].path = malloc(size))) return n;
    snprintf(more[n].path, size, "%s%s%s", dir, *dir ? "/" : "", name);
    return n + 1;
}

long cartographer_join(const char *dir, const char *current, FILE *out)
{
    struct log *logs = NULL;
    struct entry e;
    struct dirent *d;
    DIR *folder = opendir(dir);
    const char *from = NULL, *newer = NULL;     /* the line of the "new"; the last one passed on the way to a save */
    int n = 0, i, from_log = 0, newer_log = 0, seeking = 0, slot = 0, clock = 0;
    long entries = 0;

    while (folder && (d = readdir(folder)) != NULL)
        if (is_log_name(d->d_name)) n = add_log(&logs, n, dir, d->d_name);
    if (folder) closedir(folder);
    if (n) qsort(logs, (size_t)n, sizeof *logs, by_path);       /* the names are the times */
    for (i = 0; i < n && strcmp(logs[i].path, current); i++) {}
    if (i == n && *current) n = add_log(&logs, n, "", current); /* --journey's file is elsewhere */

    /* back from the newest entry to where this game began */
    for (i = n - 1; i >= 0 && !from; i--) {
        const char *p;
        if (!read_log(&logs[i])) {
            logs[i].size = 0;
            continue;
        }
        for (p = logs[i].text + logs[i].size; p > logs[i].text && !from; ) {
            for (p--; p > logs[i].text && p[-1]; p--) {}        /* the start of the line before */
            if (!read_entry(p, &e)) continue;
            if (!strcmp(e.event, "new")) {
                if (!seeking) from = p, from_log = i;
                else if (!newer) newer = p, newer_log = i;
            } else if (seeking) {
                if (strcmp(e.event, "save") || e.a != slot) continue;
                seeking = 0;
                if (e.clock == clock) newer = NULL;             /* this is the save: on from here */
                else if (newer) from = newer, from_log = newer_log;
            } else if (!strcmp(e.event, "restore")) {
                seeking = 1;
                slot = e.a;
                clock = e.clock;
            }
        }
    }
    if (!from && newer) from = newer, from_log = newer_log;     /* the save is in no log */

    for (i = from ? from_log : 0; i < n; i++) {
        const char *p = from && i == from_log ? from : logs[i].text, *end = logs[i].text + logs[i].size;
        for (; p && p < end; p += strlen(p) + 1) {
            if (!read_entry(p, &e)) continue;
            if (!entries++) fprintf(out, "%s\n", logs[i].text); /* one header, the first's */
            fprintf(out, "%s\n", p);
        }
    }
    for (i = 0; i < n; i++) {
        free(logs[i].path);
        free(logs[i].text);
    }
    free(logs);
    return entries;
}

/* ---- the page ---- */

static const char page_top[] =
    "<!DOCTYPE html>\n<html lang=\"en\"><head><meta charset=\"utf-8\"><title>Ultima Cartographer</title></head>\n"
    "<body style=\"font:1rem sans-serif;margin:3rem\">\n<p id=\"say\">Opening Ultima Cartographer...</p>\n"
    "<script type=\"text/plain\" id=\"log\">";

/* 1,000,000: Firefox takes addresses of 1 MB, Chromium of 2 */
static const char page_end[] =
    "</script>\n<script>\nconst map = '" SITE "#u8';\n"
    "(async () => {\n"
    "  const log = document.getElementById('log').textContent.trim();\n"
    "  let to = map, packed = '';\n"
    "  if (log) try {\n"
    "    const zip = new Blob([log]).stream().pipeThrough(new CompressionStream('gzip'));\n"
    "    for (const b of new Uint8Array(await new Response(zip).arrayBuffer())) packed += String.fromCharCode(b);\n"
    "    packed = btoa(packed).replace(/\\+/g, '-').replace(/\\//g, '_').replace(/=/g, '');\n"
    "    if (packed.length < 1000000) to = map + '?journey=' + packed;\n"
    "  } catch (e) { console.error(e); }\n"
    "  if (log && to === map) document.getElementById('say').innerHTML =\n"
    "    'This journey could not be sent along. <a href=\"' + map + '\">Open Ultima Cartographer</a> and choose the logs there: they are in the folder journeys, beside this page.';\n"
    "  else location.replace(to);\n"
    "})();\n</script></body></html>\n";

/* PATH as a file:// address */
static void file_url(char *out, size_t size, const char *path)
{
    size_t n = (size_t)snprintf(out, size, "file://%s", path[0] == '/' ? "" : "/");
    for (; *path && n + 4 < size; path++) {
        unsigned char c = (unsigned char)*path;
        if (c == '\\') c = '/';
        if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || strchr("/:-_.~", c))
            out[n++] = (char)c;
        else
            n += (size_t)snprintf(out + n, size - n, "%%%02X", c);
    }
    out[n] = 0;
}

int cartographer_open(void)
{
    char dir[1200], page[1200], url[4096];
    FILE *out;
    long entries;
    int bad;
    snprintf(dir, sizeof dir, "%s/journeys", journey_home());
    snprintf(page, sizeof page, "%s/cartographer.html", journey_home());
    if (!*journey_home() || !(out = fopen(page, "wb"))) {
        fprintf(stderr, PORT_NAME ": cannot write %s\n", page);
        return CARTO_NO_PAGE;
    }
    fputs(page_top, out);
    entries = cartographer_join(dir, journey_file(), out);      /* its lines hold no '<' */
    fputs(page_end, out);
    bad = ferror(out);
    if (fclose(out) || bad) {
        fprintf(stderr, PORT_NAME ": cannot write %s\n", page);
        return CARTO_NO_PAGE;
    }
    fprintf(stderr, PORT_NAME ": journey: %ld entries for Ultima Cartographer\n", entries);
    file_url(url, sizeof url, page);
    if (plat_open_url(url)) return CARTO_NO_BROWSER;
    return entries ? CARTO_OPENED : CARTO_NO_JOURNEY;
}
