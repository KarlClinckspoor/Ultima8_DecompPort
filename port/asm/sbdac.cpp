// sbdac.cpp: replaces SBDAC.ASM, the Sound Blaster side of the mixer (dac.cpp). In DOS the card played a
// 256-byte DMA buffer in a loop, two halves of 128 samples, and DAC_update mixed into the half it had left.
// Here the card is a position on Exhume's sound clock (ail_now_us, the music's clock too), at the card's
// rate, and each half filled goes to Exhume's DAC (hw_dac_play) at the moment the card would next play it.
// SB.ASM, the card's own routines, has no part in the port. stopPlayback and DAC_AreYouHungry, which
// nothing calls, are not here.
#include <dos.h>
#include "PORTCPP.H"
#include "SNDMGR.H"
#include "dac.h"
extern "C" {
#include "port.h"
#include "sound/aildrv.h"
}

#define DMA_HALF	128		// bytes in each half of the DMA buffer
#define SAMPLE_RATE	11025
// The SB's time constant for SAMPLE_RATE, as SB.ASM's sbsamplerate reckons it: the card plays
// 1000000 / (256 - 166) = 11111 samples a second.
#define TIME_CONSTANT	((256 - 1000000 / SAMPLE_RATE) & 0xFF)

SbCard sb = {0, 0, 0, 1, 0, 0, 0, 0x220, 7};
static uint64_t cardStart;		// when the DMA loop started, on the sound clock
static uint64_t nextBlock;		// the sample, counted from cardStart, the last block given ends at

#ifdef HOOKED
extern "C" uint16 u8RpCardHalf(uint16 position);	// SNDMGR.C: the half as recorded
#endif

// The sample the card is at, counted from the DMA loop's start. Under AIL's lock: the timer thread
// moves the clock.
static uint64_t cardSample(void)
{
	return (ail_now_us() - cardStart) * (1000000u / (256 - TIME_CONSTANT)) / 1000000u;
}

// SB.ASM's sbfifopos: where in the buffer the card is, 0 to 255.
static uint16_t fifoPosition(void)
{
	if (!sb.dmaStarted)
		return 0;
	ail_lock();
	uint16_t pos = (uint16_t)(cardSample() % (2 * DMA_HALF));
	ail_unlock();
	return pos;
}

// unsigned char DAC_update(void)
// Mixes into the next half once the card is no longer playing it. Returns the half the card is in.
unsigned char DAC_update(void)
{
	sb.mondo++;
	uint16_t pos = fifoPosition();
#ifdef HOOKED
	pos = u8RpCardHalf(pos);
#endif
	uint8_t half = (int16_t)pos >= DMA_HALF ? DMA_HALF : 0;
	if (half != sb.fillHalf)
		DRV_UpdateHardware();
	return half;
}

// Starts the DMA loop if not yet started.
static int16_t startPlayback(void)
{
	if (!sb.dmaStarted)
	{
		sb.dmaStarted = 1;
		ail_lock();
		cardStart = ail_now_us();
		ail_unlock();
		nextBlock = 0;
	}
	return 0;
}

// int DAC_Init(...): the buffer and the card. The card is always there: the port's own; a port or IRQ
// of 0, which had SB.ASM look for the card, takes the one at 220h, IRQ 7. 0, or -1 when the buffer's
// halves lie in two 64K DMA pages, which the DMA controller could not loop over.
int16_t DAC_Init(int16_t port, int16_t irq, uint16_t dmaOffset, uint16_t dmaSelector, uint16_t dmaParagraph,
		 int16_t dma)
{
	sb.bufOffset = dmaOffset;
	sb.bufSelector = dmaSelector;
	sb.bufSegment = dmaParagraph;
	sb.dmaChannel = (uint16_t)dma;
	uint32_t at = (uint32_t)dmaParagraph << 4;
	if ((at >> 16) != ((at + DMA_HALF) >> 16))
	{
		sb.dmaStarted = 0;
		return -1;
	}
	if (port && irq)
	{
		sb.sbPort = (uint16_t)port;
		sb.sbIrq = (uint16_t)irq;
	}
	return startPlayback();
}

void DAC_Deinit(void)
{
	if (sb.dmaStarted)
	{
		sb.dmaStarted = 0;
		ail_lock();
		hw_dac_stop(ail_now_us());
		ail_unlock();
	}
}

int16_t DAC_Pause(void)
{
	return DAC_IsPaused = 1;
}

int16_t DAC_UnPause(void)
{
	return DAC_IsPaused = 0;
}

// The card's byte for a mixed sample, -512 to 511: SBDAC.ASM's clip table, -128 to 127 shifted to
// 0 to 255 and the rest clipped. The four channels' sum stays within -480 to 480.
static uint8_t clip(int16_t v)
{
	if (v < -512 || v > 511)
		port_fatal("DAC_Output: a mixed sample of %d is past the clip table", v);
	return v < -128 ? 0 : v > 127 ? 255 : (uint8_t)(v + 128);
}

// Clips DMA_HALF mixed samples into the half at fillHalf, then moves fillHalf to the other half. The
// block goes to the sound card for the next time the card comes to that half, or right after the last
// block given, if that is later.
char DAC_Output(const int16_t *mixed)
{
	uint8_t *out = (uint8_t *)MK_FP(sb.bufSelector, (uint16_t)(sb.bufOffset + sb.fillHalf));
	for (int i = 0; i < DMA_HALF; i++)
		out[i] = clip(mixed[i]);
	uint8_t half = sb.fillHalf;
	sb.fillHalf ^= DMA_HALF;
	if (!sb.dmaStarted)
		return 0;
	ail_lock();
	uint64_t now = cardSample();
	uint64_t at = now - now % (2 * DMA_HALF) + half;
	if (at < now)
		at += 2 * DMA_HALF;
	if (at < nextBlock)
		at = nextBlock;
	nextBlock = at + DMA_HALF;
	hw_dac_play(out, DMA_HALF, TIME_CONSTANT,
		    cardStart + at * 1000000u / (1000000u / (256 - TIME_CONSTANT)));
	ail_unlock();
	return 0;
}
