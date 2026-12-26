/* mousedrv.h: the mouse as the dispatcher's poll reads it (port/mousedrv.cpp). */
#ifndef MOUSEDRV_H
#define MOUSEDRV_H
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif
/* The next change of the buttons that the poll has not seen, with the position it was made at; with
   none waiting, the buttons and the position now. Only the poll takes changes: int 33h's function 3
   tells how the mouse is now, as DOS's driver does. */
void mouse_poll(uint16_t *buttons, uint16_t *x, uint16_t *y);
#ifdef __cplusplus
}
#endif
#endif
