/* u8io.cpp: the interrupt flag and the timer's IRQ, as the game's C++ and port/asm reach them.

   The interrupt flag. In the port the timer's work runs on the game's thread, at its reads of the
   clock, as in the replay build (KERNEL.C's rpTickHandler only counts u8RpClock), so nothing the
   flag kept out can come between two of the game's instructions: INTS_OFF and the rest do nothing,
   as Exhume's disable and enable do.

   The timer's IRQ goes through Exhume's 8259 PICs (exhume/runtime/port/sys/pic.c), whose masks
   INTERUPT.ASM's disableInterrupt and enableInterrupt set (port/asm/interupt.cpp): a tick that comes
   while the kernel has IRQ 0 masked is held, and counted when it unmasks it. Exhume's PIT thread
   raises IRQ 0 at the rate the kernel programs (Kernel::setPitDivisor's ports 43h and 40h,
   exhume/runtime/port/sys/pit.c). */
#include <stdint.h>
extern "C" {
#include "port.h"
}
#include "u8io.h"
#include "HOOKGAME.H"

extern "C" void port_ints_save_off(void) {}
extern "C" void port_ints_restore(void) {}
extern "C" void port_ints_off(void) {}
extern "C" void port_ints_on(void) {}

/* the PIT's interrupts so far, GAME_TIME's clock (HOOKGAME.H; KERNEL.C defines the replay DOS
   build's) */
volatile unsigned int u8RpClock = 0;

/* IRQ 0's handler: rpTickHandler's work. */
static void tick(void)
{
	__atomic_add_fetch(&u8RpClock, 1u, __ATOMIC_RELAXED);
}

void u8_timer_start(void)
{
	pic_handler(0, tick);
}
