// flags: -P -2 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r- -zCKERNEL_TEXT
// name: RPKERNEL.C
// replay: only

// The replay build's timer (W3; ultima8-portable/docs/EQUIVALENCE.md section 3.3). Never part of
// the retail link.
//
// The replay build never takes IRQ 0 and never programs the PIT: KERNEL.C's setPitDivisor,
// setPitPeriod, seizeRealTimeVector and releaseRealTimeVector call rp_pit_set where the port's
// kernel.cpp calls plat_pit_set, with rp_pit_tick as the handler, and rp_pump (REPLAY.C, as
// events.c's run_pit) calls rp_pit_tick once for each PIT period of the replay clock.
//
// Segments: no new one (contract 6b). The code goes into KERNEL_TEXT, as REPLAY.C's does.

#include <phapi.h>
#include <dos.h>
#include <mem.h>
#include "..\GLIB\PROCESS.H"
#include "KERNEL.H"
#include "RPHOOK.H"

// RPASM.ASM: the IRQ mask disableInterrupt and enableInterrupt keep (interupt.cpp's picMask).
extern "C" unsigned char isInterruptMasked(char);

// kernel.cpp Kernel::pitTick: IRQ 0, unless the game masked it.
//
//     if (timerVectorChanged && !isInterruptMasked(0)) realTimeInterruptHandler();
//
// The handler is entered as Kernel::doProcesses enters it for its own call (the same
// statements: a zeroed REGS_BINT passed by value, interrupts off, ES 0; the interrupt function
// is called with pushf / call far and returns with iret, and the copy of the frame is taken off
// the stack afterwards), except that processBlank is not set: the handler runs as for a timer
// interrupt, sends its (now empty) end of interrupt and moves to the kernel's interrupt stack.
extern "C" void rp_pit_tick(void)
{
	REGS_BINT regs;
	int size;

	if (!Kernel::timerVectorChanged || isInterruptMasked(0))
		return;
	memset(&regs, 0, sizeof(regs));
	size = sizeof(regs);
	asm pushf
	asm cli
	asm xor ax, ax
	asm mov es, ax
	Kernel::realTimeInterruptHandler(regs);
	asm add sp, size
	asm popf
}

// The bound extender (lib/RUN286B.EXE) refuses the image ("Fatal error 286.2250 ... Bad .EXE
// file") when an import of the retail one is gone: the replay BiosTimer no longer calls
// DosRealFarCall, so the import is kept here, by a pointer nothing calls.
void (far pascal *rpKeepDosRealFarCall)() = (void (far pascal *)())DosRealFarCall;

// kernel.cpp Kernel::setPitDivisor's period:
//
//     divisor ? (uint32_t)((uint64_t)divisor * 1000000u / 1193182u) : 54925u
//
// divisor * 1000000 overflows 32 bits. With a = divisor * 1000 = 1193182 h + r (r < 1193182),
// divisor * 1000000 / 1193182 = 1000 h + r * 1000 / 1193182, and r * 1000 < 2^31: the floor of
// the sum is 1000 h + floor(r * 1000 / 1193182), since 1000 h is whole.
extern "C" unsigned long rp_pit_divisor_us(unsigned divisor)
{
	unsigned long a, h, r;

	if (divisor == 0)
		return 54925UL;
	a = (unsigned long) divisor * 1000UL;
	h = a / 1193182UL;
	r = a % 1193182UL;
	return h * 1000UL + r * 1000UL / 1193182UL;
}
