// Host test of source/U8/REPLAY.C against the port's own platform model (tools/dos/rptest.py
// builds and runs it; rptest_port.c is the port's side).
//
//   rptest [SESSION.U8R]
//
// 1. Keys: keysBiosWord == events.c keys_bios_word for every 16-bit key code with modifiers
//    0..0x3FF, and for keys 0..0x1FF with every 16-bit modifier word; biosModifiers ==
//    bios_modifiers for every modifier word.
// 2. Stream reader: get32 == record.c get_number + the uint32 cast, on random LEB128 strings
//    (long, over-long, cut off).
// 3. Clock: rp_ticks and rp_milliseconds == the port's 64-bit formulas and plat_ticks /
//    plat_milliseconds, for every ms up to 2e7 and random ms over the whole 32-bit range.
// 4. PIT: rp_pit_set + runPit against events.c plat_pit_set + run_pit over random periods,
//    clock jumps (up to days) and restarts: the same handler calls at the same times, and the
//    same pit_next after every step.
// 5. Sound card: rp_pcm_start/queue/pending against audio.c's plat_pcm_* over random rates,
//    counts and clock jumps.
// 6. Record and replay: a scripted "game" runs against the port's model with random input
//    (rptest_port.c records it as record.c would), then against REPLAY.C replaying those bytes;
//    every return value, handler call (PIT, mouse), clock, key, mouse and sound state and
//    checkpoint count must match, and the replay must end on the recording's END.
// 7. With a SESSION.U8R: replays the whole recording (values served as they come), which
//    checks every checkpoint's time against the clock model, and prints the counts for
//    rptest.py to compare with its own decoder.
#include <setjmp.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

#include "REPLAY.C"

extern "C" {
uint16_t port_bios_modifiers(uint16_t mod);
uint16_t port_keys_bios_word(uint16_t key, uint16_t mod);
void port_reset(uint64_t seed);
const uint8_t *port_finish(int code, size_t *length);
void port_set_clock(int64_t us);
void port_run_pit(void);
int64_t port_pit_next(void);
void port_pcm_reset(void);
extern uint32_t port_pumps, port_checks, port_values;

typedef void (*plat_timer_fn)(void);
typedef void (*plat_mouse_fn)(uint16_t events, uint16_t buttons, int16_t x, int16_t y);
void plat_pump(void);
int16_t plat_key_available(void);
uint16_t plat_key_bios(void);
uint16_t plat_key_modifiers(void);
void plat_mouse_state(int16_t *x, int16_t *y, uint16_t *buttons);
void plat_mouse_set_handler(plat_mouse_fn fn);
void plat_mouse_set_bounds(int16_t left, int16_t top, int16_t right, int16_t bottom);
void plat_mouse_move_to(int16_t x, int16_t y);
void plat_pit_set(plat_timer_fn fn, uint32_t period_us);
uint32_t plat_ticks(void);
uint32_t plat_milliseconds(void);
uint64_t plat_microseconds(void);
void plat_pcm_start(uint32_t rate);
int32_t plat_pcm_queue(const uint8_t *samples, int32_t count);
int32_t plat_pcm_pending(void);
uint32_t record_value(int tag, uint32_t live);
int16_t u8_getch(void);
int16_t u8_kbhit(void);
char *u8_gets(char *buffer);
void u8_delay(uint16_t milliseconds);
}

static int failures = 0;

#define CHECK(cond, ...) do { if (!(cond)) { if (failures++ < 20) { printf("FAIL %s:%d: ", __FILE__, __LINE__); \
	printf(__VA_ARGS__); printf("\n"); } } } while (0)

// ------------------------------------------------------------------ host I/O for REPLAY.C

static std::vector<uint8_t> hostData;
static size_t hostAt;
static bool hostHave;
static std::string hostReport;
static jmp_buf hostJump;
static int hostCode;

extern "C" int rp_host_read(unsigned char *buffer, unsigned size)
{
	size_t n;

	if (!hostHave)
		return -1;
	if (buffer == 0)
		return 0;
	n = hostData.size() - hostAt;
	if (n > size)
		n = size;
	memcpy(buffer, hostData.data() + hostAt, n);
	hostAt += n;
	return (int) n;
}

extern "C" void rp_host_report(const char *text)
{
	hostReport = text;
}

extern "C" void rp_host_exit(int code)
{
	hostCode = code;
	longjmp(hostJump, 1);
}

static void replayReset(const std::vector<uint8_t> *data)
{
	resetState();
	hostAt = 0;
	hostHave = data != 0;
	if (data)
		hostData = *data;
	hostReport.clear();
	hostCode = -1;
}

// For the direct tests: the module as after ensure(), with no recording.
static void replayDirect(void)
{
	replayReset(0);
	started = 1;
}

static uint64_t rngState;

static uint32_t rnd(void)
{
	rngState = rngState * 6364136223846793005ull + 1442695040888963407ull;
	return (uint32_t) (rngState >> 33);
}

// ------------------------------------------------------------------ 1. keys

static void testKeys(void)
{
	uint32_t key, mod, n = 0;

	for (key = 0; key < 0x10000; key++)
		for (mod = 0; mod < 0x400; mod++, n++)
		{
			uint16_t want = port_keys_bios_word((uint16_t) key, (uint16_t) mod);
			uint16_t got = keysBiosWord((rp_u16) key, (rp_u16) mod);

			CHECK(want == got, "keys_bios_word(%#x, %#x) = %#x, REPLAY.C %#x", key, mod, want, got);
		}
	for (key = 0; key < 0x200; key++)
		for (mod = 0x400; mod < 0x10000; mod++, n++)
			CHECK(port_keys_bios_word((uint16_t) key, (uint16_t) mod) == keysBiosWord((rp_u16) key, (rp_u16) mod),
				"keys_bios_word(%#x, %#x)", key, mod);
	for (mod = 0; mod < 0x10000; mod++)
		CHECK(port_bios_modifiers((uint16_t) mod) == biosModifiers((rp_u16) mod), "bios_modifiers(%#x)", mod);
	printf("keys: %u (key, modifier) pairs and 65536 modifier words\n", n);
}

// ------------------------------------------------------------------ 2. LEB128

// record.c get_number, then get32's (uint32_t) cast.
static bool refNumber(const std::vector<uint8_t> &d, size_t *at, uint32_t *out)
{
	uint64_t v = 0;
	int shift = 0;

	while (*at < d.size() && shift < 64)
	{
		uint8_t b = d[(*at)++];

		v |= (uint64_t) (b & 0x7F) << shift;
		if (!(b & 0x80))
		{
			*out = (uint32_t) v;
			return true;
		}
		shift += 7;
	}
	*out = (uint32_t) v;
	return false;
}

static void testNumbers(void)
{
	static unsigned char buffer[READ_SIZE];
	int trial;

	rngState = 7;
	for (trial = 0; trial < 200000; trial++)
	{
		std::vector<uint8_t> d;
		int len = 1 + (int) (rnd() % 14), i, ok = 1;
		size_t at = 0;
		uint32_t want, got;
		bool wantOk;

		for (i = 0; i < len; i++)
			d.push_back((uint8_t) ((rnd() & 0x7F) | (i < len - 1 || rnd() % 5 == 0 ? 0x80 : 0)));
		wantOk = refNumber(d, &at, &want);
		replayReset(&d);
		readBuffer = buffer;
		got = get32(&ok);
		CHECK(wantOk == (ok != 0), "get32 ok on %d bytes", len);
		if (wantOk)
			CHECK(want == got && fileAt == at, "get32 = %#x, record.c %#x", got, want);
	}
	printf("stream: 200000 LEB128 strings\n");
}

// ------------------------------------------------------------------ 3. clock

static void testClock(void)
{
	uint64_t i;
	uint32_t ms;

	replayDirect();
	rngState = 11;
	for (i = 0; i < 20000000 + 20000000ull; i++)
	{
		ms = i < 20000000 ? (uint32_t) i : rnd() ^ (rnd() << 16);
		gameMs = ms;
		uint64_t us = (uint64_t) ms * 1000;
		CHECK(rp_ticks() == (uint32_t) (us * 60 / 1000000), "ticks at %u ms", ms);
		CHECK(rp_milliseconds() == (uint32_t) (us / 1000), "milliseconds at %u ms", ms);
		if (i % 97 == 0)
		{
			port_set_clock((int64_t) us);
			CHECK(plat_ticks() == rp_ticks() && plat_milliseconds() == rp_milliseconds(), "plat_ticks at %u ms", ms);
		}
	}
	printf("clock: 4e7 times, up to 2^32 ms (49 days)\n");
}

// ------------------------------------------------------------------ 4. PIT

static std::vector<uint64_t> pitPort, pitReplay;

static void pitPortHandler(void) { pitPort.push_back(plat_microseconds()); }
static void pitReplayHandler(void) { pitReplay.push_back((uint64_t) gameMs * 1000); }

static void testPit(void)
{
	int trial, step;
	uint64_t calls = 0;

	rngState = 13;
	for (trial = 0; trial < 3000; trial++)
	{
		uint64_t us = 0;

		port_reset(1);
		replayDirect();
		rp_pit_set_handler((void *) pitReplayHandler);
		pitPort.clear();
		pitReplay.clear();
		for (step = 0; step < 400; step++)
		{
			uint32_t r = rnd() % 100;

			if (r < 8)
			{
				uint32_t period = rnd() % 4 == 0 ? (1 + rnd() % 100) * 1000 : rnd() % 4 == 0 ? 0 : 1 + rnd() % 3000000;
				int on = rnd() % 5 != 0;

				plat_pit_set(on ? pitPortHandler : NULL, period);
				rp_pit_set(on, period);
			}
			else
			{
				uint32_t jump = rnd() % 50 == 0 ? rnd() % 864000000 : rnd() % 3 == 0 ? rnd() % 200 : rnd() % 3;

				us += (uint64_t) jump * 1000;
				if (us >= 4000000000ull * 1000)
					us = 0;
				port_set_clock((int64_t) us);
				gameMs = (rp_u32) (us / 1000);
				port_run_pit();
				runPit();
			}
			CHECK(pitPort == pitReplay, "PIT calls differ (trial %d step %d)", trial, step);
			CHECK((uint64_t) port_pit_next() == (uint64_t) pitNextMs * 1000 + pitNextUs || !pitOn,
				"pit_next %lld, REPLAY.C %u ms %u us (trial %d step %d)", (long long) port_pit_next(),
				(unsigned) pitNextMs, (unsigned) pitNextUs, trial, step);
			if (pitPort != pitReplay)
				break;
		}
		calls += pitPort.size();
	}
	printf("PIT: 3000 runs of 400 steps, %llu handler calls\n", (unsigned long long) calls);
}

// ------------------------------------------------------------------ 5. sound card

static void testPcm(void)
{
	static uint8_t samples[70000];
	int trial, step;

	rngState = 17;
	for (trial = 0; trial < 3000; trial++)
	{
		uint64_t us = 0;

		port_reset(1);
		port_pcm_reset();
		replayDirect();
		for (step = 0; step < 300; step++)
		{
			uint32_t r = rnd() % 100;

			if (r < 5)
			{
				uint32_t rate = rnd() % 3 ? 11025 : rnd() % 10 == 0 ? 0 : 1 + rnd() % 65535;

				plat_pcm_start(rate);
				rp_pcm_start(rate);
			}
			else if (r < 40)
			{
				uint32_t count = rnd() % 3 ? 128 : rnd() % 65536;
				int32_t want = plat_pcm_queue(samples, (int32_t) count);
				unsigned got = rp_pcm_queue(count);

				CHECK((uint32_t) want == got, "pcm_queue %d, REPLAY.C %u", want, got);
			}
			else if (r < 70)
			{
				int32_t want = plat_pcm_pending();

				CHECK((uint32_t) want == rp_pcm_pending(), "pcm_pending %d, REPLAY.C %lu (trial %d step %d)", want,
					(unsigned long) rp_pcm_pending(), trial, step);
				CHECK((want < 512) == (rp_pcm_hungry() != 0), "pcm_hungry");
			}
			else
			{
				uint32_t jump = rnd() % 40 == 0 ? rnd() % 864000000 : rnd() % 2 ? rnd() % 30 : rnd() % 2000;

				us += (uint64_t) jump * 1000;
				if (us >= 4000000000ull * 1000)
					break;  // REPLAY.C's clock holds 2^32 ms
				port_set_clock((int64_t) us);
				gameMs = (rp_u32) (us / 1000);
			}
		}
	}
	printf("sound card: 3000 runs of 300 steps\n");
}

// ------------------------------------------------------------------ 6. record and replay

static std::vector<uint64_t> *trace;
static uint64_t handlerState;

static uint32_t handlerRnd(void)
{
	handlerState = handlerState * 6364136223846793005ull + 1442695040888963407ull;
	return (uint32_t) (handlerState >> 33);
}

struct PortSide;
struct ReplaySide;
template <class S> static void onPit(void);
template <class S> static void onMouse(unsigned events, unsigned buttons, int x, int y);

struct PortSide
{
	static void pitHandler(void) { onPit<PortSide>(); }
	static void mouseHandler(uint16_t e, uint16_t b, int16_t x, int16_t y) { onMouse<PortSide>(e, b, x, y); }
	static void pump(void) { plat_pump(); }
	static int keyAvailable(void) { return u8_kbhit(); }
	static unsigned keyBios(void) { return plat_key_bios(); }
	static int getch(void) { return u8_getch(); }
	static void gets(char *b) { u8_gets(b); }
	static void delay(unsigned n) { u8_delay((uint16_t) n); }
	static void bounds(int l, int t, int r, int b) { plat_mouse_set_bounds((int16_t) l, (int16_t) t, (int16_t) r, (int16_t) b); }
	static void moveTo(int x, int y) { plat_mouse_move_to((int16_t) x, (int16_t) y); }
	static void mouseOn(int on) { plat_mouse_set_handler(on ? mouseHandler : NULL); }
	static void pitSet(int on, uint32_t period) { plat_pit_set(on ? pitHandler : NULL, period); }
	static void pcmStart(unsigned rate) { plat_pcm_start(rate); }
	static unsigned pcmQueue(unsigned n) { static uint8_t s[65536]; return (unsigned) plat_pcm_queue(s, (int32_t) n); }
	static uint32_t pcmPending(void) { return (uint32_t) plat_pcm_pending(); }
	static uint32_t value(int tag) { return record_value(tag, 0); }
	static unsigned modifiers(void) { return plat_key_modifiers(); }
	static void mouse(int *x, int *y, unsigned *b)
	{
		int16_t mx, my;
		uint16_t mb;

		plat_mouse_state(&mx, &my, &mb);
		*x = mx;
		*y = my;
		*b = mb;
	}
	static uint64_t us(void) { return plat_microseconds(); }
	static uint32_t ticks(void) { return plat_ticks(); }
	static uint32_t checks(void) { return port_checks; }
	static uint32_t pumps(void) { return port_pumps; }
};

struct ReplaySide
{
	static void pitHandler(void) { onPit<ReplaySide>(); }
	static void mouseHandler(unsigned e, unsigned b, int x, int y) { onMouse<ReplaySide>(e, b, x, y); }
	static void pump(void) { rp_pump(); }
	static int keyAvailable(void) { return rp_kbhit(); }
	static unsigned keyBios(void) { return rp_key_bios(); }
	static int getch(void) { return rp_getch(); }
	static void gets(char *b) { rp_gets(b); }
	static void delay(unsigned n) { rp_delay(n); }
	static void bounds(int l, int t, int r, int b) { rp_mouse_set_bounds(l, t, r, b); }
	static void moveTo(int x, int y) { rp_mouse_move_to(x, y); }
	static void mouseOn(int on) { rp_mouse_set_handler(on ? (void *) mouseHandler : 0); }
	static void pitSet(int on, uint32_t period) { rp_pit_set_handler((void *) pitHandler); rp_pit_set(on, period); }
	static void pcmStart(unsigned rate) { rp_pcm_start(rate); }
	static unsigned pcmQueue(unsigned n) { return rp_pcm_queue(n); }
	static uint32_t pcmPending(void) { return (uint32_t) rp_pcm_pending(); }
	static uint32_t value(int tag) { return (uint32_t) rp_value(tag); }
	static unsigned modifiers(void) { return rp_key_modifiers(); }
	static void mouse(int *x, int *y, unsigned *b) { rp_mouse_state(x, y, b); }
	static uint64_t us(void) { return (uint64_t) gameMs * 1000; }
	static uint32_t ticks(void) { return (uint32_t) rp_ticks(); }
	static uint32_t checks(void) { return checkpoints; }
	static uint32_t pumps(void) { return ::pumps; }
};

enum { T_PIT = 1000, T_MOUSE, T_ACTION, T_STATE };

template <class S> static void onPit(void)
{
	uint32_t r = handlerRnd() % 100;

	trace->push_back(T_PIT);
	trace->push_back(S::us());
	// A handler that polls the keyboard (a nested pump does nothing), or sets the timer again.
	if (r < 10)
		trace->push_back((uint64_t) S::keyAvailable());
	else if (r < 13)
		S::pitSet(1, 1000 + handlerRnd() % 30000);
	else if (r < 14)
		S::pitSet(0, 0);
}

template <class S> static void onMouse(unsigned events, unsigned buttons, int x, int y)
{
	trace->push_back(T_MOUSE);
	trace->push_back(events);
	trace->push_back(buttons);
	trace->push_back((uint64_t) (int64_t) x);
	trace->push_back((uint64_t) (int64_t) y);
	if (handlerRnd() % 10 == 0)
		trace->push_back((uint64_t) S::keyAvailable());
}

template <class S> static void script(uint64_t seed, int actions, std::vector<uint64_t> &out)
{
	uint64_t state = seed;
	int i;

	trace = &out;
	handlerState = seed ^ 0x5555;
	S::pitSet(1, 16667);
	S::mouseOn(1);
	for (i = 0; i < actions; i++)
	{
		uint32_t r;
		char line[300];

		state = state * 6364136223846793005ull + 1442695040888963407ull;
		r = (uint32_t) (state >> 33);
		out.push_back(T_ACTION);
		out.push_back(i);
		switch (r % 1000 < 400 ? 0 : 1 + r % 15)
		{
		case 0: S::pump(); break;
		case 1: out.push_back((uint64_t) S::keyAvailable()); break;
		case 2: if (r % 4 == 0) out.push_back(S::keyBios()); break;
		case 3: if (r % 4 == 0) out.push_back((uint64_t) S::getch()); break;
		case 4:
			if (r % 50 == 0)
			{
				S::gets(line);
				for (char *c = line; *c; c++)
					out.push_back((uint8_t) *c);
			}
			break;
		case 5: S::delay((r >> 8) % 120); break;
		case 6: S::bounds((int) ((r >> 4) % 700) - 30, (int) ((r >> 12) % 260) - 30, (int) ((r >> 8) % 700) - 30,
			(int) ((r >> 16) % 260) - 30); break;
		case 7: S::moveTo((int) ((r >> 4) % 800) - 80, (int) ((r >> 12) % 300) - 50); break;
		case 8:
			{
				uint32_t p = (r >> 8) % 3 == 0 ? 0 : (r >> 8) % 3 == 1 ? 1000 * (1 + (r >> 12) % 50) : 1 + (r >> 10) % 70000;

				S::pitSet((r >> 20) % 4 != 0, p);
			}
			break;
		case 9: S::pcmStart((r >> 8) % 2 ? 11025 : (r >> 9) % 65536); break;
		case 10: out.push_back(S::pcmQueue((r >> 8) % 3 ? 128 : (r >> 10) % 65536)); break;
		case 11: out.push_back(S::pcmPending()); break;
		case 12: out.push_back(S::value(1 + (int) ((r >> 8) % 5))); break;
		case 13: S::mouseOn((r >> 8) % 5 != 0); break;
		default:
			{
				int x, y;
				unsigned b;

				S::mouse(&x, &y, &b);
				out.push_back(T_STATE);
				out.push_back(S::modifiers());
				out.push_back((uint64_t) (int64_t) x);
				out.push_back((uint64_t) (int64_t) y);
				out.push_back(b);
				out.push_back(S::us());
				out.push_back(S::ticks());
				out.push_back(S::checks());
				out.push_back(S::pumps());
			}
		}
	}
}

static const char *header(int crlf)
{
	return crlf ? "U8REC 1\r\nversion=test\r\nmusic=a\r\nquantum=1000\r\nrp=2\r\narg=-x\r\nend\r\n"
		: "U8REC 1\nversion=test\nmusic=r\nquantum=1000\nrp=2\nend\n";
}

static void testReplay(void)
{
	int seed;
	uint64_t pumpsTotal = 0, bytes = 0, maxUs = 0;

	for (seed = 1; seed <= 60; seed++)
	{
		// Static: they live across the longjmp out of the replay.
		static std::vector<uint64_t> want, got;
		static std::vector<uint8_t> file;
		const uint8_t *body;
		size_t length;
		const char *h = header(seed % 2);
		int actions = seed <= 50 ? 20000 : 200000;

		want.clear();
		got.clear();

		port_reset((uint64_t) seed * 977);
		port_pcm_reset();
		script<PortSide>((uint64_t) seed, actions, want);
		want.push_back(port_checks);
		want.push_back(port_pumps);
		body = port_finish(0, &length);
		file.assign(h, h + strlen(h));
		file.insert(file.end(), body, body + length);
		pumpsTotal += port_pumps;
		bytes += file.size();
		if (plat_microseconds() > maxUs)
			maxUs = plat_microseconds();

		replayReset(&file);
		if (setjmp(hostJump) == 0)
		{
			script<ReplaySide>((uint64_t) seed, actions, got);
			got.push_back(checkpoints);
			got.push_back(pumps);
			// The recording's END is next. A pump now meets it, unless a checkpoint is due first
			// (then the port's replay would stop on that too: the game ends without that pump).
			CHECK(next.idle == 0 && next.op == OP_END, "seed %d: the replay is not at the recording's END", seed);
			if (gameMs >= nextCheckMs)
				rp_host_exit(-2);
			rp_pump();
			CHECK(false, "seed %d: the replay did not end at the recording's END", seed);
		}
		else
		{
			size_t k = 0;

			while (k < want.size() && k < got.size() && want[k] == got[k])
				k++;
			CHECK(hostCode == -2 || (hostCode == 0 && hostReport.find("end finished: the recording's end (exit code 0)") != std::string::npos),
				"seed %d: ended with %d: %s", seed, hostCode, hostReport.c_str());
			CHECK(want == got, "seed %d: traces differ at entry %zu of %zu/%zu", seed, k, want.size(), got.size());
			CHECK(fileAt == file.size(), "seed %d: %lu of %zu bytes read", seed, (unsigned long) fileAt, file.size());
		}
	}
	printf("record and replay: 60 sessions, %llu pumps, %llu bytes, clock up to %.1f hours\n",
		(unsigned long long) pumpsTotal, (unsigned long long) bytes, maxUs / 3.6e9);
}

// ------------------------------------------------------------------ 7. a real recording

static int testRecording(const char *path)
{
	FILE *f = fopen(path, "rb");
	std::vector<uint8_t> file;
	int c;

	if (!f)
	{
		printf("FAIL cannot open %s\n", path);
		return 1;
	}
	while ((c = fgetc(f)) != EOF)
		file.push_back((uint8_t) c);
	fclose(f);
	replayReset(&file);
	if (setjmp(hostJump) == 0)
	{
		ensure();
		for (;;)
		{
			if (next.idle == 0 && next.op == OP_VALUE)
				rp_value((int) next.a);
			else
				rp_pump();
		}
	}
	printf("recording: exit %d\n%s", hostCode, hostReport.c_str());
	printf("RESULT pumps=%lu events=%lu v1=%lu v2=%lu v3=%lu v4=%lu v5=%lu checks=%lu ms=%lu bytes=%lu\n",
		(unsigned long) pumps, (unsigned long) eventsTaken, (unsigned long) values[1], (unsigned long) values[2],
		(unsigned long) values[3], (unsigned long) values[4], (unsigned long) values[5],
		(unsigned long) checkpoints, (unsigned long) gameMs, (unsigned long) fileAt);
	CHECK(hostCode == 0, "the recording did not replay to its end");
	return 0;
}

int main(int argc, char **argv)
{
	testKeys();
	testNumbers();
	testClock();
	testPit();
	testPcm();
	testReplay();
	if (argc > 1)
		testRecording(argv[1]);
	printf(failures ? "rptest: %d FAILURES\n" : "rptest: all passed\n", failures);
	return failures ? 1 : 0;
}
