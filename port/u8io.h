/* u8io.h: the timer's IRQ (port/u8io.cpp). */
#ifndef U8_IO_H
#define U8_IO_H

/* IRQ 0's handler set in Exhume's PICs: from then each pic_raise(0) of the port's timer counts a
   tick in u8RpClock, or is held while the kernel has IRQ 0 masked. Called from the port's main, which
   is C (port/portmain.c). */
#ifdef __cplusplus
extern "C"
#endif
void u8_timer_start(void);

#endif
