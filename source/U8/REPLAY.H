#ifndef REPLAY_H
#define REPLAY_H

// The rp_* interface REPLAY.C defines: section 3.5 of ultima8-portable/docs/EQUIVALENCE.md,
// word for word, and after it the few functions REPLAY.C adds for the hook sites (marked
// "beyond 3.5"; the orchestrator adds them to the contract or drops them).
//
// RPHOOK.H (W1's) carries the same 3.5 declarations; this private copy lets REPLAY.C build
// before W1's branch is merged. Both declare the same functions the same way, so including both
// is harmless.
//
// Also compiled by a host C++ compiler for the unit test (tools/dos/rptest.cpp): there the
// DOS-only parts (ffblk, find_t, far) are left out.

#ifdef __BORLANDC__
#include <dos.h>
#include <dir.h>
#include "RPHOOK.H"
#else
#ifndef far
#define far
#endif
#endif

#ifdef __cplusplus
#define RP_C extern "C"
#else
#define RP_C
#endif

// rp_pump's linkage follows RPHOOK.H. W1's RPHOOK.H declares every rp_* function extern "C"
// (it also defines RP_YIELD). The phase 0 spike's RPHOOK.H, on branches without W1's work,
// declares rp_pump alone, with C++ linkage, and KERNEL.C calls it by that name; a function
// cannot have both linkages in one file, so until then rp_pump keeps the C++ one.
#if defined(__BORLANDC__) && !defined(RP_YIELD)
#define RP_PUMP_LINKAGE
#else
#define RP_PUMP_LINKAGE RP_C
#endif

RP_PUMP_LINKAGE void rp_pump(void);
RP_C int           rp_kbhit(void);
RP_C int           rp_getch(void);
RP_C char         *rp_gets(char *buffer);
RP_C void          rp_delay(unsigned milliseconds);
RP_C int           rp_key_available(void);            /* plat_key_available */
RP_C unsigned      rp_key_bios(void);                 /* plat_key_bios: scan high, ASCII low */
RP_C unsigned      rp_key_modifiers(void);            /* BIOS shift flags */
RP_C unsigned      rp_mouse_buttons(void);            /* 1 left, 2 right */
RP_C void          rp_mouse_state(int *x, int *y, unsigned *buttons);
RP_C void          rp_mouse_set_handler(void far *handler);   /* 0 removes it */
RP_C void          rp_mouse_move_to(int x, int y);
RP_C void          rp_mouse_set_bounds(int left, int top, int right, int bottom);  /* -1 leaves a side */
RP_C unsigned long rp_value(int tag);                 /* section 1.2 */
#ifdef __BORLANDC__
RP_C int           rp_findfirst(const char *path, struct ffblk *found, int attrib);
RP_C int           rp_findnext(struct ffblk *found);
RP_C unsigned      rp_dos_findfirst(const char *path, unsigned attrib, struct find_t *found);
RP_C unsigned      rp_dos_findnext(struct find_t *found);
#endif
RP_C void          rp_pit_set(int on, unsigned long period_us);
RP_C int           rp_pcm_hungry(void);               /* nonzero when a block is due */
RP_C void          rp_checkpoint_save(void);

// ---- Beyond 3.5 ----

// The PIT handler rp_pump runs (run_pit), as plat_pit_set's fn: called as void far (void).
// rp_pit_set(on, period) then plays plat_pit_set(on ? fn : 0, period). W3 decides what it is.
RP_C void          rp_pit_set_handler(void far *handler);
// The sound card model (section 1.3): plat_pcm_start and plat_pcm_queue. SBDAC.ASM calls
// rp_pcm_start(11025) where startPlayback has started the DMA loop, rp_pcm_start(0) where
// DAC_Deinit stops it (plat_pcm_stop), and rp_pcm_queue(128) at the end of DAC_Output.
RP_C void          rp_pcm_start(unsigned rate);
RP_C unsigned      rp_pcm_queue(unsigned count);      /* the samples taken */
RP_C unsigned long rp_pcm_pending(void);              /* plat_pcm_pending */
// plat_milliseconds and plat_ticks (60 a second) on the replay clock.
RP_C unsigned long rp_milliseconds(void);
RP_C unsigned long rp_ticks(void);

// For RPDUMP.C's CALL section (W5): pumps, events taken, values read by tag 1 to 5, periodic
// checkpoints, as of just before the checkpoint being written (the pump in progress and the
// checkpoint itself not counted; contract 6c).
RP_C void          rp_call_counts(unsigned long *counts);   /* 8 of them */
// RPDUMP.C could not write STATE.OUT: the replay ends with this reason (exit code 1).
RP_C void          rp_dump_failed(const char far *why);

#endif
