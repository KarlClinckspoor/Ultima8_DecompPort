#ifndef RPHOOK_H
#define RPHOOK_H

// Replay hooks: the places where the game takes something from outside (the clock, the keyboard,
// the mouse, file times) or where the portable port pumps its platform layer.
//
// Without REPLAY every macro is exactly the tokens the original source had there, so the
// retail build is unchanged byte for byte (build.py checks this). With REPLAY (build.py
// --replay) the macros call REPLAY.C, which plays a port recording back.
//
// The contract (names, sites, streams): ultima8-portable/docs/EQUIVALENCE.md.

#ifdef REPLAY

void rp_pump(void);

// The port's plat_pump(): one step of the recording.
#define RP_PUMP() rp_pump()

#else

#define RP_PUMP()

#endif

#endif
