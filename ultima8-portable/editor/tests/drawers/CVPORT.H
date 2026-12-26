// See port.h here.
#pragma once
#include <stdint.h>
struct Point { int16_t x, y; };
struct Rect { int16_t f_00, f_02, f_04, f_06; };
struct Vport
{
	uint16_t seg;
	struct { uint16_t *index; } graphicYtable;
	Rect rect;
};
