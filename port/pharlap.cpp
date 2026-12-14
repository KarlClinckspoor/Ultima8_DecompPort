/* pharlap.cpp: the Phar Lap 286|DOS-Extender calls the game makes (port/include/phapi.h), over the
   port's linear memory and selectors (u8sel.h). It also replaces DOSFIX32\SPANKER.C and
   DOSFIX32\DESCRIPT.C, which put the game's own jump table in front of the extender's interrupts
   to save 32-bit registers the extender did not, and took a profile there.

   Every call returns 0, or an error code: the game tests only for non-zero. */
#include <string.h>
extern "C" {
#include "port.h"
}
#include "CDESC.H"
#include "SPANKER.H"
#include "pharlap.h"
#include "u8sel.h"

#define ERROR_NOT_ENOUGH_MEMORY 8
#define ERROR_INVALID_PARAMETER 87

/* Ranges handed out, in order of address: conventional memory and extended memory each. */
struct Range {
	uint32_t base, size;
};
struct Pool {
	uint32_t first, end, grain;
	int count;
	Range used[64];
};

/* Conventional memory starts where a program would under DOS and the extender, and ends below the
   VGA's window. */
static Pool conventional = { 0x00010000, 0x000A0000, 16 };
static Pool extended = { U8_EXTENDED, U8_LINEAR_SIZE, 4096 };

static uint32_t take(Pool *p, uint32_t size)
{
	uint32_t at = p->first;
	int i;

	if (size == 0 || size > p->end - p->first || p->count == (int)(sizeof(p->used) / sizeof(p->used[0])))
		return 0;
	size = (size + p->grain - 1) & ~(p->grain - 1);
	for (i = 0; i < p->count; i++) {
		if (p->used[i].base - at >= size)
			break;
		at = p->used[i].base + p->used[i].size;
	}
	if (p->end - at < size)
		return 0;
	memmove(&p->used[i + 1], &p->used[i], (p->count - i) * sizeof(Range));
	p->used[i].base = at;
	p->used[i].size = size;
	p->count++;
	memset(u8_host(at), 0, size);
	return at;
}

static int give(Pool *p, uint32_t base)
{
	int i;

	for (i = 0; i < p->count; i++)
		if (p->used[i].base == base) {
			p->count--;
			memmove(&p->used[i], &p->used[i + 1], (p->count - i) * sizeof(Range));
			return 1;
		}
	return 0;
}

static USHORT map(uint32_t base, ULONG size, SEL *sel)
{
	if (size == 0 || !u8_host(base) || !u8_host(base + (uint32_t)size - 1))
		return ERROR_INVALID_PARAMETER;
	*sel = u8_sel_map(base, (uint32_t)size);
	return *sel ? 0 : ERROR_NOT_ENOUGH_MEMORY;
}

USHORT DosAllocRealSeg(ULONG size, USHORT *para, SEL *sel)
{
	uint32_t base;

	u8_sel_init();
	base = size > 0xFFFFFFFFul ? 0 : take(&conventional, (uint32_t)size);
	if (!base)
		return ERROR_NOT_ENOUGH_MEMORY;
	if (map(base, size, sel)) {
		give(&conventional, base);
		return ERROR_NOT_ENOUGH_MEMORY;
	}
	u8_sel_own(*sel, base, (uint32_t)size);
	*para = base >> 4;
	return 0;
}

USHORT DosMapRealSeg(USHORT para, ULONG size, SEL *sel)
{
	uint32_t base = (uint32_t)para << 4;
	USHORT error = map(base, size, sel);

	if (!error)
		u8_sel_own(*sel, base, (uint32_t)size);
	return error;
}

USHORT DosMapLinSeg(ULONG linear, ULONG size, SEL *sel)
{
	return map((uint32_t)linear, size, sel);
}

USHORT DosAllocLinMem(ULONG size, ULONG *linear)
{
	uint32_t base;

	u8_sel_init();
	base = size > 0xFFFFFFFFul ? 0 : take(&extended, (uint32_t)size);
	if (!base)
		return ERROR_NOT_ENOUGH_MEMORY;
	*linear = base;
	return 0;
}

USHORT DosFreeLinMem(ULONG linear)
{
	return give(&extended, (uint32_t)linear) ? 0 : ERROR_INVALID_PARAMETER;
}

/* Frees a selector, and the conventional memory DosAllocRealSeg gave with it. */
USHORT DosFreeSeg(SEL sel)
{
	Desc *d = LocalDescriptorTable::getDesc(sel);

	if (sel < 8 || d->access != 0xF3)
		return ERROR_INVALID_PARAMETER;
	give(&conventional, (uint32_t)d->getBase());
	u8_sel_unmap(sel);
	return 0;
}

USHORT DosGetBIOSSeg(SEL *sel)
{
	return DosMapRealSeg(0x40, 0x100, sel);
}

/* The exit list. */

static PEXITLIST exitList[32];
static int exitCount;

USHORT DosExitList(USHORT code, PEXITLIST routine)
{
	if ((code & 0xFF) == EXLST_ADD) {
		if (exitCount == (int)(sizeof(exitList) / sizeof(exitList[0])))
			return ERROR_NOT_ENOUGH_MEMORY;
		exitList[exitCount++] = routine;
	}
	return 0;
}

void u8_run_exit_list(void)
{
	while (exitCount)
		(*exitList[--exitCount])(0);
}

/* Interrupts. The game asks real mode for one thing, the address of DOS's InDOS flag, so that its
   timer leaves DOS alone while a call is in progress; here no call ever is. The flag is a zero
   byte in the BIOS's print screen area, which nothing writes. */
#define INDOS_PARA 0x50

USHORT DosRealIntr(USHORT vector, REGS16 *regs, ULONG, short, ...)
{
	if (vector == 0x21 && regs->ax >> 8 == 0x34) {
		regs->es = INDOS_PARA;
		regs->bx = 0;
		return 0;
	}
	port_fatal("real mode interrupt %02X, ax %04X, is not in the port", vector, regs->ax);
}

/* The only real mode address called is the BIOS's timer handler, whose work (the tick count, the
   diskette motor) the port's runtime does. */
USHORT DosRealFarCall(REALPTR, REGS16 *, ULONG, short, ...)
{
	return 0;
}

/* Whether an interrupt arrived in real mode, inside DOS or the BIOS. */
USHORT DosIsRealIntr(REGS_BINT *)
{
	return 0;
}

static PIHANDLER handlers[256];

static void machinesOwn(REGS_BINT)
{
}

static USHORT setVector(USHORT vector, PIHANDLER handler, PIHANDLER *old, REALPTR *oldReal)
{
	if (vector > 255)
		return ERROR_INVALID_PARAMETER;
	*old = handlers[vector] ? handlers[vector] : machinesOwn;
	*oldReal = 0xF0000000ul + vector * 4;   /* not 0, and not called: DosRealFarCall */
	handlers[vector] = handler == machinesOwn ? 0 : handler;
	return 0;
}

USHORT DosSetPassToProtVec(USHORT vector, PIHANDLER handler, PIHANDLER *old, REALPTR *oldReal)
{
	return setVector(vector, handler, old, oldReal);
}

USHORT DosSetRealProtVec(USHORT vector, PIHANDLER handler, REALPTR, PIHANDLER *old, REALPTR *oldReal)
{
	return setVector(vector, handler, old, oldReal);
}

PIHANDLER u8_int_handler(unsigned vector)
{
	return vector < 256 ? handlers[vector] : 0;
}

/* SPANKER.C. There is no descriptor of an interrupt to keep, so a handler goes straight in, and no
   profile is taken: the cheat key that starts one (ANIM.C) reports it off. */

unsigned char Spanky::profiling = 0;
unsigned char Spanky::initialized = 0;
unsigned short Spanky::numCsIpPtrs = 0;

void Spanky::init(void)
{
	initialized = 1;
}

void Spanky::uninit(void)
{
	initialized = 0;
}

void Spanky::dosSetPassToProtVec(short vector, PIHANDLER handler, PIHANDLER *old, REALPTR *oldReal)
{
	DosSetPassToProtVec(vector, handler, old, oldReal);
}

void Spanky::dosSetRealProtVec(short vector, PIHANDLER handler, REALPTR real, PIHANDLER *old, REALPTR *oldReal)
{
	DosSetRealProtVec(vector, handler, real, old, oldReal);
}

void Spanky::checkProfiler(void)
{
}

void Spanky::toggleProfiler(void)
{
}
