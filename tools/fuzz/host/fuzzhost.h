// The port side of tools/u8fuzz.py: what the glue files share.
//
// Each glue_<module>.cpp gives the routines of one port module C entry points (fz_<name>)
// that tools/fuzz/targets.toml names, taking scalars and plain buffers in the DOS layout, and
// registers the port's globals the targets read and write with FZ_GLOBAL, so the fuzzer can
// set them before a call and read them after (fz_global).
#ifndef FUZZHOST_H
#define FUZZHOST_H

#include <stddef.h>
#include <stdint.h>

#if defined(_WIN32)
#define FZ_EXPORT extern "C" __declspec(dllexport)
#else
#define FZ_EXPORT extern "C" __attribute__((visibility("default")))
#endif

struct FzGlobal
{
	const char *name;
	void *address;
	size_t size;
	FzGlobal *next;
	FzGlobal(const char *name, void *address, size_t size);
};

// FZ_GLOBAL(module_seed, seed): the fuzzer's name for the global, then the variable itself.
#define FZ_GLOBAL(name, var) static FzGlobal fz_global_##name(#name, (void *)&(var), sizeof(var))

#endif
