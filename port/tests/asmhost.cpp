// asmhost.cpp: what port/asm needs from the rest of the port, for the library tools/asmtest.py tests it in.
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

extern "C" {
uint16_t port_ds, port_ss;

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
