#ifndef RPDUMP_H
#define RPDUMP_H

// The replay build's state dump (RPDUMP.C): STATE.OUT, ultima8-portable/docs/EQUIVALENCE.md
// section 4. REPLAY.C calls it at every checkpoint (section 5) with the checkpoint's kind
// (0 light, 1 full, 2 save, 3 final), its index (every checkpoint counted from 0) and its
// game_ms. The CALL section's counts come from REPLAY.C through rp_call_counts (REPLAY.H).

#ifdef __cplusplus
#define RPDUMP_C extern "C"
#else
#define RPDUMP_C
#endif

RPDUMP_C void rp_dump_checkpoint(int kind, unsigned long index, unsigned long game_ms);
// Flushes and closes STATE.OUT (after the final checkpoint); a later checkpoint is not written.
RPDUMP_C void rp_dump_close(void);
// The game is leaving through its own exit (REPLAY.C atExit): the final written next has no
// screen (SCR length 0; contract revision 1.5), the exit systems having restored text mode.
RPDUMP_C void rp_dump_game_exited(void);
// RP_VIDEO_MODE_SET (RPHOOK.H), right after VideoMode::activate's int 10h: after mode 13h the
// DAC is set to all zeros, as the port's palette starts (video.c video_reset).
RPDUMP_C void rp_video_mode_set(int mode);

#endif
