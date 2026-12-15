// dcmp8.cpp: replaces lib/DCMP8.ASM, Speech Compression's 1993 DCMP8 decoder for the speech files
// (SOUND/SONARC.C), linked into U8.EXE as a finished object.
//
// A compressed block: a word, its length in bytes; a word, the number of samples; a word that
// only evens the checksum; a byte, the coding (8 to 21: a row of the width table); a byte, the
// order of the filter; that many filter coefficients, words, the last applied first; then the
// samples, packed least significant bit first. Each sample is a prefix of trailing zeros, which
// picks a width from the row, and that many bits of value. The samples go to dst after `order`
// bytes of history (what dst held), and the filter then adds to each sample, in order, the sum
// of the coefficients times the `order` samples before it, rounded from 1/4096ths.
//
// DOS's offsets are 16 bits, and the reads and writes wrap within their segment; the game's blocks
// are smaller than a segment, so a block whose words say otherwise is a damaged file. One shows here:
// a length word of 0 or 1 has the checksum read 65536 words, past the end of any block the game
// makes, which under Phar Lap faults; the port stops there with port_fatal. A coding outside 8 to
// 21 reads DOS's code after the table as widths; the speech files have none.
#include <stdint.h>
#include "SONARC.H"
extern "C" {
#include "port.h"
}

// Trailing zero bits of each byte value (8 for 0).
static const uint8_t trailing_zeros[256] = {
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 5,
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 6,
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 5,
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 7,
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 5,
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 6,
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 5,
	0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 4, 0, 1, 0, 2, 0, 1, 0, 3, 0, 1, 0, 2, 0, 1, 0, 8,
};

// Per coding, 27 bytes: the bits each prefix length takes (9), the bits of value after it (9),
// and what the value's high byte is XORed with (9).
static const uint8_t width_table[14 * 27] = {
	1, 2, 3, 4, 5, 6, 7, 7, 7, 1, 1, 2, 3, 4, 5, 6,
	7, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1, 2, 3, 4, 5,
	6, 6, 6, 6, 2, 2, 3, 4, 5, 6, 7, 7, 7, 0, 0xFF, 0xFF,
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1, 2, 3, 4, 5, 5, 5, 5, 5, 3,
	3, 4, 5, 6, 7, 7, 7, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 1, 2, 3, 4, 4, 4, 4, 4, 4, 4, 4, 5, 6, 7, 7,
	7, 7, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1, 2, 3, 3,
	3, 3, 3, 3, 3, 5, 5, 6, 7, 7, 7, 7, 7, 7, 0, 0xFF,
	0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 1, 2, 2, 2, 2, 2, 2, 2, 2,
	6, 6, 7, 7, 7, 7, 7, 7, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 1, 1, 1, 1, 1, 1, 1, 1, 1, 7, 7, 7, 7, 7,
	7, 7, 7, 7, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 2, 3,
	4, 5, 6, 7, 8, 8, 1, 1, 1, 2, 3, 4, 5, 6, 7, 0,
	0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 2, 3, 4, 5, 6, 7, 7,
	7, 1, 2, 2, 3, 4, 5, 6, 7, 7, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 0xFF, 0, 2, 3, 4, 5, 6, 6, 6, 6, 1, 3, 3, 4,
	5, 6, 7, 7, 7, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 2,
	3, 4, 5, 5, 5, 5, 5, 1, 4, 4, 5, 6, 7, 7, 7, 7,
	0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 2, 3, 4, 4, 4, 4,
	4, 4, 1, 5, 5, 6, 7, 7, 7, 7, 7, 0, 0, 0xFF, 0xFF, 0xFF,
	0xFF, 0xFF, 0xFF, 0xFF, 0, 2, 3, 3, 3, 3, 3, 3, 3, 1, 6, 6,
	7, 7, 7, 7, 7, 7, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0,
	2, 2, 2, 2, 2, 2, 2, 2, 1, 7, 7, 7, 7, 7, 7, 7,
	7, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
};

// The bit stream, as the assembly keeps it: DX, its next 16 bits; CH, how many of DH's are left.
struct Bits
{
	const uint8_t *src;
	uint16_t dx;
	uint8_t ch;

	// Drops cl bits (shr dx,cl), taking the next byte into DH when DH runs out.
	void drop(uint8_t cl)
	{
		if (ch < cl)
		{
			dx >>= ch;		// what DH had left
			cl -= ch;
			dx = (uint16_t)((dx & 0x00FF) | *src++ << 8);
			ch = 8;
		}
		dx >>= cl;
		ch -= cl;
	}
};

// unpack_samples: count (0 for 65536) samples of the coding into dst.
static void unpack_samples(uint8_t coding, uint16_t count, const uint8_t *src, uint8_t *dst)
{
	const uint8_t *row = width_table + 27 * (uint8_t)(coding - 8);
	Bits b = { src + 2, (uint16_t)(src[0] | src[1] << 8), 8 };

	do
	{
		uint8_t k = trailing_zeros[b.dx & 0xFF];
		b.drop(row[k]);
		uint8_t width = row[k + 9], cl = width & 31;
		uint8_t al = (uint8_t)(b.dx & 0xFF);
		al = (uint8_t)((al >> (cl & 7)) | (al << ((8 - (cl & 7)) & 7)));	// ror al,cl
		uint16_t ax = (uint16_t)(int16_t)(int8_t)al;				// cbw
		ax ^= (uint16_t)(row[k + 18] << 8);
		ax = (uint16_t)(ax << cl);
		*dst++ = (uint8_t)((ax >> 8) ^ 0x80);
		b.drop(width);
	}
	while (--count);
}

// apply_filter: each of count (0 for 65536) samples, from samples[order] on, less the rounded sum
// of the order coefficients times the samples before it (as signed bytes, from 80h).
static void apply_filter(uint16_t order, uint16_t count, uint8_t *samples, const uint8_t *coefficients)
{
	const uint8_t *last = coefficients + 2 * order;

	do
	{
		const uint8_t *s = samples++;
		const uint8_t *c = last;
		uint16_t cx = order;
		int32_t sum = 0;

		do
		{
			int16_t coefficient = (int16_t)(c[0] | c[1] << 8);
			sum += (int32_t)(int8_t)(*s++ ^ 0x80) * coefficient;
			c -= 2;
		}
		while (--cx);
		uint32_t u = (uint32_t)sum;
		*(uint8_t *)s -= (uint8_t)((u >> 12) + (u >> 11 & 1));
	}
	while (--count);
}

// The block's words XOR to ACEDh, or -1 and nothing written; else the samples in dst, and 0.
extern "C" int16 pascal DCMP8(char *src, char *dst)
{
	const uint8_t *in = (const uint8_t *)src;
	uint16_t words = (uint16_t)((in[0] | in[1] << 8) >> 1);
	uint16_t check = 0;

	if (words == 0)
		port_fatal("DCMP8: a speech block of length %u", (unsigned)(in[0] | in[1] << 8));
	for (uint16_t i = 0; i < words; i++)
		check ^= (uint16_t)(in[2 * i] | in[2 * i + 1] << 8);
	if (check != 0xACED)
		return -1;
	uint16_t order = in[7];
	uint16_t count = (uint16_t)(in[2] | in[3] << 8);
	unpack_samples(in[6], count, in + 2 * order + 8, (uint8_t *)dst + order);
	if (order)
		apply_filter(order, count, (uint8_t *)dst, in + 6);
	return 0;
}
