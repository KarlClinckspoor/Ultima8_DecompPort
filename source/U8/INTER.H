#ifndef INTER_H
#define INTER_H
#include "PORTCPP.H"

// A usecode process's stack; it grows down from the top of the buffer.
class Data
{
public:
	char buffer[200];
	char *sp;
	char *top;
	uint16 bp;

	Data(char *, unsigned short);
	void operator=(Data &);
	void makeFrame(int16);

	int16 popWord(void) { int16 v = *(int16 *)sp; sp += 2; return v; }
	int32 popLong(void) { int32 v = *(int32 *)sp; sp += 4; return v; }
	void pushByte(char v) { *(sp -= 1) = v; }
	void pushWord(int16 v) { *(int16 *)(sp -= 2) = v; }
	void pushLong(int32 v) { *(int32 *)(sp -= 4) = v; }
	void pushPtr(char *p) { FAR_STORE(sp -= 4, p); }
	void reserve(int16 size) { sp -= size; }
	char *stackPtr(int16 offset) { return sp + offset; }
	int16 stackWord(int16 offset) { return *(int16 *)(sp + offset); }

	// Locals live at negative offsets from bp, arguments at positive ones.
	char *localPtr(int16 offset) { return (char *)this + bp + offset; }
	char localByte(int16 offset) { return ((char *)this + bp)[offset]; }
	int16 localWord(int16 offset) { return *(int16 *)((char *)this + bp + offset); }
	int32 localLong(int16 offset) { return *(int32 *)((char *)this + bp + offset); }
	void setLocalByte(int16 offset, char v) { ((char *)this + bp)[offset] = v; }
	void setLocalWord(int16 offset, int16 v) { *(int16 *)((char *)this + bp + offset) = v; }
	void setLocalLong(int16 offset, int32 v) { *(int32 *)((char *)this + bp + offset) = v; }
};

class Debugger;
class UnkProcess;

class Routine : public Data
{
public:
	char *ip;
	UnkProcess *process;
	unsigned char pad_da[2];
	unsigned char suspended;	// set by a suspend: resuming skips pushing the base return address

	Routine(char *init, unsigned short size, char *code, UnkProcess *owner) : Data(init, size)
	{
		ip = code;
		suspended = 0;
		process = owner;
	}
	void jump(int32);
	void jumpFar(int32);
	int16 interpret(int32 &);
};

// One word of a dependency list: a pid or a DEP_ operator.
class ProcessSel
{
public:
	uint16 pid;

	ProcessSel(void);
	ProcessSel(unsigned short p) { pid = p; }
	unsigned char isOperator(void) { return (pid & 0x400) ? 1 : 0; }
	unsigned char isProcess(void) { return !isOperator(); }
};

int16 numToStr(unsigned short);
int32 strToNum(char *);
void *resolve(unsigned short);
#ifndef __TURBOC__
// Calls intrinsic number with the DOS argument bytes at args; its result as DX:AX.
int32 port_intrinsic(uint16 number, char *args, int16 argBytes);
// An editor may stop the scripts (port/debug.cpp): asked before each instruction, when there is one.
extern unsigned char port_debug_on;
void port_debug_step(Routine *);
#endif

extern Debugger *debugger;
extern uint16 unkDebug;

#endif
