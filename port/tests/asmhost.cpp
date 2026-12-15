// asmhost.cpp: what port/asm needs from the rest of the port, for the library tools/asmtest.py tests it in.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

extern "C" {
uint16_t port_ds, port_ss;

// The port accesses a routine makes, as pairs of port and value (-1 for a read): tools/asmtest.py
// compares them with the original's.
int portLog[0x100000];
int portCount;

static void logPort(int port, int value)
{
	if (portCount * 2 + 2 > (int)(sizeof portLog / sizeof portLog[0]))
		abort();
	portLog[portCount * 2] = port;
	portLog[portCount * 2 + 1] = value;
	portCount++;
}

void outportb(unsigned port, unsigned char value)
{
	logPort(port, value);
}

unsigned char inportb(unsigned port)
{
	logPort(port, -1);
	return portCount * 37 + 11;		// as asmtest.py's port_gives
}

void port_log(const char *, ...)
{
}

void port_fatal(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);
	fputc('\n', stderr);
	abort();
}
}

// The game's (MISC/CEXIT.C).
void Fatal(const char *format, ...)
{
	va_list args;

	va_start(args, format);
	vfprintf(stderr, format, args);
	va_end(args);
	fputc('\n', stderr);
	abort();
}

// The cache's variables (XCACHE/CACHE.C), for cachenod.cpp.
// Nothing here calls makePtr; CACHE.H's inline getPtr names it.
#include "CACHE.H"

void *makePtr(uint32)
{
	abort();
}

uint32 CacheNodePtr::base;
int32 CacheNodePtr::freeBytes;
CacheNodePtr CacheNodePtr::cache;
CacheNodePtr CacheNodePtr::blockRoot;
CacheNodePtr CacheNodePtr::freeRoot;
CacheNodePtr CacheNodePtr::largestFreeNode;

// The interrupt flag (port/u8io.cpp in the game): nothing interrupts the test.
extern "C" void port_ints_save_off(void)
{
}

extern "C" void port_ints_restore(void)
{
}
