/* Weak stand-ins for the functions of the shooting game overlay that the robot, weapon and
 * data files call and whose own files (xrg_sound.c, rg_draw.c) are not in the build yet.
 *
 * Each one is a weak definition: the real function replaces it at link time when its file
 * joins the build, and the stand-in is then deleted from this file. A robot or weapon
 * without a sound driver or a view rings and draws nothing, which is what these do. */
#include "x1_run_report.h"

#include "ov12/rg_draw.h"
#include "ov12/xrg_sound.h"

#define X1_PENDING __attribute__((weak))

/* ---- Sound objects (ov12/xrg_sound.c) ---- */
X1_PENDING void x1_DisposeXrgSound(XrgSound *sound) {
    X1_PENDING_CALLED();
    (void)sound;
}
X1_PENDING void x1_XrgSoundPassTime(XrgSound *sound, float dt) {
    X1_PENDING_CALLED();
    (void)sound;
    (void)dt;
}
X1_PENDING void x1_XrgSoundRing(XrgSound *sound, int soundId) {
    X1_PENDING_CALLED();
    (void)sound;
    (void)soundId;
}
X1_PENDING void x1_XrgSoundRingMoving(XrgSound *sound, int forceRestart, float timer) {
    X1_PENDING_CALLED();
    (void)sound;
    (void)forceRestart;
    (void)timer;
}
X1_PENDING void x1_XrgSoundRingStopMoving(XrgSound *sound) {
    X1_PENDING_CALLED();
    (void)sound;
}
X1_PENDING void x1_XrgSoundRingVol(XrgSound *sound, int soundId, int gain) {
    X1_PENDING_CALLED();
    (void)sound;
    (void)soundId;
    (void)gain;
}

/* ---- Views of the scene renderer (ov12/rg_draw.c) ---- */
X1_PENDING int x1_RgDrawViewIsPointInView(RgDrawView *pView, const RgVector position, float margin) {
    X1_PENDING_CALLED();
    (void)pView;
    (void)position;
    (void)margin;
    return 0;
}
