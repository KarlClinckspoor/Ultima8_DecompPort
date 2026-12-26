// Stand-ins for what port/asm's drawers take from the port, so that u8edit-rules can draw the editor's
// frames with them (tests/rules.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>
#define SIZE_IS(type, size) static_assert(sizeof(type) == (size), #type)
void *pm_segbase(uint16_t seg);
[[noreturn]] void Fatal(const char *why, ...);
