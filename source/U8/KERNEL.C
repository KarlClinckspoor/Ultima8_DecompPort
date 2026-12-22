// flags: -P -2 -O -Ob -Oe -Og -Oi -Ol -Om -Ov -Z -G -k- -d -r-
// name: KERNEL.C

#include <phapi.h>
#include <dos.h>
#include <mem.h>
#include <stdarg.h>
#include <alloc.h>
#include "..\GLIB\PROCESS.H"
#include "KERNEL.H"
#include "chargen.H"
#include "ERROR.H"
#include "STDINT.H"
#include "SYSTIMER.H"
#include "BIOSTIME.H"
#include "FILESPEC.H"
#include "FLEX.H"
#include "CGLOBVP.H"
#include "SPANKER.H"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifndef __TURBOC__
#include "savefmt.h"	// DOS's layout of what is saved here as it lies in memory
#endif

// Inline in the shared headers when this file was built.
inline unsigned char BaseFile::is_valid(void) { return handle != -1; }
inline BaseFile::~BaseFile(void) { if (is_valid()) close(); }
inline SharedFile::SharedFile(void) {}
inline FlexFile::FlexFile(void) {}
inline Index::Index(void) { size = 0; offset = 0; }

extern "C" void PutPixel(Vport *, int16, int16, int16);
extern CharacterGenerator charGen;

Process **Kernel::processList = 0;
uint16 *Kernel::processSize = 0;
uint16 Kernel::reconfigureCounter = 0xffff;
uint16 Kernel::currentScanSlot = 0;
uint16 Kernel::currentLinearScanPid = 0;
uint16 Kernel::maxProcesses = 100;
uint16 Kernel::totalProcesses = 0;
uint16 Kernel::currentProcess = 0;
uint16 Kernel::currentProcessSize = 0;
unsigned char Kernel::expandOnDemand = 0;
unsigned char Kernel::processing = 0;
unsigned char Kernel::initialized = 0;
unsigned char Kernel::keyboardVectorChanged[1] = {0};
unsigned char Kernel::keyboardBufferOverflow[1] = {0};
unsigned char Kernel::restarting = 0;
uint16 Kernel::numPhantoms = 0;
uint16 Kernel::searchingRef = 0;
uint16 Kernel::searchingProcessType = 6;
unsigned char Kernel::keyboardBufferHead[2] = {0, 0};
unsigned char Kernel::keyboardBufferTail[2] = {0, 0};
uint16 *Kernel::priorityCount = 0;
uint32 Kernel::theCurrentTick = 0;
unsigned char Kernel::currentPriority = 1;
unsigned char Kernel::abortDoProcesses = 0;
uint16 Kernel::currentPolledIntPid = 0;
unsigned char Kernel::origKeyboardProt[4] = {0, 0, 0, 0};
unsigned char Kernel::origKeyboardReal[4] = {0, 0, 0, 0};
char **Kernel::idStringList = 0;
uint16 Kernel::pitDivisor = 0;
uint32 Kernel::pitPeriod = 0;
IntList Kernel::realTimeList = IntList();
unsigned char Kernel::interruptDebug = 0;
uint16 Kernel::hertz = 0;
uint16 Kernel::totalSafe = 0;
uint16 Kernel::totalNonSafe = 0;
uint16 Kernel::interruptStackSegment = 0;
uint16 Kernel::interruptStackOffset = 0;
#if defined(__TURBOC__) && defined(REPLAY)
uint16 Kernel::interruptStackSize = 0x1800;	// the sound hooks write the recording from here too
#else
uint16 Kernel::interruptStackSize = 0x960;
#endif
uint16 Kernel::exceptionStackSegment = 0;
uint16 Kernel::exceptionStackOffset = 0;
uint16 Kernel::exceptionStackSize = 0x960;
uint16 Kernel::oldIntStackSeg = 0;
uint16 Kernel::oldIntStackOff = 0;
uint16 Kernel::oldExceptionStackSeg = 0;
uint16 Kernel::oldExceptionStackOff = 0;
uint16 Kernel::currentInterruptPid = 0;
uint16 Kernel::currentExceptionPid = 0;
unsigned char Kernel::inInterrupt = 0;
unsigned char Kernel::interruptPending = 0;
unsigned char Kernel::easyAtomicFlag = 0;
unsigned char Kernel::intStatusChanged = 0;
unsigned char Kernel::realTimeEnabled = 0;
unsigned char Kernel::timerVectorChanged = 0;
unsigned char Kernel::wantRealTime = 0;
unsigned char Kernel::reentrancyFlag = 0;
unsigned char Kernel::reentrantException = 0;
unsigned char Kernel::processBlank = 0;
unsigned char *Kernel::inDosPtr = 0;
PIHANDLER Kernel::origProt = 0;
uint32 Kernel::origReal = 0;
REGS_BINT *Kernel::borlandInterruptRegsPtr = 0;
REGS_BINT *Kernel::borlandExceptionRegsPtr = 0;
unsigned char *Kernel::quickRefProcessArray = 0;
unsigned char *Kernel::quickProcessTypeArray = 0;
uint32 *Kernel::accumulatorTable = 0;
unsigned char Kernel::magicNumberEnd = 0xec;
unsigned char Kernel::magicNumberTerminator = 0xee;
#ifdef HOOKED
uint32 Kernel::rpRan = 0;	// the clock's ticks rpPump has run
#endif
#if defined(__TURBOC__) && defined(REPLAY)
// The replay build's PIT handler (HOOKGAME.H): it counts the interrupt, the clock GAME_TIME reads,
// and leaves the timer's work to rpPump.
volatile uint32 u8RpClock = 0;
static void interrupt rpTickHandler(REGS_BINT)
{
	u8RpClock++;
	sendEoi(0);
}
#endif

void initKernel(void)
{
	Kernel::init();
}

void uninitKernel(void)
{
	Kernel::uninit();
}

void Kernel::init(void)
{
	uint16 es;
	uint16 bx;
	unsigned short para;
	unsigned short sel;
	uint32 linear;
	uint16 seg;
	uint16 offset;
	BiosTimer *timer;
	REGS16 regs;

	if (initialized)
		halt(__FILE__, 261);	// __LINE__
	initialized = 1;
	initMemory();
	hertz = 0;
	if (DosAllocRealSeg(interruptStackSize, &para, &sel))
		halt(__FILE__, 283);	// __LINE__
	interruptStackSegment = sel;
	if (DosAllocRealSeg(exceptionStackSize, &para, &sel))
		halt(__FILE__, 288);	// __LINE__
	exceptionStackSegment = sel;

	// Find DOS's InDOS flag.
	memset(&regs, 0, sizeof(regs));
	regs.ax = 0x3400;
	DosRealIntr(0x21, &regs, 0L, 0);
	INTS_ON;
	es = regs.es;
	bx = regs.bx;
	linear = (es << 4) + bx;
	offset = linear & 0xf;
	seg = linear >> 4;
	DosMapRealSeg(seg, 16L, &sel);
	inDosPtr = (unsigned char *)MK_FP(sel, offset);

	disableInterrupt(0);
	seizeRealTimeVector();
	stdIntHandler = new StdIntHandler;
	timer = new BiosTimer;
	timer->setTimerVector(origReal, origProt);
	timer->connectToRealTime(1);
	new SystemTimer;
}

void Kernel::uninit(void)
{
	if (initialized) {
		initialized = 0;
		disableRealTimeInterrupts();
		releaseRealTimeVector();
		setPitPeriod(54920L);
		enableInterrupt(0);
		freeMemory();
	}
}

void Kernel::error(void)
{
	if (initialized) {
		disableRealTimeInterrupts();
		releaseRealTimeVector();
		setPitPeriod(54920L);
		enableInterrupt(0);
	}
}

void Kernel::doProcesses(void)
{
	Process *p;
	unsigned char priority;
	int16 size;
	REGS_BINT regs;

	processing = 1;
	memset(&regs, 0, sizeof(regs));
	size = sizeof(regs);
	for (currentProcess = 0; currentProcess < maxProcesses; currentProcess++) {
		p = processList[currentProcess];
		if (isProcess(p)) {
			if (!p->isPhantom()) {
				if (p->isSkipped())
					p->flags &= ~PROC_SKIP;
				else if (!p->dependList.isAllocated()) {
					if (!p->isSuspended()) {
						if (p->isLinearProcess()) {
							if (!p->isLinearExecutor())
								halt(__FILE__, 536);	// __LINE__
						}
						priority = p->getPriority();
						if (p->isDaemon() || priority == currentPriority || priority == 31)
							p->process();
					}
				}
			}
		}
#ifdef HOOKED
		rpPump();
#endif
		if (interruptPending && realTimeEnabled) {
			INTS_SAVE_OFF;
#ifdef __TURBOC__
			asm xor ax, ax
			asm mov es, ax
#else
			_ES = 0;
#endif
			processBlank = 1;
			realTimeInterruptHandler(regs);
#ifdef __TURBOC__
			asm add sp, size	// the caller of an interrupt function drops its frame
#endif
			processBlank = 0;
			INTS_RESTORE;
		}
		freePhantoms();
		if (abortDoProcesses) {
			abortDoProcesses = 0;
			break;
		}
	}
	if (priorityCount[currentPriority] == 0)
		calculateProcessPriority();
	reconfigureCheck();
	processing = 0;
}

void Kernel::calculateProcessPriority(void)
{
	unsigned char highest = 1;
	uint16 i;
	Process *p;

	for (i = 0; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p)) {
			if (p->getPriority() > highest && p->getPriority() != 31)
				highest = p->getPriority();
		}
	}
	setCurrentPriority(highest);
	abortDoProcesses = 0;
}

void Kernel::reconfigureCheck(void)
{
	uint16 i;

	if (reconfigureCounter != 0xffff) {
		reconfigureCounter--;
		if (reconfigureCounter == 0) {
			for (i = maxProcesses - 1; i >= 100; i--)
				if (isProcess(processList[i]))
					break;
			if (i == 99 && totalProcesses + 30 < 100) {
				reconfigureShrink(100);
				return;
			}
			if (maxProcesses - 20 > i && totalProcesses + 30 < maxProcesses - 20) {
				reconfigureShrink(maxProcesses - 20);
				return;
			}
			reconfigureCounter = 150;
		}
	}
}

void Kernel::reconfigureShrink(unsigned short newMax)
{
	uint16 i;
	Process **newList;
	Process **oldList;
	uint16 *newSize;
	uint16 *oldSize;
	char **newIds;
	char **oldIds;

	newSize = new uint16[newMax];
	newList = new Process *[newMax];
	newIds = new char *[newMax];
	if (!newList || !newSize || !newIds)
		halt(__FILE__, 727);	// __LINE__
	for (i = 0; i < newMax; i++) {
		newList[i] = processList[i];
		newSize[i] = processSize[i];
		newIds[i] = idStringList[i];
	}
	oldList = processList;
	oldSize = processSize;
	oldIds = idStringList;
	INTS_SAVE_OFF;
	processList = newList;
	processSize = newSize;
	idStringList = newIds;
	maxProcesses = newMax;
	if (newMax != 100)
		reconfigureCounter = 150;
	else
		reconfigureCounter = 0xffff;
	INTS_RESTORE;
	delete oldList;
	delete oldSize;
	delete oldIds;
}

unsigned char Kernel::reconfigureExpand(void)
{
	uint16 i;
	uint16 newMax = maxProcesses + 30;
	Process **newList;
	Process **oldList;
	uint16 *newSize;
	uint16 *oldSize;
	char **newIds;
	char **oldIds;

	if (!expandOnDemand)
		halt(__FILE__, 786);	// __LINE__
	if (newMax > 1023)
		halt(__FILE__, 790);	// __LINE__
	newList = new Process *[newMax];
	newSize = new uint16[newMax];
	newIds = new char *[newMax];
	if (!newList || !newSize || !newIds)
		halt(__FILE__, 803);	// __LINE__
	memset(newIds, 0, newMax * sizeof(char *));
	for (i = 0; i < maxProcesses; i++) {
		newList[i] = processList[i];
		newSize[i] = processSize[i];
		newIds[i] = idStringList[i];
	}
	for (i = maxProcesses; i < newMax; i++) {
		newList[i] = 0;
		newSize[i] = 0;
		newIds[i] = 0;
	}
	oldList = processList;
	oldSize = processSize;
	oldIds = idStringList;
	INTS_SAVE_OFF;
	processList = newList;
	processSize = newSize;
	idStringList = newIds;
	maxProcesses += 30;
	reconfigureCounter = 150;
	INTS_RESTORE;
	delete oldList;
	delete oldSize;
	delete oldIds;
	return 1;
}

int16 Kernel::getNumProcesses(unsigned short ref, ProcessType type)
{
	uint16 i;
	int16 count;
	Process *p;

	i = 0;
	count = 0;
	for (; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && p->ref == ref && (type == PT_ANY || p->processType == type) && !p->isPhantom())
			count++;
	}
	return count;
}

int16 Kernel::getNumLinearProcesses(unsigned short ref, ProcessType type)
{
	uint16 i;
	int16 count;
	Process *p;

	i = 0;
	count = 0;
	for (; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && p->ref == ref && (type == PT_ANY || p->processType == type) && !p->isPhantom())
			count++;
	}
	return count;
}

int16 Kernel::getOpenSlot(void)
{
	uint16 i;
	Process **slot;

	do {
		slot = processList;
		for (i = 0; i < maxProcesses; i++)
			if (!isProcess(*slot++))
				return i;
	} while (reconfigureExpand());
	return -1;
}

uint16 Kernel::spawn(Process *p)
{
	uint16 slot;

	if (!initialized)
		halt(__FILE__, 920);	// __LINE__
	if (!isProcess(p))
		halt(__FILE__, 923);	// __LINE__
	slot = getOpenSlot();
	processList[slot] = p;
	p->setPid(slot);
	setProcessSize(slot, currentProcessSize);
	currentProcessSize = 0;
	totalProcesses++;
	idStringList[slot] = "Default";
	return slot;
}

Process *Kernel::getProcess(unsigned short pid)
{
	Process *p;

	if (pid == 0)
		return 0;
	if (pid >= maxProcesses)
		return 0;
	p = processList[pid];
	if (!isProcess(p))
		return 0;
	if (p->isPhantom())
		;
	return p;
}

void Kernel::resetRef(unsigned short ref, ProcessType type)
{
	killProcess(ref, type, PriorityClass(0x21));
}

void Kernel::killProcess(unsigned short ref, ProcessType type, PriorityClass priorities)
{
	Process *p;
	uint16 i;

	if (!priorities.isValid())
		halt(__FILE__, 1005);	// __LINE__
	if (isProcessRefActive(ref)) {
		for (i = 3; i < maxProcesses; i++) {
			p = processList[i];
			if (isProcess(p) && (ref == 0 || p->ref == ref) && (type == PT_ANY || p->processType == type)
					&& !p->isDaemon() && !p->isTerminated() && priorities.contains(p->getPriority()))
				p->fail(0);
		}
	}
}

// The process types to kill follow priorities, ended by PT_END.
void Kernel::killProcessSpecifiedPTypes(unsigned short ref, PriorityClass priorities, ...)
{
	ProcessType type;
	Process *p;
	uint16 i;
	uint16 j;
	uint16 count;
	va_list ap;
	unsigned short arg;
	unsigned short types[10];

	if (!priorities.isValid())
		halt(__FILE__, 1045);	// __LINE__
	va_start(ap, priorities);
	for (count = 0; count < 10; count++) {
		arg = VA_SMALL(unsigned short, ap);
		types[count] = arg;
		if (arg == PT_END)
			break;
	}
	if (count == 10)
		halt(__FILE__, 1062);	// __LINE__
	if (isProcessRefActive(ref)) {
		for (i = 3; i < maxProcesses; i++) {
			p = processList[i];
			if (isProcess(p) && p->ref == ref && !p->isDaemon() && !p->isTerminated()
					&& priorities.contains(p->getPriority())) {
				type = p->processType;
				for (j = 0; j < count; j++)
					if (types[j] == type) {
						p->fail(0);
						break;
					}
			}
		}
	}
}

void Kernel::killProcessNonSpecifiedPTypes(unsigned short ref, PriorityClass priorities, ...)
{
	ProcessType type;
	Process *p;
	uint16 i;
	uint16 j;
	uint16 count;
	va_list ap;
	unsigned short arg;
	unsigned short types[10];

	if (!priorities.isValid())
		halt(__FILE__, 1112);	// __LINE__
	va_start(ap, priorities);
	for (count = 0; count < 10; count++) {
		arg = VA_SMALL(unsigned short, ap);
		types[count] = arg;
		if (arg == PT_END)
			break;
	}
	if (count == 10)
		halt(__FILE__, 1129);	// __LINE__
	if (isProcessRefActive(ref)) {
		for (i = 3; i < maxProcesses; i++) {
			p = processList[i];
			if (isProcess(p) && p->ref == ref && !p->isDaemon() && !p->isTerminated()
					&& priorities.contains(p->getPriority())) {
				type = p->processType;
				for (j = 0; j < count; j++)
					if (types[j] == type)
						break;
				if (j == count)
					p->fail(0);
			}
		}
	}
}

void Kernel::restart(void)
{
	Process *p;
	ProcessInterrupt *pi;
	uint16 i;

	restarting = 1;
	for (i = 3; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p)) {
			if (p->isTerminated() && !p->isPhantom())
				halt(__FILE__, 1183);	// __LINE__
			if (p->isInterrupt()) {
				pi = (ProcessInterrupt *)p;
				if (pi->intFlags & 8)
					pi->interruptHandler(8, 0);
			}
			if (!p->isDaemon() && !p->isTerminated())
				p->fail(0);
		}
	}
	restarting = 0;
}

void Kernel::addDepElement(unsigned short pid, unsigned short element)
{
	PidEntry entry(element);
	Process *p;

	if (pid && element) {
		p = getProcess(pid);
		p->dependList.appendToList(element);
		if (entry.isPid()) {
			getProcess(element)->setActiveDep(pid);
			p->setPassiveDep(element);
		}
	}
}

Process *Kernel::findValidProcess(unsigned short ref, ProcessType type)
{
	Process *p;

	searchingRef = ref;
	searchingProcessType = type;
	for (currentScanSlot = 3; currentScanSlot < maxProcesses; currentScanSlot++) {
		p = processList[currentScanSlot];
		if (isProcess(p) && (ref == 0 || p->ref == ref) && (type == PT_ANY || p->processType == type)
				&& !p->isPhantom()) {
			currentScanSlot++;
			return p;
		}
	}
	return 0;
}

Process *Kernel::findNextValidProcess(void)
{
	Process *p;
	unsigned short ref = searchingRef;
	ProcessType type = (ProcessType)searchingProcessType;

	if (currentScanSlot >= maxProcesses)
		return 0;
	for (; currentScanSlot < maxProcesses; currentScanSlot++) {
		p = processList[currentScanSlot];
		if (isProcess(p) && (ref == 0 || p->ref == ref) && (type == PT_ANY || p->processType == type)
				&& !p->isPhantom()) {
			currentScanSlot++;
			return p;
		}
	}
	return 0;
}

Process *Kernel::getLinearExecutor(unsigned short ref, ProcessType type)
{
	uint16 i;
	Process *p;

	if (type < 0xf0 || type > 0xf7 || isProcessTypeActive(ref, type)) {
		for (i = 3; i < maxProcesses; i++) {
			p = processList[i];
			if (isProcess(p) && p->ref == ref && p->processType == type && p->isLinearExecutor()
					&& !p->isPhantom()) {
				currentLinearScanPid = i;
				return p;
			}
		}
	}
	currentLinearScanPid = maxProcesses;
	return 0;
}

// The next process in the chain waits on the current one.
Process *Kernel::getNextLinear(void)
{
	Process *p;
	uint16 i;
	unsigned short ref;
	ProcessType type;
	uint16 j;
	uint16 last;

	if (currentLinearScanPid == maxProcesses)
		return 0;
	p = processList[currentLinearScanPid];
	ref = p->ref;
	type = p->processType;
	for (i = 3; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && p->isLinearProcess() && p->ref == ref && p->processType == type
				&& !p->isPhantom() && p->dependList.isAllocated()) {
			last = p->dependList.count - 1;
			for (j = 0; j < last; j++)
				if (p->dependList.getMember(j) == currentLinearScanPid) {
					currentLinearScanPid = i;
					return p;
				}
		}
	}
	currentLinearScanPid = maxProcesses;
	return 0;
}

void Kernel::setCurrentLinearScanPid(unsigned short pid)
{
	Process *p = getProcess(pid);

	if (!p->isLinearProcess())
		halt(__FILE__, 1369);	// __LINE__
	currentLinearScanPid = pid;
}

uint16 Kernel::getCurrentProcess(void)
{
	Process *p;

	if (currentProcess >= maxProcesses)
		return 0;
	p = processList[currentProcess];
	if (!isProcess(p) || p->isPhantom())
		return 0;
	return currentProcess;
}

void Kernel::appendLinearProcess(Process *p)
{
	Process *last;
	Process *next;

	if (!p->isLinearProcess())
		halt(__FILE__, 1395);	// __LINE__
	last = getLinearExecutor(p->ref, p->processType);
	if (!last) {
		p->setLinearExecutor();
		return;
	}
	for (next = getNextLinear(); next; next = getNextLinear())
		last = next;
	last->setActiveDep(p->pid);
	p->setPassiveDep(last->pid);
	p->dependList.addToList(last->pid);
}

void Kernel::makeInvalid(unsigned short pid)
{
	Process *p = getProcess(pid);
	unsigned short ref = processList[pid]->ref;
	ProcessType type = processList[pid]->processType;

	priorityCount[p->getPriority()]--;
	if (p->isF10_4()) {
		remove(pid);
		free(p);
	} else
		p->setPhantom();
	totalProcesses--;
	if (ref)
		checkProcessRefActive(ref);
	if (ref && type >= 0xf0 && type <= 0xf7)
		checkProcessTypeActive(ref, type);
}

void Kernel::remove(unsigned short pid)
{
	processList[pid] = 0;
	processSize[pid] = 0;
	idStringList[pid] = 0;
}

void Kernel::setCurrentPriority(unsigned char priority)
{
	if (currentPriority != priority) {
		currentPriority = priority;
		abortDoProcesses = 1;
	}
}

void Kernel::checkSynchronization(Process *p)
{
	if (shouldSynchronize(p))
		p->flags |= PROC_SKIP;
}

// A process spawned ahead of the scan this cycle waits for the next one.
unsigned char Kernel::shouldSynchronize(Process *p)
{
	if (processing && p->pid > currentProcess)
		return 1;
	return 0;
}

void Kernel::sendMessage(Message message, MessageAddress address, MessageGroup group, unsigned short from, int32 data)
{
	uint16 i;
	Process *p;

	for (i = 0; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && (address == 0 || (p->messageGroups & group)))
			p->receiveMessage(message, from, data);
	}
}

void Kernel::setCurrentProcessSize(unsigned short size)
{
	if (currentProcessSize)
		halt(__FILE__, 1524);	// __LINE__
	currentProcessSize = size;
}

void Kernel::initMemory(void)
{
	processList = new Process *[maxProcesses];
	processSize = new uint16[maxProcesses];
	priorityCount = new uint16[32];
	if (!processList || !processSize || !priorityCount)
		halt(__FILE__, 1543);	// __LINE__
	memset(processList, 0, maxProcesses * sizeof(Process *));
	memset(processSize, 0, maxProcesses * sizeof(uint16));
	memset(priorityCount, 0, 32 * sizeof(uint16));
	quickRefProcessArray = new unsigned char[1152];
	if (!quickRefProcessArray)
		halt(__FILE__, 1554);	// __LINE__
	memset(quickRefProcessArray, 0, 1152);
	quickProcessTypeArray = new unsigned char[9216];
	if (!quickProcessTypeArray)
		halt(__FILE__, 1565);	// __LINE__
	memset(quickProcessTypeArray, 0, 9216);
	accumulatorTable = new uint32[4096];
	if (!accumulatorTable)
		halt(__FILE__, 1576);	// __LINE__
	clrAccumulator();
	idStringList = new char *[maxProcesses];
	if (!idStringList)
		halt(__FILE__, 1587);	// __LINE__
	memset(idStringList, 0, maxProcesses * sizeof(char *));
}

void Kernel::freeProcesses(void)
{
	uint16 i;
	Process *p;

	for (i = 0; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && !p->isPhantom() && !p->isDaemon()) {
			p->freeMemory();
			if (p->allocations)
				halt(__FILE__, 1610);	// __LINE__
			free(p);
			processList[i] = 0;
		}
	}
}

void Kernel::freeDaemons(void)
{
	uint16 i;
	Process *p;

	for (i = 0; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && p->isDaemon() && !p->isPhantom()) {
			p->freeMemory();
			if (p->allocations)
				halt(__FILE__, 1638);	// __LINE__
			free(p);
			processList[i] = 0;
		}
	}
}

void Kernel::freePhantoms(void)
{
	uint16 i;
	Process *p;

	if (numPhantoms) {
		for (i = 3; i < maxProcesses && numPhantoms; i++) {
			p = processList[i];
			if (isProcess(p) && p->isPhantom()) {
				if (p->allocations)
					halt(__FILE__, 1668);	// __LINE__
				remove(i);
				free(p);
				numPhantoms--;
			}
		}
	}
}

void Kernel::freeMemory(void)
{
	if (realTimeEnabled)
		halt(__FILE__, 1707);	// __LINE__
	freeProcesses();
	freeDaemons();
	freePhantoms();
	free(processList);
	free(processSize);
	free(priorityCount);
	processList = 0;
	processSize = 0;
	priorityCount = 0;
	if (realTimeList.isAllocated())
		realTimeList.clear();
	free(quickRefProcessArray);
	quickRefProcessArray = 0;
	free(quickProcessTypeArray);
	quickProcessTypeArray = 0;
	free(accumulatorTable);
	accumulatorTable = 0;
	free(idStringList);
	idStringList = 0;
}

void Kernel::load(char *name)
{
	uint16 i;
	int16 record = 0;
	uint16 offset;
	Process *p;
	FileSpec spec("", name, "kernel", "dat");

	if (inInterrupt || !initialized)
		halt(__FILE__, 1770);	// __LINE__
	if (spec.exists()) {
		unsigned char *savedInDos;
		uint16 savedIntSeg;
		uint16 savedIntOff;
		uint16 savedExcSeg;
		uint16 savedExcOff;
		PIHANDLER savedProt;
		uint32 savedReal;
		Process *timer;
		unsigned char found;

#ifndef __TURBOC__
		port_check_save(spec);
#endif
		disableRealTimeInterrupts();
		setPitDivisor(0);
		releaseRealTimeVector();
		enableInterrupt(0);
		freeMemory();
		FlexFile file(spec, ReadOnly, -1);
		record++;

		// The kernel's statics come back in one record; keep what belongs
		// to this session.
		savedInDos = inDosPtr;
		savedIntSeg = interruptStackSegment;
		savedIntOff = interruptStackOffset;
		savedExcSeg = exceptionStackSegment;
		savedExcOff = exceptionStackOffset;
		savedProt = origProt;
		savedReal = origReal;
#ifdef __TURBOC__
		file.readRecord(record++, &processList);
#else
		port_load_statics(file, record++);
#endif
		inDosPtr = savedInDos;
		interruptStackSegment = savedIntSeg;
		interruptStackOffset = savedIntOff;
		exceptionStackSegment = savedExcSeg;
		exceptionStackOffset = savedExcOff;
		origProt = savedProt;
		origReal = savedReal;

		initMemory();
		file.seekRecord(record++);
		realTimeList.load(&file);
		file.readRecord(record++, processSize);
		file.readRecord(record++, quickRefProcessArray);
		file.readRecord(record++, quickProcessTypeArray);
		file.readRecord(record++, priorityCount);
#ifdef __TURBOC__
		file.readRecord(record++, idStringList);
		for (i = 0; i < maxProcesses; i++) {
			offset = FP_OFF(idStringList[i]);
			if (offset)
				idStringList[i] = (char *)MK_FP(_DS, offset);
		}
#endif

		record = 10;
		for (i = 0; i < maxProcesses; i++) {
			if (processSize[i] == 0) {
				record += 2;
				continue;
			}
#ifdef __TURBOC__
			processList[i] = (Process *)operator new(processSize[i]);
			p = processList[i];
			if (!p)
				halt(__FILE__, 1930);	// __LINE__
			file.readRecord(record++, p, processSize[i]);
			file.seekRecord(record++);
			p->load(&file);
#else
			p = processList[i] = port_load_process(file, record++, processSize[i]);
			file.seekRecord(record);
			p->load(&file);
			port_load_extra(file, record++, p);
#endif
		}
#ifndef __TURBOC__
		port_load_names(file, 7);
#endif
		for (i = 0; i < maxProcesses; i++)
			if (processList[i])
				processList[i]->postLoad();

		found = 0;
		for (i = 0; i < maxProcesses; i++) {
			timer = processList[i];
			if (isProcess(timer) && timer->processType == 3) {
				if (found)
					halt(__FILE__, 1963);	// __LINE__
				found = 1;
				((BiosTimer *)timer)->setTimerVector(origReal, origProt);
			}
		}
		disableInterrupt(0);
		seizeRealTimeVector();
		setPitDivisor(pitDivisor);
		realTimeOn();
		if (magicNumberEnd != 0xed)
			halt(__FILE__, 1989);	// __LINE__
		magicNumberEnd = 0xec;
		if (magicNumberTerminator == 0xef)
			halt(__FILE__, 1994);	// __LINE__
		magicNumberTerminator = 0xee;
	} else
		restart();
}

void Kernel::save(char *name)
{
	uint16 i;
	int16 record = 0;
	FlexFile file;
	FileSpec spec("", name, "kernel", "dat");
	char id[30] = "Kernel Ver. 1.00 - T. Zurovec";
	uint16 defines = 0;
	Index index;
	Process *p;
	char buffer[100];

	if (inInterrupt || !initialized)
		halt(__FILE__, 2026);	// __LINE__
	for (i = 0; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && !p->isPhantom() && !p->isSaved())
			p->fail(0);
	}
	freePhantoms();
	realTimeOff();
	setPitDivisor(0);
	releaseRealTimeVector();
	enableInterrupt(0);
	magicNumberEnd = 0xed;
	magicNumberTerminator = 0xef;
	file.create(spec, maxProcesses * 2 + 10);

	// The build options the kernel was compiled with.
	defines |= 0x002;
	defines |= 0x004;
	defines |= 0x008;
	defines |= 0x010;
	defines |= 0x020;
	defines |= 0x040;
	defines |= 0x100;
	defines |= 0x200;
	defines |= 0x400;
	defines |= 0x800;
	sprintf(buffer, "Defines=%x Id=%s", defines, id);
	file.writeRecord(record++, buffer, strlen(buffer) + 1);

#ifdef __TURBOC__
	file.writeRecord(record++, &processList, 157);
#else
	port_save_statics(file, record++);
#endif
	file.getIndex(record, index);
	file.seek(0, FromEnd);
	index.offset = file.size();
	realTimeList.save(&file);
	index.size = file.size() - index.offset;
	file.setIndex(record++, index);
#ifdef __TURBOC__
	file.writeRecord(record++, processSize, maxProcesses * 2);
#else
	port_save_sizes(file, record++);
#endif
	file.writeRecord(record++, quickRefProcessArray, 1152);
	file.writeRecord(record++, quickProcessTypeArray, 9216);
	file.writeRecord(record++, priorityCount, 64);
#ifdef __TURBOC__
	file.writeRecord(record++, idStringList, maxProcesses * 4);
#else
	port_save_names(file, record++);
#endif

	record = 10;
	for (i = 0; i < maxProcesses; i++) {
		p = processList[i];
		if (isProcess(p) && p->isSaved()) {
#ifdef __TURBOC__
			file.writeRecord(record++, p, processSize[i]);
#else
			port_save_process(file, record++, p);
#endif
			file.getIndex(record, index);
			file.seek(0, FromEnd);
			index.offset = file.size();
			p->save(&file);
#ifndef __TURBOC__
			port_save_extra(file, p);
#endif
			index.size = file.size() - index.offset;
			file.setIndex(record++, index);
		} else
			record += 2;
	}
	magicNumberEnd = 0xec;
	magicNumberTerminator = 0xee;
	disableInterrupt(0);
	seizeRealTimeVector();
	setPitDivisor(pitDivisor);
	realTimeOn();
}

#if defined(__TURBOC__) && defined(REPLAY)
static uint16 rpDivisor = 0;	// the PIT's, for RPFILM.C
#endif

void Kernel::setPitDivisor(unsigned short divisor)
{
#if defined(__TURBOC__) && defined(REPLAY)
	rpDivisor = divisor;
#endif
	INTS_SAVE_OFF;
#ifdef __TURBOC__
	asm mov al, 0x36
	asm out 0x43, al
	asm mov ax, divisor
	asm out 0x40, al
	asm mov al, ah
	asm nop
	asm out 0x40, al
#else
	outportb(0x43, 0x36);
	outportb(0x40, divisor & 0xFF);
	outportb(0x40, divisor >> 8);
#endif
	INTS_RESTORE;
}

void Kernel::setPitPeriod(uint32 microseconds)
{
	INTS_SAVE_OFF;
	hertz = 1000000L / microseconds;
	pitPeriod = microseconds;
	if (microseconds <= 54920L)
		microseconds = microseconds * 10000 / 8380;
	else
		halt(__FILE__, 2293);	// __LINE__
	pitDivisor = microseconds;
	setPitDivisor(microseconds);
	INTS_RESTORE;
}

void Kernel::realTimeExecutor(void)
{
	ProcessRealTime *p;
	uint32 flags;
	uint16 pid;
	unsigned char inDos;
	unsigned char runAll;
	unsigned char savedFlag;
	uint16 savedIndex;
	uint16 savedLast;
	uint16 savedCurrent;

	runAll = 1;
	if (interruptDebug) {
		Process *current;
		uint16 currentPid;

		if (processBlank)
			PutPixel(GlobalVport::main_screen, 2, 0, ((int32)rand() << 8) / 32768L);
		else
			PutPixel(GlobalVport::main_screen, 0, 0, ((int32)rand() << 8) / 32768L);
		currentPid = getCurrentProcess();
		if (currentPid) {
			current = getProcess(currentPid);
			charGen.makeString(0, 2, "PT=%x - %s ", current->processType, idStringList[currentPid]);
		}
	}
	if (reentrantException)
		runAll = 0;
	else if (totalNonSafe) {
		inDos = *inDosPtr ? 1 : 0;
		if (interruptPending) {
			if (processBlank) {
				if (inDos)
					goto done;
				interruptPending = 0;
			} else if (inDos || processing) {
				if (!totalSafe)
					goto done;
				runAll = 0;
			} else
				interruptPending = 0;
		} else if (inDos || processing) {
			interruptPending = 1;
			if (!totalSafe)
				goto done;
			runAll = 0;
		}
	}
	if (reentrantException) {
		savedFlag = realTimeList.changed;
		savedIndex = realTimeList.current;
		savedLast = realTimeList.last;
	}
	realTimeList.last = realTimeList.count;
	if (realTimeList.last) {
		realTimeList.last--;
		for (realTimeList.current = 0; realTimeList.current < realTimeList.last; realTimeList.current++) {
			pid = realTimeList.getMember(realTimeList.current);
			p = (ProcessRealTime *)getProcess(pid);
			flags = p->intFlags;
			if (flags & 2) {
				if (reentrantException) {
					if (p->isSafeInterrupt()) {
						currentExceptionPid = pid;
						p->realTimeCycle();
						currentExceptionPid = 0;
					}
				} else if (processBlank) {
					if ((p->getPriority() == currentPriority || p->getPriority() == 31) && !p->isSafeInterrupt()) {
						savedCurrent = currentProcess;
						currentProcess = pid;
						currentInterruptPid = pid;
						p->realTimeCycle();
						currentInterruptPid = 0;
						currentProcess = savedCurrent;
					}
				} else if (p->isSafeInterrupt()) {
					INTS_SAVE_OFF;
					currentInterruptPid = pid;
					p->realTimeCycle();
					currentInterruptPid = 0;
					INTS_RESTORE;
				} else if (runAll && (p->getPriority() == currentPriority || p->getPriority() == 31)) {
					savedCurrent = currentProcess;
					currentProcess = pid;
					currentInterruptPid = pid;
					p->realTimeCycle();
					currentInterruptPid = 0;
					currentProcess = savedCurrent;
				}
			}
		}
	} else
		halt(__FILE__, 2507);	// __LINE__
	if (reentrantException) {
		realTimeList.changed = savedFlag;
		realTimeList.current = savedIndex;
		realTimeList.last = savedLast;
	}
done:
	;
}

unsigned char Kernel::isRealInterrupt(void)
{
	if (!inInterrupt)
		halt(__FILE__, 2526);	// __LINE__
	if (reentrantException) {
		if (DosIsRealIntr(borlandExceptionRegsPtr))
			return 1;
	} else if (DosIsRealIntr(borlandInterruptRegsPtr))
		return 1;
	return 0;
}

REGS_BINT *Kernel::getRegsStructure(void)
{
	if (reentrantException)
		return borlandExceptionRegsPtr;
	return borlandInterruptRegsPtr;
}

void Kernel::addToRealTime(unsigned short pid, unsigned char start)
{
	ProcessRealTime *p = (ProcessRealTime *)processList[pid];

	if (!p->isInterrupt() || !p->isRealTime())
		halt(__FILE__, 2593);	// __LINE__
	realTimeOff();
	p->flags |= PROC_ONREALTIME;
	if (p->isSafeInterrupt())
		totalSafe++;
	else
		totalNonSafe++;
	realTimeList.addToList(pid);
	calculateTimerRate();
	if (easyAtomicFlag) {
		realTimeOn();
		return;
	}
	if (start)
		enableRealTimeInterrupts();
}

void Kernel::removeFromRealTime(unsigned short pid)
{
	ProcessRealTime *p = (ProcessRealTime *)processList[pid];

	realTimeOff();
	if (p->isSafeInterrupt())
		totalSafe--;
	else {
		totalNonSafe--;
		if (totalNonSafe == 0)
			interruptPending = 0;
	}
	realTimeList.removeFromList(pid);
	if (realTimeList.isAllocated()) {
		calculateTimerRate();
		realTimeOn();
		return;
	}
	interruptPending = 0;
	disableRealTimeInterrupts();
}

void Kernel::seizeRealTimeVector(void)
{
	if (timerVectorChanged) {
		halt(__FILE__, 2671);	// __LINE__
		return;
	}
#if defined(__TURBOC__) && defined(REPLAY)
	Spanky::dosSetPassToProtVec(8, rpTickHandler, &origProt, &origReal);
#else
	Spanky::dosSetPassToProtVec(8, realTimeInterruptHandler, &origProt, &origReal);
#endif
	timerVectorChanged = 1;
}

void Kernel::releaseRealTimeVector(void)
{
	PIHANDLER prot;
	REALPTR real;

	if (timerVectorChanged) {
		Spanky::dosSetRealProtVec(8, origProt, origReal, &prot, &real);
		timerVectorChanged = 0;
	}
}

void Kernel::enableRealTimeInterrupts(void)
{
	if (inInterrupt) {
		wantRealTime = 1;
		intStatusChanged = 1;
		return;
	}
	if (realTimeList.isAllocated()) {
		INTS_SAVE_OFF;
		realTimeEnabled = 1;
		enableInterrupt(0);
		INTS_RESTORE;
	}
}

void Kernel::disableRealTimeInterrupts(void)
{
	if (inInterrupt) {
		wantRealTime = 0;
		intStatusChanged = 1;
		return;
	}
	INTS_SAVE_OFF;
	disableInterrupt(0);
	realTimeEnabled = 0;
	INTS_RESTORE;
}

// The PIT runs at the rate of the most frequent real-time process.
void Kernel::calculateTimerRate(void)
{
	uint16 pid;
	ProcessRealTime *p;
	uint16 i;
	uint16 last;
	uint32 period;
	uint32 shortest;

	INTS_SAVE_OFF;
	if (realTimeList.isAllocated()) {
		last = realTimeList.count - 1;
		for (i = 0, shortest = 1000000L; i < last; i++) {
			pid = realTimeList.getMember(i);
			p = (ProcessRealTime *)getProcess(pid);
			if ((period = p->period) < shortest)
				shortest = period;
		}
		setPitPeriod(shortest);
	}
	INTS_RESTORE;
}

void Kernel::execute(uint32 ticks, void (*idle)(void))
{
	for (;;) {
		theCurrentTick = systemTimer->ticks;
		doProcesses();
		if (idle)
			idle();
		while (theCurrentTick + ticks > systemTimer->ticks)
#ifdef HOOKED
			rpPump();
#else
			;
#endif
	}
}

#ifdef HOOKED
// The timer's work at a fixed point (HOOKGAME.H): each PIT interrupt counted since the last pump
// runs here as the interrupt would have run it, on the interrupt stack and through the same
// executor, which defers the unsafe processes when it comes inside doProcesses. Not from inside
// the handler itself, which a pump in a process it runs could reach: those ticks wait for the
// next pump.
void Kernel::rpPump(void)
{
	uint32 now;
	int16 size;
	REGS_BINT regs;

	now = GAME_TIME();
	if (reentrancyFlag)
		return;
	while (rpRan != now) {
		rpRan++;
		if (!realTimeEnabled) {
#if defined(__TURBOC__) && defined(REPLAY)
			u8RpFilmTick(rpDivisor);
#endif
			continue;
		}
		memset(&regs, 0, sizeof(regs));
		size = sizeof(regs);
		INTS_SAVE_OFF;
#ifdef __TURBOC__
		asm xor ax, ax	// as doProcesses' call: ES no selector that the work could free
		asm mov es, ax
#else
		_ES = 0;
#endif
		realTimeInterruptHandler(regs);
#ifdef __TURBOC__
		asm add sp, size	// the caller of an interrupt function drops its frame
#else
		(void)size;
#endif
		INTS_RESTORE;
#if defined(__TURBOC__) && defined(REPLAY)
		u8RpFilmTick(rpDivisor);
#endif
	}
#if defined(__TURBOC__) && defined(REPLAY)
	u8RpFilmFrame();
#endif
}
#endif

void Kernel::realTimeOn(void)
{
	if (easyAtomicFlag)
		enableInterrupt(0);
}

void Kernel::realTimeOff(void)
{
	easyAtomicFlag = realTimeEnabled;
	if (realTimeEnabled)
		disableInterrupt(0);
}

// Moves onto the kernel's own stack: the exception stack when it interrupts
// itself.
void interrupt Kernel::realTimeInterruptHandler(REGS_BINT regs)
{
	if (reentrancyFlag) {
		reentrantException = 1;
		borlandExceptionRegsPtr = &regs;
		oldExceptionStackSeg = _SS;
		oldExceptionStackOff = _SP;
		_AX = exceptionStackSegment;
		_SS = _AX;
		_SP = exceptionStackSize + exceptionStackOffset;
	} else {
		reentrancyFlag = 1;
		borlandInterruptRegsPtr = &regs;
		oldIntStackSeg = _SS;
		oldIntStackOff = _SP;
		_AX = interruptStackSegment;
		_SS = _AX;
		_SP = interruptStackSize + interruptStackOffset;
	}
	if (processBlank) {
		if (reentrantException)
			sendEoi(0);
	} else
		sendEoi(0);
	interruptHandlerStage2();
	if (reentrantException) {
		reentrantException = 0;
		_SS = oldExceptionStackSeg;
		_SP = oldExceptionStackOff;
		return;
	}
	reentrancyFlag = 0;
	_SS = oldIntStackSeg;
	_SP = oldIntStackOff;
}

void Kernel::interruptHandlerStage2(void)
{
	uint16 safe;

	if (reentrantException) {
		disableInterrupt(0);
		realTimeExecutor();
		enableInterrupt(0);
		borlandExceptionRegsPtr = 0;
		return;
	}
	safe = totalSafe;
	intStatusChanged = 0;
	if (!safe)
		disableInterrupt(0);
	inInterrupt = 1;
	INTS_ON;
#ifdef __TURBOC__
	asm cld
#endif
	realTimeExecutor();
	INTS_OFF;
	inInterrupt = 0;
	borlandInterruptRegsPtr = 0;
	if (intStatusChanged) {
		if (wantRealTime) {
			enableRealTimeInterrupts();
			return;
		}
		disableRealTimeInterrupts();
		return;
	}
	if (!safe)
		enableInterrupt(0);
}

void Kernel::checkIntegrity(void)
{
	uint16 i;

	for (i = 0; i < maxProcesses; i++)
		if (isProcess(processList[i]) && processList[i]->pid != i)
			halt(__FILE__, 3401);	// __LINE__
}

// One bit per item ref: set while a process belongs to it.
void Kernel::setProcessRefActive(unsigned short ref)
{
	unsigned char bits;
	unsigned char bit;
	uint16 index;

	index = ref >> 3;
	bits = quickRefProcessArray[index];
	bit = ref & 7;
	bits |= 1 << bit;
	quickRefProcessArray[index] = bits;
}

void Kernel::clrProcessRefActive(unsigned short ref)
{
	unsigned char bits;
	unsigned char bit;
	uint16 index;

	index = ref >> 3;
	bits = quickRefProcessArray[index];
	bit = ref & 7;
	bits &= ~(1 << bit);
	quickRefProcessArray[index] = bits;
}

void Kernel::checkProcessRefActive(unsigned short ref)
{
	Process *p;

	p = findValidProcess(ref, PT_ANY);
	if (p)
		setProcessRefActive(ref);
	else
		clrProcessRefActive(ref);
}

unsigned char Kernel::isProcessRefActive(unsigned short ref)
{
	unsigned char bits;
	unsigned char bit;

	bits = quickRefProcessArray[ref >> 3];
	bit = ref & 7;
	if (bits & (1 << bit))
		return 1;
	return 0;
}

// One bit per special process type (PT_FIRST and up) for each item ref.
void Kernel::setProcessTypeActive(unsigned short ref, ProcessType type)
{
	unsigned char *p = quickProcessTypeArray + ref;
	int16 bit = type - PT_FIRST;

	bit = 1 << bit;
	*p |= bit;
}

void Kernel::clrProcessTypeActive(unsigned short ref, ProcessType type)
{
	unsigned char *p = quickProcessTypeArray + ref;
	int16 bit = type - PT_FIRST;

	bit = 1 << bit;
	*p &= ~bit;
}

void Kernel::checkProcessTypeActive(unsigned short ref, ProcessType type)
{
	Process *p;

	p = findValidProcess(ref, type);
	if (p)
		setProcessTypeActive(ref, type);
	else
		clrProcessTypeActive(ref, type);
}

unsigned char Kernel::isProcessTypeActive(unsigned short ref, ProcessType type)
{
	unsigned char *p = quickProcessTypeArray + ref;
	int16 bit = type - PT_FIRST;

	bit = 1 << bit;
	if (*p & bit)
		return 1;
	return 0;
}

void Kernel::clrAccumulator(void)
{
	memset(accumulatorTable, 0, 16384);
}

// Counts how often each process type runs.
void Kernel::checkAccumulator(void)
{
	uint16 pid = getCurrentProcess();

	if (pid) {
		Process *p = getProcess(pid);
		accumulatorTable[p->processType] = accumulatorTable[p->processType] + 1;
	}
}
