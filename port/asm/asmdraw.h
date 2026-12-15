// asmdraw.h: what the port's C++ for the drawing modules shares (port/asm). Each file there replaces
// the .ASM of its name; tools/asmtest.py runs both on the same input and compares what they leave.
#ifndef U8_ASMDRAW_H
#define U8_ASMDRAW_H

#include <stdint.h>
#include <string.h>
extern "C" {
#include "port.h"
}
#include "CVPORT.H"

// The pixels of a viewport, whose seg is the selector of their memory. Offsets from here are 16 bits,
// as from es:0.
inline uint8_t *VpMem(const Vport *vp)
{
	return (uint8_t *)pm_segbase(vp->seg);
}

// The x86 string instructions the drawing modules were written with (rep movsb, rep movsw,
// rep stosb, rep stosw), on a block addressed the way a selector's segment was: by 16-bit
// offsets from its start. Offsets wrap at 64K, the count is cx (16 bits, unsigned; 0 moves
// nothing), and a backward move (std) steps both offsets down. A word is read whole and then
// written, so overlapping moves come out exactly as the instructions left them, including the
// smear of a forward move onto itself.
//
// A block shorter than 64K faulted in DOS past its end; here it runs into the next one.

#define SEGMENT_SIZE 0x10000

// The low word of a 16-bit multiply (imul ax, cx or mul); signed and unsigned agree on it.
inline uint16_t Mul16(uint16_t a, uint16_t b)
{
	return (uint16_t)((uint32_t)a * b);
}

// Moves count units of size bytes (1 for movsb, 2 for movsw) from src:si to dst:di. di and si
// end past the last unit, as the instruction leaves them.
inline void SegMovs(uint8_t *dst, uint16_t &di, const uint8_t *src, uint16_t &si, uint16_t count,
	uint16_t size, bool backward)
{
	if (count == 0)
		return;
	uint32_t bytes = (uint32_t)count * size;

	// When nothing wraps and the copy runs away from the overlap, memmove gives the same bytes.
	if (!backward)
	{
		if (di + bytes <= SEGMENT_SIZE && si + bytes <= SEGMENT_SIZE)
		{
			uint8_t *d = dst + di;
			const uint8_t *s = src + si;
			if ((uintptr_t)s >= (uintptr_t)d || (uintptr_t)(s + bytes) <= (uintptr_t)d)
			{
				memmove(d, s, bytes);
				di = (uint16_t)(di + bytes);
				si = (uint16_t)(si + bytes);
				return;
			}
		}
	}
	else
	{
		uint32_t span = bytes - size;	// from the lowest unit to the first one
		if (di >= span && si >= span && di + size <= SEGMENT_SIZE && si + size <= SEGMENT_SIZE)
		{
			uint8_t *d = dst + di - span;
			const uint8_t *s = src + si - span;
			if ((uintptr_t)s <= (uintptr_t)d || (uintptr_t)(d + bytes) <= (uintptr_t)s)
			{
				memmove(d, s, bytes);
				di = (uint16_t)(di - bytes);
				si = (uint16_t)(si - bytes);
				return;
			}
		}
	}

	uint16_t step = backward ? (uint16_t)-size : size;
	while (count--)
	{
		uint8_t lo = src[si];
		if (size == 2)
		{
			uint8_t hi = src[(uint16_t)(si + 1)];
			dst[di] = lo;
			dst[(uint16_t)(di + 1)] = hi;
		}
		else
			dst[di] = lo;
		di += step;
		si += step;
	}
}

// Stores count units of size bytes (1 for stosb: the low byte of value, 2 for stosw: low byte
// then high byte) at dst:di, forward. di ends past the last unit.
inline void SegStos(uint8_t *dst, uint16_t &di, uint16_t value, uint16_t count, uint16_t size)
{
	uint8_t lo = (uint8_t)value;
	uint8_t hi = size == 2 ? (uint8_t)(value >> 8) : lo;
	uint32_t bytes = (uint32_t)count * size;

	if (lo == hi && di + bytes <= SEGMENT_SIZE)
	{
		memset(dst + di, lo, bytes);
		di = (uint16_t)(di + bytes);
		return;
	}
	while (count--)
	{
		dst[di++] = lo;
		if (size == 2)
			dst[di++] = hi;
	}
}

// Shape frame layout and clip flags shared by the skip drawers (SKIPDRAW.INC).
//
// Each row is a list of skip/run pairs that ends once the frame's width is
// used up:  skip, run, pixels..., skip, run, pixels..., ...
// skip is a count of transparent pixels, run a count of pixels that follow.
// In a compressed frame run holds count*2 + fill; with fill set one pixel
// byte follows and is repeated count times.
//
// A frame is read straight from the shape data as stored (a shape file's frame
// from its compression word on), so the layout is the DOS one: five words, then
// one word per row, packed (compat.h packs every struct after it), little-endian.
struct SKIPFRAME
{
	uint16_t sfFlags;	// SF_COMPRESSED
	int16_t sfWidth;
	int16_t sfHeight;
	int16_t sfXOff;		// hot spot, from the frame's left
	int16_t sfYOff;		// hot spot, from the frame's top
	uint16_t sfRows[1];	// per row, offset of its data from its own entry
};
SIZE_IS(SKIPFRAME, 12);


#define SF_COMPRESSED	1

// Which end of each row, in stored order, the viewport cuts off.
#define CLIP_HEAD	1
#define CLIP_TAIL	2

// The row table entry of a frame's row, and the row's data (which starts
// that many bytes from the entry). Shape data is byte-aligned, so the entry
// is read a byte at a time.
inline const uint8_t *SkipFrameRowEntry(const SKIPFRAME *frame, uint16_t row)
{
	return (const uint8_t *)frame + offsetof(SKIPFRAME, sfRows) + (uint16_t)(row * 2);
}

inline const uint8_t *SkipFrameRowData(const uint8_t *entry)
{
	return entry + (uint16_t)(entry[0] | entry[1] << 8);
}

// The game declares these in several places, with char or void pointers to the frame and the colour
// table; the names have C linkage, so what they are called here does not matter to it.
extern "C" {
int16_t SkipDraw(Vport *vp, int16_t x, int16_t y, const SKIPFRAME *frame);
int16_t FlipSkipDraw(Vport *vp, int16_t x, int16_t y, const SKIPFRAME *frame);
int16_t SkipTransformDraw(Vport *vp, int16_t x, int16_t y, const SKIPFRAME *frame, const uint8_t *remap);
int16_t FlipSkipTransformDraw(Vport *vp, int16_t x, int16_t y, const SKIPFRAME *frame, const uint8_t *remap);
int16_t SkipDoubleTransformDraw(Vport *vp, int16_t x, int16_t y, const SKIPFRAME *frame, const uint8_t *mix);
int16_t FlipSkipDoubleTransformDraw(Vport *vp, int16_t x, int16_t y, const SKIPFRAME *frame, const uint8_t *mix);
int16_t Collision(const SKIPFRAME *frame, Point origin, Point at);
int16_t PutPixel(Vport *vp, int16_t x, int16_t y, int16_t color);
void SaveRect(Vport *vp, void *buffer, Rect *rect);
void RestoreRect(Vport *vp, void *buffer, Rect *rect);
void MoveScreenUp(Vport *, int16_t);
void MoveScreenDown(Vport *, int16_t);
void MoveScreenLeft(Vport *, int16_t);
void MoveScreenRight(Vport *, int16_t);
void MoveScreenUpLeft(Vport *, int16_t, int16_t);
void MoveScreenUpRight(Vport *, int16_t, int16_t);
void MoveScreenDownLeft(Vport *, int16_t, int16_t);
void MoveScreenDownRight(Vport *, int16_t, int16_t);
}

#endif
