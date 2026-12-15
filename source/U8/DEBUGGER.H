#ifndef DEBUGGER_H
#define DEBUGGER_H
#include "PORTCPP.H"

class BreakPoint
{
public:
	char file[9];
	int16 line;
};

// One entry of the usecode call stack the debugger follows.
class Info
{
public:
	char file[9];
	char *symbols;
	char *data;
	char *process;
};

class Debugger
{
public:
	int16 numBreaks;
	BreakPoint breaks[10];
	uint16 currentLine;
	unsigned char tracing;
	unsigned char steppingOver;
	int32 stepDepth;	// calls entered since the step began
	int16 currentInfo;
	Info infos[30];

	Debugger(void);
	virtual void atBreakPoint(void);
	virtual void graphicVideoMode(void);
	Info *getCurrentInfo(void) { return currentInfo ? &infos[currentInfo - 1] : 0; }
	void lineChange(unsigned short);
	void addBreakPoint(char *, int16);
	void removeBreakPoint(char *, int16);
	int16 getNextBreak(char *, int16);
	unsigned char isBreakPointAt(char *, int16);
	void pushFile(char *, char *, char *, char *);
	void pushFile(Info *);
	void popFile(void);
	void stepOver(void);
	void reset(void);
	char *currentFile(void);
};

#endif
