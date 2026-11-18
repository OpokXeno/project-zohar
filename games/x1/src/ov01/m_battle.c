/*
 * OV01 original TU 16: 0x00a31348..0x00a314b8 (6 functions)
 */
#include "common.h"

/* batFlags bits: set once MBattleInit has run, set while paused. */
#define MBATTLE_FLAG_INITIALIZED 0x1
#define MBATTLE_FLAG_PAUSED 0x2

static int batFlags = 0;
static const char battleMBattleInitCalledToDoubleText[32] = "MBattleInit: Called to double";

extern void x1_MOutputDebugStringWarn(const char *format, ...);
extern void x1_MEfObjInit(void);
extern void x1_MEfObjEnabled(short enabled);
extern void x1_MCamInit(void);
extern void x1_MCamExec(void);
extern void x1_MMvInit(void);
extern void x1_MMvExec(void);
extern int x1_MMvIsPlaying(void);
extern void x1_MMvStop(void);
extern void x1_MMv2Init(void);
extern void x1_MMv2Exec(void);
extern void x1_MMv2Stop(void);

void x1_MBattlePause(short pause);

/* Initializes the effect objects, camera and movie players once; returns 0 when already initialized. */
int x1_MBattleInit(void) {
    if (batFlags & MBATTLE_FLAG_INITIALIZED) {
        x1_MOutputDebugStringWarn(battleMBattleInitCalledToDoubleText);
        return 0;
    }

    x1_MEfObjInit();
    x1_MCamInit();
    x1_MMvInit();
    x1_MMv2Init();
    batFlags = MBATTLE_FLAG_INITIALIZED;
    return 1;
}

/* Initializes the battle if needed, then enables the effect objects. */
void x1_MBattleCreate(void) {
    if (!(batFlags & MBATTLE_FLAG_INITIALIZED)) {
        x1_MBattleInit();
    }
    x1_MEfObjInit();
    x1_MEfObjEnabled(1);
}

/* Disables the effect objects, stops both movie players and clears the pause state. */
void x1_MBattleDestroy(void) {
    x1_MEfObjEnabled(0);
    if (x1_MMvIsPlaying() != 0) {
        x1_MMvStop();
    }
    x1_MMv2Stop();
    x1_MBattlePause(0);
}

void x1_MBattleExec(void) {
    x1_MCamExec();
    x1_MMvExec();
    x1_MMv2Exec();
}

extern void x1_MCamShow(float reached);
extern void x1_MMvDrawAgain(void);
extern int x1_StepDrawTick;

/*
 * The battle's camera and movie on the picture of a frame: the camera as it is at the part
 * reached of the logic frame, and the movie's picture again on a frame that starts no logic
 * frame (MBattleExec advanced and drew it on the frame that started one).
 */
void x1_MBattleShow(float reached) {
    x1_MCamShow(reached);
    if (!x1_StepDrawTick) {
        x1_MMvDrawAgain();
    }
}

void x1_MBattlePause(short pause) {
    if (pause != 0) {
        batFlags |= MBATTLE_FLAG_PAUSED;
        return;
    }
    /* Clears the pause bit and bit 0x4, which has no named flag. */
    batFlags &= ~6;
}

int x1_MBattleIsInPause(void) {
    return (batFlags & MBATTLE_FLAG_PAUSED) != 0;
}
