/* xmistubs.c: what tools/xmicheck.py's library gives port/xmidrv.cpp and Exhume's XMIDI driver in
   place of the port's runtime: the hardware they write, recorded with the service tick it belongs
   to (an MPU-401 byte as chip -1, an FM register as chip << 16 | register); AIL's lock, which
   nothing else takes here; the log; and fopen and fread (Exhume's compat.h makes them bc_fopen and
   bc_fread), which give the shim the driver file the tool names, whatever it asks for. */
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#define NW (1 << 22)
uint32_t xmi_tick;
int xmi_nw;
uint32_t xmi_w_tick[NW];
int32_t xmi_w_chip[NW], xmi_w_val[NW];
const char *xmi_dll;
int port_fm_music;      /* portmain.c's: 0, the driver is the file the tool names */

static void put(int32_t chip, int32_t val)
{
    if (xmi_nw < NW) {
        xmi_w_tick[xmi_nw] = xmi_tick;
        xmi_w_chip[xmi_nw] = chip;
        xmi_w_val[xmi_nw] = val;
        xmi_nw++;
    }
}

void hw_mpu_byte(unsigned b) { put(-1, (int32_t)(b & 0xFF)); }
void hw_opl_write(int chip, unsigned reg, unsigned val) { put(chip << 16 | (int32_t)reg, (int32_t)(val & 0xFF)); }
void hw_opl_mode(int kind) { (void)kind; }
uint64_t ail_now_us(void) { return (uint64_t)xmi_tick * 8333; }
void ail_log(const char *fmt, ...) { (void)fmt; }
void ail_lock(void) {}
void ail_unlock(void) {}

void port_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}

FILE *bc_fopen(const char *path, const char *mode)
{
    (void)path;
    return fopen(xmi_dll, mode);
}

size_t bc_fread(void *b, size_t s, size_t n, FILE *f) { return fread(b, s, n, f); }
