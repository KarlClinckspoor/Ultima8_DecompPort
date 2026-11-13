// COLLIDE: the port's game/u8/collide.cpp (included: compiled as it is, one translation unit;
// included rather than listed in CMakeLists.txt so the world family adds no lines there).
//
// The assembly reaches the frame through a far pointer and walks it with 16-bit offsets in
// the frame's segment, which wrap at 64K; the port walks host memory, which does not. The
// fuzzer passes the whole 64K segment and the frame's offset in it; the glue hands the port a
// pointer into a mirror of the segment (MIRRORS copies end to end), so that where the DOS
// offset wraps the port reads the same bytes. A frame inside the segment, read by rows inside
// the frame, never wraps: the mirror only matters for rows reached through an overflowed row
// number, and for walks that run off a malformed row (gen_world.collide_frame keeps those
// bounded: the segment around the frame has no zero bytes). Furthest the port can read from
// the frame start: 10 + 0xFFFE (row table entry) + 0xFFFF (row data offset) + the walk, which
// progresses at least one column per three bytes outside zero runs of the frame itself.
#include <string.h>

#include "collide.cpp"

#include "fuzzhost.h"

#define MIRRORS 8

static uint8_t mirror[MIRRORS * 0x10000];

FZ_EXPORT int16_t fz_Collision(const uint8_t *seg, uint16_t fo, int16_t ox, int16_t oy, int16_t x, int16_t y)
{
	for (int i = 0; i < MIRRORS; i++)
		memcpy(mirror + i * 0x10000, seg, 0x10000);
	// Point's constructors live in crect.cpp, which is not linked: lay the two out in storage.
	alignas(Point) unsigned char origin[sizeof(Point)], at[sizeof(Point)];
	memcpy(origin, &ox, 2);
	memcpy(origin + 2, &oy, 2);
	memcpy(at, &x, 2);
	memcpy(at + 2, &y, 2);
	return Collision((const SKIPFRAME *)(mirror + fo), *(Point *)origin, *(Point *)at);
}
