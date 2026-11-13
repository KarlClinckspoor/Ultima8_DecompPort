// DAC and SBDAC: the port's game/u8/dac.cpp and game/u8/sbdac.cpp, included here as they are
// (their state is file-scope statics: the channels, VolumeTable, silentBlocks, clipTable), so
// neither is in FUZZ_PORT_SOURCES.
//
// The DOS routines keep four 36-byte Channel records in DGROUP (DAC.ASM's Channel STRUC); the
// port keeps a struct with host pointers. dac_chans is that DOS image (144 bytes): before each
// call the glue unpacks it into the port's channels, after it packs them back, so the fuzzer
// compares the records byte for byte:
//
//   +0 chState, +1 chPad (the port has none: kept), +2 chLoopLen, +4 chSeg, +6 chStart,
//   +8 chLoopStart, +10 chLoopEnd, +12 chEnd, +14 chRestart, +16 chStop, +18 chBaseStep,
//   +20 chBaseFrac, +22 chPos, +24 chPosFrac, +26 chStep, +28 chStepFrac, +30 chSpare (none:
//   kept), +32 chVolume, +34 chVolTable (a DGROUP offset into VolumeTable).
//
// Sample addressing: DOS names a sample by selector and offset and counts positions in the
// segment; the port keeps the address it was given as `base` and counts from 0 there. The
// fuzzer gives one 64K sample segment (seg, its DOS selector sel); a chSeg equal to sel unpacks
// to base = seg with the positions as they are, and a port base inside seg packs back to chSeg
// = sel with (base - seg) added to every position, modulo 64K as the DOS offsets wrap. Any
// other chSeg (a random record) is carried through untouched, as is a chVolTable that is not a
// row of VolumeTable. vt is VolumeTable's DGROUP offset.
#include <string.h>

#include "dac.cpp"
#include "sbdac.cpp"

#include "fuzzhost.h"

// ---- the platform and the sound manager, as far as these modules reach them

static uint8_t dac_dma[256];			// the DMA buffer image DAC_Output fills (see below)
static uint8_t dac_fillhalf;			// SBDAC's fillHalf: the half the next block goes to
static uint8_t *dac_dma_out;			// the fuzzer's DMA buffer for this call
static uint16_t dac_callbacks;			// digital_call_back calls (none in the fuzzed domain)
FZ_GLOBAL(dac_fillhalf, dac_fillhalf);
FZ_GLOBAL(dac_callbacks, dac_callbacks);

void plat_pcm_start(uint32_t) {}
void plat_pcm_stop(void) {}
int32_t plat_pcm_pending(void) { return 0; }

// The port queues each block where DOS clipped it into the half of its DMA buffer at
// fillHalf and flipped fillHalf; the glue puts the queued block where DOS put it, so the
// fuzzer compares the DMA buffer and fillHalf.
int32_t plat_pcm_queue(const uint8_t *samples, int32_t count)
{
	if (dac_dma_out && count == DMA_HALF)
		memcpy(dac_dma_out + dac_fillhalf, samples, DMA_HALF);
	dac_fillhalf ^= DMA_HALF;
	return count;
}

void digital_call_back(int16_t)
{
	dac_callbacks++;
}

// ---- the DOS image of the channels

static uint8_t dac_chans[4 * 36];
FZ_GLOBAL(dac_chans, dac_chans);
FZ_GLOBAL(dac_volume_table, VolumeTable);
FZ_GLOBAL(dac_silent_blocks, silentBlocks);
FZ_GLOBAL(dac_buffer, DACBuffer);
FZ_GLOBAL(dac_is_paused, DAC_IsPaused);

static char *g_seg;
static uint16_t g_sel, g_vt;
static uint16_t keepSeg[4], keepVol[4];
static char foreignSeg[4];
static const int8_t foreignVol[4] = {0};

static uint16_t rd(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }
static void wr(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void unpack(void)
{
	for (int i = 0; i < NUM_CHANNELS; i++)
	{
		const uint8_t *d = dac_chans + 36 * i;
		Channel *c = &channels[i];
		c->state = d[0];
		c->loopLen = rd(d + 2);
		keepSeg[i] = rd(d + 4);
		c->base = keepSeg[i] == g_sel ? g_seg : &foreignSeg[i];
		c->start = rd(d + 6);
		c->loopStart = rd(d + 8);
		c->loopEnd = rd(d + 10);
		c->end = rd(d + 12);
		c->restart = rd(d + 14);
		c->stop = rd(d + 16);
		c->baseStep = rd(d + 18);
		c->baseFrac = rd(d + 20);
		c->pos = rd(d + 22);
		c->posFrac = rd(d + 24);
		c->step = rd(d + 26);
		c->stepFrac = rd(d + 28);
		c->volume = (int16_t)rd(d + 32);
		keepVol[i] = rd(d + 34);
		uint16_t rel = (uint16_t)(keepVol[i] - g_vt);
		c->volTable = (rel & 0xFF) == 0 && rel < 16 * 256 ? VolumeTable[rel >> 8] : &foreignVol[i];
	}
}

static void pack(void)
{
	for (int i = 0; i < NUM_CHANNELS; i++)
	{
		uint8_t *d = dac_chans + 36 * i;
		const Channel *c = &channels[i];
		uint16_t off = 0;
		uint16_t seg = keepSeg[i];
		if (c->base >= g_seg && c->base < g_seg + 0x10000)
		{
			off = (uint16_t)(c->base - g_seg);
			seg = g_sel;
		}
		d[0] = c->state;
		wr(d + 2, c->loopLen);
		wr(d + 4, seg);
		wr(d + 6, (uint16_t)(c->start + off));
		wr(d + 8, (uint16_t)(c->loopStart + off));
		wr(d + 10, (uint16_t)(c->loopEnd + off));
		wr(d + 12, (uint16_t)(c->end + off));
		wr(d + 14, (uint16_t)(c->restart + off));
		wr(d + 16, (uint16_t)(c->stop + off));
		wr(d + 18, c->baseStep);
		wr(d + 20, c->baseFrac);
		wr(d + 22, (uint16_t)(c->pos + off));
		wr(d + 24, c->posFrac);
		wr(d + 26, c->step);
		wr(d + 28, c->stepFrac);
		wr(d + 32, (uint16_t)c->volume);
		if (c->volTable == &foreignVol[i])
			wr(d + 34, keepVol[i]);
		else
			wr(d + 34, (uint16_t)(g_vt + (c->volTable - VolumeTable[0])));
	}
}

static void enter(char *seg, uint16_t sel, uint16_t vt)
{
	g_seg = seg;
	g_sel = sel;
	g_vt = vt;
	unpack();
}

// A far pointer argument (offset | selector << 16) as the port's data pointer.
static char *data_ptr(uint32_t farptr)
{
	return (uint16_t)(farptr >> 16) == g_sel ? g_seg + (uint16_t)farptr : &foreignSeg[0];
}

// ---- the routines (seg: the 64K sample segment; sel: its DOS selector; vt: VolumeTable's offset)

FZ_EXPORT void fz_DGTL_channel_volume(char *seg, uint16_t sel, uint16_t vt, int16_t channel, int16_t volume)
{
	enter(seg, sel, vt);
	DGTL_channel_volume(channel, volume);
	pack();
}

FZ_EXPORT void fz_DGTL_channel_rate(char *seg, uint16_t sel, uint16_t vt, int16_t channel, int16_t rate)
{
	enter(seg, sel, vt);
	DGTL_channel_rate(channel, rate);
	pack();
}

FZ_EXPORT void fz_DGTL_play(char *seg, uint16_t sel, uint16_t vt, int16_t channel, uint32_t sample, int16_t length,
                            int16_t rate, int16_t volume)
{
	enter(seg, sel, vt);
	DGTL_play(channel, data_ptr(sample), length, rate, volume);
	pack();
}

FZ_EXPORT void fz_DGTL_stop(char *seg, uint16_t sel, uint16_t vt, int16_t channel)
{
	enter(seg, sel, vt);
	DGTL_stop(channel);
	pack();
}

FZ_EXPORT void fz_DGTL_play_ambient(char *seg, uint16_t sel, uint16_t vt, int16_t channel, uint32_t sample,
                                    int16_t length, int16_t loopStart, int16_t loopLength, int16_t rate, int16_t volume)
{
	enter(seg, sel, vt);
	DGTL_play_ambient(channel, data_ptr(sample), length, loopStart, loopLength, rate, volume);
	pack();
}

FZ_EXPORT void fz_DGTL_release(char *seg, uint16_t sel, uint16_t vt, int16_t channel)
{
	enter(seg, sel, vt);
	DGTL_release(channel);
	pack();
}

FZ_EXPORT void fz_DGTL_set_voice(char *seg, uint16_t sel, uint16_t vt, int16_t channel, uint32_t sample,
                                 int16_t length, int16_t loopStart, int16_t loopLength)
{
	enter(seg, sel, vt);
	DGTL_set_voice(channel, data_ptr(sample), length, loopStart, loopLength);
	pack();
}

FZ_EXPORT void fz_StopAllChannels(char *seg, uint16_t sel, uint16_t vt)
{
	enter(seg, sel, vt);
	StopAllChannels();
	pack();
}

// VolumeTable is a registered global: the fuzzer sets it (zero, as DOS has it before
// start-up) and compares it after.
FZ_EXPORT void fz_BuildVolumeTables(void)
{
	BuildVolumeTables();
}

// The mixer: DRV_UpdateHardware mixes the playing channels into DACBuffer and hands the block
// to DAC_Output, which clips it into the DMA buffer (dma: 256 bytes) at fillHalf.
FZ_EXPORT void fz_DRV_UpdateHardware(char *seg, uint16_t sel, uint16_t vt, uint8_t *dma)
{
	static int clip = (buildClipTable(), 1);
	(void)clip;
	enter(seg, sel, vt);
	dac_dma_out = dma;
	DRV_UpdateHardware();
	dac_dma_out = 0;
	pack();
}

// DAC_Output alone: DACBuffer's first 128 sums clipped into the DMA buffer at fillHalf.
FZ_EXPORT void fz_DAC_Output(uint8_t *dma)
{
	static int clip = (buildClipTable(), 1);
	(void)clip;
	dac_dma_out = dma;
	DAC_Output(DACBuffer);
	dac_dma_out = 0;
}

FZ_EXPORT void fz_DAC_Pause(void)
{
	DAC_Pause();
}

FZ_EXPORT void fz_DAC_UnPause(void)
{
	DAC_UnPause();
}
