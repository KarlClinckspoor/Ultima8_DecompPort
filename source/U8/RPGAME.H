/* RPGAME.H: Ultima 8's bindings for Exhume's runtime/replay/replay.c (its first comment lists
   them), which includes this file. Only the replay build reads it: replay.c compiled as C with the
   game's switches and -DREPLAY, and every game source compiled with -DREPLAY too (build.py
   --replay, which writes U8RP.EXE). The gate never compiles it. The reads behind the hooks are the
   game's own, in DISPATCH.C and KERNEL.C (HOOKGAME.H says where each hook sits); the dump's game
   sections are RPDUMP.C's. Plain C: replay.c is not C++. */
#ifndef RPGAME_H
#define RPGAME_H

#include "portable.h"

/* RECORD.OUT's first four bytes */
#define RP_MAGIC        "U8RP"

/* the clock: the PIT's interrupts since the replay build's handler took over (KERNEL.C). The
   PIT's rate is the game's own choice (Kernel::setPitPeriod); the recording holds the clock as
   read, so a replay needs no rate. */
#define RP_CLOCK        u8RpClock

/* the key read: the BIOS key, scan code high and ASCII low, or 0 when none waits (DISPATCH.C).
   The stop key is Shift-F9 (scan 5Ch), which Ultima 8 never uses (WORLD.C takes F1 to F10 and
   some of their Shift, Ctrl and Alt forms, not Shift-F9); the BIOS's int 16h function 0 gives no
   F11 or F12. Neither recording nor replay lets the game see it. */
#define RP_KEY_READ()   u8RpKeyRead()
#define RP_STOP_SCAN    0x5C

/* the key state the key read changes: Ultima 8 keeps none (the shift flags it reads are RECORDED
   values), and replay.c needs at least one byte, so one that never changes */
extern unsigned char u8RpKeyState[1];
#define RP_KEYSTATE     u8RpKeyState
#define RP_KEYSTATE_LEN 1

/* the mouse: one int 33h AX=3 a poll of the dispatcher (DISPATCH.C's rpMouse calls MOUSE, then
   MBUTTONS); the buttons read are those of the same poll */
#define RP_MOUSE_READ() u8RpMouseRead()
#define RP_MOUSE_DX     u8RpMouseX
#define RP_MOUSE_DY     u8RpMouseY
#define RP_BUTTONS_READ() u8RpButtons

/* the joystick: Ultima 8 has none and never calls JOY_READ or JOY_BUTTONS; replay.c's hooks for
   them still compile */
extern int u8RpJoy[4];
#define RP_JOY_READ()   ((void)0)
#define RP_JOYB_READ()  ((void)0)
#define RP_JOY_X        (u8RpJoy[0])
#define RP_JOY_Y        (u8RpJoy[1])
#define RP_JOYB_0       (u8RpJoy[2])
#define RP_JOYB_1       (u8RpJoy[3])

/* the random state: RANDINT.ASM's seed, urandom's. random(n) is Borland's rand, whose seed is
   RPDUMP.C's section BRND */
long GetRandomSeed(void);
#define RP_RAND_SEED()  ((uint32)GetRandomSeed())

/* C0's null pointer check: Borland C++ 3.1's large model has none, so the NULL section's word is
   the sum of DS:0..30h as it is, the same in every run of one build */
#define RP_NULL_SUM_FROM 0
#define RP_NULL_SUM     0

/* what the game does on its way out (RPDUMP.C: the exit systems, which put back the PIT, the
   vectors and the video mode) */
int u8RpShutdown(void);
#define RP_SHUTDOWN()   u8RpShutdown()

/* The clock's tick, for SLAVE_TIMER's DDA and the moment of a sound read, neither of which
   Ultima 8 uses: the BIOS rate the game starts from (54925 us, divisor 65536). */
#define RP_TICK_US      54925UL
#define RP_PIT_DIVISOR  0xFFFFu

/* Phar Lap 286's protected mode (RPDUMP.C): selectors onto the real-mode interrupt vector table
   and the VGA's 64 KB at A000h */
unsigned char far *u8RpIvt(void);
unsigned u8RpVga(void);
#define RP_IVT_PTR()    u8RpIvt()
#define RP_VGA_SEG      u8RpVga()

/* ---- The dump: the game's sections (RPDUMP.C: TIME, ITEM, NPC, FLAG, BRND), then RAND, NULL, CNTS,
   and in a full dump PAL (the DAC, 768 six-bit values) and SCRN (the 320x200 frame, mode 13h's
   64000 bytes at A000:0000, one a pixel, as the game draws it). */
int u8RpLevel(void);
int u8RpSections(void);
char *u8RpTag(int s);
unsigned long u8RpLength(int s);
int u8RpPiece(int s, int k, unsigned char far **p, unsigned long *n);

#define RP_LEVEL        u8RpLevel()
#define RP_NSECTIONS(full, level, fb) (u8RpSections() + 3 + ((full) ? 2 : 0))

#define RP_U8_SCREEN() do { \
        int rp_i_; \
        section("PAL ", 768); \
        outportb(0x3C7, 0); \
        for (rp_i_ = 0; rp_i_ < 768; rp_i_++) { \
            bounce[rp_i_ & 0xFF] = inportb(0x3C9); \
            if ((rp_i_ & 0xFF) == 0xFF) dump_bytes(bounce, 256); \
        } \
        section("SCRN", 64000U); \
        dump_far((unsigned char far *)MK_FP(RP_VGA_SEG, 0), 64000U); \
    } while (0)

#define RP_DUMP(full, level, fb) do { \
        int rp_s_, rp_k_; \
        unsigned char far *rp_p_; \
        unsigned long rp_n_; \
        for (rp_s_ = 0; rp_s_ < u8RpSections(); rp_s_++) { \
            section(u8RpTag(rp_s_), u8RpLength(rp_s_)); \
            for (rp_k_ = 0; u8RpPiece(rp_s_, rp_k_, &rp_p_, &rp_n_); rp_k_++) \
                dump_far(rp_p_, rp_n_); \
        } \
        dump_rand(); \
        dump_null(); \
        dump_counts(); \
        if (full) RP_U8_SCREEN(); \
    } while (0)

#ifndef __TURBOC__
/* the port, under replay: the hardware's time (the music driver's and the card's) moves with the
   replayed clock, one tick of the PIT's divisor a tick (Exhume's sound/ail.c, AIL_GAME_PIT) */
void port_clock_read(uint32 t);
/* and --video takes its pictures by it (port/video.c) */
void video_clock(void);
#define RP_PORT_CLOCK_READ(t) (port_clock_read(t), video_clock())
/* the port, playing: rest while the game waits on the clock, and stop at a clock read while the
   settings screen is open */
void port_idle(void);
void port_pause_wait(void);
#define RP_PORT_IDLE() port_idle()
#define RP_PORT_PAUSE() port_pause_wait()
#endif

#endif
