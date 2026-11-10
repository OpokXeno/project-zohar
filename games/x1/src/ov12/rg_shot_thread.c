#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_shot_thread.h"
#include "ov12/rg_error.h"
#include "ov12/rg_weapon.h"

const char x1_shotThreadAssertThreadNotNil[] = "pThread != NIL";
const char x1_shotThreadSourcePath[] = "../rg_shot_thread.euc.c";
const char x1_shotThreadUnknownStatusFormat[] = "unknown shot thread status %d";

/*
 * Attaches weapon to the thread and creates its shot motion controller, unless the
 * arm type is the back arm. Without a weapon or parent actor the thread is disabled.
 */
static void _SetShotThread(RgShotThread *thread, RgWeapon *weapon, int armType, XrgActor *parentActor) {
    RgShotMotCont *motCont;

    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 0x32);
    }
    motCont = thread->motCont;
    if (motCont != 0) {
        x1_DisposeRgShotMotCont(motCont);
        thread->motCont = 0;
    }
    if (weapon != 0 && parentActor != 0 && x1_RgWeaponGetActor(weapon) != 0) {
        thread->weapon = weapon;
        thread->status = RG_SHOT_THREAD_IDLE;
        if (armType != RG_EQUIP_TYPE_BACK && !(x1_RgWeaponGetControlFlag(weapon) & 0x20)) {
            thread->motCont = x1_CreateRgShotMotCont(parentActor, x1_RgWeaponGetActor(weapon), armType);
        }
    } else {
        motCont = thread->motCont;
        thread->status = RG_SHOT_THREAD_DISABLED;
        thread->weapon = 0;
        if (motCont != 0) {
            x1_DisposeRgShotMotCont(motCont);
            thread->motCont = 0;
        }
    }
    thread->elapsedTime = 0.0f;
    thread->motionId = RG_SHOT_THREAD_NO_MOTION;
}

/* Clears a shot thread to the disabled state with no weapon or motion. */
static void _InitShotThread(RgShotThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 0x59);
    }
    thread->weapon = 0;
    thread->motCont = 0;
    thread->motionId = RG_SHOT_THREAD_NO_MOTION;
    thread->status = RG_SHOT_THREAD_DISABLED;
    thread->elapsedTime = 0.0f;
    thread->active = 0;
}

/* Allocates a shot thread and clears it. */
RgShotThread *x1_CreateRgShotThread(void) {
    RgShotThread *thread;

    thread = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgShotThread), x1_shotThreadSourcePath, 0x69);
    _InitShotThread(thread);
    return thread;
}

/* Detaches the weapon and frees the thread. */
void x1_DisposeRgShotThread(RgShotThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 0x71);
    }
    _SetShotThread(thread, 0, -1, 0);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), thread, x1_shotThreadSourcePath, 0x73);
}

int x1_RgShotThreadGetStatus(RgShotThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 0x7D);
    }
    return thread->status;
}

/* Attaches weapon to the thread for the given arm type and parent actor. */
void x1_RgShotThreadInit(RgShotThread *thread, RgWeapon *weapon, int armType, XrgActor *parentActor) {
    _SetShotThread(thread, weapon, armType, parentActor);
}

/* Stops the motion and any attached shot and returns an enabled thread to idle. */
void x1_RgShotThreadSleep(RgShotThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 0x90);
    }
    if (thread->status != RG_SHOT_THREAD_DISABLED) {
        thread->status = RG_SHOT_THREAD_IDLE;
        thread->motionId = RG_SHOT_THREAD_NO_MOTION;
        if (thread->motCont != 0) {
            x1_RgShotMotContStop(thread->motCont);
        }
        if (x1_RgWeaponIsAttachedShot(thread->weapon) != 0) {
            x1_RgWeaponShotStop(thread->weapon);
        }
        x1_RgWeaponSetdown(thread->weapon);
    }
}

void x1_RgShotThreadMotOff(RgShotThread *thread) {
    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 0xA7);
    }
    if (thread->motCont != 0) {
        x1_DisposeRgShotMotCont(thread->motCont);
        thread->motCont = 0;
    }
}

/*
 * Starts the motion described by info on an enabled thread and marks it active.
 * The motion restarts only when its id changes or the thread is idle.
 */
void x1_RgShotThreadStart(RgShotThread *thread, RgShotMotStartInfo *info) {
    int motion;

    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 0xB6);
    }
    if (thread->status != RG_SHOT_THREAD_DISABLED) {
        if (thread->status == RG_SHOT_THREAD_IDLE || thread->motionId != info->motion) {
            thread->motionId = info->motion;
            thread->frame = info->frame;
            motion = info->motion;
            thread->status = RG_SHOT_THREAD_SETUP;
            thread->duration = info->duration;
            thread->elapsedTime = 0.0f;
            if (motion != RG_SHOT_THREAD_NO_MOTION && thread->motCont != 0) {
                x1_RgShotMotContPlay(thread->motCont, motion);
            }
        }
        thread->active = 1;
    }
}

/* Advances the thread's state machine (setup, shoot, stop) and its motion controller by deltaTime. */
void x1_RgShotThreadPassTime(RgShotThread *thread, float deltaTime) {
    int status;
    int hasAttachedShot;

    if (thread == 0) {
        x1_assert_prog(x1_shotThreadAssertThreadNotNil, x1_shotThreadSourcePath, 218);
    }
    if (thread->status == RG_SHOT_THREAD_DISABLED) {
        return;
    }

    thread->elapsedTime += deltaTime;
    if (x1_RgWeaponGetShotNum(thread->weapon) <= 0.0f) {
        thread->active = 0;
    }

    /* Runs the state machine until a pass leaves the state unchanged. */
    status = thread->status;
    do {
        thread->status = status;
        switch ((unsigned int)status) {
        case RG_SHOT_THREAD_IDLE: break;
        case RG_SHOT_THREAD_SETUP:
            x1_RgWeaponSetup(thread->weapon);
            if (thread->elapsedTime >= thread->frame) {
                thread->shotCount = 0;
                status = RG_SHOT_THREAD_SHOOT;
            }
            break;
        case RG_SHOT_THREAD_SHOOT:
            x1_RgWeaponShot(thread->weapon);
            thread->shotCount++;
            hasAttachedShot = x1_RgWeaponIsAttachedShot(thread->weapon);
            if (thread->active == 0 && hasAttachedShot == 0 && thread->shotCount >= 2U) {
                status = RG_SHOT_THREAD_STOP;
                if (thread->motCont != 0) {
                    x1_RgShotMotContStop(thread->motCont);
                }
            } else if (thread->elapsedTime >= thread->duration) {
                thread->elapsedTime = thread->frame;
                if (thread->motionId != RG_SHOT_THREAD_NO_MOTION && thread->motCont != 0) {
                    x1_RgShotMotContSetFrame(thread->motCont, thread->frame);
                }
            }
            break;
        case RG_SHOT_THREAD_STOP:
            x1_RgWeaponShotStop(thread->weapon);
            status = RG_SHOT_THREAD_IDLE;
            x1_RgWeaponSetdown(thread->weapon);
            break;
        default: x1_RgError(x1_shotThreadUnknownStatusFormat, x1_shotThreadSourcePath, 296, status); break;
        }
    } while (status != thread->status);

    /* Advances the motion controller once the state machine has settled. */
    if (thread->motionId != RG_SHOT_THREAD_NO_MOTION && thread->motCont != 0) {
        x1_RgShotMotContPassTime(thread->motCont, deltaTime);
    }
    thread->active = 0;
}
