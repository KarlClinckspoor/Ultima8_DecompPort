// Written by tools/gensavefmt.py: how each process class lies in a DOS saved game (savefmt.h).
#include <phapi.h>
#include <new>
#include <typeinfo>
#include "AMUSIC.H"
#include "ANIM.H"
#include "ANIMCALL.H"
#include "ANIMCLAS.H"
#include "ANIMPRIM.H"
#include "AUXFUNCS.H"
#include "BALLS.H"
#include "BARK.H"
#include "BARKFIDG.H"
#include "BIOSTIME.H"
#include "CAMERA.H"
#include "COMBATBR.H"
#include "DSFXMAN.H"
#include "EGG.H"
#include "FLICPLAY.H"
#include "GAMETIME.H"
#include "GRANTPEA.H"
#include "GRAVITY.H"
#include "IRGUMP.H"
#include "ITEM.H"
#include "ITEMCACH.H"
#include "KTIMER.H"
#include "LOITER.H"
#include "NPC.H"
#include "PAGAN.H"
#include "PAL.H"
#include "PATHFIND.H"
#include "PREAMBLE.H"
#include "PROCESS.H"
#include "PROCMON.H"
#include "PROFILER.H"
#include "REFSTORE.H"
#include "SPRITE.H"
#include "STATREST.H"
#include "STDINT.H"
#include "SYSTIMER.H"
#include "U8DISPAT.H"
#include "UPROCESS.H"
#include "WAIT.H"
#include "WORLD.H"
#include "savefmt.h"

// A copy has the virtual tables of its class, which is all that this is for.
template <class T> static void copyOf(void *to, const void *from) { ::new (to) T(*(const T *)from); }

typedef char hostSizeAccurateTimer[sizeof(AccurateTimer) == 47 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAccurateTimer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 19}, {SV_END, 0}};
typedef char hostSizeAdvance[sizeof(Advance) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAdvance[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeAilTimer[sizeof(AilTimer) == 42 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAilTimer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 14}, {SV_END, 0}};
typedef char hostSizeAltitudeFall[sizeof(AltitudeFall) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAltitudeFall[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeAnimPrimitive[sizeof(AnimPrimitive) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAnimPrimitive[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeAnimation[sizeof(Animation) == 64 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAnimation[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 36}, {SV_END, 0}};
typedef char hostSizeAvatarDeathWatch[sizeof(AvatarDeathWatch) == 29 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAvatarDeathWatch[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 1}, {SV_DROPPED, 0}, {SV_END, 0}};
typedef char hostSizeAvatarSwingToggler[sizeof(AvatarSwingToggler) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsAvatarSwingToggler[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeBall[sizeof(Ball) == 44 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBall[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 11}, {SV_DROPPED, 0}, {SV_BYTES, 5}, {SV_END, 0}};
typedef char hostSizeBarkFidget[sizeof(BarkFidget) == 33 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBarkFidget[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 5}, {SV_END, 0}};
typedef char hostSizeBiosTimer[sizeof(BiosTimer) == 46 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBiosTimer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 18}, {SV_DROPPED, 0}, {SV_END, 0}};
typedef char hostSizeBlockEnd[sizeof(BlockEnd) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBlockEnd[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeBlockStart[sizeof(BlockStart) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBlockStart[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeBogusProcess[sizeof(BogusProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBogusProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeBow[sizeof(Bow) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBow[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeBurn[sizeof(Burn) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsBurn[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeCameraProcess[sizeof(CameraProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCameraProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeCarefulStep[sizeof(CarefulStep) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCarefulStep[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeCast1[sizeof(Cast1) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCast1[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeCast2[sizeof(Cast2) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCast2[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeCast3[sizeof(Cast3) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCast3[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeClearFeignDeath[sizeof(ClearFeignDeath) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsClearFeignDeath[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeClimb[sizeof(Climb) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsClimb[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeCombatBrain[sizeof(CombatBrain) == 42 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCombatBrain[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 14}, {SV_END, 0}};
typedef char hostSizeCombatStand[sizeof(CombatStand) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCombatStand[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeCoolKeyboard[sizeof(CoolKeyboard) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsCoolKeyboard[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeDeathGumpProcess[sizeof(DeathGumpProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsDeathGumpProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeDeathLoader[sizeof(DeathLoader) == 29 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsDeathLoader[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 1}, {SV_END, 0}};
typedef char hostSizeDorkProcess[sizeof(DorkProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsDorkProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeDrawWeapon[sizeof(DrawWeapon) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsDrawWeapon[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeDrown[sizeof(Drown) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsDrown[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeEdgeBalance[sizeof(EdgeBalance) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsEdgeBalance[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeEggHatcher[sizeof(EggHatcher) == 29 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsEggHatcher[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 1}, {SV_END, 0}};
typedef char hostSizeEnliven[sizeof(Enliven) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsEnliven[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeEnterCast[sizeof(EnterCast) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsEnterCast[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeExitCast[sizeof(ExitCast) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsExitCast[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeExplode[sizeof(Explode) == 29 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsExplode[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 1}, {SV_END, 0}};
typedef char hostSizeFadeProcess[sizeof(FadeProcess) == 41 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFadeProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 4}, {SV_DROPPED, 0}, {SV_BYTES, 9}, {SV_END, 0}};
typedef char hostSizeFallDown[sizeof(FallDown) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFallDown[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeFallRecDmg[sizeof(FallRecDmg) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFallRecDmg[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeFallRecHurt[sizeof(FallRecHurt) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFallRecHurt[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeFallRecovery[sizeof(FallRecovery) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFallRecovery[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeFidget[sizeof(Fidget) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFidget[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeFidget2[sizeof(Fidget2) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFidget2[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeFlicPlayer[sizeof(FlicPlayer) == 1655 + 14 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFlicPlayer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 1564}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_BYTES, 45}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_BYTES, 6}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_BYTES, 6}, {SV_DROPPED, 0}, {SV_BYTES, 6}, {SV_END, 0}};
typedef char hostSizeFutureAnim[sizeof(FutureAnim) == 44 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsFutureAnim[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 16}, {SV_END, 0}};
typedef char hostSizeGameTime[sizeof(GameTime) == 35 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGameTime[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeGetHit[sizeof(GetHit) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGetHit[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeGetUp[sizeof(GetUp) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGetUp[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeGiveItem[sizeof(GiveItem) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGiveItem[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeGrantPeaceSpell[sizeof(GrantPeaceSpell) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGrantPeaceSpell[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeGravityTracker[sizeof(GravityTracker) == 40 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGravityTracker[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 12}, {SV_DROPPED, 0}, {SV_END, 0}};
typedef char hostSizeGravityTrackerCling[sizeof(GravityTrackerCling) == 42 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGravityTrackerCling[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 12}, {SV_DROPPED, 0}, {SV_BYTES, 2}, {SV_END, 0}};
typedef char hostSizeGumpNotifier[sizeof(GumpNotifier) == 100 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsGumpNotifier[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 72}, {SV_END, 0}};
typedef char hostSizeHeadShaker[sizeof(HeadShaker) == 46 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsHeadShaker[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 18}, {SV_END, 0}};
typedef char hostSizeHighReach[sizeof(HighReach) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsHighReach[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeItemCreator[sizeof(ItemCreator) == 41 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsItemCreator[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 13}, {SV_END, 0}};
typedef char hostSizeItemDestroyer[sizeof(ItemDestroyer) == 32 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsItemDestroyer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 4}, {SV_END, 0}};
typedef char hostSizeKick[sizeof(Kick) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsKick[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeKneel[sizeof(Kneel) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsKneel[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeKneelDown[sizeof(KneelDown) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsKneelDown[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeKneelUp[sizeof(KneelUp) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsKneelUp[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeLedgeClimb[sizeof(LedgeClimb) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsLedgeClimb[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeLedgeSwing[sizeof(LedgeSwing) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsLedgeSwing[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeLoiter[sizeof(Loiter) == 34 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsLoiter[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 6}, {SV_END, 0}};
typedef char hostSizeLookLeft[sizeof(LookLeft) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsLookLeft[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeLookRight[sizeof(LookRight) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsLookRight[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeLowReach[sizeof(LowReach) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsLowReach[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeMainMenuProcess[sizeof(MainMenuProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsMainMenuProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeMakeSemi[sizeof(MakeSemi) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsMakeSemi[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeMidReach[sizeof(MidReach) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsMidReach[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeMusicProcess[sizeof(MusicProcess) == 42 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsMusicProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 14}, {SV_END, 0}};
typedef char hostSizeNinjaFlip[sizeof(NinjaFlip) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsNinjaFlip[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizePaganProcess[sizeof(PaganProcess) == 51 + 11 * sizeof(void *) ? 1 : -1];
static const SaveOp opsPaganProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 18}, {SV_DROPPED, 0}, {SV_BYTES, 4}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_BYTES, 1}, {SV_DROPPED, 0}, {SV_END, 0}};
typedef char hostSizePathFinder[sizeof(PathFinder) == 55 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsPathFinder[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 27}, {SV_END, 0}};
typedef char hostSizePreambleProcess[sizeof(PreambleProcess) == 78 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsPreambleProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 2}, {SV_VTABLE, 4}, {SV_BYTES, 48}, {SV_END, 0}};
typedef char hostSizeProcessMonitor[sizeof(ProcessMonitor) == 48 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsProcessMonitor[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 20}, {SV_END, 0}};
typedef char hostSizeProfiler[sizeof(Profiler) == 42 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsProfiler[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 14}, {SV_END, 0}};
typedef char hostSizeQuickWait[sizeof(QuickWait) == 44 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsQuickWait[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 16}, {SV_END, 0}};
typedef char hostSizeRefreshWorld[sizeof(RefreshWorld) == 30 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsRefreshWorld[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 2}, {SV_END, 0}};
typedef char hostSizeReleaseTrigger[sizeof(ReleaseTrigger) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsReleaseTrigger[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeRestoreMusicProcess[sizeof(RestoreMusicProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsRestoreMusicProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeResultProcess[sizeof(ResultProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsResultProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeRetreat[sizeof(Retreat) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsRetreat[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeRoundTimer[sizeof(RoundTimer) == 30 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsRoundTimer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 2}, {SV_END, 0}};
typedef char hostSizeRun[sizeof(Run) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsRun[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeRunningLeap[sizeof(RunningLeap) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsRunningLeap[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeScheduler[sizeof(Scheduler) == 32 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsScheduler[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 4}, {SV_END, 0}};
typedef char hostSizeScrollProcess[sizeof(ScrollProcess) == 49 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsScrollProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 21}, {SV_END, 0}};
typedef char hostSizeScrollProcessPlusPlus[sizeof(ScrollProcessPlusPlus) == 66 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsScrollProcessPlusPlus[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 38}, {SV_END, 0}};
typedef char hostSizeSheathWeapon[sizeof(SheathWeapon) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSheathWeapon[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeSitDown[sizeof(SitDown) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSitDown[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeSitUp[sizeof(SitUp) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSitUp[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeSoundTimer[sizeof(SoundTimer) == 42 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSoundTimer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 14}, {SV_END, 0}};
typedef char hostSizeSoundTimerIITheSequel[sizeof(SoundTimerIITheSequel) == 42 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSoundTimerIITheSequel[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 14}, {SV_END, 0}};
typedef char hostSizeSpeakerManager[sizeof(SpeakerManager) == 30 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSpeakerManager[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_DROPPED, 0}, {SV_BYTES, 2}, {SV_END, 0}};
typedef char hostSizeSpeechProcess[sizeof(SpeechProcess) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSpeechProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeSprite[sizeof(Sprite) == 42 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSprite[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 14}, {SV_END, 0}};
typedef char hostSizeStand[sizeof(Stand) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsStand[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeStandingLeap[sizeof(StandingLeap) == 74 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsStandingLeap[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 23}, {SV_END, 0}};
typedef char hostSizeStatRestorer[sizeof(StatRestorer) == 44 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsStatRestorer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 16}, {SV_END, 0}};
typedef char hostSizeStdIntHandler[sizeof(StdIntHandler) == 46 + 9 * sizeof(void *) ? 1 : -1];
static const SaveOp opsStdIntHandler[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 3}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 5}, {SV_VTABLE, 3}, {SV_BYTES, 4}, {SV_DROPPED, 0}, {SV_BYTES, 5}, {SV_END, 0}};
typedef char hostSizeStorageData[sizeof(StorageData) == 37 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsStorageData[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_DROPPED, 0}, {SV_BYTES, 9}, {SV_END, 0}};
typedef char hostSizeSuspendAvatar[sizeof(SuspendAvatar) == 29 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSuspendAvatar[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 1}, {SV_END, 0}};
typedef char hostSizeSwingWeapon[sizeof(SwingWeapon) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSwingWeapon[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeSwingWeapon2[sizeof(SwingWeapon2) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSwingWeapon2[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeSystemTimer[sizeof(SystemTimer) == 46 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsSystemTimer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 18}, {SV_END, 0}};
typedef char hostSizeTalk[sizeof(Talk) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsTalk[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeTeleporterProcess[sizeof(TeleporterProcess) == 32 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsTeleporterProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 4}, {SV_END, 0}};
typedef char hostSizeTimer[sizeof(Timer) == 47 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsTimer[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 19}, {SV_END, 0}};
typedef char hostSizeTypeChanger[sizeof(TypeChanger) == 30 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsTypeChanger[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 2}, {SV_END, 0}};
typedef char hostSizeU8Dispatcher[sizeof(U8Dispatcher) == 28 + 7 * sizeof(void *) ? 1 : -1];
static const SaveOp opsU8Dispatcher[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_DOS_PAD, 1}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_END, 0}};
typedef char hostSizeUnkProcess[sizeof(UnkProcess) == 240 + 11 * sizeof(void *) ? 1 : -1];
static const SaveOp opsUnkProcess[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 202}, {SV_INNER, 0}, {SV_INNER, 0}, {SV_BYTES, 2}, {SV_DROPPED, 0}, {SV_DROPPED, 0}, {SV_BYTES, 3}, {SV_DROPPED, 0}, {SV_BYTES, 5}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeUnstunNpc[sizeof(UnstunNpc) == 28 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsUnstunNpc[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_END, 0}};
typedef char hostSizeVertLeap[sizeof(VertLeap) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsVertLeap[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeWait[sizeof(Wait) == 46 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsWait[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 18}, {SV_END, 0}};
typedef char hostSizeWaitForVictim[sizeof(WaitForVictim) == 37 + 5 * sizeof(void *) ? 1 : -1];
static const SaveOp opsWaitForVictim[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 9}, {SV_END, 0}};
typedef char hostSizeWalk[sizeof(Walk) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsWalk[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};
typedef char hostSizeWork[sizeof(Work) == 58 + 6 * sizeof(void *) ? 1 : -1];
static const SaveOp opsWork[] = {{SV_VTABLE, 0}, {SV_BYTES, 20}, {SV_VTABLE, 1}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_VTABLE, 2}, {SV_BYTES, 4}, {SV_KEPT, 0}, {SV_BYTES, 23}, {SV_DROPPED, 0}, {SV_BYTES, 7}, {SV_END, 0}};

const SaveClass saveClasses[] = {
	{"AccurateTimer", &typeid(AccurateTimer), {0x0374, 0x0374}, sizeof(AccurateTimer), 61, opsAccurateTimer, copyOf<AccurateTimer>},
	{"Advance", &typeid(Advance), {0x25EB, 0x25EB}, sizeof(Advance), 76, opsAdvance, copyOf<Advance>},
	{"AilTimer", &typeid(AilTimer), {0x367B, 0x367B}, sizeof(AilTimer), 56, opsAilTimer, copyOf<AilTimer>},
	{"AltitudeFall", &typeid(AltitudeFall), {0x21A7, 0x21A7}, sizeof(AltitudeFall), 76, opsAltitudeFall, copyOf<AltitudeFall>},
	{"AnimPrimitive", &typeid(AnimPrimitive), {0x941B, 0x9443}, sizeof(AnimPrimitive), 76, opsAnimPrimitive, copyOf<AnimPrimitive>},
	{"Animation", &typeid(Animation), {0x0305, 0x0305}, sizeof(Animation), 78, opsAnimation, copyOf<Animation>},
	{"AvatarDeathWatch", &typeid(AvatarDeathWatch), {0x191F, 0x191F}, sizeof(AvatarDeathWatch), 47, opsAvatarDeathWatch, copyOf<AvatarDeathWatch>},
	{"AvatarSwingToggler", &typeid(AvatarSwingToggler), {0x9395, 0x93BD}, sizeof(AvatarSwingToggler), 42, opsAvatarSwingToggler, copyOf<AvatarSwingToggler>},
	{"Ball", &typeid(Ball), {0x2B02, 0x2B02}, sizeof(Ball), 62, opsBall, copyOf<Ball>},
	{"BarkFidget", &typeid(BarkFidget), {0x948F, 0x94B7}, sizeof(BarkFidget), 47, opsBarkFidget, copyOf<BarkFidget>},
	{"BiosTimer", &typeid(BiosTimer), {0x8BA4, 0x8BC2}, sizeof(BiosTimer), 64, opsBiosTimer, copyOf<BiosTimer>},
	{"BlockEnd", &typeid(BlockEnd), {0x1DCB, 0x1DCB}, sizeof(BlockEnd), 76, opsBlockEnd, copyOf<BlockEnd>},
	{"BlockStart", &typeid(BlockStart), {0x1DFF, 0x1DFF}, sizeof(BlockStart), 76, opsBlockStart, copyOf<BlockStart>},
	{"BogusProcess", &typeid(BogusProcess), {0x83C0, 0x83DE}, sizeof(BogusProcess), 42, opsBogusProcess, copyOf<BogusProcess>},
	{"Bow", &typeid(Bow), {0x22DF, 0x22DF}, sizeof(Bow), 76, opsBow, copyOf<Bow>},
	{"Burn", &typeid(Burn), {0x1E67, 0x1E67}, sizeof(Burn), 76, opsBurn, copyOf<Burn>},
	{"CameraProcess", &typeid(CameraProcess), {0x594D, 0x594D}, sizeof(CameraProcess), 42, opsCameraProcess, copyOf<CameraProcess>},
	{"CarefulStep", &typeid(CarefulStep), {0x254F, 0x254F}, sizeof(CarefulStep), 76, opsCarefulStep, copyOf<CarefulStep>},
	{"Cast1", &typeid(Cast1), {0x23E3, 0x23E3}, sizeof(Cast1), 76, opsCast1, copyOf<Cast1>},
	{"Cast2", &typeid(Cast2), {0x23AF, 0x23AF}, sizeof(Cast2), 76, opsCast2, copyOf<Cast2>},
	{"Cast3", &typeid(Cast3), {0x237B, 0x237B}, sizeof(Cast3), 76, opsCast3, copyOf<Cast3>},
	{"ClearFeignDeath", &typeid(ClearFeignDeath), {0x1DA7, 0x1DA7}, sizeof(ClearFeignDeath), 42, opsClearFeignDeath, copyOf<ClearFeignDeath>},
	{"Climb", &typeid(Climb), {0x0AE4, 0x0AE4}, sizeof(Climb), 76, opsClimb, copyOf<Climb>},
	{"CombatBrain", &typeid(CombatBrain), {0x9688, 0x96B0}, sizeof(CombatBrain), 56, opsCombatBrain, copyOf<CombatBrain>},
	{"CombatStand", &typeid(CombatStand), {0x24E7, 0x24E7}, sizeof(CombatStand), 76, opsCombatStand, copyOf<CombatStand>},
	{"CoolKeyboard", &typeid(CoolKeyboard), {0x7225, 0x7239}, sizeof(CoolKeyboard), 42, opsCoolKeyboard, copyOf<CoolKeyboard>},
	{"DeathGumpProcess", &typeid(DeathGumpProcess), {0x1943, 0x1943}, sizeof(DeathGumpProcess), 42, opsDeathGumpProcess, copyOf<DeathGumpProcess>},
	{"DeathLoader", &typeid(DeathLoader), {0x1D83, 0x1D83}, sizeof(DeathLoader), 43, opsDeathLoader, copyOf<DeathLoader>},
	{"DorkProcess", &typeid(DorkProcess), {0x68F1, 0x6905}, sizeof(DorkProcess), 42, opsDorkProcess, copyOf<DorkProcess>},
	{"DrawWeapon", &typeid(DrawWeapon), {0x2687, 0x2687}, sizeof(DrawWeapon), 76, opsDrawWeapon, copyOf<DrawWeapon>},
	{"Drown", &typeid(Drown), {0x1E9B, 0x1E9B}, sizeof(Drown), 76, opsDrown, copyOf<Drown>},
	{"EdgeBalance", &typeid(EdgeBalance), {0x2173, 0x2173}, sizeof(EdgeBalance), 76, opsEdgeBalance, copyOf<EdgeBalance>},
	{"EggHatcher", &typeid(EggHatcher), {0x16B3, 0x16B3}, sizeof(EggHatcher), 43, opsEggHatcher, copyOf<EggHatcher>},
	{"Enliven", &typeid(Enliven), {0x19A7, 0x19A7}, sizeof(Enliven), 42, opsEnliven, copyOf<Enliven>},
	{"EnterCast", &typeid(EnterCast), {0x244B, 0x244B}, sizeof(EnterCast), 76, opsEnterCast, copyOf<EnterCast>},
	{"ExitCast", &typeid(ExitCast), {0x2417, 0x2417}, sizeof(ExitCast), 76, opsExitCast, copyOf<ExitCast>},
	{"Explode", &typeid(Explode), {0x2B2E, 0x2B2E}, sizeof(Explode), 43, opsExplode, copyOf<Explode>},
	{"FadeProcess", &typeid(FadeProcess), {0x118E, 0x118E}, sizeof(FadeProcess), 59, opsFadeProcess, copyOf<FadeProcess>},
	{"FallDown", &typeid(FallDown), {0x18C7, 0x18C7}, sizeof(FallDown), 76, opsFallDown, copyOf<FallDown>},
	{"FallRecDmg", &typeid(FallRecDmg), {0x210B, 0x210B}, sizeof(FallRecDmg), 76, opsFallRecDmg, copyOf<FallRecDmg>},
	{"FallRecHurt", &typeid(FallRecHurt), {0x213F, 0x213F}, sizeof(FallRecHurt), 76, opsFallRecHurt, copyOf<FallRecHurt>},
	{"FallRecovery", &typeid(FallRecovery), {0x24B3, 0x24B3}, sizeof(FallRecovery), 76, opsFallRecovery, copyOf<FallRecovery>},
	{"Fidget", &typeid(Fidget), {0x206F, 0x206F}, sizeof(Fidget), 76, opsFidget, copyOf<Fidget>},
	{"Fidget2", &typeid(Fidget2), {0x203B, 0x203B}, sizeof(Fidget2), 76, opsFidget2, copyOf<Fidget2>},
	{"FlicPlayer", &typeid(FlicPlayer), {0x6C86, 0x6C9A}, sizeof(FlicPlayer), 1705, opsFlicPlayer, copyOf<FlicPlayer>},
	{"FutureAnim", &typeid(FutureAnim), {0x950B, 0x9533}, sizeof(FutureAnim), 58, opsFutureAnim, copyOf<FutureAnim>},
	{"GameTime", &typeid(GameTime), {0x0331, 0x0331}, sizeof(GameTime), 49, opsGameTime, copyOf<GameTime>},
	{"GetHit", &typeid(GetHit), {0x251B, 0x251B}, sizeof(GetHit), 76, opsGetHit, copyOf<GetHit>},
	{"GetUp", &typeid(GetUp), {0x1893, 0x1893}, sizeof(GetUp), 76, opsGetUp, copyOf<GetUp>},
	{"GiveItem", &typeid(GiveItem), {0x1F03, 0x1F03}, sizeof(GiveItem), 76, opsGiveItem, copyOf<GiveItem>},
	{"GrantPeaceSpell", &typeid(GrantPeaceSpell), {0x95A8, 0x95D0}, sizeof(GrantPeaceSpell), 42, opsGrantPeaceSpell, copyOf<GrantPeaceSpell>},
	{"GravityTracker", &typeid(GravityTracker), {0x0B44, 0x0B44}, sizeof(GravityTracker), 58, opsGravityTracker, copyOf<GravityTracker>},
	{"GravityTrackerCling", &typeid(GravityTrackerCling), {0x0AB4, 0x0AB4}, sizeof(GravityTrackerCling), 60, opsGravityTrackerCling, copyOf<GravityTrackerCling>},
	{"GumpNotifier", &typeid(GumpNotifier), {0x6D4D, 0x6D61}, sizeof(GumpNotifier), 114, opsGumpNotifier, copyOf<GumpNotifier>},
	{"HeadShaker", &typeid(HeadShaker), {0x8DBF, 0x8DE7}, sizeof(HeadShaker), 60, opsHeadShaker, copyOf<HeadShaker>},
	{"HighReach", &typeid(HighReach), {0x220F, 0x220F}, sizeof(HighReach), 76, opsHighReach, copyOf<HighReach>},
	{"ItemCreator", &typeid(ItemCreator), {0x9563, 0x958B}, sizeof(ItemCreator), 55, opsItemCreator, copyOf<ItemCreator>},
	{"ItemDestroyer", &typeid(ItemDestroyer), {0x9537, 0x955F}, sizeof(ItemDestroyer), 46, opsItemDestroyer, copyOf<ItemDestroyer>},
	{"Kick", &typeid(Kick), {0x1E33, 0x1E33}, sizeof(Kick), 76, opsKick, copyOf<Kick>},
	{"Kneel", &typeid(Kneel), {0x22AB, 0x22AB}, sizeof(Kneel), 76, opsKneel, copyOf<Kneel>},
	{"KneelDown", &typeid(KneelDown), {0x2007, 0x2007}, sizeof(KneelDown), 76, opsKneelDown, copyOf<KneelDown>},
	{"KneelUp", &typeid(KneelUp), {0x1FD3, 0x1FD3}, sizeof(KneelUp), 76, opsKneelUp, copyOf<KneelUp>},
	{"LedgeClimb", &typeid(LedgeClimb), {0x20A3, 0x20A3}, sizeof(LedgeClimb), 76, opsLedgeClimb, copyOf<LedgeClimb>},
	{"LedgeSwing", &typeid(LedgeSwing), {0x20D7, 0x20D7}, sizeof(LedgeSwing), 76, opsLedgeSwing, copyOf<LedgeSwing>},
	{"Loiter", &typeid(Loiter), {0x9633, 0x965B}, sizeof(Loiter), 48, opsLoiter, copyOf<Loiter>},
	{"LookLeft", &typeid(LookLeft), {0x2347, 0x2347}, sizeof(LookLeft), 76, opsLookLeft, copyOf<LookLeft>},
	{"LookRight", &typeid(LookRight), {0x2313, 0x2313}, sizeof(LookRight), 76, opsLookRight, copyOf<LookRight>},
	{"LowReach", &typeid(LowReach), {0x2277, 0x2277}, sizeof(LowReach), 76, opsLowReach, copyOf<LowReach>},
	{"MainMenuProcess", &typeid(MainMenuProcess), {0x1220, 0x1220}, sizeof(MainMenuProcess), 42, opsMainMenuProcess, copyOf<MainMenuProcess>},
	{"MakeSemi", &typeid(MakeSemi), {0x71D1, 0x71E5}, sizeof(MakeSemi), 42, opsMakeSemi, copyOf<MakeSemi>},
	{"MidReach", &typeid(MidReach), {0x2243, 0x2243}, sizeof(MidReach), 76, opsMidReach, copyOf<MidReach>},
	{"MusicProcess", &typeid(MusicProcess), {0x3163, 0x3163}, sizeof(MusicProcess), 56, opsMusicProcess, copyOf<MusicProcess>},
	{"NinjaFlip", &typeid(NinjaFlip), {0x247F, 0x247F}, sizeof(NinjaFlip), 76, opsNinjaFlip, copyOf<NinjaFlip>},
	{"PaganProcess", &typeid(PaganProcess), {0x71F9, 0x720D}, sizeof(PaganProcess), 89, opsPaganProcess, copyOf<PaganProcess>},
	{"PathFinder", &typeid(PathFinder), {0x9600, 0x9628}, sizeof(PathFinder), 69, opsPathFinder, copyOf<PathFinder>},
	{"PreambleProcess", &typeid(PreambleProcess), {0x1244, 0x1244}, sizeof(PreambleProcess), 94, opsPreambleProcess, copyOf<PreambleProcess>},
	{"ProcessMonitor", &typeid(ProcessMonitor), {0x0485, 0x0485}, sizeof(ProcessMonitor), 62, opsProcessMonitor, copyOf<ProcessMonitor>},
	{"Profiler", &typeid(Profiler), {0x8B6E, 0x8B8C}, sizeof(Profiler), 56, opsProfiler, copyOf<Profiler>},
	{"QuickWait", &typeid(QuickWait), {0x6CB2, 0x6CC6}, sizeof(QuickWait), 58, opsQuickWait, copyOf<QuickWait>},
	{"RefreshWorld", &typeid(RefreshWorld), {0x11FC, 0x11FC}, sizeof(RefreshWorld), 44, opsRefreshWorld, copyOf<RefreshWorld>},
	{"ReleaseTrigger", &typeid(ReleaseTrigger), {0x19EF, 0x19EF}, sizeof(ReleaseTrigger), 42, opsReleaseTrigger, copyOf<ReleaseTrigger>},
	{"RestoreMusicProcess", &typeid(RestoreMusicProcess), {0x1268, 0x1268}, sizeof(RestoreMusicProcess), 42, opsRestoreMusicProcess, copyOf<RestoreMusicProcess>},
	{"ResultProcess", &typeid(ResultProcess), {0x0B18, 0x0B18}, sizeof(ResultProcess), 42, opsResultProcess, copyOf<ResultProcess>},
	{"Retreat", &typeid(Retreat), {0x25B7, 0x25B7}, sizeof(Retreat), 76, opsRetreat, copyOf<Retreat>},
	{"RoundTimer", &typeid(RoundTimer), {0x0400, 0x0400}, sizeof(RoundTimer), 44, opsRoundTimer, copyOf<RoundTimer>},
	{"Run", &typeid(Run), {0x2723, 0x2723}, sizeof(Run), 76, opsRun, copyOf<Run>},
	{"RunningLeap", &typeid(RunningLeap), {0x2583, 0x2583}, sizeof(RunningLeap), 76, opsRunningLeap, copyOf<RunningLeap>},
	{"Scheduler", &typeid(Scheduler), {0x1BA2, 0x1BA2}, sizeof(Scheduler), 46, opsScheduler, copyOf<Scheduler>},
	{"ScrollProcess", &typeid(ScrollProcess), {0x58E9, 0x58E9}, sizeof(ScrollProcess), 63, opsScrollProcess, copyOf<ScrollProcess>},
	{"ScrollProcessPlusPlus", &typeid(ScrollProcessPlusPlus), {0x590D, 0x590D}, sizeof(ScrollProcessPlusPlus), 80, opsScrollProcessPlusPlus, copyOf<ScrollProcessPlusPlus>},
	{"SheathWeapon", &typeid(SheathWeapon), {0x2653, 0x2653}, sizeof(SheathWeapon), 76, opsSheathWeapon, copyOf<SheathWeapon>},
	{"SitDown", &typeid(SitDown), {0x1F9F, 0x1F9F}, sizeof(SitDown), 76, opsSitDown, copyOf<SitDown>},
	{"SitUp", &typeid(SitUp), {0x1F6B, 0x1F6B}, sizeof(SitUp), 76, opsSitUp, copyOf<SitUp>},
	{"SoundTimer", &typeid(SoundTimer), {0x568E, 0x568E}, sizeof(SoundTimer), 56, opsSoundTimer, copyOf<SoundTimer>},
	{"SoundTimerIITheSequel", &typeid(SoundTimerIITheSequel), {0x56BA, 0x56BA}, sizeof(SoundTimerIITheSequel), 56, opsSoundTimerIITheSequel, copyOf<SoundTimerIITheSequel>},
	{"SpeakerManager", &typeid(SpeakerManager), {0x56E6, 0x56E6}, sizeof(SpeakerManager), 48, opsSpeakerManager, copyOf<SpeakerManager>},
	{"SpeechProcess", &typeid(SpeechProcess), {0x19CB, 0x19CB}, sizeof(SpeechProcess), 42, opsSpeechProcess, copyOf<SpeechProcess>},
	{"Sprite", &typeid(Sprite), {0x8DF3, 0x8E1B}, sizeof(Sprite), 56, opsSprite, copyOf<Sprite>},
	{"Stand", &typeid(Stand), {0x26EF, 0x26EF}, sizeof(Stand), 76, opsStand, copyOf<Stand>},
	{"StandingLeap", &typeid(StandingLeap), {0x9450, 0x9478}, sizeof(StandingLeap), 92, opsStandingLeap, copyOf<StandingLeap>},
	{"StatRestorer", &typeid(StatRestorer), {0x027D, 0x027D}, sizeof(StatRestorer), 58, opsStatRestorer, copyOf<StatRestorer>},
	{"StdIntHandler", &typeid(StdIntHandler), {0x8D5C, 0x8D84}, sizeof(StdIntHandler), 72, opsStdIntHandler, copyOf<StdIntHandler>},
	{"StorageData", &typeid(StorageData), {0x02C5, 0x02C5}, sizeof(StorageData), 55, opsStorageData, copyOf<StorageData>},
	{"SuspendAvatar", &typeid(SuspendAvatar), {0x16FB, 0x16FB}, sizeof(SuspendAvatar), 43, opsSuspendAvatar, copyOf<SuspendAvatar>},
	{"SwingWeapon", &typeid(SwingWeapon), {0x261F, 0x261F}, sizeof(SwingWeapon), 76, opsSwingWeapon, copyOf<SwingWeapon>},
	{"SwingWeapon2", &typeid(SwingWeapon2), {0x21DB, 0x21DB}, sizeof(SwingWeapon2), 76, opsSwingWeapon2, copyOf<SwingWeapon2>},
	{"SystemTimer", &typeid(SystemTimer), {0x8AD7, 0x8AF5}, sizeof(SystemTimer), 60, opsSystemTimer, copyOf<SystemTimer>},
	{"Talk", &typeid(Talk), {0x1F37, 0x1F37}, sizeof(Talk), 76, opsTalk, copyOf<Talk>},
	{"TeleporterProcess", &typeid(TeleporterProcess), {0x16D7, 0x16D7}, sizeof(TeleporterProcess), 46, opsTeleporterProcess, copyOf<TeleporterProcess>},
	{"Timer", &typeid(Timer), {0x03A0, 0x03A0}, sizeof(Timer), 61, opsTimer, copyOf<Timer>},
	{"TypeChanger", &typeid(TypeChanger), {0x96E0, 0x9708}, sizeof(TypeChanger), 44, opsTypeChanger, copyOf<TypeChanger>},
	{"U8Dispatcher", &typeid(U8Dispatcher), {0x7390, 0x73A4}, sizeof(U8Dispatcher), 51, opsU8Dispatcher, copyOf<U8Dispatcher>},
	{"UnkProcess", &typeid(UnkProcess), {0x89F7, 0x8A15}, sizeof(UnkProcess), 278, opsUnkProcess, copyOf<UnkProcess>},
	{"UnstunNpc", &typeid(UnstunNpc), {0x18FB, 0x18FB}, sizeof(UnstunNpc), 42, opsUnstunNpc, copyOf<UnstunNpc>},
	{"VertLeap", &typeid(VertLeap), {0x26BB, 0x26BB}, sizeof(VertLeap), 76, opsVertLeap, copyOf<VertLeap>},
	{"Wait", &typeid(Wait), {0x03CC, 0x03CC}, sizeof(Wait), 60, opsWait, copyOf<Wait>},
	{"WaitForVictim", &typeid(WaitForVictim), {0x96B4, 0x96DC}, sizeof(WaitForVictim), 51, opsWaitForVictim, copyOf<WaitForVictim>},
	{"Walk", &typeid(Walk), {0x2757, 0x2757}, sizeof(Walk), 76, opsWalk, copyOf<Walk>},
	{"Work", &typeid(Work), {0x1ECF, 0x1ECF}, sizeof(Work), 76, opsWork, copyOf<Work>},
	{0}
};

// Members with a virtual table of their own, by SV_VTABLE's number; 0 is the object itself.
const uint16 saveMembers[][SAVE_BUILDS] = {{0, 0}, {0x8CC5, 0x8CED}, {0x8D16, 0x8D3E}, {0x8CCD, 0x8CF5}, {0x08A2, 0x08A2}};

// The searches of usecode, kinds 2 to 6 (U8/INTER.C).
const uint16 saveFinders[][SAVE_BUILDS] = {{0x08A2, 0x08A2}, {0x88A6, 0x88C4}, {0x1722, 0x1722}, {0x1726, 0x1726}, {0x0B3C, 0x0B3C}};

const SaveName saveNames[] = {
	{"AccurateTimer", {0x0366, 0x0366}},
	{"AilTimer", {0x3672, 0x3672}},
	{"AnimPrimitive", {0x9400, 0x9428}},
	{"Animation", {0x02FB, 0x02FB}},
	{"BarkFidget", {0x9484, 0x94AC}},
	{"BiosTimer", {0x8B9A, 0x8BB8}},
	{"Camera", {0x58BA, 0x58BA}},
	{"ClearFeignDeath", {0x1D3B, 0x1D3B}},
	{"CombatBrain", {0x967A, 0x96A2}},
	{"CoolKeyboard", {0x71AE, 0x71C2}},
	{"DeathLoader", {0x1D77, 0x1D77}},
	{"Dispatcher", {0x734A, 0x735E}},
	{"EggHatcher", {0x16A8, 0x16A8}},
	{"FlicPlayer", {0x6C52, 0x6C66}},
	{"FutureAnim", {0x9500, 0x9528}},
	{"GameTime", {0x02F2, 0x02F2}},
	{"GrantPeaceSpell", {0x9596, 0x95BE}},
	{"Gravity", {0x0AA2, 0x0AA2}},
	{"HeadShaker", {0x8DB4, 0x8DDC}},
	{"ItemCreator", {0x94E6, 0x950E}},
	{"ItemDestroyer", {0x94F2, 0x951A}},
	{"Loiter", {0x962C, 0x9654}},
	{"Monitor", {0x0424, 0x0424}},
	{"Music", {0x11ED, 0x11ED}},
	{"PaganScroller", {0x71BB, 0x71CF}},
	{"PathFinder", {0x95D4, 0x95FC}},
	{"Preamble", {0x11F3, 0x11F3}},
	{"Profiler", {0x8B04, 0x8B22}},
	{"QuickWait", {0x6C48, 0x6C5C}},
	{"RestoreMusic", {0x11E6, 0x11E6}},
	{"RoundTimer", {0x0356, 0x0356}},
	{"Scheduler", {0x1A50, 0x1A50}},
	{"SoundTimer", {0x5672, 0x5672}},
	{"SoundTimer II: The Sequel", {0x5658, 0x5658}},
	{"SpeakerManager", {0x5649, 0x5649}},
	{"Sprite", {0x8DEC, 0x8E14}},
	{"StatRestorer", {0x0270, 0x0270}},
	{"StdIntHandler", {0x8D4E, 0x8D76}},
	{"StorageData", {0x02AE, 0x02AE}},
	{"SwingToggler", {0x9097, 0x90BF}},
	{"SystemTimer", {0x8AC0, 0x8ADE}},
	{"Teleporter", {0x1680, 0x1680}},
	{"Timer", {0x035B, 0x035B}},
	{"TypeChanger", {0x9660, 0x9688}},
	{"Wait", {0x0361, 0x0361}},
	{"WaitForVictim", {0x966C, 0x9694}},
	{0}
};
