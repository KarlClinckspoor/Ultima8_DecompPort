/* ailgame.h: Ultima 8's bindings for Exhume's AIL library (exhume/runtime/port/sound/ail.c includes it
   first). The game calls the XMIDI driver's own entry points (source/_lib/AIL.H, XMI_*), which the port
   maps onto the library's driver; it has no FM extension of its own.

   The game's kernel programs the PIT and ran Miles' AIL16 timer services as one of its real-time
   processes (EVENT/KTIMER.C, whose port is port/ktimer.cpp; lib/AIL16.ASM): AIL_GAME_PIT. */
#ifndef U8_AILGAME_H
#define U8_AILGAME_H
#include "compat.h"
#include "portable.h"

#define AIL_GAME_PIT 1

/* AIL 2's description of a driver, as its describe_driver call gives it (the game takes it as a void *,
   source/_lib/AIL.H). */
struct DrvrDesc {
    unsigned short min_api;
    unsigned short drvr_type;           /* 0x02: 2 digital, 3 XMIDI */
    char data_suffix[4];                /* 0x04 */
    char far *dev_names;                /* 0x08 */
    short io, irq, dma, drq;            /* 0x0C */
};

/* AIL 2's sound buffer, 12 bytes. The game plays its digital sound through its own mixer
   (DAC.ASM), not through AIL's; the library declares the calls that take one all the same. */
struct SoundBuff {
    unsigned short pack_type;
    unsigned short sample_rate;
    char far *data;                     /* 0x04 */
    unsigned long len;                  /* 0x08 */
};
#endif
