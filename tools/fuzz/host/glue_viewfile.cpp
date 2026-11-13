// VIEWFILE: the port's game/u8/viewfile.cpp (ViewFile::parse), included here as it is.
//
// The assembly takes `this` (unused), a far pointer to the offsets, a far pointer to the text,
// the length and the base added to every offset, and scans from offset 0 of the text's segment
// (the fuzzer puts the text there, as Phar Lap's one selector per allocation did).
//
// After the first line parse writes text[edi - 2] with edi a uint32_t. When the first line
// ends at edi = 1 or 0 (an LF first, a one-byte or an empty text) the index wraps to
// FFFFFFFFh or FFFFFFFEh: on a 64-bit host the port writes 4 GB past the text
// (FINDINGS-misc.md V1). To see that write instead of crashing the fuzzer, the glue runs parse
// on a copy of the text placed at the start of a reserved address range of 4 GB + 64K, with
// the page holding text + FFFFFFFEh committed, and guard bytes around the text itself. It
// reports in viewfile_guard which watched bytes changed: bit i (i < 16) the byte at
// text - 16 + i, bit 16 + i the byte at text + size + i, bit 32 + j (j = 0, 1) the byte at
// text + FFFFFFFEh + j; viewfile_wrap holds the bytes at text + FFFFFFFEh and FFFFFFFFh (low,
// high) and viewfile_under those at text - 1 and text - 2.
#include <string.h>

#include "viewfile.cpp"

#include "fuzzhost.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <sys/mman.h>
#endif

#define VF_GUARD 16
#define VF_MAX 0x10000
#define VF_FILL 0xA5
#define VF_PAGE 0x1000
#define VF_HEAD VF_PAGE				// text starts one page into the range
#define VF_WRAP 0xFFFFFFFEull			// where text[(uint32_t)(0 - 2)] lands

static uint64_t viewfile_guard;
static uint16_t viewfile_wrap;
static uint16_t viewfile_under;
FZ_GLOBAL(viewfile_guard, viewfile_guard);
FZ_GLOBAL(viewfile_wrap, viewfile_wrap);
FZ_GLOBAL(viewfile_under, viewfile_under);

static char *vf_range;

static char *vf_setup(void)
{
	if (vf_range)
		return vf_range;
	uint64_t wrapPage = (VF_HEAD + VF_WRAP) & ~(uint64_t)(VF_PAGE - 1);
	uint64_t total = wrapPage + 2 * VF_PAGE;
#if defined(_WIN32)
	char *r = (char *)VirtualAlloc(NULL, (SIZE_T)total, MEM_RESERVE, PAGE_NOACCESS);
	if (!r)
		return NULL;
	VirtualAlloc(r, VF_HEAD + VF_MAX + VF_PAGE, MEM_COMMIT, PAGE_READWRITE);
	VirtualAlloc(r + wrapPage, 2 * VF_PAGE, MEM_COMMIT, PAGE_READWRITE);
#else
	char *r = (char *)mmap(NULL, total, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
	if (r == MAP_FAILED)
		return NULL;
	mprotect(r, VF_HEAD + VF_MAX + VF_PAGE, PROT_READ | PROT_WRITE);
	mprotect(r + wrapPage, 2 * VF_PAGE, PROT_READ | PROT_WRITE);
#endif
	vf_range = r;
	return r;
}

// text: the text buffer (size bytes, the DOS segment from offset 0); len: the length passed
// to parse (at most size). Returns -32768 if the address range could not be reserved.
FZ_EXPORT int16_t fz_ViewFileParse(uint32_t *offsets, char *text, uint32_t len, uint32_t base, uint32_t size)
{
	char *r = vf_setup();
	if (!r)
		return -32768;
	if (size > VF_MAX)
		size = VF_MAX;
	char *t = r + VF_HEAD;
	memset(t - VF_GUARD, VF_FILL, VF_GUARD + size + VF_GUARD);
	memcpy(t, text, size);
	t[VF_WRAP] = (char)VF_FILL;
	t[VF_WRAP + 1] = (char)VF_FILL;
	alignas(ViewFile) unsigned char storage[sizeof(ViewFile)];
	memset(storage, 0, sizeof(storage));
	// parse reads no member; the object is raw storage (ViewFile's constructor is in
	// debugump.cpp, which this host does not link).
	int16_t lines = ((ViewFile *)storage)->parse(offsets, t, len, base);
	memcpy(text, t, size);
	viewfile_guard = 0;
	for (int i = 0; i < VF_GUARD; i++)
	{
		if ((uint8_t)t[i - VF_GUARD] != VF_FILL)
			viewfile_guard |= 1ull << i;
		if ((uint8_t)t[size + i] != VF_FILL)
			viewfile_guard |= 1ull << (VF_GUARD + i);
	}
	for (int j = 0; j < 2; j++)
		if ((uint8_t)t[VF_WRAP + j] != VF_FILL)
			viewfile_guard |= 1ull << (32 + j);
	viewfile_wrap = (uint16_t)((uint8_t)t[VF_WRAP] | ((uint8_t)t[VF_WRAP + 1] << 8));
	viewfile_under = (uint16_t)((uint8_t)t[-1] | ((uint8_t)t[-2] << 8));
	return lines;
}
