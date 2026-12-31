/* portmain.c: replaces nothing in the game; it is what DOS, Phar Lap's loader and C0 did before
   the game's main (U8\MAIN.C, run on the game's thread by port/u8main.cpp): it reads the port's
   options, finds the user's game (Exhume's sys/gamedir.c) and lays the port's home directory over
   it, starts the PIT, the timer's IRQ and the sound, and runs the game under the platform layer.
   `u8port --help` lists the options. Modelled on UW2Decomp's src/port/sys/main.c. */
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include "windows/console.h"
#endif
#include "port.h"
#include "journey.h"
#include "cartographer.h"
#include "live.h"
#include "video.h"
#include "debug.h"
#include "f11menu.h"
#include "sys/link.h"
#include "sys/inscript.h"
#include "plat.h"
#include "protmode.h"
#include "sound/audio.h"
#include "sound/mt32roms.h"

int u8_main(int argc, char *argv[]);    /* port/u8main.cpp: PORT_GAME_MAIN */
#include "u8io.h"
#include "sys/enhance.h"
#include "ui/settings.h"
#include "reach.h"
#include "moveleap.h"
#include "fixes.h"
#include "savecheck.h"
extern const struct enhance_flag fix_table[];      /* fixtab.c */
void borland_init(void);
void bc_exit(int status);
void int0_install(void);
void pharlap_run_exit_list(void);
void port_blackbox_close(int crashed);
void audio_set_volume(int percent);
extern int16_t rp_request;              /* the runtime's replay/replay.c: 0 off, 1 record, 2 replay */

int port_fm_music;                      /* 1: the music is the Sound Blaster's (xmidrv.cpp) */
int port_trace;                         /* -v: port_log writes (port.h) */

void port_log(const char *fmt, ...)
{
    va_list ap;
    if (!port_trace) return;
    va_start(ap, fmt);
    fputs("u8port: ", stderr);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

static int windowed;                    /* there is a player at a window */
static _Thread_local int game_thread;
static _Atomic int game_over;           /* the game's thread has ended the game, and does no more */
static char last_words[512];

/* Kept for main to show once the window is gone: a message box is the main thread's to open. */
void port_last_words(const char *text)
{
    if (!last_words[0]) snprintf(last_words, sizeof last_words, "%s", text);
}

void port_exit_chain(void)
{
    pharlap_run_exit_list();
    game_over = 1;
}

void port_fatal(const char *fmt, ...)
{
    char text[512];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(text, sizeof text, fmt, ap);
    va_end(ap);
    fprintf(stderr, "u8port: %s\n", text);
    if (game_thread) {
        port_last_words(text);
        game_over = 1;
        plat_game_exit(1);
    }
    if (windowed) plat_message(1, "Ultima 8 cannot start", text);
    exit(1);
}

/* live.c's "quit", on the game's thread between two things it does: nothing is left to wait for */
void port_quit(void)
{
    game_over = 1;
    plat_game_exit(0);
}

/* The game's DEBUG_BREAK, int 3 (PORTCPP.H): with no debugger loaded DOS's vector is an iret. */
void port_debug_break(void)
{
    port_log("int 3 (DEBUG_BREAK)\n");
}

/* Interrupt 0, a divide overflow: x86-64 raises SIGFPE for an integer divide by zero or
   overflow, and the handler here runs whatever the game put on interrupt 0, then what DOS did
   (sys/borland.c's vectors). arm64 does not trap: its divide gives 0 and goes on. */
typedef void (*isr_fn)(void);
isr_fn port_vector(int n);

void port_dos_int0(void)
{
    static const char msg[] = "\r\nDivide overflow\r\n";
    fwrite(msg, 1, sizeof msg - 1, stderr);
    bc_exit(0xFF);
}

static void on_fpe(int sig)
{
    isr_fn f = port_vector(0);
    (void)sig;
    if (f && f != port_dos_int0) f();
    port_dos_int0();
}

void int0_install(void)
{
    signal(SIGFPE, on_fpe);
}

/* Whether path is U8.EXE, version 2.13 (sys/gamedir.c): its size and the CRC-32 of all of it but the
   three tables an editor may change (portgame.h), which count as zeros. */
#define U8_EXE_SIZE 935440L
#define U8_EXE_CRC 0x070771C1u
static char game_exe[2048];             /* the last one that was */

static void blank_table(unsigned char *buf, long at, long n, long from, long size)
{
    long i, a = from > at ? from : at, b = from + size < at + n ? from + size : at + n;
    for (i = a; i < b; i++) buf[i - at] = 0;
}

int port_check_exe(const char *path)
{
    static uint32_t table[256];
    unsigned char buf[65536];
    uint32_t crc = 0xFFFFFFFFu;
    size_t n;
    long size = 0;
    FILE *f = fopen(path, "rb");
    int i, k;
    if (!f) return -1;
    if (!table[1])
        for (i = 0; i < 256; i++) {
            uint32_t c = (uint32_t)i;
            for (k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            table[i] = c;
        }
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) {
        blank_table(buf, size, (long)n, U8_ARMOUR_AT, U8_ARMOUR_SIZE);
        blank_table(buf, size, (long)n, U8_WEAPONS_AT, U8_WEAPONS_SIZE);
        blank_table(buf, size, (long)n, U8_MONSTERS_AT, U8_MONSTERS_SIZE);
        size += (long)n;
        for (i = 0; i < (int)n; i++) crc = table[(crc ^ buf[i]) & 0xFF] ^ (crc >> 8);
    }
    fclose(f);
    if (size != U8_EXE_SIZE) return -2;
    if ((crc ^ 0xFFFFFFFFu) != U8_EXE_CRC) return -3;
    snprintf(game_exe, sizeof game_exe, "%s", path);
    return 0;
}

static int read_at(FILE *f, long at, unsigned char *to, size_t n)
{
    return fseek(f, at, SEEK_SET) == 0 && fread(to, 1, n, f) == n;
}

/* The weapon, armour and monster tables (exetables.cpp); the rest of the program is the port's own. */
int port_load_exe(const char *path)
{
    unsigned char armour[U8_ARMOUR_SIZE], weapons[U8_WEAPONS_SIZE], monsters[U8_MONSTERS_SIZE];
    FILE *f = fopen(path, "rb");
    int r = -1;
    if (f && read_at(f, U8_ARMOUR_AT, armour, sizeof armour) && read_at(f, U8_WEAPONS_AT, weapons, sizeof weapons)
        && read_at(f, U8_MONSTERS_AT, monsters, sizeof monsters))
        r = u8_exe_tables(armour, weapons, monsters);
    if (f) fclose(f);
    if (r > 0) fprintf(stderr, "u8port: U8.EXE has changed weapon, armour or monster tables; playing with them\n");
    if (r < 0) fprintf(stderr, "u8port: the tables of %s cannot be read; playing with the original ones\n", path);
    return 0;
}

/* The replay build's selector onto the VGA's 64 KB at A000h (RPGAME.H, RPFILM.C), made once, as
   RPDUMP.C's DosMapRealSeg makes it in DOS. */
unsigned u8RpVga(void)
{
    static unsigned sel;
    if (!sel) sel = sel_map(0xA0000u, 0x10000u);
    /* in text mode a VGA has nothing at A000h: what the game copies there is lost, and reads give FF */
    if (vga_text_rows()) memset(sel_host(0xA0000u), 0xFF, 0x10000u);
    return sel;
}

/* U8PORT_ROM_FONT: a file with the characters of a machine's own video BIOS, 8x8, 8x14 and 8x16,
   in place of the runtime's free ones. For comparing the text screens with DOS's (docs/PORT-EXHUME.md). */
static void rom_font(void)
{
    static unsigned char fonts[VGABIOS_FONTS];
    const char *path = getenv("U8PORT_ROM_FONT");
    FILE *f;
    size_t n;
    if (!path || !*path) return;
    f = fopen(path, "rb");
    n = f ? fread(fonts, 1, sizeof fonts, f) : 0;
    if (f) fclose(f);
    if (n != sizeof fonts) port_fatal("%s does not hold the %u bytes of a BIOS's fonts", path, (unsigned)sizeof fonts);
    vgabios_set_fonts(fonts);
}

static int game_argc;
static char **game_argv;

static int game(void *arg)
{
    (void)arg;
    game_thread = 1;
#ifdef _WIN32
    int0_install();                     /* a signal's handler is a thread's own there */
#endif
    return u8_main(game_argc, game_argv);
}

/* The end of the program with the game perhaps still running (the window closed, --exit-after). The
   game's thread stops at its next read of the clock, which is never in the middle of a save; then what
   is still in memory goes to its files. A replay does not stop so, and writes nothing to keep. */
static void end_game(void)
{
    int ms;

    if (!game_over && rp_request != 2) {
        debug_leave();
        port_pause(1);
        for (ms = 0; !game_over && !port_game_parked() && ms < 3000; ms += 5) plat_sleep_ns(5000000);
        if (!game_over && !port_game_parked()) fprintf(stderr, "u8port: the game did not stop in 3 s\n");
    }
    port_blackbox_close(0);
    port_flush_writes();
}

/* --replay: the recording goes into the home directory as REPLAY.IN, where replay.c opens it. */
static int copy_to_home(const char *src, const char *home, const char *name)
{
    char path[1200];
    unsigned char buf[65536];
    size_t n;
    FILE *in = fopen(src, "rb"), *out;
    snprintf(path, sizeof path, "%s/%s", home, name);
    out = in ? fopen(path, "wb") : NULL;
    if (!out) {
        fprintf(stderr, "u8port: cannot copy %s to %s\n", src, path);
        if (in) fclose(in);
        return 1;
    }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return 0;
}

static int home_dir(const char *p)
{
    char buf[1024];
    char *s;
    struct stat st;
    if (snprintf(buf, sizeof buf, "%s", p) >= (int)sizeof buf) return -1;
    for (s = buf + 1; ; s++)
        if (*s == '/' || *s == '\\' || !*s) {
            char c = *s;
            *s = 0;
            if (stat(buf, &st) != 0) {
#ifdef _WIN32
                _mkdir(buf);
#else
                mkdir(buf, 0755);
#endif
            }
            if (!c) break;
            *s = c;
        }
    return stat(p, &st) == 0 && S_ISDIR(st.st_mode) ? 0 : -1;
}

#ifdef __APPLE__       /* not .u8port, the older port's, as on Windows */
#define HOME_FOLDER "Library/Application Support/u8port-beta"
#else
#define HOME_FOLDER ".u8port"
#endif

static const char help_text[] =
    "usage: u8port [options] [game arguments]\n"
    "\n"
    "Plays Ultima 8 from your own copy of the game (the GOG release's U8.EXE, version 2.13).\n"
    "\n"
    "  --data DIR             the game's folder (U8.EXE, STATIC, USECODE, SOUND); found by\n"
    "                         itself when not given ($U8PORT_DATA, the last folder used, GOG's)\n"
    "  --home DIR             where saved games and settings go ($U8PORT_HOME, else "
#ifdef _WIN32
    "%APPDATA%\\u8port-beta)\n"
#else
    "~/" HOME_FOLDER ")\n"
#endif
    "  --mt32-roms PATH       your MT-32 or CM-32L ROM images (a folder, or a file in it); looked for\n"
    "                         in roms/ in the home and in DOSBox's folders when not given. Without\n"
    "                         them the music is the Sound Blaster's\n"
    "  --no-audio             open no audio device\n"
    "  --audio-wav FILE       write everything the sound cards play to a WAV file (44100 Hz)\n"
    "  --ail-log FILE         log every AIL call and driver service\n"
    "  --hw-log FILE          log every register write and MIDI byte the drivers make\n"
    "  --scale N              this run's window scale, 1 to 8 (the settings screen's, 3x at first)\n"
    "  --hidden               no window; the scan-out still runs\n"
    "  --screenshot-after MS  write the screen to a PNG MS milliseconds after start\n"
    "  --screenshot FILE      that PNG's name (u8port.png)\n"
    "  --exit-after MS        quit MS milliseconds after start\n"
    "  --record               record the session to RECORD.OUT in the home directory\n"
    "  --record-session       record it to a folder of its own in recordings/ in the home, with the saved\n"
    "                         games it starts from (F11, Game, Record a session; docs/RECORDING.md)\n"
    "  --replay FILE          replay a recording instead of reading the clock, keyboard and mouse\n"
"  --video FILE           with --replay: film it, with its sound, at the game's pace (.mp4; needs ffmpeg\n"
    "                         or U8PORT_FFMPEG; docs/RECORDING.md)\n"
"  --journey FILE         log the Hero's journey to FILE, of a replay too (docs/JOURNEY.md)\n"
"  --no-journey           do not log it (a run with a window logs to journeys/ in the home)\n"
    "  --input-script FILE    keys and mouse events at set times, for tests\n"
    "                         (exhume/runtime/port/sys/inscript.c)\n"
    "  --enhance NAME[,NAME]  put right bugs of the original engine, off unless asked for; kept for the\n"
    "                         next start. fixes: all of them; list: what there is (docs/FIXES.md)\n"
    "  --no-enhance NAME[,NAME]  turn them off again (fixes: all)\n"
    "  --reach N              how many times as far as the original the Avatar reaches, 1 to 3; kept for\n"
    "                         the next start. 2 in a window; 1 when hidden, recorded or replayed\n"
    "                         (F11, Enhancements, while playing; docs/ENHANCEMENTS.md)\n"
    "  --moving-leap on|off   the leap of faith while walking or running too, not only from standing; kept for\n"
    "                         the next start. On in a window; off when hidden, recorded or replayed\n"
    "  --link PORT            tell an editor listening at 127.0.0.1:PORT where the game is\n"
    "                         (docs/LIVE-VIEW.md; u8edit starts the port with it)\n"
    "  --check-save FILE...   say whether saved games (U8SAVE.nnn) can be loaded, and play nothing\n"
    "  -v                     trace (also U8PORT_TRACE=1)\n"
    "  -h, --help             this list\n"
    "\n"
    "Anything else goes to the game as its own command line.\n";

static void usage(int full)
{
    if (full) {
        fputs(help_text, stdout);
        exit(0);
    }
    fputs("usage: u8port [options] [game arguments]; u8port --help lists the options\n", stderr);
    exit(2);
}

/* The fixes (fixes.h), set once before the game starts. A replay has its recording's; a run with a window keeps
   what it is told in the settings file, for the next; a hidden one, which is a test's, has only what it is told. */
static int fixes(const char *home, const char *replay, int request, int window, const char **on, int n_on,
                 const char **off, int n_off)
{
    uint32_t mask = 0;
    int i, carries;

    if (request == 2) {
        if (n_on || n_off) {
            fprintf(stderr, "u8port: enhance: a replay plays with what its recording has\n");
            return 1;
        }
        if (replay && enhance_from_recording(replay, &mask, &carries) < 0) return 1;
    } else {
        if (window) enhance_load(home, &mask);
        for (i = 0; i < n_on; i++)
            if (!strcmp(on[i], "fixes")) mask |= enhance_kind_mask(ENH_FIX);
            else if (enhance_parse(on[i], &mask, 1, 1) < 0) return 1;
        for (i = 0; i < n_off; i++)
            if (!strcmp(off[i], "fixes")) mask &= ~enhance_kind_mask(ENH_FIX);
            else if (enhance_parse(off[i], &mask, 0, 1) < 0) return 1;
        if (window && (n_on || n_off)) enhance_save(home, mask);
    }
    enhance_on = mask;
    enhance_log();
    return 0;
}

/* The settings screen's rows (F11); the fixes' it adds itself. */
static void reach_row(int percent)
{
    if (!rp_request) reach_set(percent);        /* a recording and its replay keep the original's */
}
static void moving_leap_row(int on)
{
    if (!rp_request) moving_leap_set(on);
}
enum { ROW_REACH, ROW_MOVING_LEAP, ROW_VOLUME, ROW_MOUSE, ROW_FULL, ROW_SCALE, ROW_ASPECT, ROW_WHOLE, ROW_FOLDER,
       ROW_COMMON };    /* so many are on every screen; what follows depends on the run (menu_rows) */

static int most_scale(void) { return plat_max_scale(settings_value(ROW_ASPECT)); }
static void display_row(int unused)
{
    (void)unused;
    plat_set_display(settings_value(ROW_FULL), settings_value(ROW_SCALE) + 1, settings_value(ROW_ASPECT), settings_value(ROW_WHOLE));
}
static const char *const mouse_names[] = { "Follow", "Lock", NULL };
static const char *const mouse_kept[] = { "follow", "lock", NULL };
static const char *const scale_names[] = { "1x", "2x", "3x", "4x", "5x", "6x", "7x", "8x", NULL };
static const char *const scale_kept[] = { "1", "2", "3", "4", "5", "6", "7", "8", NULL };

static const char *map_said = "Open";
static const char *map_says(void) { return map_said; }
static void map_row(int unused)
{
    static const char *const said[] = { "Opened", "Opened, no journey yet", "No browser", "Cannot write the page" };
    (void)unused;
    map_said = said[cartographer_open()];
}
static const char *mods_says(void) { return "Open"; }

static const struct setting common_rows[] = {
    { .tab = SET_TAB_ENHANCE, .label = "Reach, % of original", .kind = SET_SLIDER, .key = REACH_KEY,
      .lo = REACH_MIN, .hi = REACH_MAX, .step = REACH_STEP, .def = REACH_DEFAULT, .apply = reach_row },
    { .tab = SET_TAB_ENHANCE, .label = "Leap of faith on the move", .kind = SET_BOOL, .key = MOVELEAP_KEY,
      .def = MOVELEAP_DEFAULT, .apply = moving_leap_row },
    { .tab = SET_TAB_SOUND, .label = "Volume", .kind = SET_SLIDER, .key = "volume", .lo = 0, .hi = 100, .step = 10,
      .def = 100, .apply = audio_set_volume },
    { .tab = SET_TAB_CONTROLS, .label = "Mouse", .kind = SET_CYCLE, .key = "mouse", .names = mouse_names, .stored = mouse_kept,
      .apply = plat_set_mouse_lock },
    { .tab = SET_TAB_DISPLAY, .label = "Fullscreen", .kind = SET_BOOL, .key = "fullscreen", .apply = display_row },
    { .tab = SET_TAB_DISPLAY, .label = "Window scale", .kind = SET_CYCLE, .key = "scale", .names = scale_names, .stored = scale_kept,
      .def = 2, .apply = display_row, .limit = most_scale },
    { .tab = SET_TAB_DISPLAY, .label = "4:3 aspect", .kind = SET_BOOL, .key = "aspect", .def = 1, .apply = display_row },
    { .tab = SET_TAB_DISPLAY, .label = "Whole-number scaling", .kind = SET_BOOL, .key = "integer", .def = 1, .apply = display_row },
    { .tab = SET_TAB_GAME, .label = "Game folder", .kind = SET_FOLDER, .key = "data", .restart = 1, .check = port_game_dir_ok,
      .refuse = "That folder does not hold Ultima 8 version 2.13" },
};

static const struct setting journey_rows[] = {
    { .tab = SET_TAB_GAME, .label = "Record hero's journey", .kind = SET_BOOL, .key = "journey", .def = 1, .apply = journey_set,
      .about = "Where the Avatar goes and what happens, for Ultima Cartographer" },
    { .tab = SET_TAB_GAME, .label = "Open in Cartographer", .kind = SET_ACTION, .says = map_says, .apply = map_row,
      .about = "The journey of this game so far, on the maps, in your browser" },
};
static const struct setting record_start = {
    .tab = SET_TAB_GAME, .label = "Record a session", .kind = SET_ACTION, .says = record_says, .apply = record_row,
    .about = "For a bug report. The game starts again to record: save first" };
static const struct setting record_stop = {
    .tab = SET_TAB_GAME, .label = "Record a session", .kind = SET_ACTION, .says = record_says, .apply = record_row,
    .about = "Recording. Quitting ends it too. Stopping starts the game again: save first" };
static const struct setting editor_rows[] = {
    { .tab = SET_TAB_GAME, .label = "Connect to u8edit", .kind = SET_ACTION, .says = editor_says, .apply = editor_row,
      .about = "The editor's map then follows this game. It is started if it is not open" },
    { .tab = SET_TAB_FIXES, .label = "Mods, in u8edit", .kind = SET_ACTION, .says = mods_says, .apply = mods_row,
      .about = "No spitter fire, no sinking stones, faults of the maps put right, and more" },
};
#define CHEAT(name, what, help) \
    { .tab = SET_TAB_CHEATS, .label = what, .kind = SET_ACTION, .says = cheats_says, .apply = cheat_##name, .about = help }
static const char *cheats_word(void) { return cheats_on() ? "On" : "Off"; }
static const struct setting cheat_rows[] = {
    { .tab = SET_TAB_CHEATS, .label = "Cheats", .kind = SET_ACTION, .says = cheats_word, .apply = cheats_row,
      .about = "The game's own, until you quit. With them on, a click on the Avatar has a menu too" },
    CHEAT(menu, "The cheat menu", "F9. Teleport, far reach, people, flags, time, sounds. F7 leaves it"),
    CHEAT(heal, "Heal", "Alt-F4. All hit points and mana"),
    CHEAT(immortal, "Immortal, invincible, no", "Shift-F4. From one to the next. Any key goes on"),
    CHEAT(stats, "Set the statistics", "F3. Type dexterity, strength and intelligence, 0 to 25, Enter after each"),
    CHEAT(weapons, "Weapons", "Shift-F2. One of each, on the ground around the Avatar"),
    CHEAT(armour, "Armour", "Shift-F5. All of it, on the ground around the Avatar"),
    CHEAT(bombs, "Bombs", "Shift-F3. A few, on the ground around the Avatar"),
    CHEAT(monster, "Make a monster", "Shift-F1. Type its number and Enter"),
    CHEAT(fight, "Make two fight", "F4. Click one, then the other"),
    CHEAT(walk, "Send someone somewhere", "F5. Click them, then the place"),
    CHEAT(peace, "End the fights", "Ctrl-F4. All near the Avatar. It stops every script that runs, too"),
    CHEAT(counts, "Show counts", "Ctrl-F3. Frames a second, processes, free memory. Again: off"),
    CHEAT(keys, "The debug keys", "Ctrl-F1. The game's own list of them. Any key goes on"),
};
#define COUNT(a) ((int)(sizeof (a) / sizeof *(a)))

/* What this run's screen has: a replay's changes nothing, and a recording holds the keys and clicks only, so what
   a row would do to the game beside them is not on its screen. */
static int menu_rows(struct setting *to)
{
    int n = 0;
#define ADD(rows, count) (memcpy(to + n, rows, (size_t)(count) * sizeof *to), n += (count))
    ADD(common_rows, COUNT(common_rows));
    if (rp_request != 2) {
        ADD(journey_rows, COUNT(journey_rows));
        ADD(rp_request ? &record_stop : &record_start, 1);
        ADD(editor_rows, COUNT(editor_rows));
    }
    if (!rp_request) ADD(cheat_rows, COUNT(cheat_rows));
#undef ADD
    return n;
}

/* The leap of faith on the move: TEXT, --moving-leap's (NULL: not given). A window keeps it. */
static int leap_option(const char *home, const char *text, int window)
{
    int on = text && !strcmp(text, "on");

    if (text && !on && strcmp(text, "off")) {
        fprintf(stderr, "u8port: --moving-leap takes on or off\n");
        return 1;
    }
    if (rp_request) {
        if (on) {
            fprintf(stderr, "u8port: a recording and its replay have the original's jumps\n");
            return 1;
        }
    } else if (text) {
        moving_leap_set(on);
        if (window) port_config_set(home, MOVELEAP_KEY, on ? "1" : "0");
    }
    return 0;
}

/* How far the Avatar reaches: TEXT, --reach's (NULL: not given). A window keeps it. */
static int reach(const char *home, const char *text, int window)
{
    char *end, v[16];
    double times = text ? strtod(text, &end) : 0;

    if (text && (end == text || *end || !(times >= 1 && times <= 3))) {
        fprintf(stderr, "u8port: --reach takes a number from 1 to 3\n");
        return 1;
    }
    if (rp_request) {
        if (text && times != 1) {
            fprintf(stderr, "u8port: a recording and its replay have the original's reach\n");
            return 1;
        }
    } else if (text) {
        reach_set((int)(times * 100 + 0.5));
        snprintf(v, sizeof v, "%d", reach_percent());
        if (window) port_config_set(home, REACH_KEY, v);
    }
    return 0;
}

/* The settings screen, and in a window what it kept: the two above, the volume and the display (SCALE:
   --scale's, 0 when not given, which is this run's alone). */
static void comforts(const char *home, int window, int scale, PlatConfig *cfg)
{
    if (window) {
        static struct setting rows[COUNT(common_rows) + COUNT(journey_rows) + 1 + COUNT(editor_rows) + COUNT(cheat_rows)];
        settings_init(home, rows, menu_rows(rows), "Ultima 8");
        if (rp_request != 2) journey_set(settings_value(ROW_COMMON));
        reach_row(settings_value(ROW_REACH));
        moving_leap_row(settings_value(ROW_MOVING_LEAP));
        audio_set_volume(settings_value(ROW_VOLUME));
        if (scale) settings_set_value(ROW_SCALE, scale - 1);
        cfg->scale = settings_value(ROW_SCALE) + 1;
        cfg->mouse_lock = settings_value(ROW_MOUSE);
        cfg->fullscreen = settings_value(ROW_FULL);
        cfg->aspect = settings_value(ROW_ASPECT);
        cfg->integer_scale = settings_value(ROW_WHOLE);
    }
    if (reach_percent() != REACH_MIN) fprintf(stderr, "u8port: reach %d%% of the original's\n", reach_percent());
    if (moving_leap()) fprintf(stderr, "u8port: the leap of faith works on the move\n");
}

/* The game's folder when --data names none: found (sys/gamedir.c), or chosen by the player. */
static const char *find_data(const char *home, int window, char *buf, size_t n)
{
    char chosen[1024], text[2600];

    if (port_find_game(home, buf, n) == 0) return buf;
    fprintf(stderr, "u8port: no copy of Ultima 8 was found%s; give its folder with --data\n", port_game_refused());
    if (!window) return NULL;
    snprintf(text, sizeof text, "No copy of Ultima VIII was found.%s\n\nChoose the folder that holds U8.EXE, STATIC, "
             "USECODE and SOUND. This program needs %s.", port_game_refused(), PORT_GAME_DESC);
    while (plat_choose_folder("Ultima 8: where is the game?", text, chosen, sizeof chosen) == 0) {
        if (port_game_in(chosen, home, buf, n) == 0) return buf;
        snprintf(text, sizeof text, "%s\ndoes not hold %s.%s", chosen, PORT_GAME_DESC, port_game_refused());
    }
    return NULL;
}

int main(int argc, char *argv[])
{
    static char home_buf[1024], data_buf[1024];
    const char *data = NULL, *home = getenv("U8PORT_HOME"), *replay = NULL;
    const char *roms = getenv("U8PORT_MT32_ROMS"), *wav = NULL, *ail_log = NULL, *hw_log = NULL;
    const char *video = NULL, *journey = NULL, *inscript = NULL, *reach_text = NULL, *leap_text = NULL;
    const char *fix_on[16], *fix_off[16];     /* --enhance and --no-enhance, in order */
    int fixes_on = 0, fixes_off = 0;
    char roms_buf[1024];
    int audio_device = 1, journey_wanted = 1, link_port = 0, scale = 0, session = 0, i;
    static char data_full[4096];
    uint8_t *screen;
    PlatConfig cfg;
    PlatHooks hooks;

#ifdef _WIN32
    windows_console();
#endif
    memset(&cfg, 0, sizeof cfg);
    cfg.title = "Ultima 8";
    cfg.scale = 3;
    cfg.integer_scale = 1;
    cfg.aspect = 1;
    game_argv = calloc((size_t)argc + 1, sizeof *game_argv);
    game_argv[game_argc++] = "U8.EXE";
    port_trace = getenv("U8PORT_TRACE") != NULL;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (!strcmp(a, "--data") && i + 1 < argc) data = argv[++i];
        else if (!strcmp(a, "--home") && i + 1 < argc) home = argv[++i];
        else if (!strcmp(a, "--scale") && i + 1 < argc) {
            cfg.scale = atoi(argv[++i]);
            scale = cfg.scale = cfg.scale < 1 ? 1 : cfg.scale > 8 ? 8 : cfg.scale;
        }
        else if (!strcmp(a, "--hidden")) cfg.hidden = 1;
        else if (!strcmp(a, "--screenshot-after") && i + 1 < argc) cfg.screenshot_after_ms = atol(argv[++i]);
        else if (!strcmp(a, "--screenshot") && i + 1 < argc) cfg.screenshot_path = argv[++i];
        else if (!strcmp(a, "--exit-after") && i + 1 < argc) cfg.exit_after_ms = atol(argv[++i]);
        else if (!strcmp(a, "--record")) rp_request = 1;
        else if (!strcmp(a, "--record-session")) session = 1;
        else if (!strcmp(a, "--replay") && i + 1 < argc) { rp_request = 2; replay = argv[++i]; }
        else if (!strcmp(a, "--mt32-roms") && i + 1 < argc) roms = argv[++i];
        else if (!strcmp(a, "--audio-wav") && i + 1 < argc) wav = argv[++i];
        else if (!strcmp(a, "--video") && i + 1 < argc) video = argv[++i];
        else if (!strcmp(a, "--no-audio")) audio_device = 0;
        else if (!strcmp(a, "--ail-log") && i + 1 < argc) ail_log = argv[++i];
        else if (!strcmp(a, "--hw-log") && i + 1 < argc) hw_log = argv[++i];
        else if (!strcmp(a, "--journey") && i + 1 < argc) journey = argv[++i];
        else if (!strcmp(a, "--input-script") && i + 1 < argc) inscript = argv[++i];
        else if (!strcmp(a, "--link") && i + 1 < argc) link_port = atoi(argv[++i]);
        else if (!strcmp(a, "--no-journey")) journey_wanted = 0;
        else if (!strcmp(a, "--enhance") && i + 1 < argc && fixes_on < 16) fix_on[fixes_on++] = argv[++i];
        else if (!strcmp(a, "--no-enhance") && i + 1 < argc && fixes_off < 16) fix_off[fixes_off++] = argv[++i];
        else if (!strcmp(a, "--reach") && i + 1 < argc) reach_text = argv[++i];
        else if (!strcmp(a, "--moving-leap") && i + 1 < argc) leap_text = argv[++i];
        else if (!strcmp(a, "--check-save") && i + 1 < argc) {
            int bad = 0;
            while (++i < argc) {
                const char *why = port_save_file(argv[i]);
                printf("%s: %s\n", argv[i], why ? why : "good");
                bad |= why != NULL;
            }
            return bad;
        }
        else if (!strcmp(a, "-v")) port_trace = 1;
        else if (!strcmp(a, "--help") || !strcmp(a, "-h")) usage(1);
        else if (a[0] == '-' && a[1] == '-') usage(0);
        else game_argv[game_argc++] = argv[i];
    }
    windowed = !cfg.hidden && !cfg.exit_after_ms;
    enhance_init(fix_table, FIX_COUNT, "Ultima 8");
    for (i = 0; i < fixes_on; i++)
        if (!strcmp(fix_on[i], "list")) {
            enhance_list(stdout);
            return 0;
        }
    {
        const char *h = getenv("HOME");
#ifdef _WIN32
        /* not u8port, which is the older port's; the packages' folder on Linux has this name too */
        if (!h && getenv("APPDATA")) snprintf(home_buf, sizeof home_buf, "%s/u8port-beta", getenv("APPDATA"));
        else
#endif
        snprintf(home_buf, sizeof home_buf, "%s/" HOME_FOLDER, h ? h : ".");
        if (!home) home = home_buf;
    }
    if (home_dir(home)) {
        fprintf(stderr, "u8port: cannot create the home directory %s (--home)\n", home);
        return 1;
    }
    if (!data) {
        data = find_data(home, windowed, data_buf, sizeof data_buf);
        if (!data) return 1;
    } else if (port_game_dir_ok(data) != 0) {
        fprintf(stderr, "u8port: %s does not hold %s\n", data, PORT_GAME_DESC);
        return 1;
    }
    if (rp_request != 1 && rp_request != 2) rp_request = 0;
    if (video && (rp_request != 2 || wav)) {
        fprintf(stderr, "u8port: --video goes with --replay, and without --audio-wav\n");
        return 1;
    }
    if (video && video_open(video)) return 1;
#ifdef _WIN32
    if (!_fullpath(data_full, data, sizeof data_full))
#else
    if (!realpath(data, data_full))
#endif
        snprintf(data_full, sizeof data_full, "%s", data);
    if (!cfg.hidden) port_config_set(home, "data", data_full);      /* for a start without --data (sys/gamedir.c reads it) */
    menu_init(argc, argv, home_buf, data_full);
    if (session) {
        char full[1100];        /* the recording is closed when the working folder is another */
        if (rp_request) {
            fprintf(stderr, "u8port: --record-session does not go with --record or --replay\n");
            return 1;
        }
#ifdef _WIN32
        if (!_fullpath(full, home, sizeof full) || port_blackbox_start(full)) {
#else
        char *p = realpath(home, NULL);
        snprintf(full, sizeof full, "%s", p ? p : home);
        free(p);
        if (port_blackbox_start(full)) {
#endif
            fprintf(stderr, "u8port: cannot make a folder for the recording in %s\n", home);
            return 1;
        }
    }
    if (fixes(home, replay, rp_request, !cfg.hidden, fix_on, fixes_on, fix_off, fixes_off)) return 1;
    if (reach(home, reach_text, !cfg.hidden) || leap_option(home, leap_text, !cfg.hidden)) return 1;
    comforts(home, !cfg.hidden, scale, &cfg);
    if (inscript && inscript_load(inscript, plat_key_byte, plat_pointer_event)) return 1;
    if (journey_open(journey, home, journey_wanted && !cfg.hidden && rp_request != 2, argv[0])) return 1;
    if (game_exe[0]) port_load_exe(game_exe);   /* before the working folder is home (plat_files_init) */
    if (plat_files_init(data, home)) {
        fprintf(stderr, "u8port: %s is not a directory (give the game's folder with --data)\n", data);
        return 1;
    }
    if (rp_request != 2) {
        const char *done = port_check_gamedat();
        if (done) {
            fprintf(stderr, "u8port: %s\n", done);
            if (windowed) plat_message(1, "Ultima 8", done);
        }
    }
    /* the VGA's memory is linear A0000h, which the game reaches through selectors
       (GRAPHICS\CVIDMODE.C, CPYVD.ASM's SlamScreen) */
    screen = sel_host(0xA0000u);
    if (!screen) port_fatal("the Phar Lap layer's linear memory does not reach A0000h");
    vga_linear_window(screen);
    /* and the text screen's, B8000h (TextSelector), for the cheat menu and the other text windows */
    vga_text_window(sel_host(0xB8000u));
    rom_font();
    if (replay && copy_to_home(replay, home, "REPLAY.IN")) return 1;
    if (rp_request == 0 && (wav || (audio_device && !cfg.hidden))) {
        /* GOG's game is set up for the MT-32, which is silent without the user's ROMs: then the music
           is the Sound Blaster's. Not in a recording or a replay, whose answers are the driver's. */
        if (mt32roms_locate(roms, NULL, NULL, home, data, roms_buf, sizeof roms_buf)) roms = roms_buf;
        else port_fm_music = 1;
    }
    if (video) {
        /* the driver's answers change nothing the game does (docs/RECORDING.md): the film has music without the ROMs too */
        wav = video_sound();
        if (mt32roms_locate(roms, NULL, NULL, home, data, roms_buf, sizeof roms_buf)) roms = roms_buf;
        else port_fm_music = 1;
    }
    audio_config(wav, roms, audio_device && !cfg.hidden);
    ail_set_logs(ail_log, hw_log);
    ail_set_slaved(rp_request == 2);    /* under replay the sound's timers follow the replayed clock */
    borland_init();
    int0_install();                     /* a division by zero is DOS's "Divide overflow" */
    port_crash_handlers();
    pit_start();
    u8_timer_start();
    memset(&hooks, 0, sizeof hooks);
    hooks.scanout = vga_scanout;
    hooks.key = kbd_byte;
    hooks.pointer = mouse_event;
    hooks.ending = end_game;
    if (inscript) hooks.tick = inscript_tick;
    debug_test_stops();
    live_init(data_full, journey_home(), rp_request == 2 ? "replay" : rp_request ? "record" : "play");
    if (link_port && live_start(link_port)) return 1;
    i = plat_run(&cfg, &hooks, game, NULL);
    link_stop();
    if (windowed && last_words[0]) plat_message(1, "Ultima 8 has stopped", last_words);
    menu_restart();
    return i;
}
