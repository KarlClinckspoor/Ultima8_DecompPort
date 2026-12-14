#ifndef DSFXMAN_H
#define DSFXMAN_H
#include "PORTCPP.H"

#include "..\GLIB\PROCESS.H"

class DAD;
class SoundEffectFlex;
class SpeechFlex;

// Sample number of the current speech; its data comes from speechFile.
#define SPEECH_SAMPLE	255

// A sound that follows an item: its volume falls with the item's distance.
struct Speaker
{
	int32 handle;
	unsigned short item;
	short maxVolume;
};

class SpeakerManager : public Process
{
public:
	Speaker *speakers;
	short count;

	SpeakerManager(short);
	virtual void process(void);
	virtual ~SpeakerManager(void);
	virtual void freeMemory(void);
	virtual void postLoad(void);
	void add(int32, unsigned short, short);
	void remove(int16, unsigned short);
	void remove(int32);
	void flush(void);
};

// Streams the next chunk of each large sample.
class SoundTimerIITheSequel : public ProcessRealTime
{
public:
	SoundTimerIITheSequel(void);
	virtual void process(void);
	virtual ~SoundTimerIITheSequel(void);
	virtual void interruptHandler(uint32, uint32);
	void start(void);
	void stop(void);
};

// Services the sound driver and resumes suspended ambient sounds.
class SoundTimer : public ProcessRealTime
{
public:
	SoundTimer(void);
	virtual void process(void);
	virtual ~SoundTimer(void);
	virtual void interruptHandler(uint32, uint32);
	void start(void);
	void stop(void);
};

// A sound card's settings, as kept in u8.ini.
class SoundCard
{
public:
	int16 type;
	int16 port;
	int16 irq;
	int16 dma;

	SoundCard(void) { type = port = irq = 0; dma = -1; }
};

unsigned char sample_load(short, DAD *&);
void sample_load_chunk(short, char *, int16, int32);
void sample_report(int32, short);
int16 GetVolumeByDistance(unsigned short, short);
void checkFlush(int16);
int32 ActualSamplePlay(int16, unsigned short, unsigned char, unsigned char, int16);
int32 ActualSamplePlayAmbient(int16, unsigned short, unsigned char, unsigned char, int16);
void soundInit(int16, int16, int16);
void soundDeInit(void);
unsigned char playSpeech(short, char *);
void playSFX(int16);
void playSFX(int16, unsigned char);
void singlePlay(int16);
void playSFX(int16, int16);
void playSFX(int16, int16, unsigned short);
void playAmbientSFX(int16);
void playAmbientSFX(int16, int16);
void playAmbientSFX(int16, int16, unsigned short);
void stopSFX(int16, unsigned short);
void stopSFX(int16);
void discardSFX(int16);
void setVolumeSFX(int16, int16);
void rewindSFX(int16);
unsigned char isSFXPlaying(int16);
void getSoundStuff(int16 &, int16 &, int16 &, int16 &, int16 &, int16 &, int16 &, int16 &, unsigned char &, unsigned char &, char *, char *);
void playCombatMusic(char);
void playMusic(char);
void restoreMusic(void);
void changePitchSFX(int16, int16);

extern SoundEffectFlex *SFXfile;
extern SpeechFlex *speechFile;
extern int16 *voices;
extern char currentLanguage;
extern SoundTimer *TheSoundTimer;
extern SoundTimerIITheSequel *TheSoundTimerII;
extern SpeakerManager *SpkrMgr;
extern char *soundDir;
extern char *soundFileName;
extern uint16 discards[10];
extern uint16 speechEnded;
extern char *speechQueue;
extern uint16 speechIndex;
extern char *decompressionBuffer;
extern unsigned char speaking;
extern char *soundNames[4];
extern char *musicNames[7];
extern SoundCard mcard;
extern SoundCard scard;

#endif
