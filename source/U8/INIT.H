#ifndef INIT_H
#define INIT_H
#include "PORTCPP.H"

class CommandLineOptions;
class LargeGameSystem;

enum Language ENUM16
{
	Language_0,
	ENGLISH = 0,
	FRENCH = 1,
	GERMAN = 2
};

class CommandLineOptions
{
public:
	int16 recordMode;		// 1 record, 2 playback
	int16 test;
	Language language;	// -1 keeps the saved one
	int16 demo;
	int16 f_08;
	int32 cacheSize;

	CommandLineOptions(void)
	{
		recordMode = 0;
		test = 0;
		language = (Language)-1;
		demo = 0;
		f_08 = 0;
		cacheSize = 0x800000L;
	}
};

// Raises the DOS file handle limit and widens the runtime's handle table to match.
class FileHandleExtender
{
public:
	unsigned char closed;

	FileHandleExtender(void);
	~FileHandleExtender(void);
	void uninit(void);
	unsigned char check(void);
};

class SimpleExitSystem
{
public:
	static void exit(void);
	static unsigned char initialized;
};

void pascal UNINITFILEHANDLEEXTENDER(unsigned short);
int16 controlBreakHandler(void);
void initDispatcher(int16);
void uninitDispatcher(void);
void initWorldGump(void);
void initLanguage(Language);
void initDeathLoader(void);
void uninitDeathLoader(void);
void createInitialProcesses(void);
void initSystem(CommandLineOptions);
void load(short);
void save(short);

extern int16 sport;
extern int16 sirq;
extern int16 sdrq;
extern int16 sdma;
extern int16 mport;
extern int16 mirq;
extern int16 mdrq;
extern int16 mdma;
extern char *ExeName;
extern char *lines;
extern unsigned char doneIniting;
extern unsigned char demoing;
extern unsigned char musicOn;
extern unsigned char soundOn;
extern LargeGameSystem *theSystem;
extern uint16 _openfd[40];
extern FileHandleExtender fileHandleExtender;
extern unsigned char old0[4];

#endif
