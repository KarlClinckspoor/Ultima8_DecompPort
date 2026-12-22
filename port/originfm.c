/* originfm.c: what Origin's ALE.INC adds to YAMAHA.INC in the FM chip's driver, A16SBFM.DLL, as
   Exhume's extension of its yamaha.c (yamaha.h, struct AilFmExt; port/xmidrv.cpp gives it to the
   synthesiser). The addresses are the DLL's code segment's. ALE.INC's time-variant timbres are not
   here: the 269 of MUSIC.FLX's library are all plain .BNK ones, 14 bytes.

   This is C, apart from xmidrv.cpp, because the game's C++ is compiled with Borland's packed
   structures and Exhume's Yam is not. tools/xmicheck.py --stress compares it with the DLL. */
#include "sound/yamaha.h"

/* TV_switch_voice (0644h): a note off has freed a voice, which goes to the first note without one. */
static void voiceFreed(Yam *y)
{
    int si, bx;

    for (si = 0; si < y->nslots; si++)
        if (y->S_status[si] != YAM_FREE && y->S_voice[si] == 0xFF)
            break;
    if (si == y->nslots)
        return;
    for (bx = 0; bx < y->nvoices; bx++)
        if (y->V_channel[bx] == 0xFF)
            break;
    if (bx == y->nvoices)
        return;
    y->S_voice[si] = (uint8_t)bx;
    y->MIDI_voices[y->S_channel[si]]++;
    y->V_channel[bx] = y->S_channel[si];
    y->S_update[si] = YAM_U_ALL_REGS;
    yam_update_priority(y);
}

/* serve_synth (0767h), after every service: the voices go by priority again 5 times in 120. */
static void servePriorities(Yam *y)
{
    y->pri_accum += 5;
    if (y->pri_accum >= 120)
    {
        y->pri_accum -= 120;
        yam_update_priority(y);
    }
}

/* TV_phase (099Ch), for a timbre the game's library does not have: a silent note. */
static void noPhase(Yam *y, int si)
{
    y->S_type[si] = YAM_BNK_INST;
    y->S_BLOCK[si] = 0x20;
    y->S_duration[si] = 0xFFFF;
    y->S_p_val[si] = 0;
    y->S_v0_val[si] = y->S_v1_val[si] = 0;
    y->S_KSLTL_0[si] = y->S_KSLTL_1[si] = 0;
    y->S_scale_01[si] = 2;
}

const AilFmExt u8OriginFm = {"ALE.INC (A16SBFM.DLL)", 0, noPhase, voiceFreed, servePriorities};
