// Call stubs, port side: the log and tables behind fz_stub_call (fzstubs.h). stubs.py
// configures the stubs of the target being run before each case (fz_stub_reset,
// fz_stub_config) and reads the log after each call (fz_stub_count, fz_stub_entry).
#include <string.h>

#include "fuzzhost.h"
#include "fzstubs.h"

#define FZ_STUBS	16
#define FZ_ARGS		8
#define FZ_ROWS		64
#define FZ_COLS		6
#define FZ_LOG_CAP	48	// = stubs.LOG_CAP
#define FZ_DEREF	32	// = stubs.DEREF_MAX

enum { KIND_VALUE, KIND_PTR, KIND_DEREF };

struct FzStub
{
	char name[96];
	int nargs;
	int kinds[FZ_ARGS];
	int nbytes[FZ_ARGS];
	int rows, cols;
	uint16_t table[FZ_ROWS][FZ_COLS];
	int neffects;
	int effects[FZ_COLS][3];	// argument, offset, size
	int count;
};

struct FzEntry
{
	int32_t stub;
	int32_t nargs;
	uint64_t val[FZ_ARGS];
	uint8_t bytes[FZ_ARGS][FZ_DEREF];
};

static FzStub fz_stubs[FZ_STUBS];
static int fz_nstubs;
static FzEntry fz_log[FZ_LOG_CAP];
static int fz_calls;

FZ_EXPORT int fz_stub_log_cap(void)
{
	return FZ_LOG_CAP;
}

FZ_EXPORT void fz_stub_reset(int n)
{
	fz_nstubs = n < FZ_STUBS ? n : FZ_STUBS;
	fz_calls = 0;
	memset(fz_log, 0, sizeof(fz_log));
	for (int i = 0; i < FZ_STUBS; i++)
		fz_stubs[i].count = 0;
}

FZ_EXPORT void fz_stub_config(int i, const char *name, int nargs, const int *kinds, const int *nbytes, int rows,
                              int cols, const uint16_t *table, int neffects, const int *effects)
{
	if (i < 0 || i >= FZ_STUBS)
		return;
	FzStub &s = fz_stubs[i];
	memset(&s, 0, sizeof(s));
	strncpy(s.name, name, sizeof(s.name) - 1);
	s.nargs = nargs < FZ_ARGS ? nargs : FZ_ARGS;
	for (int j = 0; j < s.nargs; j++)
	{
		s.kinds[j] = kinds[j];
		s.nbytes[j] = nbytes[j] < FZ_DEREF ? nbytes[j] : FZ_DEREF;
	}
	s.rows = rows < FZ_ROWS ? rows : FZ_ROWS;
	s.cols = cols < FZ_COLS ? cols : FZ_COLS;
	for (int r = 0; r < s.rows; r++)
		for (int c = 0; c < s.cols; c++)
			s.table[r][c] = table[r * cols + c];
	s.neffects = neffects < FZ_COLS ? neffects : FZ_COLS;
	for (int e = 0; e < s.neffects; e++)
		for (int k = 0; k < 3; k++)
			s.effects[e][k] = effects[e * 3 + k];
}

FZ_EXPORT int fz_stub_count(void)
{
	return fz_calls;
}

FZ_EXPORT FzEntry *fz_stub_entry(int k)
{
	return &fz_log[k];
}

// A call of a stubbed callee from port code. A name the target does not configure is logged
// with stub number -1 (the comparison then fails, naming the call).
uint32_t fz_stub_call(const char *name, int nargs, const FzArg *args)
{
	int i;
	for (i = 0; i < fz_nstubs; i++)
		if (!strcmp(fz_stubs[i].name, name))
			break;
	int k = fz_calls++;
	if (i == fz_nstubs)
	{
		if (k < FZ_LOG_CAP)
		{
			fz_log[k].stub = -1;
			fz_log[k].nargs = nargs;
		}
		return 0;
	}
	FzStub &s = fz_stubs[i];
	if (k < FZ_LOG_CAP)
	{
		FzEntry &e = fz_log[k];
		e.stub = i;
		e.nargs = nargs;
		for (int j = 0; j < nargs && j < FZ_ARGS; j++)
		{
			e.val[j] = args[j].value;
			if (j < s.nargs && s.kinds[j] == KIND_DEREF && args[j].ptr)
				memcpy(e.bytes[j], args[j].ptr, s.nbytes[j]);
		}
	}
	int row = s.count++;
	if (row >= s.rows)
		return 0;
	for (int e = 0; e < s.neffects; e++)
	{
		int a = s.effects[e][0];
		if (a < nargs && args[a].ptr)
		{
			uint8_t *p = (uint8_t *)args[a].ptr + s.effects[e][1];
			uint16_t v = s.table[row][2 + e];
			p[0] = (uint8_t)v;
			if (s.effects[e][2] == 2)
				p[1] = (uint8_t)(v >> 8);
		}
	}
	return s.table[row][0] | (uint32_t)s.table[row][1] << 16;
}
