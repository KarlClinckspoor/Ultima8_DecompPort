// HOOKGAME.H: Ultima 8's bindings for the record and replay hooks of Exhume's portable.h, which
// includes it first (exhume/runtime/README.md, "The project's side"). portable.h makes each hook
// the original tokens under Borland without REPLAY (the gate proves they cost no byte), and a call
// into Exhume's replay.c under REPLAY and in the port.
//
// Ultima 8 takes its inputs from interrupts, not from reads in its own code: the PIT runs the
// real-time processes (KERNEL.C's realTimeInterruptHandler), and the mouse driver calls
// NEWHOOK.ASM's mouseHook. A recording has to give them back at the same points of the program,
// so the replay build and the port take them at fixed points instead: the PIT only counts its
// interrupts (the clock GAME_TIME reads), and the timer's work runs at pumps (Kernel::rpPump:
// doProcesses between two processes, and the loops that wait on the clock); the mouse is read
// once a poll of the dispatcher (MOUSE, MBUTTONS) and each change is handed to the handlers as
// mouseHook did. Those sites are block hooks:
//
//     #ifdef HOOKED
//         <the hooked code>
//     #else
//         <the original lines, untouched>
//     #endif
//
// The sound needs no more than that: the game mixes its digital sounds itself and steps the music
// driver itself, both from the timer's work. SND_READ holds what they read back: driver 0 is the
// card, the half of the DMA buffer it is playing (SBDAC.ASM's DAC_update through SNDMGR.C's
// u8RpCardHalf), and driver 1 the XMIDI driver, a sequence's status, measure and branches
// (AMUSIC.CPP).
//
// HOOKED is the replay DOS build (-DREPLAY) and the port; the original build never defines it,
// so the original tokens are what it compiles.
#ifndef HOOKGAME_H
#define HOOKGAME_H

#if !defined(__TURBOC__) || defined(REPLAY)
#define HOOKED 1
#endif

// RECORDED(id, x): a value from outside the program that no other stream holds (portable.h). The
// ids, one a site:
#define HOOK_RECORDED 1
#define RV_SHIFT_MOUSE   1	// EVENT/CMSELECT.C MouseSelectChronicler::handle: the BIOS shift flags
#define RV_SHIFT_TRACKER 2	// ANIM.C handleTracker: the same, for the cheat's test
#define RV_DAY_OF_WEEK   3	// CONTGUMP.C, the cheat's code: int 21h AH=2Ah, AL
#define RV_MOUSE_DRIVER  4	// EVENT/CMOUSE.C MouseDevice::init (replay build): the driver's answer
#define RV_MOUSE_BUTTONS 5	// the same: its number of buttons
#define RV_TYPED_INT     6	// WORLD.C InputWindowGump::getInt: a number typed through DOS (the cheat menu)
#define RV_GOTO_MAPZ     7	// WORLD.C goTo: a test's teleport, the map above the height
#define RV_GOTO_XY       8	// the same: x above y

// The key that asks for a test's teleport (WORLD.C goTo), as Dispatcher::poll makes it of scan code 2
// without a character, which no BIOS gives: only the port's link puts it in a recording (port/live.c).
#define GOTO_KEY	0x102

#ifdef HOOKED
// The reads behind the hooks (rpgame.h hands them to replay.c as RP_KEY_READ, RP_MOUSE_READ and
// RP_BUTTONS_READ), and where the hooks leave the mouse and keep the clock.
#ifdef __cplusplus
extern "C" {
#endif
unsigned u8RpKeyRead(void);	// DISPATCH.C: the BIOS key, scan code high and ASCII low, or 0
unsigned u8RpShiftRead(void);	// DISPATCH.C: the BIOS shift flags (int 16h AH=2, AL)
unsigned u8RpDayOfWeek(void);	// DISPATCH.C: the day of the week, 0 Sunday (int 21h AH=2Ah, AL)
void u8RpMouseRead(void);	// DISPATCH.C: int 33h AX=3 into u8RpMouseX, u8RpMouseY, u8RpButtons
extern int u8RpMouseX, u8RpMouseY, u8RpButtons;
#ifndef __TURBOC__
extern unsigned u8GotoMapZ, u8GotoXY;	// port/u8input.cpp: where a test's teleport goes
#endif
#ifdef __TURBOC__
void far u8RpFilmTick(unsigned divisor);	// RPFILM.C: a replay as a video
void far u8RpFilmFrame(void);
#endif
#ifdef __TURBOC__
extern volatile unsigned long u8RpClock;	// KERNEL.C: the PIT's interrupts so far, GAME_TIME's clock
#else
extern volatile unsigned int u8RpClock;	// the port's (port/u8io.cpp): 32 bits, as in DOS
#endif
#ifdef __cplusplus
}
#endif
#endif

#endif
