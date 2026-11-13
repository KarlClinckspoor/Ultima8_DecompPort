// RANDINT: the port's game/u8/randint.cpp, compiled here as it is.
//
// The seed is a file-scope static in randint.cpp, and SetRandomSeed cannot set an even seed,
// so the module's source is included into this file (one translation unit, the port's code
// unchanged) to give the fuzzer the seed itself. randint.cpp is not in FUZZ_PORT_SOURCES.
#include "randint.cpp"

#include "fuzzhost.h"

FZ_GLOBAL(randint_seed, seed);

FZ_EXPORT int16_t fz_RandInt(void)
{
	return RandInt();
}

FZ_EXPORT int16_t fz_Ultima5Random(int16_t a, int16_t b)
{
	return Ultima5Random(a, b);
}

FZ_EXPORT void fz_SetRandomSeed(int32_t s)
{
	SetRandomSeed(s);
}

FZ_EXPORT int32_t fz_GetRandomSeed(void)
{
	return GetRandomSeed();
}

FZ_EXPORT int16_t fz_PseudoRandom(int16_t n)
{
	return PseudoRandom(n);
}
