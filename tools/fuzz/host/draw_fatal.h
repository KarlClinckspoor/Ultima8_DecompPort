// The draw family's stand-in for the port's Fatal (ferror.cpp, not linked: it ends the game).
// Two draw routines of the port call it where the DOS routine faulted or crashed: scale on a
// divide by zero (SCALE.ASM's `div` raised #DE), FlipSkipDoubleTransformDraw on a row that
// breaks SDFDXF.ASM's stack. Here Fatal sets draw_fatal (an FZ_GLOBAL, read by the targets'
// known checks) and returns to the glue entry that set the jump buffer, so the fuzzer goes on.
#ifndef FUZZ_DRAW_FATAL_H
#define FUZZ_DRAW_FATAL_H

#include <setjmp.h>
#include <stdint.h>

extern jmp_buf *draw_fatal_jump;
extern int32_t draw_fatal;

// In a glue entry: DRAW_FATAL_GUARD(return value-or-nothing) before calling the port routine.
#define DRAW_FATAL_GUARD(...) \
	jmp_buf fatal_jump_here; \
	draw_fatal = 0; \
	draw_fatal_jump = &fatal_jump_here; \
	if (setjmp(fatal_jump_here)) \
	{ \
		draw_fatal_jump = nullptr; \
		return __VA_ARGS__; \
	}

#define DRAW_FATAL_DONE() (draw_fatal_jump = nullptr)

#endif
