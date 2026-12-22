/* journey.h: the Hero's journey (port/journey.cpp, port/journeylog.c; docs/JOURNEY.md), a log of where the
   Avatar went and what happened. It only reads the game: no random number, nothing loaded, no memory of the
   game's heap, so a replay with the log on is the same as without it. */
#ifndef JOURNEY_H
#define JOURNEY_H

#ifdef __cplusplus
extern "C" {
#endif
/* FILE: --journey's, or NULL. PLAYER: a player's run, logged in HOME. -1 if FILE cannot be made */
int journey_open(const char *file, const char *home, int player, const char *argv0);
int journey_on(void);
/* V: level, x, y, z, clock, hp, a, b */
void journey_entry(const char *event, const int v[8]);
#ifdef __cplusplus
}

/* Called from the game's source, where the host's build says so (#ifndef __TURBOC__). */
void port_journey_pass(void);		/* once a pass of the main loop */
void port_journey_new(void);		/* a new game's files were unpacked at the start */
void port_journey_saved(short slot);
void port_journey_loaded(short slot);	/* slot 0 is the beginning */
void port_journey_killed(unsigned short npc, unsigned short by);
void port_journey_barked(unsigned short item);
void port_journey_asked(void);		/* the Avatar is offered keywords */
void port_journey_ending(void);
#endif

#endif
