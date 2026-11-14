// The draw family's Fatal (see draw_fatal.h). Weak, in case another family's glue defines one.
#include <stdio.h>
#include <stdlib.h>

#include "draw_fatal.h"
void Fatal(const char *, ...);   // ferror.h (not included: u8port.h renames stdio)
#include "fuzzhost.h"

jmp_buf *draw_fatal_jump;
int32_t draw_fatal;
FZ_GLOBAL(draw_fatal, draw_fatal);

__attribute__((weak)) void Fatal(const char *message, ...)
{
	draw_fatal = 1;
	if (draw_fatal_jump)
		longjmp(*draw_fatal_jump, 1);
	fprintf(stderr, "u8fuzzhost: Fatal outside a guarded call: %s\n", message);
	abort();
}
