// dac.h: the mixer's state (port/asm/dac.cpp, from DAC.ASM), laid out as DAC.ASM's _DATA was, for the
// card (sbdac.cpp) and the test (port/tests/asmstubs.cpp).
#ifndef U8_DAC_H
#define U8_DAC_H

#include <stddef.h>
#include <stdint.h>

#define DAC_CHANNELS	4
#define BLOCK_SAMPLES	128	// output samples mixed per update

// One sound channel, DAC.ASM's Channel. Offsets are into the sample's selector; positions and steps
// are 16.16 fixed point.
struct DacChannel
{
	uint8_t state;		// CH_IDLE, CH_PLAYING, CH_RELEASED
	uint8_t pad;
	uint16_t loopLen;	// nonzero makes the sample loop
	uint16_t seg;
	uint16_t start;
	uint16_t loopStart;
	uint16_t loopEnd;
	uint16_t end;
	uint16_t restart;	// where play resumes on reaching stop when looping
	uint16_t stop;
	uint16_t baseStep;	// the step as last set, kept beside the live one
	uint16_t baseFrac;
	uint16_t pos;
	uint16_t posFrac;
	uint16_t step;		// the advance per output sample: rate / 11025
	uint16_t stepFrac;
	uint16_t spare;
	uint16_t volume;	// 0..255
	uint16_t volTable;	// the VolumeTable row for volume, as an offset into the table (DOS: into DGROUP)
};

// DAC.ASM's _DATA up to DACBuffer, in its order.
struct DacData
{
	int8_t volumeTable[16][256];	// row v: s * v / 16 for each signed sample byte s
	DacChannel chan[DAC_CHANNELS];
	uint16_t chanTable[DAC_CHANNELS];
	uint16_t blockStart, runLength, runEnd;
	uint8_t mixIndex, pad;
	int16_t silentBlocks;
};

extern DacData dac;

// SBDAC.ASM's _DATA, what the port keeps of it (sbdac.cpp).
struct SbCard
{
	uint8_t fillHalf;	// the half DAC_Output fills next: 0 or 128
	uint16_t dmaStarted;
	uint16_t mondo;		// DAC_update's calls
	uint16_t dmaChannel;
	uint16_t bufOffset;
	uint16_t bufSelector;
	uint16_t bufSegment;	// the buffer's real-mode paragraph
	uint16_t sbPort;
	uint16_t sbIrq;
};

extern SbCard sb;

// The test (port/tests/asmcases.py, MODULE_VARS) finds the mixer's state at these offsets; the game's
// C++ is compiled packed, as Borland laid it out.
#define DAC_OFFSET_IS(T, m, n) typedef char offsetOf##T##m[offsetof(T, m) == (n) ? 1 : -1]
DAC_OFFSET_IS(DacData, chan, 4096);
DAC_OFFSET_IS(DacData, blockStart, 4248);
DAC_OFFSET_IS(DacData, silentBlocks, 4256);
DAC_OFFSET_IS(DacChannel, seg, 4);
DAC_OFFSET_IS(DacChannel, volTable, 34);
DAC_OFFSET_IS(SbCard, dmaStarted, 1);
DAC_OFFSET_IS(SbCard, bufOffset, 7);
DAC_OFFSET_IS(SbCard, bufSelector, 9);

extern "C" {
extern unsigned char DACBuffer[512];	// signed words; the first BLOCK_SAMPLES are mixed
extern int16_t DAC_IsPaused;
void DRV_UpdateHardware(void);
void digital_call_back(int16_t channel);

// The card's side (sbdac.cpp).
int16_t DAC_Init(int16_t port, int16_t irq, uint16_t dmaOffset, uint16_t dmaSelector, uint16_t dmaParagraph,
		 int16_t dma);
void DAC_Deinit(void);
int16_t DAC_Pause(void);
int16_t DAC_UnPause(void);
char DAC_Output(const int16_t *mixed);
}

#endif
