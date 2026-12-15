// dac.cpp: replaces DAC.ASM, the mixer: four 8-bit sample channels into DACBuffer, 128 samples at a
// time, at the card's call (sbdac.cpp's DAC_update), and handed to the card. Routine for routine as the
// assembly did it, its 16-bit offsets wrapping in the sample's selector and its test for a block that
// stays clear of the stop as it made it. DGTL_set_voice and MixBlockFull, which nothing calls, are not
// here.
#include <dos.h>
#include <string.h>
#include "PORTCPP.H"
#include "SNDMGR.H"
#include "dac.h"
extern "C" {
#include "port.h"
}

#define MIX_RATE	11025		// the rate the steps are reckoned at
#define SILENT_BLOCKS	20		// silent blocks sent once idle, before pausing the card
#define MAX_VOLUME	255

#define CH_IDLE		0
#define CH_PLAYING	1
#define CH_RELEASED	2		// plays on to the end without looping

DacData dac = {{{0}}, {}, {0, 0, 0, 0}, 0, 0, 0, 0, 0, SILENT_BLOCKS};
unsigned char DACBuffer[512];
int16_t DAC_IsPaused = 0;

static int16_t &mixed(int n)
{
	return *(int16_t *)(DACBuffer + 2 * n);
}

// The channel's record, or 0 when the number is out of range (a signed comparison, as the assembly's).
static DacChannel *channel(int16_t n)
{
	return n >= 0 && n < DAC_CHANNELS ? &dac.chan[n] : 0;
}

// Row v of the table holds the high byte of 16 * v * s, s the sample byte as signed: s * v / 16
// rounded down.
static void BuildVolumeTables(void)
{
	for (int row = 0; row < 16; row++)
		for (int i = 0; i < 256; i++)
			dac.volumeTable[row][i] = (int8_t)(uint8_t)((uint16_t)(row * 16 * (int8_t)(uint8_t)i) >> 8);
}

static void StopAllChannels(void)
{
	for (int i = 0; i < DAC_CHANNELS; i++)
		dac.chan[i].state = CH_IDLE;
}

// The step is rate / MIX_RATE in 16.16.
static void setStep(DacChannel *c, int16_t rate)
{
	uint16_t r = (uint16_t)rate;

	c->step = c->baseStep = r / MIX_RATE;
	c->stepFrac = c->baseFrac = (uint16_t)(((uint32_t)(r % MIX_RATE) << 16) / MIX_RATE);
}

// int DGTL_init(int port, int irq, int dma, unsigned dmaSelector, unsigned dmaOffset, unsigned dmaParagraph)
// -1 when the card cannot be set up.
int16 DGTL_init(int16 port, int16 irq, int16 dma, uint16 selector, int16 offset, uint16 paragraph)
{
	BuildVolumeTables();
	StopAllChannels();
	return DAC_Init(port, irq, (uint16_t)offset, selector, paragraph, dma);
}

void DGTL_shutdown(void)
{
	StopAllChannels();
	DAC_Deinit();
}

// The volume is kept as given; the row is that of the volume up to 255. A negative one would take a row
// past the table, in DOS whatever DGROUP held there: the port stops.
void DGTL_channel_volume(int16 channel_, int16 volume)
{
	DacChannel *c = channel(channel_);
	if (!c)
		return;
	c->volume = (uint16_t)volume;
	uint16_t v = volume > MAX_VOLUME ? MAX_VOLUME : (uint16_t)volume;
	uint16_t row = (uint16_t)(v << 4) & 0xFF00;
	if (row >= sizeof dac.volumeTable)
		port_fatal("DGTL_channel_volume: volume %d has no row of the table", volume);
	c->volTable = row;
}

void DGTL_channel_rate(int16 channel_, int16 rate)
{
	DacChannel *c = channel(channel_);
	if (c)
		setStep(c, rate);
}

void DGTL_play(int16 channel_, char *data, int16 length, int16 rate, int16 volume)
{
	DacChannel *c = channel(channel_);
	if (!c)
		return;
	c->seg = FP_SEG(data);
	c->start = c->loopStart = c->loopEnd = FP_OFF(data);
	c->end = (uint16_t)(c->start + length);
	c->loopLen = 0;
	setStep(c, rate);
	DGTL_channel_volume(channel_, volume);
	c->restart = c->start;
	c->stop = c->end;
	c->pos = c->start;
	c->posFrac = 0;
	c->state = CH_PLAYING;
}

void DGTL_stop(int16 channel_)
{
	DacChannel *c = channel(channel_);
	if (c)
		c->state = CH_IDLE;
}

// Plays to the loop's end, then repeats the loop until released.
void DGTL_play_ambient(int16 channel_, char *data, int16 length, int16 loopStart, int16 loopLength, int16 rate,
		       int16 volume)
{
	DacChannel *c = channel(channel_);
	if (!c)
		return;
	c->seg = FP_SEG(data);
	c->start = FP_OFF(data);
	c->loopStart = (uint16_t)(loopStart + c->start);
	c->loopEnd = (uint16_t)(c->loopStart + loopLength);
	c->end = (uint16_t)(c->start + length);
	c->loopLen = (uint16_t)loopLength;
	setStep(c, rate);
	DGTL_channel_volume(channel_, volume);
	c->restart = c->loopStart;
	c->stop = c->loopLen ? c->loopEnd : c->end;
	c->pos = c->start;
	c->posFrac = 0;
	c->state = CH_PLAYING;
}

// Lets a looping channel play on to its end; an idle one plays again from where it stopped.
void DGTL_release(int16 channel_)
{
	DacChannel *c = channel(channel_);
	if (!c)
		return;
	c->stop = c->end;
	c->state = CH_RELEASED;
}

// A sample byte of the channel, through its volume row.
static int16_t sample(const DacChannel *c, const uint8_t *seg, uint16_t at)
{
	return dac.volumeTable[c->volTable >> 8][seg[at]];
}

// Adds one playing channel into DACBuffer. A channel reaching its stop loops back to the restart while
// looping, else goes idle and the game is called back with its number.
static void mixChannel(int number)
{
	DacChannel *c = &dac.chan[number];
	if (c->state == CH_IDLE)
		return;
	const uint8_t *seg = (const uint8_t *)MK_FP(c->seg, 0);
	uint16_t si, cx;

	// The whole block at once when its last sample, at pos + 128 * step - 1 in 16.16, still lies
	// before the stop. The sum is the assembly's: 32 bits, whatever carried past them lost.
	uint32_t step = (uint32_t)c->step << 16 | c->stepFrac;
	uint32_t last = (step << 7) + 0xFFFF + ((uint32_t)c->pos << 16 | c->posFrac);
	if ((uint16_t)(last >> 16) < c->stop)
	{
		si = c->pos;
		cx = c->posFrac;
		dac.blockStart = si;
		for (int n = 0; n < BLOCK_SAMPLES; n++)
		{
			mixed(n) += sample(c, seg, si);
			uint32_t f = (uint32_t)cx + c->stepFrac;
			cx = (uint16_t)f;
			si = (uint16_t)(si + c->step + (f >> 16));
		}
	}
	else
	{
		// One sample at a time, up to the stop.
		dac.mixIndex = 0;
		for (;;)
		{
			dac.runLength = (uint16_t)(c->stop - c->pos);
			si = c->pos;
			dac.blockStart = si;
			dac.runEnd = (uint16_t)(si + dac.runLength);
			cx = c->posFrac;
			bool ended;
			for (;;)
			{
				mixed(dac.mixIndex) += sample(c, seg, si);
				dac.mixIndex++;
				uint32_t f = (uint32_t)cx + c->stepFrac;
				cx = (uint16_t)f;
				si = (uint16_t)(si + c->step + (f >> 16));
				if (si >= dac.runEnd)
				{
					ended = true;
					break;
				}
				if (dac.mixIndex == BLOCK_SAMPLES)
				{
					ended = false;
					break;
				}
			}
			if (!ended)
				break;		// to the save below
			if (c->state != CH_PLAYING || c->loopLen == 0)
			{
				c->state = CH_IDLE;
				digital_call_back((int16_t)number);
				return;
			}
			c->posFrac = cx;
			c->pos = c->restart;
			if (dac.mixIndex == BLOCK_SAMPLES)
				return;
		}
	}
	c->posFrac = cx;
	c->pos = (uint16_t)(c->pos + (uint16_t)(si - dac.blockStart));
}

// Mixes the next block and hands it to the card. With every channel idle it sends SILENT_BLOCKS more
// blocks of silence, then pauses the card.
void DRV_UpdateHardware(void)
{
	uint8_t playing = 0;
	for (int i = 0; i < DAC_CHANNELS; i++)
		playing = (uint8_t)(playing + dac.chan[i].state);
	if (!playing)
	{
		if (DAC_IsPaused)
			return;
		if (dac.silentBlocks < 0)
		{
			DAC_Pause();
			return;
		}
		dac.silentBlocks--;
		memset(DACBuffer, 0, 2 * BLOCK_SAMPLES);
		DAC_Output((const int16_t *)DACBuffer);
		return;
	}
	dac.silentBlocks = SILENT_BLOCKS;
	if (DAC_IsPaused)
		DAC_UnPause();
	memset(DACBuffer, 0, 2 * BLOCK_SAMPLES);
	for (int i = 0; i < DAC_CHANNELS; i++)
		mixChannel(i);
	DAC_Output((const int16_t *)DACBuffer);
}
