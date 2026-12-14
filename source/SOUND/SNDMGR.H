#ifndef SNDMGR_H
#define SNDMGR_H
#include "PORTCPP.H"

// A loaded sample: a 32-byte header, then the 8-bit data.
class DAD
{
public:
	int32 size;
	short rate;
	short f_06;
	short f_08;
	short f_0a;
	short f_0c;
	unsigned char pad_0e[18];
	char data[1];
};
SIZE_IS(DAD, 33);

struct SampleEntry
{
	short users;
	DAD *dad;
};

// Samples over STREAM_SIZE bytes play from two STREAM_CHUNK buffers that
// are refilled from the file while the other one plays.
#define STREAM_CHUNK	0x7F00
#define STREAM_SIZE		0xFE00L

#define NUM_CHANNELS	4

struct SoundChannel
{
	int32 handle;
	short sample;
	short priority;
	short volume;
	short rate;
	char ambient;
	char streamed;
	short chunksLeft;
	short lastChunkSize;
	char *bufferA;
	char *bufferB;
	int32 filePos;
	char playB;
	char needLoad;
};

class SndMgr
{
public:
	short sampleCount;
	SampleEntry *samples;
	unsigned short dmaParagraph;
	unsigned short dmaSelector;
	short maxSuspended;
	short numSuspended;
	SoundChannel *suspended;
	short activeChannels;
	int32 lastHandle;
	int32 memoryUsed;
	SoundChannel channels[NUM_CHANNELS];

	SndMgr(short, short);
	~SndMgr(void);
	unsigned char init_sound_blaster(short, short, short);
	unsigned char load(short, DAD *);
	void stop_channel(short);
	void discard(short);
	int32 play(short, short, short, int16);
	void rewind(int32);
	void stop(int32);
	int32 play_ambient(short, short, short, int16);
	void release_ambient(int32);
	void stop_ambient(int32);
	int16 get_sample_number(int32);
	int32 get_sample_handle(short);
	void stop_all(void);
	void flush(void);
	void set_volume(int32, short);
	void set_pitch(int32 &, short);
	void change_pitch(int32 &, int16);
	void update(void);
	void update_ambient(void);
	void update_huge_samples(void);
	int16 get_channel(short, short);
	void suspend_ambient(short);
	void resume_ambient(short);
};

void SoundBlasterExitListHook(void);
extern "C" void digital_call_back(int16);

// Digital sound driver.
extern "C" {
int16 DGTL_init(int16 port, int16 irq, int16 dma, uint16 selector, int16, uint16 paragraph);
void DGTL_shutdown(void);
void DGTL_channel_volume(int16 channel, int16 volume);
void DGTL_channel_rate(int16 channel, int16 rate);
void DGTL_play(int16 channel, char *data, int16 length, int16 rate, int16 volume);
void DGTL_stop(int16 channel);
void DGTL_play_ambient(int16 channel, char *data, int16 length, int16, int16, int16 rate, int16 volume);
void DGTL_release(int16 channel);
unsigned char DAC_update(void);
extern unsigned char DACBuffer[512];
}

extern SndMgr *SoundManager;
extern unsigned char SoundSystemActive;

#endif
