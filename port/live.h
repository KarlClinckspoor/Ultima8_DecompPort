/* live.h: what the port tells an editor over Exhume's link, and what it does for it (port/live.c,
   port/livestate.cpp; docs/LIVE-VIEW.md). */
#ifndef LIVE_H
#define LIVE_H

#ifdef __cplusplus
extern "C" {
#endif

/* main's: what the first frame tells an editor. They are kept, not copied */
void live_init(const char *data, const char *home, const char *mode);
/* main's: the link to the editor at PORT, which started this game (its token is in the environment), with its first
   frame. -1 if there is none. For a game that is on already: f11menu.h's live_join */
int live_start(int port);

/* live.c's, for the game's side */
int live_on(void);
int live_started(void);         /* there was an editor: what it said last may still wait, "quit" above all */
int live_due(int what);         /* is it time for the next one of these? */
enum { LIVE_WHERE, LIVE_STATE, LIVE_PEOPLE };
enum { LIVE_FIELDS = 10 };      /* map, x, y, z, the camera's x, y, z, seconds played, 1 if the player has control,
                                   1 if the Avatar is dead */
void live_where(const int v[LIVE_FIELDS]);
/* n is 8 bytes so that the struct is the same in the packed C++ and in C */
typedef struct LivePart { const void *data; unsigned long long n; } LivePart;
void live_parts(char kind, const LivePart *parts, int count);
void live_state(const LivePart *parts, int count);
/* of each character: slot, x, y, z, shape, frame (all of it: the item arrays have its low byte), status */
enum { LIVE_PERSON = 7 };
void live_people(const unsigned short *v, int count);
/* The scripts that run and what is said, told one by one; live_told sends what is not as it was last time. */
void live_script(int unit, int offset, int item, int pid);
void live_speech(int item, const char *text);
void live_told(void);

/* the game's, for live.c, on the game's thread: 0 or why not */
const char *live_goto(int map, int x, int y, int z);
/* the same while a session is recorded, for a test: as a key, with the place in the recording (HOOKGAME.H's GOTO_KEY) */
const char *live_goto_key(int map, int x, int y, int z);
int live_hits(int npc, int *guarded);                   /* livestate.cpp's: hit points, and whether blows do nothing; -1: no such person */
void u8_goto_key(int map, int x, int y, int z);         /* u8input.cpp's */

/* An item of the running game changed by the editor. SHAPE is what the editor takes SLOT to be: a slot may have
   been given to another item since. */
enum { LIVE_MOVE, LIVE_INTO, LIVE_MAKE, LIVE_MAKEIN, LIVE_REMOVE };
typedef struct LiveItem {
    int what, slot, shape;
    int frame, status, quality, npc, map;       /* of a new one */
    int x, y, z;
    int holder, holder_shape;
} LiveItem;
/* 0, and the item's slot in it->slot, or why not */
const char *live_item(LiveItem *it);

/* what live_due told is due again */
void live_fresh(void);
void live_commands(void);
void port_quit(void);           /* main's: the program ends */
#ifdef __cplusplus
}
void port_live_pass(void);      /* once a pass of the main loop */
void port_live_now(void);       /* the whole of it told at once: a script stops here */
/* whose P is: its own word for it, or what it was started on (a look or a use says it only so) */
class UnkProcess;
int port_script_item(const UnkProcess *p);
/* Which class's code IP is in, and where (port/debug.cpp) */
unsigned char port_script_place(const char *ip, unsigned short *unit, unsigned short *offset);
#endif

#endif
