// RANDINT.ASM: the game's random numbers.
//
// A 32-bit generator of which each call gives the new high word: nearly seed * 10003h + 1,
// but not quite (RandInt below). Its seed is saved with the game (the avatar's randomSeed),
// so the sequence has to be this one exactly.
#include "u8port.h"
#include "randint.h"

static uint32_t seed = 0x0BAD0BADUL;

// The assembly works in 16-bit halves:
//
//	(ax:cx) = 3 * seed		add cx, cx / rcl ax, 1 / add cx, bx / adc ax, seed+2
//	add ax, bx			ax += the old low word, for the * 10000h
//	inc cx				cx += 1
//	adc ax, 0
//
// inc leaves the carry flag alone, so adc adds the carry of add ax, bx (which the
// multiplication by 10003h would have dropped), and the + 1 never carries into the high word.
// So this is not seed * 10003h + 1 once either carry happens (tests/asm_diff.py, RAND).
int16_t RandInt(void)
{
	uint32_t triple = seed * 3;
	uint16_t lo = (uint16_t)(triple + 1);
	uint32_t hi = (triple >> 16) + (seed & 0xFFFF);

	hi += hi >> 16;
	seed = (uint32_t)(uint16_t)hi << 16 | lo;
	return (int16_t)(uint16_t)hi;
}

// A number from low to high, either way round (unsigned). Over the whole 16-bit range the
// assembly skipped the division and so always gave the lower bound; kept.
int16_t Ultima5Random(int16_t a, int16_t b)
{
	uint16_t r = (uint16_t)RandInt();
	uint16_t low = (uint16_t)a;
	uint16_t high = (uint16_t)b;
	uint16_t range;

	if (high < low)
	{
		uint16_t t = high;
		high = low;
		low = t;
	}
	range = (uint16_t)(high - low + 1);
	return (int16_t)(low + (range ? r % range : 0));
}

// The low bit is always set.
void SetRandomSeed(int32_t s)
{
	seed = (uint32_t)s | 1;
}

int32_t GetRandomSeed(void)
{
	return (int32_t)seed;
}

// 0 to n - 1 (unsigned); 0 for 0.
int16_t PseudoRandom(int16_t n)
{
	uint16_t r = (uint16_t)RandInt();

	return (int16_t)(n ? r % (uint16_t)n : 0);
}
