/* The port's side of tools/dos/rptest.cpp: the port's own platform model, compiled from its
 * sources, acting as the recorder.
 *
 * events.c is included whole (so its statics are reachable), and rptest.py extracts the
 * digitised-sound model from audio.c ("---- Speech ----" to plat_pcm_stop) and u8_getch,
 * u8_kbhit, u8_gets and u8_delay from u8port.cpp into rptest_excerpts.c, included at the end.
 * Everything else events.c calls is stubbed here. record_pump_read, record_checkpoint and
 * record_value are the recorder: each pump's input comes from a seeded generator, and is
 * written as record.c's record_pump_write/record_checkpoint/record_value would write it, so the
 * bytes this side produces are a SESSION.U8R body REPLAY.C must replay in step.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "events.c"

/* ---- stubs ---- */

static port_options test_options;
static int mutex_dummy;

MTY_Mutex *MTY_MutexCreate(void) { return (MTY_Mutex *) &mutex_dummy; }
void MTY_MutexLock(MTY_Mutex *m) { (void) m; }
void MTY_MutexUnlock(MTY_Mutex *m) { (void) m; }
void MTY_Sleep(uint32_t ms) { (void) ms; }
const port_options *options(void) { return &test_options; }
int64_t settings_hold(void) { return 0; }
bool record_replaying(void) { return true; }
bool record_replay_fast(void) { return true; }
void record_pump_write(uint32_t q, const port_event *e, uint32_t c) { (void) q; (void) e; (void) c; }
void test_input_poll(void) {}
int64_t backend_elapsed_us(void) { return 0; }
void video_refresh(bool force) { (void) force; }
void video_view_rect(MTY_Size view, int32_t *x, int32_t *y, int32_t *w, int32_t *h)
{
	(void) view;
	*x = *y = 0;
	*w = 640;
	*h = 400;
}
bool video_write_game_shot(const char *path) { (void) path; return false; }
bool path_join(char *out, size_t size, const char *dir, const char *name)
{
	return snprintf(out, size, "%s/%s", dir, name) < (int) size;
}
void backend_sleep(uint32_t ms) { (void) ms; }
void plat_console_write(const char *text) { (void) text; }

/* ---- the recorder ---- */

static uint8_t *rec;
static size_t rec_len, rec_cap;
static uint32_t rec_idle;
static uint64_t in_state;
uint32_t port_pumps, port_checks, port_values;

static uint32_t in_rand(void)
{
	in_state = in_state * 6364136223846793005ull + 1442695040888963407ull;
	return (uint32_t) (in_state >> 33);
}

static void put_byte(uint8_t b)
{
	if (rec_len == rec_cap) {
		rec_cap = rec_cap ? rec_cap * 2 : 65536;
		rec = realloc(rec, rec_cap);
	}
	rec[rec_len++] = b;
}

/* record.c put_number. */
static void put_number(uint64_t v)
{
	while (v >= 0x80) {
		put_byte((uint8_t) (v | 0x80));
		v >>= 7;
	}
	put_byte((uint8_t) v);
}

static void put_op(int op)
{
	put_byte((uint8_t) op);
	put_number(rec_idle);
	rec_idle = 0;
}

static uint32_t gen_step(void)
{
	uint32_t r = in_rand() % 1000;

	if (r < 600)
		return in_rand() % 6;
	if (r < 950)
		return 5 + in_rand() % 46;
	if (r < 995)
		return 100 + in_rand() % 4901;
	if (r < 999)
		return 100000 + in_rand() % 900001;
	return 3600000;   /* an hour: the clocks pass 2^32 us within a few of these */
}

static const uint16_t some_keys[] = {
	0x1C, 0x1C, 0x1C, 0x01, 0x0E, 0x0F, 0x39, 0x1E, 0x10, 0x02, 0x0D, 0x3B, 0x44, 0x57, 0x58, 0x47, 0x48,
	0x4A, 0x4C, 0x4E, 0x53, 0x11C, 0x135, 0x147, 0x148, 0x149, 0x14B, 0x14D, 0x14F, 0x150, 0x151, 0x152,
	0x153, 0x59, 0x37, 0x2A, 0x1D,
};

static void gen_event(port_event *e)
{
	uint32_t r = in_rand() % 10;

	memset(e, 0, sizeof *e);
	e->pressed = in_rand() % 10 < 7;
	if (r < 4) {
		e->kind = EVENT_KEY;
		e->key = in_rand() % 3 ? some_keys[in_rand() % (sizeof some_keys / sizeof *some_keys)]
			: (uint16_t) (in_rand() % 0x200);
		e->mod = (uint16_t) (in_rand() % 4 ? in_rand() % 0x400 : 0);
	} else if (r < 8) {
		e->kind = EVENT_MOVE;
		e->x = (int16_t) ((int32_t) (in_rand() % 760) - 50);
		e->y = (int16_t) ((int32_t) (in_rand() % 320) - 50);
	} else if (r < 9) {
		e->kind = EVENT_BUTTON;
		e->button = (uint16_t) (1 + in_rand() % 2);
	} else {
		e->kind = EVENT_FOCUS_LOST;
	}
}

/* record.c put_event. */
static void put_event(const port_event *e)
{
	put_byte((uint8_t) (e->kind | (e->pressed ? 0x80 : 0)));
	switch (e->kind) {
	case EVENT_KEY:
		put_number(e->key);
		put_number(e->mod);
		break;
	case EVENT_MOVE:
		put_number((uint16_t) e->x);
		put_number((uint16_t) e->y);
		break;
	case EVENT_BUTTON:
		put_number(e->button);
		break;
	default:
		break;
	}
}

/* The live input of a pump, written as record_pump_write writes it. */
uint32_t record_pump_read(port_event *events, uint32_t max, uint32_t *count)
{
	uint32_t r = in_rand() % 100, step = 0, n = 0;

	port_pumps++;
	if (r >= 25)
		step = gen_step();
	if (r >= 75) {
		n = 1 + in_rand() % 4;
		if (in_rand() % 400 == 0)
			n = max;
		for (uint32_t i = 0; i < n; i++)
			gen_event(&events[i]);
	}
	*count = n;
	if (step == 0 && n == 0) {
		rec_idle++;
	} else if (n == 0) {
		put_op(1);
		put_number(step);
	} else {
		put_op(2);
		put_number(step);
		put_number(n);
		for (uint32_t i = 0; i < n; i++)
			put_event(&events[i]);
	}
	return step;
}

void record_checkpoint(int64_t us)
{
	put_op(4);
	put_number((uint64_t) (us / 1000));
	for (int i = 0; i < 8; i++)
		put_byte((uint8_t) in_rand());
	port_checks++;
}

uint32_t record_value(int tag, uint32_t live)
{
	uint32_t v = in_rand() % 8 == 0 ? 0xFFFFFFFFu : in_rand() * 2654435761u + in_rand();

	(void) live;
	put_op(3);
	put_number((uint32_t) tag);
	put_number(v);
	port_values++;
	return v;
}

/* ---- for the test ---- */

uint16_t port_bios_modifiers(uint16_t mod)
{
	return bios_modifiers((MTY_Mod) mod);
}

uint16_t port_keys_bios_word(uint16_t key, uint16_t mod)
{
	return keys_bios_word((MTY_Key) key, (MTY_Mod) mod);
}

/* The state at program start, and an empty recording whose input comes from seed. */
void port_reset(uint64_t seed)
{
	game_us = 0;
	held_us = 0;
	next_check_us = CHECK_US;
	next_shot_us = 0;
	key_head = key_count = 0;
	pending_scan = -1;
	modifiers = 0;
	mouse_x = mouse_y = 0;
	mouse_buttons = 0;
	mouse_handler = NULL;
	bound_left = 0;
	bound_top = 0;
	bound_right = MOUSE_WIDTH - 1;
	bound_bottom = MOUSE_HEIGHT - 1;
	pit_fn = NULL;
	pit_period_us = 0;
	pit_next_us = 0;
	pumping = false;
	clock_start_us = 0;
	rec_len = 0;
	rec_idle = 0;
	in_state = seed;
	port_pumps = port_checks = port_values = 0;
}

/* record.c record_finish: END with the exit code; the recording's body. */
const uint8_t *port_finish(int code, size_t *length)
{
	uint32_t z = (uint32_t) ((code << 1) ^ (code >> 31));

	put_op(5);
	put_number(z);
	*length = rec_len;
	return rec;
}

/* Direct access for the clock sweeps. */
void port_set_clock(int64_t us) { game_us = us; }
void port_run_pit(void) { run_pit(); }
int64_t port_pit_next(void) { return pit_next_us; }

/* ---- the port's digitised sound (audio.c) and u8port.cpp's keyboard and delay ---- */

#define PCM_BUFFER_SIZE 65536
static MTY_Mutex *pcm_mutex;
static bool silent = true;
static uint8_t pcm_buffer[PCM_BUFFER_SIZE];
static uint32_t pcm_head;
static uint32_t pcm_count;
static uint32_t pcm_rate;
static double pcm_phase;

#include "rptest_excerpts.c"

void port_pcm_reset(void)
{
	game_pcm_rate = game_pcm_count = 0;
	game_pcm_last_us = 0;
	game_pcm_part = 0;
}
