#ifndef FLICPLAY_H
#define FLICPLAY_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"
#include "CPALETTE.H"
#include "CRECT.H"
#include "FLEX.H"

// Ends after a number of ticks.
class QuickWait : public ProcessRealTime
{
public:
	int16 ticks;

	QuickWait(short, short);
	virtual void process(void);
	virtual void interruptHandler(uint32, uint32);
};

class CacheFont;
class FastFlex;

// One scripted event of a flic: at a frame, do `type` with `value`.
class FlicEvent
{
public:
	int16 frame;
	int16 type;
	int16 value;
};
SIZE_IS(FlicEvent, 6);

// Plays a flic from a flex file (record 0 holds its event script) on a timer.
class FlicPlayer : public ProcessRealTime
{
public:
	FlicEvent events[256];
	unsigned char pad_638;
	int16 textY;
	unsigned char pad_63b[2];
	Rect textRect;
	unsigned char pad_645;
	CacheFont *font;
	FastFlex *flex;
	char filename[30];
	unsigned char loop;
	int16 state;
	int16 record;
	int16 numRecords;
	Index index;
	char *underText;
	Palette *palette;
	char *speech;
	unsigned char f_687;
	int16 speed;
	PaletteData paletteData;
	char *paletteChunk;
	char *frameData;
	int16 value;
	unsigned char pad_69b[2];
	unsigned char shown;
	unsigned char fading;
	PaletteData *fadePalette;
	int16 loopCount;
	int16 frameCount;
	int16 nextEvent;

	FlicPlayer(char *, unsigned char, unsigned char);
	virtual void process(void);
	virtual ~FlicPlayer(void);
	virtual void interruptHandler(uint32, uint32);
};

void PauseGame(void);
int16 playIntro(unsigned char, unsigned char, unsigned char);
int16 playEndgame(void);

#endif
