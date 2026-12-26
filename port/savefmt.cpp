/* savefmt.cpp: DOS's KERNEL.DAT, read and written by the port (savefmt.h).

   DOS wrote the kernel's variables and every process object as they lay in memory. The port's classes
   are packed as Borland's were, so an object here has the same bytes but for its pointers, 4 bytes in
   DOS, and its virtual table pointers, 2 bytes there: port/savetable.cpp lists where each class has
   them. A virtual table's address also says which class a saved object is of. */
#include <string.h>
#include <stdlib.h>
#include "PORTCPP.H"
#include "KERNEL.H"
#include "STDINT.H"
#include "ERROR.H"
#include "CEXIT.H"
#include "UPROCESS.H"
#include "BALLS.H"
#include "savefmt.h"
#include "savecheck.h"

inline Index::Index(void) { size = 0; offset = 0; }
inline BaseFile::~BaseFile(void) { if (handle != -1) close(); }

#define MAX_DOS_SIZE 2048	// more than any process that can be saved
#define NAME_AT(unit) ((uint16)((unit) * sizeof(Overload) + 4))	// Overload::name in the table

static int readBuild = SAVE_U8;		// the program that wrote the save being read

static int writeBuild(void)
{
	static int build = -1;

	if (build < 0)
	{
		const char *want = getenv("U8PORT_SAVE_FOR");
		build = want && !strcmp(want, "replay") ? SAVE_REPLAY : SAVE_U8;
	}
	return build;
}

static void put16(unsigned char *&to, uint16 v)
{
	*to++ = (unsigned char)v;
	*to++ = (unsigned char)(v >> 8);
}

static void put32(unsigned char *&to, uint32 v)
{
	put16(to, (uint16)v);
	put16(to, (uint16)(v >> 16));
}

static uint16 get16(const unsigned char *&from)
{
	uint16 v = from[0] | from[1] << 8;
	from += 2;
	return v;
}

static uint32 get32(const unsigned char *&from)
{
	uint32 v = get16(from);
	return v | (uint32)get16(from) << 16;
}

static const SaveClass *classOf(Process *p)
{
	const SaveClass *c;

	for (c = saveClasses; c->name; c++)
		if (*c->type == typeid(*p))
			return c;
	Fatal("%s %d: no saved form for %s\n", __FILE__, __LINE__, typeid(*p).name());
	return 0;
}

// The kernel's variables, as they follow one another in KERNEL.C and so in DOS's data segment. Reading
// and writing go through the same list, so that the two cannot differ.
class Statics
{
public:
	unsigned char bytes[SAVE_STATICS];
	unsigned char *at;
	int loading;

	Statics(int l) { memset(bytes, 0, sizeof(bytes)); at = bytes; loading = l; }
	void var(void *v, int n)
	{
		if (loading)
			memcpy(v, at, n);
		else
			memcpy(at, v, n);
		at += n;
	}
	void skip(int n) { at += n; }
	void own(void *v, int n)	// this session's: saved, and not loaded
	{
		if (loading)
			at += n;
		else
			var(v, n);
	}
	void list(IntList &l, int build)
	{
		if (loading)
		{
			const unsigned char *from = at + 6;
			at += 2;
			var(&l.count, 2);
			var(&l.linearType, 2);
			l.data = get32(from) ? &l.count : 0;	// IntList::load asks only whether there is one
			at += 4;
		}
		else
		{
			put16(at, saveMembers[3][build]);
			var(&l.count, 2);
			var(&l.linearType, 2);
			put32(at, FAR_LONG(l.data));
		}
		var(&l.changed, 1);
		var(&l.current, 2);
		var(&l.last, 2);
	}
	void all(int build);
};

#define VAR(name) var(&Kernel::name, sizeof(Kernel::name))
#define OWN(name) own(&Kernel::name, sizeof(Kernel::name))

void Statics::all(int build)
{
	skip(8);	// processList, processSize: initMemory makes these
	VAR(reconfigureCounter);
	VAR(currentScanSlot);
	VAR(currentLinearScanPid);
	VAR(maxProcesses);
	VAR(totalProcesses);
	VAR(currentProcess);
	VAR(currentProcessSize);
	VAR(expandOnDemand);
	VAR(processing);
	VAR(initialized);
	VAR(keyboardVectorChanged);
	VAR(keyboardBufferOverflow);
	VAR(restarting);
	VAR(numPhantoms);
	VAR(searchingRef);
	VAR(searchingProcessType);
	VAR(keyboardBufferHead);
	VAR(keyboardBufferTail);
	skip(4);	// priorityCount
	VAR(theCurrentTick);
	VAR(currentPriority);
	VAR(abortDoProcesses);
	VAR(currentPolledIntPid);
	VAR(origKeyboardProt);
	VAR(origKeyboardReal);
	skip(4);	// idStringList
	VAR(pitDivisor);
	VAR(pitPeriod);
	list(Kernel::realTimeList, build);
	VAR(interruptDebug);
	VAR(hertz);
	VAR(totalSafe);
	VAR(totalNonSafe);
	OWN(interruptStackSegment);
	OWN(interruptStackOffset);
	OWN(interruptStackSize);
	OWN(exceptionStackSegment);
	OWN(exceptionStackOffset);
	OWN(exceptionStackSize);
	VAR(oldIntStackSeg);
	VAR(oldIntStackOff);
	VAR(oldExceptionStackSeg);
	VAR(oldExceptionStackOff);
	VAR(currentInterruptPid);
	VAR(currentExceptionPid);
	VAR(inInterrupt);
	VAR(interruptPending);
	VAR(easyAtomicFlag);
	VAR(intStatusChanged);
	VAR(realTimeEnabled);
	VAR(timerVectorChanged);
	VAR(wantRealTime);
	VAR(reentrancyFlag);
	VAR(reentrantException);
	VAR(processBlank);
	skip(4);	// inDosPtr, origProt, origReal: DOS's load keeps this session's
	skip(4);
	OWN(origReal);
	skip(8);	// the interrupts' registers
	skip(12);	// quickRefProcessArray, quickProcessTypeArray, accumulatorTable
	VAR(magicNumberEnd);
	if (at != bytes + SAVE_STATICS)
		halt(__FILE__, __LINE__);
}

void port_save_statics(FlexFile &file, int16 record)
{
	Statics s(0);

	s.all(writeBuild());
	file.writeRecord(record, s.bytes, SAVE_STATICS);
}

void port_load_statics(FlexFile &file, int16 record)
{
	Statics s(1);

	file.readRecord(record, s.bytes);
	s.all(readBuild);
}

// The sizes of the objects in DOS, which its load allocates.
void port_save_sizes(FlexFile &file, int16 record)
{
	uint16 *sizes = new uint16[Kernel::maxProcesses];
	uint16 i;

	for (i = 0; i < Kernel::maxProcesses; i++)
	{
		Process *p = Kernel::processList[i];
		sizes[i] = p && p->isSaved() ? classOf(p)->dosSize : 0;
	}
	file.writeRecord(record, sizes, Kernel::maxProcesses * 2);
	delete[] sizes;
}

// The processes' names, which the process monitor shows: DOS's load takes each as an offset in its data
// segment. A usecode process's is in the table of units, which is not there, so DOS shows what it finds.
void port_save_names(FlexFile &file, int16 record)
{
	unsigned char *bytes = new unsigned char[Kernel::maxProcesses * 4];
	unsigned char *to = bytes;
	const char *units = (const char *)RoutineIndex::overloadTable;
	uint16 i;

	for (i = 0; i < Kernel::maxProcesses; i++)
	{
		Process *p = Kernel::processList[i];
		const char *name = p ? Kernel::idStringList[i] : 0;
		const UnkProcess *unk = p ? dynamic_cast<UnkProcess *>(p) : 0;
		uint16 at = 0;

		if (name && unk && units && name == units + NAME_AT(unk->unit))
			at = NAME_AT(unk->unit);
		else if (name)
			for (const SaveName *n = saveNames; n->name; n++)
				if (!strcmp(n->name, name))
					at = n->at[writeBuild()];
		put32(to, at);
	}
	file.writeRecord(record, bytes, Kernel::maxProcesses * 4);
	delete[] bytes;
}

// After the processes: a usecode process's name is found again by its unit.
void port_load_names(FlexFile &file, int16 record)
{
	unsigned char *bytes = new unsigned char[Kernel::maxProcesses * 4];
	const unsigned char *from = bytes;
	uint16 i;

	memset(bytes, 0, Kernel::maxProcesses * 4);
	file.readRecord(record, bytes);
	for (i = 0; i < Kernel::maxProcesses; i++)
	{
		uint16 at = (uint16)get32(from);
		Process *p = Kernel::processList[i];
		UnkProcess *unk = p ? dynamic_cast<UnkProcess *>(p) : 0;

		Kernel::idStringList[i] = 0;
		if (!p)
			continue;
		if (unk && RoutineIndex::overloadTable)
			Kernel::idStringList[i] = RoutineIndex::overloadTable[unk->unit].name;
		else
			for (const SaveName *n = saveNames; n->name; n++)
				if (n->at[readBuild] == at)
					Kernel::idStringList[i] = (char *)n->name;
	}
	delete[] bytes;
}

// The offset in DOS of the place at host offset off in the object, or the other way about. The end of
// a run of bytes belongs to it: an empty usecode stack points past its buffer.
static uint16 moved(const SaveClass *c, uint32 off, int toDos)
{
	const SaveOp *op;
	uint32 host = 0;
	uint32 dos = 0;

	for (op = c->ops; op->kind != SV_END; op++)
	{
		if (op->kind == SV_BYTES)
		{
			uint32 from = toDos ? host : dos;
			if (off >= from && off <= from + op->n)
				return (uint16)((toDos ? dos : host) + off - from);
			host += op->n;
			dos += op->n;
		}
		else if (op->kind == SV_DOS_PAD)
			dos += op->n;
		else
		{
			host += sizeof(void *);
			dos += op->kind == SV_VTABLE ? 2 : 4;
		}
	}
	halt(__FILE__, __LINE__);
	return 0;
}

void port_save_process(FlexFile &file, int16 record, Process *p)
{
	const SaveClass *c = classOf(p);
	const char *object = (const char *)dynamic_cast<void *>(p);
	const char *from = object;
	unsigned char bytes[MAX_DOS_SIZE];
	unsigned char *to = bytes;
	const SaveOp *op;
	int build = writeBuild();

	if (c->dosSize > MAX_DOS_SIZE)
		halt(__FILE__, __LINE__);
	for (op = c->ops; op->kind != SV_END; op++)
	{
		const void *pointer;

		switch (op->kind)
		{
		case SV_BYTES:
			memcpy(to, from, op->n);
			to += op->n;
			from += op->n;
			continue;
		case SV_DOS_PAD:
			memset(to, 0, op->n);
			to += op->n;
			continue;
		case SV_VTABLE:
			put16(to, op->n ? saveMembers[op->n][build] : c->vtable[build]);
			break;
		case SV_KEPT:
			memcpy(&pointer, from, sizeof(pointer));
			put32(to, pointer ? FAR_LONG(pointer) : 0);
			break;
		case SV_INNER:
			// DOS's load takes the offset within the object's block from it, the block's own being 0
			memcpy(&pointer, from, sizeof(pointer));
			put16(to, moved(c, (const char *)pointer - object, 1));
			put16(to, FP_SEG(object));
			break;
		default:
			put32(to, 0);
			break;
		}
		from += sizeof(void *);
	}
	if (to != bytes + c->dosSize)
		halt(__FILE__, __LINE__);
	Ball *ball = dynamic_cast<Ball *>(p);
	if (ball && ball->numChildren)
	{
		// DOS saved the address of a ball's tail and not the tail, and used what it found there after
		// a load. Without a count it leaves it alone; the port finds it after the object
		// (port_save_extra).
		int16 count = 0;
		memcpy(bytes + moved(c, (const char *)&ball->numChildren - object, 1), &count, 2);
	}
	file.writeRecord(record, bytes, c->dosSize);
}

// What DOS does not save and does not miss, after what the object's save wrote: DOS finds each record
// by the index, so more at the end of one is nothing to it.
void port_save_extra(FlexFile &file, Process *p)
{
	Ball *ball = dynamic_cast<Ball *>(p);

	if (ball && ball->children)
		file.write((char *)ball->children, ball->numChildren * 2);
}

void port_load_extra(FlexFile &file, int16 record, Process *p)
{
	Ball *ball = dynamic_cast<Ball *>(p);
	Index index;
	int32 left;

	if (!ball)
		return;
	ball->numChildren = 0;
	left = file.tell();
	file.getIndex(record, index);
	left = index.offset + index.size - left;
	if (left > 0)
	{
		ball->numChildren = (int16)(left / 2);
		ball->children = new unsigned short[ball->numChildren];
		file.read((char *)ball->children, ball->numChildren * 2, index.offset + index.size - left);
	}
}

static const SaveClass *classAt(uint16 table)
{
	const SaveClass *c;

	for (c = saveClasses; c->name && c->vtable[readBuild] != table; c++)
		;
	return c->name ? c : 0;
}

static const unsigned char *kernelRecord(const unsigned char *b, long n, long i, long &size)
{
	const unsigned char *p = b + 0x80 + i * 8;
	uint32 at = get32(p);

	size = (long)get32(p);
	return (long)at <= n && size <= n - (long)at ? b + at : 0;
}

// What is wrong with a KERNEL.DAT, or 0. It also finds which program saved it, for the load.
extern "C" const char *port_kernel_problem(const unsigned char *b, long n)
{
	static char text[80];
	const unsigned char *r;
	long count, size, i;
	uint16 table;

#define BAD(what, value) return sprintf(text, "%s (%x)", (what), (unsigned)(value)), text
	if (n < 0x80 + 10 * 8)
		BAD("its scripts are cut short", n);
	r = b + 0x54;
	count = (long)get32(r);
	if (count < 10 || count > (n - 0x80) / 8)
		BAD("its scripts have the wrong number of records", count);
	r = kernelRecord(b, n, 1, size);
	if (!r || size != SAVE_STATICS)
		BAD("its scripts' first record has the wrong size", size);
	const unsigned char *at = r + 68;	// realTimeList, which begins with IntList's table
	table = get16(at);
	for (readBuild = 0; saveMembers[3][readBuild] != table; )
		if (++readBuild == SAVE_BUILDS) {
			readBuild = 0;
			BAD("it was saved by an unknown program", table);
		}
	at = r + 14;	// maxProcesses
	if (count != get16(at) * 2 + 10)
		BAD("its scripts have the wrong number of records", count);
	for (i = 10; i < count; i += 2)
	{
		const SaveClass *c;

		r = kernelRecord(b, n, i, size);
		if (!r)
			BAD("its scripts are cut short", i);
		if (size == 0)
			continue;
		if (size < 2)
			BAD("a script of no known class", size);
		table = get16(r);
		c = classAt(table);
		if (!c)
			BAD("a script of no known class", table);
		if (c->dosSize != size || c->dosSize > MAX_DOS_SIZE)
			BAD(c->name, size);
	}
#undef BAD
	return 0;
}

// Before Kernel::load frees what it replaces: after that the game cannot even end properly.
void port_check_save(char *name)
{
	BaseFile file(name, ReadOnly);
	int32 n = file.size();
	unsigned char *bytes = (unsigned char *)::malloc(n + 1);
	const char *why;

	file.seek(0, FromStart);
	file.read((char *)bytes, n);
	why = port_kernel_problem(bytes, n);
	::free(bytes);
	if (why)
		Fatal("%s: %s. It is not a saved game of Ultima VIII 2.13.\n"
			"Take this file away and the rest of the saved game loads, with no scripts running.\n", name, why);
}

// Makes the process that a record holds, and gives its size here. port_check_save has seen the record.
Process *port_load_process(FlexFile &file, int16 record, uint16 &size)
{
	unsigned char bytes[MAX_DOS_SIZE];
	const unsigned char *from = bytes;
	const SaveClass *c;
	const SaveOp *op;
	char *plain;
	char *object;
	char *to;

	file.readRecord(record, bytes);
	c = classAt(bytes[0] | bytes[1] << 8);
	if (!c)
		halt(__FILE__, __LINE__);

	object = (char *)operator new(c->hostSize);
	plain = new char[c->hostSize];
	to = plain;
	for (op = c->ops; op->kind != SV_END; op++)
	{
		void *pointer = 0;

		switch (op->kind)
		{
		case SV_BYTES:
			memcpy(to, from, op->n);
			to += op->n;
			from += op->n;
			continue;
		case SV_DOS_PAD:
			from += op->n;
			continue;
		case SV_VTABLE:
			from += 2;	// the copy below has them
			break;
		case SV_KEPT:
			if (get32(from))
				pointer = object;	// its load asks only whether there is one
			break;
		case SV_INNER:
			pointer = object + moved(c, (uint16)get32(from), 0);
			break;
		default:
			from += 4;
			break;
		}
		memcpy(to, &pointer, sizeof(pointer));
		to += sizeof(void *);
	}
	c->copy(object, plain);
	delete[] plain;
	size = c->hostSize;
	return (Process *)object;
}

// The first word of a search on a usecode stack: DOS had the address of the finder's virtual table
// there, and saves hold the stack (U8/INTER.C).
int16 port_finder_word(int16 kind)
{
	return saveFinders[kind - 2][writeBuild()];
}

int16 port_finder_kind(int16 word)
{
	int16 kind;
	int build;

	for (kind = 2; kind <= 6; kind++)
		for (build = 0; build < SAVE_BUILDS; build++)
			if (saveFinders[kind - 2][build] == (uint16)word)
				return kind;
	return 0;
}
