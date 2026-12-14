/* u8format.cpp: printf and scanf with Borland's sizes. It replaces nothing.

   In DOS a long is 32 bits and an int 16. The game's longs are int32 here, which the host passes as an int,
   so printf's l is dropped (the host's %ld would read 64 bits, half of them junk); so are the F and N
   that name a far or near pointer. scanf writes through a pointer to what the game declares, so there %ld
   is the host's %d and %d is its %hd. */
#include <stdio.h>
#include <stdarg.h>
#include <string.h>

/* The host's own, from here on. */
#undef vsprintf
#undef sprintf
#undef printf
#undef fprintf
#undef scanf
#undef sscanf

enum { LONGEST = 1024 };

extern "C" void port_fatal(const char *format, ...);

static void host_format(char *to, const char *from, int scanning)
{
	const char *start = from;
	char *end = to + LONGEST - 4;

	while (*from) {
		int is_long = 0, is_short = 0;

		if (to >= end)
			port_fatal("a format of %u characters", (unsigned)strlen(start));
		if (*from != '%') {
			*to++ = *from++;
			continue;
		}
		*to++ = *from++;
		while (*from && strchr("-+ #0123456789.*", *from) && to < end)
			*to++ = *from++;
		for (; *from && strchr("lhFN", *from); from++) {
			is_long |= *from == 'l';
			is_short |= *from == 'h';
		}
		if (*from && strchr("diouxXn", *from) && (is_short || (scanning && !is_long)))
			*to++ = 'h';
		else if (scanning && is_long && *from && strchr("efg", *from))
			*to++ = 'l';
		if (*from)
			*to++ = *from++;
	}
	*to = 0;
}

#define FORMATTED(call, scanning) do { \
	char host[LONGEST]; \
	va_list args; \
	int n; \
	host_format(host, format, scanning); \
	va_start(args, format); \
	n = call; \
	va_end(args); \
	return n; \
} while (0)

extern "C" int u8_vsprintf(char *to, const char *format, va_list args)
{
	char host[LONGEST];

	host_format(host, format, 0);
	return vsprintf(to, host, args);
}

extern "C" int u8_printf(const char *format, ...) { FORMATTED(vprintf(host, args), 0); }
extern "C" int u8_fprintf(FILE *file, const char *format, ...) { FORMATTED(vfprintf(file, host, args), 0); }
extern "C" int u8_sprintf(char *to, const char *format, ...) { FORMATTED(vsprintf(to, host, args), 0); }
extern "C" int u8_scanf(const char *format, ...) { FORMATTED(vscanf(host, args), 1); }
extern "C" int u8_sscanf(const char *from, const char *format, ...) { FORMATTED(vsscanf(from, host, args), 1); }
