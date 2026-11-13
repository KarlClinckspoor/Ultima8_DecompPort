// What the world family's glue files share (glue_worlddata.cpp).
#ifndef GLUE_WORLD_H
#define GLUE_WORLD_H

#include <stdint.h>

// Points ItemData's arrays at the fuzzer's buffers (0 for those a routine does not use).
void fz_set_items(uint16_t *x, uint16_t *y, uint8_t *z, uint16_t *type, uint16_t *status, uint16_t *next);

#endif
