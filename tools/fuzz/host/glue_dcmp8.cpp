// DCMP8: the port's game/sound/dcmp8.cpp (linked as its own object; host/CMakeLists.txt, the
// mouse and misc block).
//
// The assembly (lib/DCMP8.ASM, Speech Compression's decoder) is pascal: DCMP8(src, dest), far
// pointers, the callee pops them. The port takes plain pointers; the fuzzer passes the block
// buffer and the decompression buffer it compares.
#include "u8port.h"
#include "sonarc.h"

#include "fuzzhost.h"

FZ_EXPORT int16_t fz_DCMP8(char *src, char *dest)
{
	return DCMP8(src, dest);
}
