// Call stubs, port side (tools/fuzz/stubs.py has the design).
//
// A glue file that stubs a callee defines the callee itself and has it call fz_stub_call with
// its name (the target's `port` for that stub) and its arguments; the module that really
// defines the callee is then not linked. fz_stub_call logs the call, applies the effects the
// target describes for this call (writes through pointer arguments) and returns this call's
// row of the per-case table: AX in the low 16 bits, DX in the high 16 (0 past the table).
#ifndef FZSTUBS_H
#define FZSTUBS_H

#include <stdint.h>

struct FzArg
{
	uint64_t value;		// the argument (an integer as passed; a pointer's address)
	const void *ptr;	// a pointer argument, for deref and effects; 0 otherwise
};

uint32_t fz_stub_call(const char *name, int nargs, const FzArg *args);

inline FzArg fz_val(uint64_t v) { FzArg a = {v, 0}; return a; }
inline FzArg fz_ptr(const void *p) { FzArg a = {(uint64_t)(uintptr_t)p, p}; return a; }

#endif
