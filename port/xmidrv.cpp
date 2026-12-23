/* xmidrv.cpp: the XMIDI driver DLL, AILXMI.DLL, which Ultima 8 imports its XMI_ calls from
   (lib/AILXMI.DEF). The installer copied it from SOUND\: A16MT32.DLL (the Roland MT-32 through an
   MPU-401) or A16SBFM.DLL (the Sound Blaster's FM chip). Both are Miles' XMIDI driver of AIL 2.14,
   built as a Phar Lap DLL with Origin's changes ("Sound System Modifications 10-13-1993 By Aaron
   Martin"): the bar count is the music's own, set by its CALLBACK_TRIG controllers, the beat and
   bar queries are not advanced, XMI_measure_count gives at least 1 and XMI_branch_index tells
   whether it found the marker.

   Here the driver is Exhume's (runtime/port/sound): xmidi.c, the XMIDI shell, with Synth.rev214
   and Synth.origin1993 set, over mt32.c or yamaha.c. The game's view of the driver is the user's
   own file: XMI_describe_driver gives its description table, read from the DLL's data segment at
   the offset its describe_driver returns, and its device names choose the synthesiser.
   tools/xmicheck.py runs the user's DLL in Unicorn beside this C, call for call, and compares
   what each writes to the hardware and answers.

   The game serves the driver itself (MusicProcess, AMUSIC.CPP, at the table's service rate): no AIL
   timer is registered, as the DLL registered none. Every call holds AIL's lock, as the PIT's
   thread renders the card under it. */
#include <stdio.h>
#include <string.h>
#include "AIL.H"
#include "AMUSIC.H"
extern "C" {
#include "port.h"
#include "sound/aildrv.h"
extern const struct AilFmExt u8OriginFm;	// port/originfm.c
extern int port_fm_music;	// portmain.c: no MT-32 ROMs, so the Sound Blaster's driver in the user's SOUND
}

static struct Xmi {
	int loaded;
	int fallback;	// the driver is SOUND\A16SBFM.DLL, not the AILXMI.DLL the game looks at
	Synth *s;
	struct Xmidi *x;
	drvr_desc desc;
	unsigned char data[0x10000];	// the DLL's data segment: the table and its device names
} xmi;

static uint16 rd16(const unsigned char *p) { return (uint16)(p[0] | p[1] << 8); }

static int has(const unsigned char *p, long n, const char *s)
{
	long k = (long)strlen(s), i;
	for (i = 0; i + k <= n; i++)
		if (!memcmp(p + i, s, (size_t)k))
			return 1;
	return 0;
}

// The DLL: an NE file of two segments, its code (which starts with AIL's driver function table,
// as a .ADV file does) and its data. describe_driver (function 64h) loads its table's offset
// into AX: mov dx,cs:[selector]; mov ax,OFFSET table.
static int load(void)
{
	static unsigned char f[0x20000];
	FILE *fp = port_fm_music ? fopen("SOUND\\A16SBFM.DLL", "rb") : 0;
	long n, ne, segtab, align, code = 0, codelen = 0, data = 0, datalen = 0, t, ddt = -1;
	int i, nseg;

	xmi.fallback = fp != 0;
	if (!fp)
		fp = fopen("AILXMI.DLL", "rb");
	if (!fp)
		return 0;
	n = (long)fread(f, 1, sizeof f, fp);
	fclose(fp);
	if (n < 0x40 || (ne = (long)rd16(f + 0x3c)) + 64 > n || f[ne] != 'N' || f[ne + 1] != 'E')
		return 0;
	nseg = rd16(f + ne + 0x1c);
	segtab = ne + rd16(f + ne + 0x22);
	align = rd16(f + ne + 0x32);
	for (i = 0; i < nseg && i < 2; i++)
	{
		long off = (long)rd16(f + segtab + 8 * i) << align, len = rd16(f + segtab + 8 * i + 2);
		if (!len)
			len = 0x10000;
		if (off + len > n)
			return 0;
		if (i == 0) { code = off; codelen = len; }
		else { data = off; datalen = len; }
	}
	if (!codelen || !datalen)
		return 0;
	for (t = code + 2; t + 4 <= code + codelen && rd16(f + t) != 0xffff; t += 4)
		if (rd16(f + t) == 0x64)
		{
			long p = code + rd16(f + t + 2), k;
			for (k = 0; k < 32 && p + k + 3 <= code + codelen; k++)
				if (f[p + k] == 0xb8)
				{
					ddt = rd16(f + p + k + 1);
					break;
				}
		}
	if (ddt < 0 || ddt + 0x18 > datalen)
		return 0;
	memcpy(xmi.data, f + data, (size_t)datalen);
	const unsigned char *d = xmi.data + ddt;
	xmi.desc.min_API_version = rd16(d);
	xmi.desc.drvr_type = rd16(d + 2);
	memcpy(xmi.desc.data_suffix, d + 4, 4);
	xmi.desc.dev_name_table = xmi.data + rd16(d + 8);
	xmi.desc.default_IO = (int16)rd16(d + 0x0c);
	xmi.desc.default_IRQ = (int16)rd16(d + 0x0e);
	xmi.desc.default_DMA = (int16)rd16(d + 0x10);
	xmi.desc.default_DRQ = (int16)rd16(d + 0x12);
	xmi.desc.service_rate = (int16)rd16(d + 0x14);
	xmi.desc.display_size = rd16(d + 0x16);
	if (has(xmi.data, datalen, "Roland MT-32"))
		xmi.s = mt32_new();
	else if (has(xmi.data, datalen, "Sound Blaster(TM) FM") || has(xmi.data, datalen, "Thunderboard(TM) FM"))
	{
		xmi.s = yamaha_new(DRV_SBFM, &u8OriginFm);
		xmi.s->max_rec_chan = 15;	// MAX_REC_CHAN, 10 as AIL released it: the music plays on 11 to 15 too
	}
	else
		return 0;
	xmi.s->rev214 = 1;
	xmi.s->origin1993 = has(f + code, codelen, "Sound System Modifications 10-13-1993");
	xmi.x = xmidi_new(xmi.s);
	port_log("AILXMI.DLL: %s, %s\n", (char *)xmi.desc.dev_name_table,
		xmi.s->origin1993 ? "Origin's 1993 build of AIL 2.14" : "AIL 2.14");
	return 1;
}

// Every call: the driver loaded (once), and AIL's lock held.
#define XMI(dflt, body) do { \
	if (!xmi.loaded) xmi.loaded = load() ? 1 : -1; \
	if (xmi.loaded < 0) return dflt; \
	ail_lock(); body; ail_unlock(); } while (0)

void *XMI_describe_driver(void)
{
	if (!xmi.loaded)
		xmi.loaded = load() ? 1 : -1;
	if (xmi.loaded < 0)
	{
		port_log("AILXMI.DLL: missing or not an XMIDI driver\n");
		return 0;
	}
	// Music::init has just read AILXMI.DLL itself, and for the MT-32's loads no timbres: the FM chip
	// would play no note.
	if (xmi.fallback)
		Music::mpu_401_device = 0;
	return &xmi.desc;
}

int16 XMI_detect_device(uint16, uint16, uint16, uint16)
{
	XMI(0, (void)0);
	return 1;
}

void XMI_init_driver(uint16, uint16, uint16, uint16) { XMI(, xmidi_init_driver(xmi.x)); }
void pascal XMI_SERVE_DRIVER(void) { XMI(, xmidi_serve(xmi.x)); }
void XMI_shutdown_driver(char *) { XMI(, xmidi_shutdown_driver(xmi.x)); }

int16 XMI_state_table_size(void)
{
	int16 r = 0;
	XMI(0, r = (int16)xmidi_state_size(xmi.x));
	return r;
}

uint16 XMI_default_timbre_cache_size(void)
{
	uint16 r = 0;
	XMI(0, r = (uint16)xmi.s->cache_size(xmi.s));
	return r;
}

void XMI_define_timbre_cache(void *cache_addr, uint16 cache_size)
{
	XMI(, xmi.s->define_cache(xmi.s, (uint8_t *)cache_addr, cache_size));
}

void XMI_install_timbre(int16 bank, int16 patch, void *src_addr)
{
	XMI(, xmi.s->install(xmi.s, (unsigned)bank & 0xff, (unsigned)patch & 0xff, (const uint8_t *)src_addr));
}

HSEQUENCE XMI_register_sequence(void *form_xmid, uint16 sequence_num, void *state_table, void *controller_table)
{
	int r = -1;
	XMI((HSEQUENCE)-1, r = xmidi_register_seq(xmi.x, (uint8_t *)form_xmid, sequence_num, state_table,
		(uint8_t *)controller_table));
	return (HSEQUENCE)r;
}

// A handle is the game's uint16, -1 for none: as an int to xmidi.c.
static int H(HSEQUENCE s) { return (int16)s; }

void XMI_release_sequence_handle(HSEQUENCE s) { XMI(, xmidi_release_seq(xmi.x, H(s))); }
void XMI_start_sequence(HSEQUENCE s) { XMI(, xmidi_start_seq(xmi.x, H(s))); }
void XMI_stop_sequence(HSEQUENCE s) { XMI(, xmidi_stop_seq(xmi.x, H(s))); }
void XMI_resume_sequence(HSEQUENCE s) { XMI(, xmidi_resume_seq(xmi.x, H(s))); }

uint16 XMI_timbre_request(HSEQUENCE s)
{
	uint16 r = 0xffff;
	XMI(0xffff, r = (uint16)xmidi_timbre_request(xmi.x, H(s)));
	return r;
}

uint16 XMI_sequence_status(HSEQUENCE s)
{
	uint16 r = 0;
	XMI(0, r = (uint16)xmidi_seq_status(xmi.x, H(s)));
	return r;
}

void XMI_set_relative_volume(HSEQUENCE s, uint16 percent, uint16 milliseconds)
{
	XMI(, xmidi_set_rel_volume(xmi.x, H(s), percent, milliseconds));
}

void XMI_set_relative_tempo(HSEQUENCE s, uint16 percent, uint16 milliseconds)
{
	XMI(, xmidi_set_rel_tempo(xmi.x, H(s), percent, milliseconds));
}

// Origin's: the bar, but at least 1 (the DLL's own wrapper); -1 for no sequence.
int16 XMI_measure_count(HSEQUENCE s)
{
	int r = -1;
	if (H(s) == -1)
		return -1;
	XMI(-1, r = xmidi_bar_count(xmi.x, H(s)));
	return (int16)(r > 0 ? r : 1);
}

// Origin's: 1 when the sequence has the marker and moved to it, else 0.
int16 XMI_branch_index(HSEQUENCE s, uint16 marker)
{
	int r = 0;
	if (H(s) == -1)
		return 0;
	XMI(0, r = xmidi_branch_index(xmi.x, H(s), marker & 0xff));
	return (int16)r;
}
