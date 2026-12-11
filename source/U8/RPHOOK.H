#ifndef RPHOOK_H
#define RPHOOK_H

// Replay hooks: the places where the game takes something from outside (the clock, the keyboard,
// the mouse, file times) or where the portable port pumps its platform layer.
//
// Without REPLAY every macro is exactly the tokens the original source had there, so the
// retail build is unchanged byte for byte (build.py checks this). With REPLAY (build.py
// --replay) the macros call REPLAY.C, which plays a port recording back.
//
// Three kinds of site:
//  - token hooks: a macro used in both builds; without REPLAY it is the original tokens.
//  - block hooks: where the original is inline assembly (or register code the port replaced
//    as a whole), the site is
//        #ifdef REPLAY
//            <code using the hook macro, defined below under REPLAY only>
//        #else
//            <the original lines, untouched>
//        #endif
//    In an .ASM file it would be TASM's IFDEF REPLAY (build.py passes /dREPLAY), with the
//    hook's name in a comment on the IFDEF line.
//  - library hooks: kbhit, getch, gets, findfirst, findnext, _dos_findfirst and _dos_findnext
//    are redefined under REPLAY only, so a file that calls one includes this header after the
//    Borland headers. (The contract's delay and randomize have no call in source/, so they
//    are not redefined.)
//
// A module compiled with line records (-y in its flags line, /zd for TASM) keeps its line
// count: there a hook or the include takes the place of an existing blank line or shares one.
//
// The contract (names, sites, streams): ultima8-portable/docs/EQUIVALENCE.md, section 3.
// tools/dos/hooksites.py lists every site and checks the names against this file.

#ifdef REPLAY

struct ffblk;
struct find_t;

#ifdef __cplusplus
extern "C" {
#endif

// Section 3.5 of the contract, exactly; defined in REPLAY.C.
void          rp_pump(void);
int           rp_kbhit(void);
int           rp_getch(void);
char         *rp_gets(char *buffer);
void          rp_delay(unsigned milliseconds);
int           rp_key_available(void);            /* plat_key_available */
unsigned      rp_key_bios(void);                 /* plat_key_bios: scan high, ASCII low */
unsigned      rp_key_modifiers(void);            /* BIOS shift flags */
unsigned      rp_mouse_buttons(void);            /* 1 left, 2 right */
void          rp_mouse_state(int *x, int *y, unsigned *buttons);
void          rp_mouse_set_handler(void far *handler);   /* 0 removes it */
void          rp_mouse_move_to(int x, int y);
void          rp_mouse_set_bounds(int left, int top, int right, int bottom);  /* -1 leaves a side */
unsigned long rp_value(int tag);                 /* section 1.2 */
int           rp_findfirst(const char *path, struct ffblk *found, int attrib);
int           rp_findnext(struct ffblk *found);
unsigned      rp_dos_findfirst(const char *path, unsigned attrib, struct find_t *found);
unsigned      rp_dos_findnext(struct find_t *found);
void          rp_pit_set(int on, unsigned long period_us);
int           rp_pcm_hungry(void);               /* nonzero when a block is due */
void          rp_checkpoint_save(void);

// Contract revision 1.3 (section 6b), defined in REPLAY.C; their call sites are W3's.
void          rp_pit_set_handler(void far *handler);
void          rp_pcm_start(unsigned rate);       /* 0 stops */
unsigned      rp_pcm_queue(unsigned count);
unsigned long rp_pcm_pending(void);
unsigned long rp_milliseconds(void);
unsigned long rp_ticks(void);

// W3, the replay-only modules RPKERNEL.C and RPASM.ASM (section 3.3).
// The PIT handler rp_pump runs: the port's Kernel::pitTick.
void          rp_pit_tick(void);
// setPitDivisor's period in microseconds, as kernel.cpp computes it (0: the BIOS rate).
unsigned long rp_pit_divisor_us(unsigned divisor);
// The mouse handler rp_pump calls: loads AX, BX, CX, DX and calls NEWHOOK.ASM's mouseHook as
// the int 33h driver called it.
void far      rp_mouse_hook(unsigned events, unsigned buttons, int x, int y);

#ifdef __cplusplus
}
#endif

// ---- 3.1 Pumps (token hooks): the port's plat_pump() and plat_yield().
#define RP_PUMP()	rp_pump()
#define RP_YIELD()	rp_pump()

// ---- 3.2 Token hooks.
// Shift flags (int 16h AH=2), result in AL.
#define RP_SHIFT	_AL = rp_key_modifiers()
// Mouse buttons (int 33h AX=3), result in BL.
#define RP_MOUSE_STATE	_BX = rp_mouse_buttons()
// The values Music reads back from the XMI driver (tag 5): the driver is still called, the
// value the game uses comes from the recording.
#define RP_MUSIC_STATUS(h)	((void)XMI_sequence_status(h), (int)rp_value(5))
#define RP_MUSIC_READ(expr)	((void)(expr), (int)rp_value(5))
// A sequence handle goes back into the driver, so the build keeps the handle its own driver
// gave; the recorded one is taken from the stream and dropped.
#define RP_MUSIC_HANDLE(expr)	((void)rp_value(5), (expr))

// ---- 3.2 Block hooks (REPLAY only: the site keeps the original lines under #else).
// DISPATCH.C keyWaiting; retail: asm mov ah, 1 / asm int 16h / asm jnz done / asm xor ax, ax
#define RP_KEY_WAITING	return rp_key_available()
// DISPATCH.C Dispatcher::poll; retail: asm xor ah, ah / asm int 16h (result in AX).
// MISC\CBIOS.C congetkey; retail: regs.h.ah = 0; int86(0x16, &regs, &regs); (result in AX).
#define RP_KEY_BIOS	_AX = rp_key_bios()
// CONTGUMP.C ContainerGump, the cheat check; retail: asm block, int 21h AH=2Ah, AL.
#define RP_DAY_OF_WEEK	((unsigned char)rp_value(3))
// HARDWARE.C HardwareChecker::getHardDriveSpace; retail: asm block, int 21h AH=36h.
#define RP_DISK_FREE	((long)rp_value(2))
// FILE\CFILE.C BaseFile::getTime; retail: the fstat call and info.st_atime.
#define RP_FILE_HANDLE_TIME	((unsigned)rp_value(1))
// EVENT\CMOUSE.C MouseDevice; retail: the int 33h register code of each function.
// init takes the port's values (driver present, two buttons) and makes no reset or speed call.
#define RP_MOUSE_INIT	(installed_flag = 1, number_of_buttons = 2)
#define RP_MOUSE_RESET	return -1
#define RP_MOUSE_SET_HANDLER(h)	rp_mouse_set_handler(h)
#define RP_MOUSE_MOVE_TO(x, y)	rp_mouse_move_to(x, y)
#define RP_MOUSE_SET_BOUNDS(l, t, r, b)	rp_mouse_set_bounds(l, t, r, b)
#define RP_MOUSE_POSITION(px, py)	rp_mouse_state(px, py, 0)

// ---- 3.3 The timer (W3): the game never takes IRQ 0 or programs the PIT; rp_pump runs the
// handler (rp_pit_tick) on the replay clock. Block hooks in KERNEL.C setPitDivisor,
// setPitPeriod, seizeRealTimeVector, releaseRealTimeVector (kernel.cpp's plat_pit_set calls).
#define RP_PIT_SET(on, us)	(rp_pit_set_handler((void far *)rp_pit_tick), rp_pit_set((on) != 0, (us)))
// BIOSTIME.C BiosTimer::interruptHandler; retail: the call of the BIOS handler it replaced. The
// port's BiosTimer does nothing (biostime.cpp).
#define RP_BIOS_TIMER	((void)0)
// TASM sites (the .ASM line that includes the file names the hook in a comment): under REPLAY
// the include renames the module's routines so that RPASM.ASM's take their names. Nothing
// under retail.
// SBDAC.ASM, RPSBDAC.INC: DAC_update, DAC_Init, DAC_Deinit, DAC_Output as sbdac.cpp's.
#define RP_DAC
// INTERUPT.ASM, RPINT.INC: disableInterrupt, enableInterrupt, sendEoi as interupt.cpp's.
#define RP_PIC

// ---- 3.4 The save checkpoint.
#define RP_CHECKPOINT_SAVE()	rp_checkpoint_save()

// ---- The palette after the mode set (W5; defined in RPDUMP.C). GRAPHICS\CVIDMODE.C
// VideoMode::activate, right after its int 10h: after mode 13h the DAC is zeroed, as the port's
// palette starts (video.c video_reset), where DOS has the BIOS default palette.
#ifdef __cplusplus
extern "C" void rp_video_mode_set(int mode);
#else
void rp_video_mode_set(int mode);
#endif
#define RP_VIDEO_MODE_SET(mode)	rp_video_mode_set(mode)

// ---- 3.2 Library hooks.
#define kbhit()	rp_kbhit()
#define getch()	rp_getch()
#define gets(buffer)	rp_gets(buffer)
#define findfirst(path, found, attrib)	rp_findfirst(path, found, attrib)
#define findnext(found)	rp_findnext(found)
#define _dos_findfirst(path, attrib, found)	rp_dos_findfirst(path, attrib, found)
#define _dos_findnext(found)	rp_dos_findnext(found)

#else

// Retail: the original tokens.
#define RP_PUMP()
#define RP_YIELD()
#define RP_SHIFT	_AH = 2; geninterrupt(0x16)
#define RP_MOUSE_STATE	_AX = 3; geninterrupt(0x33)
#define RP_MUSIC_STATUS(h)	XMI_sequence_status(h)
#define RP_MUSIC_READ(expr)	expr
#define RP_MUSIC_HANDLE(expr)	expr
#define RP_CHECKPOINT_SAVE()
#define RP_VIDEO_MODE_SET(mode)

#endif

#endif
