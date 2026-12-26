/* memtest.cpp: tests of the port's selectors, heap and Phar Lap calls (u8sel.cpp, u8heap.cpp,
   pharlap.cpp) without the game: tools/porttest.py builds and runs it. The game's halt and Fatal
   are stood in for here, so that a test can ask for one. */
#include <setjmp.h>
#include <pthread.h>
extern "C" {
#include "port.h"
}
#include "CEXIT.H"
#include "INIT.H"
#include "APPDEBUG.H"
#include "CDESC.H"
#include "SELMNGR.H"
#include "CPROTMEM.H"
#include "SPANKER.H"
#include "journey.h"
#include "live.h"
#include "phapi.h"
#include "protmode.h"
#include "u8sel.h"

/* port/console.cpp's, which u8format.cpp's scanf reads from */
extern "C" char *u8_gets(char *line) { strcpy(line, "\r"); return line; }

static int failures, checks;
static const char *test;
static jmp_buf halted;
static int expectHalt;
static int collections;

#define CHECK(x) (checks++, (x) ? (void)0 : (void)(failures++, printf("%s: line %d: %s\n", test, __LINE__, #x)))
#define HALTS(x) do { expectHalt = 1; if (!setjmp(halted)) { x; } CHECK(expectHalt == 0); expectHalt = 0; } while (0)

static void stopped(const char *why)
{
	if (expectHalt) {
		expectHalt = 0;
		longjmp(halted, 1);
	}
	printf("%s: stopped: %s\n", test, why);
	fflush(stdout);
	_Exit(1);
}

void halt(char *, short) { stopped("halt"); }

/* spanker.cpp calls these once a pass of the main loop; there is no game here to log or show. */
void port_journey_pass(void) {}
void port_live_pass(void) {}
void Fatal(const char *, ...) { stopped("Fatal"); }
void SimpleExitSystem::exit(void) {}
void applicationGarbageCollect(unsigned char) { collections++; }

extern "C" {
uint16_t port_ds, port_ss;
void port_log(const char *, ...) {}
void port_fatal(const char *fmt, ...) { va_list a; va_start(a, fmt); vprintf(fmt, a); puts(""); stopped("port_fatal"); _Exit(1); }
}

static uint32_t seed = 1;
static uint32_t pick(uint32_t n)
{
	seed = seed * 1103515245u + 12345u;
	return (uint32_t)(((uint64_t)(seed >> 1) * n) >> 31);
}

static char data[100000];

static int same(const void *p) { return MK_FP(FP_SEG(p), FP_OFF(p)) == p; }

static void heapPointers(void)
{
	char *p = (char *)farmalloc(60000), *q = (char *)farmalloc(60000);
	unsigned i, ok = 1;

	test = "heap pointers";
	CHECK(p && q && FP_SEG(p) != FP_SEG(q) && FP_OFF(p) == 0 && FP_OFF(q) == 0);
	CHECK(((uintptr_t)p & 15) == 0);
	for (i = 0; i < 60000; i++)
		ok &= FP_SEG(p + i) == FP_SEG(p) && FP_OFF(p + i) == i && MK_FP(FP_SEG(p), i) == p + i;
	CHECK(ok);
	CHECK((unsigned short)FP_OFF(p + 40000) == 40000);
	CHECK(MK_FP(FP_SEG(p), (unsigned)(int)(short)40000) == p + 40000);      /* a sign-extended offset */
	CHECK(MK_FP(0, 0) == 0 && FP_SEG((char *)0) == 0 && FP_OFF((char *)0) == 0);
	farfree(q);
	CHECK(MK_FP(FP_SEG(p), 1) == p + 1);
	farfree(p);
}

static void selectorOrder(void)
{
	char *a = (char *)farmalloc(10), *b = (char *)farmalloc(10), *c;
	unsigned sa = FP_SEG(a), sb = FP_SEG(b);

	test = "selector order";
	CHECK((sa & 7) == 7);
	farfree(a);
	farfree(b);
	c = (char *)farmalloc(500);
	CHECK(FP_SEG(c) == sb);                 /* the last freed is given first */
	a = (char *)farmalloc(10);
	CHECK(FP_SEG(a) == sa);
	CHECK(MK_FP(sb, 0) == c);
	farfree(a);
	farfree(c);
	CHECK(MK_FP(sb, 0) == 0);               /* a freed selector points nowhere */
}

static void churn(void)
{
	static unsigned char *block[3000];
	static unsigned length[3000];
	static unsigned short tag[3000];
	uint32 total, largest, total0, largest0;
	unsigned short selectors, selectors0;
	int i, k, bad = 0, full = 0;
	unsigned j;

	test = "churn";
	ProtMemoryManager::getMemStatus(total0, largest0, selectors0);
	for (i = 0; i < 200000; i++) {
		k = pick(3000);
		if (block[k]) {
			for (j = 0; j < length[k]; j += 61)
				bad += block[k][j] != (unsigned char)(k + j);
			bad += block[k][length[k] - 1] != (unsigned char)(k + length[k] - 1);
			ProtMemoryManager::free(block[k], tag[k]);
			block[k] = 0;
		} else {
			length[k] = pick(10) ? 1 + pick(400) : 1 + pick(90000);
			tag[k] = pick(4000);
			block[k] = (unsigned char *)ProtMemoryManager::allocate(length[k], tag[k], 1);
			if (!block[k]) {
				full++;
				continue;
			}
			for (j = 0; j < length[k]; j++)
				block[k][j] = k + j;
		}
		if (i % 5000 == 0)
			ProtMemoryManager::verify((char *)"", 0);
	}
	for (k = 0; k < 3000; k++)
		if (block[k]) {
			for (j = 0; j < length[k]; j++)
				bad += block[k][j] != (unsigned char)(k + j);
			ProtMemoryManager::free(block[k], tag[k]);
		}
	ProtMemoryManager::verify((char *)"", 0);
	ProtMemoryManager::getMemStatus(total, largest, selectors);
	CHECK(bad == 0);
	CHECK(full == 0);
	CHECK(total == total0 && largest == largest0 && selectors == selectors0);       /* all joined again */
}

static void misuse(void)
{
	char *p = (char *)ProtMemoryManager::allocate(100, 7, 1), *q = (char *)malloc(10);

	test = "misuse";
	HALTS(ProtMemoryManager::free(p, 8));
	HALTS(ProtMemoryManager::free(p + 16, 7));
	HALTS(farfree(data));
	HALTS(farfree(0));
	ProtMemoryManager::free(p, 7);
	HALTS(ProtMemoryManager::free(p, 7));
	free(q);
	CHECK(farmalloc(0) == 0 && ProtMemoryManager::failedLastRequest);
	CHECK(farmalloc(0x10000000L) == 0 && ProtMemoryManager::failedLastRequest);
	collections = 0;
	CHECK(farmalloc(0x05000000L) == 0 && collections == 2);         /* asks the game twice */
	ProtMemoryManager::verify((char *)"", 0);
}

static void outOfSelectors(void)
{
	static void *p[8192];
	int n = 0, i;
	unsigned short before = SelectorManager::currentSelectorCount;

	test = "out of selectors";
	while (n < 8192 && (p[n] = farmalloc(16)) != 0)
		n++;
	CHECK(n == before - 1 && SelectorManager::currentSelectorCount == 1);  /* never the ring's head */
	CHECK(ProtMemoryManager::failedLastRequest);
	for (i = 0; i < n; i++)
		farfree(p[i]);
	CHECK(SelectorManager::currentSelectorCount == before);
}

/* The cache's block: its first 64 KB through its own selector, the rest through makePtr's. */
static void cacheBlock(void)
{
	uint32 total, largest, base;
	char *block, *first;
	int i, ok = 1;

	test = "cache block";
	ProtMemoryManager::fragments[0].getMemStatus(total, largest);
	CHECK(total == largest && total > 0x100000L);
	block = (char *)ProtMemoryManager::allocate(largest - 0x1000, 0, 0);
	CHECK(block != 0);
	base = LocalDescriptorTable::getDesc(FP_SEG(block))->getBase();
	CHECK(makePtr(base) == block);
	first = (char *)makePtr(base + 0x234567L);
	CHECK(first == block + 0x234567L && FP_OFF(first) == 0 && same(first));
	{
		HoldPointers hold;
		unsigned seg = FP_SEG(first);

		for (i = 0; i < 100; i++) {
			char *p = (char *)makePtr(base + 0x10000L + i * 0x11111L);

			ok &= p == block + 0x10000L + i * 0x11111L && same(p) && FP_OFF(p) < 0x10000;
			ok &= same(p + 300) && FP_SEG(p + 300) == FP_SEG(p) && FP_OFF(p + 300) == FP_OFF(p) + 300;
			/* ZackFile's way back to a linear address (DESKIP.C) */
			ok &= LocalDescriptorTable::table[FP_SEG(p) >> 3].getBase() + FP_OFF(p) == (int32)(base + (p - block));
		}
		CHECK(MK_FP(seg, 0) != first);
	}
	CHECK(FP_OFF(first) == 0 && MK_FP(FP_SEG(first), 0) == first);          /* put back */
	CHECK(ok);
	HALTS(makePtr(0x3FF));
	farfree(block);
}

static void programPointers(void)
{
	int local[4];
	const char *literal = "Torwin";
	char *heap = (char *)farmalloc(8);

	test = "program pointers";
	CHECK(FP_SEG(local) == port_ss);
	CHECK(same(local) && same(local + 3));
	CHECK(FP_SEG(data) == port_ds && FP_SEG(data + 99999) == port_ds && same(data + 99999));
	CHECK(FP_SEG(literal) == port_ds && MK_FP(port_ds, FP_OFF(literal)) == literal);
	CHECK(FP_SEG(heap) != port_ss && FP_SEG(heap) != port_ds);
	farfree(heap);
}

#undef malloc
#undef free
static void otherPointers(void)
{
	char *p[6];
	unsigned seg[6], off[6];
	int i;

	test = "other pointers";
	for (i = 0; i < 6; i++) {
		p[i] = (char *)malloc(200000);
		seg[i] = FP_SEG(p[i] + 5);
		off[i] = FP_OFF(p[i] + 5);
	}
	for (i = 0; i < 6; i++)                 /* the last few are good together */
		CHECK(MK_FP(seg[i], off[i] + 1000) == p[i] + 1005);
	for (i = 0; i < 6; i++)
		free(p[i]);
}

static void *elsewhere(void *)
{
	return u8_malloc(100);
}

static void newAndFree(void)
{
	unsigned short before = SelectorManager::currentSelectorCount;
	int *p = new int[10];
	uint32_t linear;
	void *other;
	pthread_t t;

	test = "new and free";
	CHECK(sel_linear(p, &linear) && FP_OFF(p) == 0);
	u8_free(p);                             /* the kernel frees what it made with new */
	p = new int;
	delete p;
	delete (int *)0;
	u8_free(0);
	CHECK(SelectorManager::currentSelectorCount == before);
	pthread_create(&t, 0, elsewhere, 0);
	pthread_join(t, &other);
	CHECK(!sel_linear(other, &linear));      /* another thread has the host's heap */
	u8_free(other);
	p = (int *)farmalloc(40);
	p[9] = 1234;
	p = (int *)farrealloc(p, 100000);
	CHECK(p[9] == 1234);
	farfree(p);
}

static void conventionalMemory(void)
{
	unsigned short para, para2, sel, sel2, alias;
	char *p, *q;
	unsigned char *flag;
	REGS16 regs;
	static unsigned char vga[0x10000];
	int n;

	test = "conventional memory";
	CHECK(DosAllocRealSeg(0x800, &para, &sel) == 0 && DosAllocRealSeg(256, &para2, &sel2) == 0);
	CHECK(para2 == para + 0x80);
	p = (char *)MK_FP(sel, 0);
	p[5] = 'x';
	CHECK(FP_SEG(p + 5) == sel && FP_OFF(p + 5) == 5);
	CHECK(DosMapRealSeg(para, 0x800, &alias) == 0 && alias != sel);
	q = (char *)MK_FP(alias, 5);
	CHECK(*q == 'x' && q == p + 5 && FP_SEG(q) == sel);
	CHECK(DosFreeSeg(alias) == 0 && FP_SEG(p) == sel);
	CHECK(DosFreeSeg(sel) == 0 && MK_FP(sel, 0) == 0 && DosFreeSeg(sel) != 0);
	CHECK(DosAllocRealSeg(0x700, &para2, &sel) == 0 && para2 == para);
	CHECK(*((char *)MK_FP(sel, 5)) == 0);
	CHECK(DosAllocRealSeg(0xA0000L, &para2, &alias) != 0);
	DosFreeSeg(sel);
	DosFreeSeg(sel2);

	memset(&regs, 0, sizeof regs);          /* the kernel's search for InDOS */
	regs.ax = 0x3400;
	CHECK(DosRealIntr(0x21, &regs, 0L, 0) == 0);
	CHECK(DosMapRealSeg(regs.es + (regs.bx >> 4), 16L, &sel) == 0);
	flag = (unsigned char *)MK_FP(sel, regs.bx & 15);
	CHECK(flag && *flag == 0);

	CHECK(DosGetBIOSSeg(&sel) == 0 && MK_FP(sel, 0x6C) == sel_host(0x46C));
	pm_add("the window", vga, sizeof vga, 0xA000);
	CHECK(DosMapRealSeg(0xA000, 0xFA00, &sel) == 0);
	CHECK(MK_FP(sel, 320) == vga + 320 && FP_SEG(vga + 320) == sel && FP_OFF(vga + 320) == 320);
	pm_remove(vga);
	CHECK(DosMapRealSeg(0xB800, 8000, &sel) == 0 && MK_FP(sel, 160) == sel_host(0xB80A0));
	for (n = 0; n < 1000 && DosAllocRealSeg(16, &para, &sel) == 0; n++)
		;
	CHECK(n > 0 && n < 1000);
}

static char order[8];
static void first(USHORT) { strcat(order, "1"); DosExitList(EXLST_EXIT, 0); }
static void second(USHORT) { strcat(order, "2"); DosExitList(EXLST_EXIT, 0); }

static void exitList(void)
{
	test = "exit list";
	DosExitList(EXLST_ADD, first);
	DosExitList(EXLST_ADD, second);
	pharlap_run_exit_list();
	pharlap_run_exit_list();
	CHECK(strcmp(order, "21") == 0);
}

static int ticks;
static void tick(REGS_BINT) { ticks++; }

/* A pointer as the 32 bits usecode keeps (PORTCPP.H's FAR_LONG). */
static void farLongs(void)
{
	char *heap = (char *)farmalloc(20000);
	int32 v = FAR_LONG(heap + 9);

	test = "far longs";
	CHECK((int16)v == 9);                   /* a string's handle is its offset in the string heap */
	CHECK(FAR_PTR(v) == heap + 9);
	CHECK(FAR_PTR(FAR_LONG(heap + 19999)) == heap + 19999);
	CHECK(FAR_PTR(v + 100) == heap + 109);
	CHECK(FAR_LONG((char *)0) == 0 && FAR_PTR(0) == 0);
	for (int i = 0; i < 100000; i += 4999)          /* the program's data, more than 64 KB of it */
		CHECK(FAR_PTR(FAR_LONG(data + i)) == data + i && FAR_LONG(data + i) == FAR_LONG(data + i));
	{
		char local[8];

		CHECK(FAR_PTR(FAR_LONG(local + 3)) == local + 3);
	}
	farfree(heap);
}

static const char *formatted(const char *format, ...)
{
	static char text[200];
	va_list args;

	va_start(args, format);
	vsprintf(text, format, args);
	va_end(args);
	return text;
}

static void formats(void)
{
	int16 small = -2;
	uint16 word = 65535;
	int32 big = -70000;
	char text[40];
	struct { int16 value, after; } in = { 0, 1234 };
	struct { int32 value, after; } in32 = { 0, 1234 };

	test = "formats";
	CHECK(!strcmp(formatted("%d %u %ld|", small, word, big), "-2 65535 -70000|"));
	CHECK(!strcmp(formatted("%ld %ld %ld %ld %ld %ld %ld %d", big, big, big, big, big, big, big, small),
		"-70000 -70000 -70000 -70000 -70000 -70000 -70000 -2"));
	CHECK(!strcmp(formatted("%5d%%%-4s%Fs%lx", small, "a", "b", (int32)255), "   -2%a   bff"));
	sprintf(text, "%04x %08lX", word, big);
	CHECK(!strcmp(text, "ffff FFFEEE90"));
	CHECK(sscanf("-5", "%d", &in.value) == 1 && in.value == -5 && in.after == 1234);
	CHECK(sscanf("1ffff", "%lx", &in32.value) == 1 && in32.value == 0x1FFFF && in32.after == 1234);
	CHECK(sscanf("word 7", "%s %d", text, &in.value) == 2 && !strcmp(text, "word") && in.value == 7);
}

static void vectors(void)
{
	PIHANDLER old, was;
	REALPTR real, wasReal;
	REGS_BINT regs;

	test = "vectors";
	memset(&regs, 0, sizeof regs);
	CHECK(pharlap_handler(8) == 0);
	Spanky::init();
	Spanky::dosSetPassToProtVec(8, tick, &old, &real);
	CHECK(old && real && pharlap_handler(8) == tick);
	(*pharlap_handler(8))(regs);
	(*old)(regs);
	CHECK(ticks == 1);
	Spanky::dosSetRealProtVec(8, old, real, &was, &wasReal);
	CHECK(was == tick && pharlap_handler(8) == 0);
	CHECK(!DosIsRealIntr(&regs));
}

int memtest(void)
{
	u8_game_thread();
	heapPointers();
	selectorOrder();
	churn();
	misuse();
	outOfSelectors();
	cacheBlock();
	programPointers();
	otherPointers();
	newAndFree();
	conventionalMemory();
	farLongs();
	formats();
	vectors();
	exitList();
	printf("memtest: %d checks, %d failed\n", checks, failures);
	return failures != 0;
}

#undef main
int main(void)
{
	return memtest();
}
