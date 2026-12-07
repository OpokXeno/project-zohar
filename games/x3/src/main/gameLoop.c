#include "common.h"
#include "shared.h"
#include "main/soundCommand.h"
#include "main/gameLoop.h"
#include "main/stageState.h"
#include "main/xgl_2.h"
#include "main/control_entry.h"
#include "main/pxyProfile.h"
#include "main/runtime.h"
#include "main/xgl_font.h"

#include "quadword.h"
#include "vu0_macro.h"
#include "main/messageRuntime.h"
#include "main/sound_driver.h"
#include "main/xgl_pad.h"
#include "main/optionsSceneReturn.h"

/* slotSetupMode0 arguments used under LOOP_FLAG_SLOT_SETUP. */
#define GAME_LOOP_SLOT_INDEX 0xA0
#define GAME_LOOP_SLOT_SETUP_VALUE 0x22
/* GameLoopBlock.displayFlags bit: apply the GIF state timings. */
#define GAME_LOOP_DISPLAY_FLAG_TIMINGS 1

extern const char *x3_gProfileAiLabel;
extern const char *x3_gProfileCameraLabel;
extern const char *x3_gProfileActorDoitLabel;
extern const char *x3_gProfileActorDispLabel;
extern const char *x3_gProfileEffectLabel;
extern const char *x3_gProfileTalkLabel;
extern const char *x3_gProfileObjLabel;
extern signed char x3_gVsyncsPerFrame;

/* Callees of the game loop (prototypes as their owning TUs declare them, or as far as known). */
int x3_soundWaitAndInitSlots(void);
void x3_synopsisShow(void);
void x3_gameRoutineStackReset(void);
s32 x3_gameRoutineReplace(int nativeStateRoutine, int repeatRequest);
void x3_soundCueUpdate(void);
int x3_gameRoutineStackRun(void);
void x3_gameLoopStartMenuUpdate(void);
void x3_gameLoopSceneUpdate(void);
void x3_gameLoopSceneDisplay(void);
int x3_gameRuntimeFullReset(void);
int x3_slotSetupMode0(int slotIndex, int setupValue, int valueCount);
void x3_pxySetTranslucentFirstAll(void);
void x3_XenoActorSetShadowPlanes(float a, float b);
void x3_pxySetFieldMode(int mode);
void x3_pxySetSyncMode(int mode);
void x3_pxySetColorScale(Vector4 *color);
void x3_pxyEnableFlag8(void);
void x3_messageSystemStep(void);
void x3_cameraActorFalloffUpdate(void);
float x3_pxyProfileEndMs(const char *name);
void x3_XenoActorDisp(void);
XglCamera *x3_xglStudioGetActiveCamera(void);
void x3_VibrationEngine(void);
Vector4 *x3_MMathCalcDirVector(Vector4 *outVector, const Vector4 *fromPoint, const Vector4 *toPoint);
Matrix4 *x3_MMathRotateMatrixY(Matrix4 *outMatrix, Matrix4 *matrix, float angle);
Matrix4 *x3_MMathInvertAffineMatrix(Matrix4 *outMatrix, float *inputMatrix);
void x3_gifStateSetTimings(int first, int second, int third);
void x3_gifStateResetTimings(void);
void x3_RgDispModelLatchPrevious(void);
void x3_sbRunThreads(void);
void x3_elevatorStepAll(void);
void x3_slotRunCallbacks(void);
void x3_mapUnitUpdateAll(void);
void x3_XenoActorDoit(void);
void x3_cameraUpdateFrame(void);
void x3_interactTargetFrameDriver(void);
void x3_mapUnitEffectsPass(void);
void x3_sefFrameUpdate(void);
float x3_pxyProfileGetMsUnchecked(const char *name);

/* Game loop: clears the loop flags and shows the synopsis, returning at once when LOOP_FLAG_ABORT is set. Otherwise
 * it resets the scheduler and runs gameRoutineStackRun once per frame: with LOOP_FLAG_FRAME_ENABLED the sound and
 * cue updates, and with LOOP_FLAG_SCENE_ENABLED the profile reset, the start menu, the scene update and the scene
 * display. After the loop it waits for the sound and initialises the slots. */
void x3_Game(void) {
    GameLoopBlock *loopBlock;

    x3_xglSleep();
    loopBlock = GAME_LOOP_BLOCK;
    loopBlock->loopFlags = 0;
    x3_gVsyncsPerFrame = 2;
    x3_synopsisShow();
    if (loopBlock->loopFlags & LOOP_FLAG_ABORT) {
        return;
    }
    x3_gameRoutineStackReset();
    x3_gameRoutineReplace((int)x3_gameRuntimeFullReset, 0);
    while (x3_xglSleep(), x3_gameRoutineStackRun()) {
        /* Reassigned each frame; the second set also keeps the pointer's base unknown to the scheduler. */
        loopBlock = GAME_LOOP_BLOCK;
        if (loopBlock->loopFlags & LOOP_FLAG_FRAME_ENABLED) {
            x3_musicQueueUpdate();
            x3_soundCueUpdate();
            if (loopBlock->loopFlags & LOOP_FLAG_SCENE_ENABLED) {
                x3_pxyProfileClearEntries();
                x3_gameLoopStartMenuUpdate();
                x3_gameLoopSceneUpdate();
                x3_gameLoopSceneDisplay();
            }
        }
    }
    x3_soundWaitAndInitSlots();
}

/* Each call keeps its VU0 result in its own 16-byte stack slot, which gives the original's frame layout. */
static inline float GameLoopSin(float angle) {
    Vector4 sinSlot;

    Vu0Sin(sinSlot.x, angle);
    return sinSlot.x;
}

/* Cosine through Vu0Cos, with the same stack slot as GameLoopSin. */
static inline float GameLoopCos(float angle) {
    Vector4 cosSlot;

    Vu0Cos(cosSlot.x, angle);
    return cosSlot.x;
}

/* Per-frame scene update: vibration, the camera-aim view setup and the draw state, then the script threads, the
 * map flags and the timed object, actor, camera and effect updates, which fill the profile fields of GameLoopBlock. */
void x3_gameLoopSceneUpdate(void) {
    GameLoopBlock *loopBlock;
    GameLoopBlock *timings;
    XglCamera *camera;
    Vector4Elements aimPoint;
    int loopFlags;

    x3_VibrationEngine();
    loopBlock = GAME_LOOP_BLOCK;
    loopFlags = loopBlock->loopFlags;
    /* The local and the member are mixed on purpose: using only one of the two in this test does not match. */
    if ((loopFlags & LOOP_FLAG_START_MENU_OPEN) && !(loopBlock->loopFlags & LOOP_FLAG_STEP_FRAME)) {
        return;
    }

    /* Aim point: the camera position plus the unit view vector built from its pitch (x) and yaw (y). */
    camera = x3_xglStudioGetActiveCamera();
    loopBlock->camera = camera;
    aimPoint.component[0] = -GameLoopSin(camera->travel.rotation.y) * GameLoopCos(camera->travel.rotation.x);
    aimPoint.component[1] = GameLoopSin(camera->travel.rotation.x);
    aimPoint.component[2] = -GameLoopCos(camera->travel.rotation.y) * GameLoopCos(camera->travel.rotation.x);
    /* component[3] is never written, as in the original. */
    Vu0SefAddVectorXYZ(&aimPoint, &aimPoint, &camera->travel.position);
    x3_MMathCalcDirVector(&loopBlock->viewDirection, &camera->travel.position, &aimPoint.vector);
    QuadwordCopyMatrixT0(loopBlock->viewMatrix, loopBlock->camera->volume[0].viewMatrix);
    x3_MMathRotateMatrixY(&loopBlock->rotationMatrix, 0, loopBlock->camera->travel.rotation.y);
    x3_MMathInvertAffineMatrix(&loopBlock->inverseViewMatrix, (float *)loopBlock->viewMatrix);
    x3_pxySetFieldMode(1);
    if (loopBlock->displayFlags & GAME_LOOP_DISPLAY_FLAG_TIMINGS) {
        x3_gifStateSetTimings(1, 0x80, 1);
    } else {
        x3_gifStateResetTimings();
    }
    x3_RgDispModelLatchPrevious();
    /* A second pointer taken after the draw setup: reassigning loopBlock instead changes the register allocation. */
    timings = GAME_LOOP_BLOCK;
    if (timings->loopFlags & LOOP_FLAG_RUN_SCRIPTS) {
        x3_sbRunThreads();
    }
    x3_elevatorStepAll();
    x3_pxyProfileBegin(x3_gProfileAiLabel);
    x3_slotRunCallbacks();
    timings->aiMs = x3_pxyProfileEndMs(x3_gProfileAiLabel);
    x3_pxyProfileBegin(x3_gProfileObjLabel);
    x3_mapUnitUpdateAll();
    timings->objMs = x3_pxyProfileEndMs(x3_gProfileObjLabel);
    x3_pxyProfileBegin(x3_gProfileActorDoitLabel);
    x3_XenoActorDoit();
    timings->actorMs = x3_pxyProfileEndMs(x3_gProfileActorDoitLabel);
    x3_pxyProfileBegin(x3_gProfileCameraLabel);
    x3_cameraUpdateFrame();
    timings->cameraMs = x3_pxyProfileEndMs(x3_gProfileCameraLabel);
    x3_interactTargetFrameDriver();
    x3_mapUnitEffectsPass();
    x3_pxyProfileBegin(x3_gProfileEffectLabel);
    x3_sefFrameUpdate();
    timings->effectMs = x3_pxyProfileEndMs(x3_gProfileEffectLabel);
    timings->pxyFlushMs = x3_pxyProfileGetMsUnchecked("pxyFlush");
}

/* Scene display: slot setup, texture drops, shadow planes, header scan, sync and colour scale state, then the movie
 * step, camera falloff and actor display, each timed into a GameLoopBlock field. */
void x3_gameLoopSceneDisplay(void) {
    GameLoopBlock *loopBlock = GAME_LOOP_BLOCK;

    int loopFlags = loopBlock->loopFlags;

    if (loopFlags & LOOP_FLAG_SLOT_SETUP) {
        /* slotSetupMode0 takes the address of the script parameter slots as an int. */
        x3_slotSetupMode0(GAME_LOOP_SLOT_INDEX, GAME_LOOP_SLOT_SETUP_VALUE, (int)loopBlock->scriptParamSlots);
        loopFlags = loopBlock->loopFlags;
    }
    if (loopFlags & LOOP_FLAG_DROP_TEX_MAPS) {
        x3_pxySetTranslucentFirstAll();
    }
    x3_XenoActorSetShadowPlanes(loopBlock->shadowPlaneTop, loopBlock->shadowPlaneBottom);
    x3_pxySetFieldMode(1);
    x3_pxySetSyncMode(2);
    x3_pxySetColorScale(&x3_stateBlockGet()->vector850);
    x3_pxyEnableFlag8();
    x3_pxyProfileBegin(x3_gProfileTalkLabel);
    x3_messageSystemStep();
    x3_cameraActorFalloffUpdate();
    loopBlock->talkMs = x3_pxyProfileEndMs(x3_gProfileTalkLabel);
    x3_pxyProfileBegin(x3_gProfileActorDispLabel);
    x3_XenoActorDisp();
    loopBlock->actorDispMs = x3_pxyProfileEndMs(x3_gProfileActorDispLabel);
}

/* Profile overlay: when LOOP_SUBFLAG_SHOW_PROFILE is set, prints the phase timings of GameLoopBlock, one line each. */
void x3_gameLoopDrawProfile(void) {
    GameLoopBlock *loopBlock = GAME_LOOP_BLOCK;
    char text[32];

    if (loopBlock->subFlags & LOOP_SUBFLAG_SHOW_PROFILE) {
        sprintf(text, "\022\010\020actor  %4.1f", loopBlock->actorMs);
        x3_xglFontDebugPrintf(8, 0x1E, text);
        sprintf(text, "\022\010\020disp   %4.1f", loopBlock->actorDispMs + loopBlock->pxyFlushMs);
        x3_xglFontDebugPrintf(8, 0x28, text);
        sprintf(text, "\022\010\020camera %4.1f", loopBlock->cameraMs);
        x3_xglFontDebugPrintf(8, 0x32, text);
        sprintf(text, "\022\010\020AI     %4.1f", loopBlock->aiMs);
        x3_xglFontDebugPrintf(8, 0x3C, text);
        sprintf(text, "\022\010\020effect %4.1f", loopBlock->effectMs);
        x3_xglFontDebugPrintf(8, 0x46, text);
        sprintf(text, "\022\010\020talk   %4.1f", loopBlock->talkMs);
        x3_xglFontDebugPrintf(8, 0x50, text);
        sprintf(text, "\022\010\020obj    %4.1f", loopBlock->objMs);
        x3_xglFontDebugPrintf(8, 0x5A, text);
    }
}

/* Profile labels in the string table of the field code (gFootstepNameFormatTable, which also holds the footstep bank
 * format; at +0x10 "Camera", +0x18 "ActorDoit", +0x28 "ActorDisp", +0x38 "Effect", +0x40 "Talk") and the "AI" label
 * before them, then the "Obj" label of this TU. */
extern const char x3_gFootstepNameFormatTable[];
extern char x3_gProfileLabelAi[];

const char *x3_gProfileAiLabel = x3_gProfileLabelAi;
const char *x3_gProfileCameraLabel = x3_gFootstepNameFormatTable + 0x10;
const char *x3_gProfileActorDoitLabel = x3_gFootstepNameFormatTable + 0x18;
const char *x3_gProfileActorDispLabel = x3_gFootstepNameFormatTable + 0x28;
const char *x3_gProfileEffectLabel = x3_gFootstepNameFormatTable + 0x38;
const char *x3_gProfileTalkLabel = x3_gFootstepNameFormatTable + 0x40;
/* A profile name slot left empty; nothing reads it. */
const char *x3_gProfileSpareLabel = 0;
char x3_gProfileObjText[] = "Obj";
const char *x3_gProfileObjLabel = x3_gProfileObjText;

typedef int s32;

typedef short s16;

#define gGameLoopRuntime (*GAME_LOOP_BLOCK)

extern PadRecord x3_PadData[];
s32 x3_padStartAndSoftResetHeld(void);
void x3_placeChangeRequest(s16 slotId, s16 slotIndex);
void x3_gameAbortRequest(void);
void x3_xglFontSelectFinalCallback(s32 flag);
void x3_slotSetAllPaused(s32 mode);
void x3_musicQueuePause(void);
void x3_soundDriverSetOutputMode(s32 mode);
void x3_soundSlotSetLevelIfStill(s32 slot, s32 level);
void x3_gameClearRuntimeFlag(void);
void x3_musicQueueResume(s32 mode);
void x3_slotReleaseFixedSlots(void);
void x3_slotReleaseSlot1(void);
void x3_seVoiceStartDefault(unsigned int handle);

typedef struct PadHalves {
    u8 pad[0x28];
    u16 held;
    u16 pressed;
} PadHalves;

/* Per-frame start menu handler. START opens the menu once the frame countdown ends; a second START after 16 steps
 * closes it. While the menu is open, the soft reset combo closes it and releases the fixed slots, and button 0x10 with
 * a valid slotId requests a change to that value slot. */
void x3_gameLoopStartMenuUpdate(void) {
    u16 held;
    u16 pressed;

    held = ((PadHalves *)x3_PadData)[0].held;
    gGameLoopRuntime.loopFlags &= ~LOOP_FLAG_STEP_FRAME;
    pressed = ((PadHalves *)x3_PadData)[0].pressed;
    if (gGameLoopRuntime.frameCountdown > 0) {
        gGameLoopRuntime.frameCountdown--;
        return;
    }
    if (!(gGameLoopRuntime.loopFlags & 0x80000000) && !(held & 0x100) && (pressed & PAD_START)) {
        if (!(gGameLoopRuntime.loopFlags & LOOP_FLAG_START_MENU_OPEN)) {
            gGameLoopRuntime.loopFlags |= LOOP_FLAG_START_MENU_OPEN;
            gGameLoopRuntime.stepCount = 0;
            x3_xglFontSelectFinalCallback(gGameLoopRuntime.nextPlaceNumber > 0);
            x3_slotSetAllPaused(1);
            x3_xglClockSampleDayTime();
            x3_musicQueuePause();
            x3_soundDriverSetOutputMode(1);
            x3_soundSlotSetLevelIfStill(1, 1);
            x3_seVoiceStartDefault(0x1A);
            return;
        }
        if (gGameLoopRuntime.stepCount < 16) {
            return;
        }
        gGameLoopRuntime.loopFlags &= ~LOOP_FLAG_START_MENU_OPEN;
        x3_gameClearRuntimeFlag();
        x3_slotSetAllPaused(0);
        x3_xglClockShiftStartTime();
        x3_musicQueueResume(16);
        x3_soundDriverSetOutputMode(0);
        x3_soundSlotSetLevelIfStill(1, 0);
        x3_seVoiceStartDefault(0x1A);
        return;
    }
    if (!(gGameLoopRuntime.loopFlags & LOOP_FLAG_START_MENU_OPEN)) {
        return;
    }
    gGameLoopRuntime.stepCount++;
    if (x3_padStartAndSoftResetHeld() != 0) {
        gGameLoopRuntime.loopFlags &= ~LOOP_FLAG_START_MENU_OPEN;
        x3_gameClearRuntimeFlag();
        x3_slotSetAllPaused(0);
        x3_slotReleaseFixedSlots();
        x3_xglClockShiftStartTime();
        x3_musicQueueFadeStop(0);
        x3_soundDriverSetOutputMode(0);
        x3_gameAbortRequest();
        return;
    }
    if (!(pressed & 0x10)) {
        return;
    }
    if (gGameLoopRuntime.nextPlaceNumber <= 0) {
        return;
    }
    gGameLoopRuntime.loopFlags &= ~(LOOP_FLAG_START_MENU_OPEN | LOOP_FLAG_RUN_SCRIPTS);
    x3_gameClearRuntimeFlag();
    x3_slotSetAllPaused(0);
    x3_slotReleaseSlot1();
    x3_xglClockShiftStartTime();
    x3_musicQueueResume(32);
    x3_soundDriverSetOutputMode(0);
    x3_seVoiceStartDefault(2);
    x3_placeChangeRequest(gGameLoopRuntime.nextPlaceNumber, gGameLoopRuntime.nextEntryMarker);
}

void x3_poolBlockWalkReport(void);
void x3_debugMenuLoop(void);
void x3_battleAlwaysEnabled(void);
void x3_cycleStepIdle(void);

/* Debug pad combos: 0x100 with pressed 1 walks the pool block report; 4 with 0x400 toggles subFlags bit 1; 1 with 0x200
 * opens the debug menu and with 0x400 calls battleAlwaysEnabled. While subFlags bit 1 is set, cycleStepIdle runs every
 * frame. */
void x3_gameLoopDebugPadUpdate(void) {
    s32 held;
    s32 pressed;

    pressed = x3_PadData[0].pressed;
    held = x3_PadData[0].held;
    if (held & 0x100) {
        if (pressed & 1) {
            x3_poolBlockWalkReport();
        }
    }
    if (held & 4) {
        if (pressed & 0x400) {
            gGameLoopRuntime.subFlags ^= 2;
        }
    }
    if (held & 1) {
        if (pressed & 0x200) {
            x3_debugMenuLoop();
        }
        if (pressed & 0x400) {
            x3_battleAlwaysEnabled();
        }
    }
    if (gGameLoopRuntime.subFlags & 2) {
        x3_cycleStepIdle();
    }
}

void x3_soundWorkSource(s32, s32, s32);
s32 x3_soundWorkBufferSize(s32);
s32 x3_poolBlockAlloc(s32);
s32 x3_poolBlockFindByTag(s32, s32, s32, s32);
void x3_poolBlockTagWordSet(s32, s32, s32);
s32 x3_soundWorkSourcesInit(void);

/* Sets up the four sound work sources: clears them, finds or allocates the 0x100000 byte pool block tagged 0xCF800000,
 * and splits it between source 0 (size of buffer 7) and source 1 (size of buffer 8). Returns 0 when the allocation
 * fails. */
s32 x3_soundWorkSourcesInit(void) {
    s32 workSourceIndex;
    s32 workBufferAddress;
    s32 firstSourceSize;

    workSourceIndex = 0;
    do {
        x3_soundWorkSource(workSourceIndex, 0, 0);
        workSourceIndex += 1;
    } while (workSourceIndex < 4);
    workBufferAddress = x3_poolBlockFindByTag(0, 1, 0xCF800000, -1);
    if (workBufferAddress == 0) {
        workBufferAddress = x3_poolBlockAlloc(0x100000);
        if (workBufferAddress == 0) {
            return 0;
        }
        x3_poolBlockTagWordSet(workBufferAddress, 1, 0xCF800000);
    }
    firstSourceSize = x3_soundWorkBufferSize(7);
    x3_soundWorkSource(0, workBufferAddress, firstSourceSize);
    workBufferAddress += firstSourceSize;
    x3_soundWorkSource(1, workBufferAddress, x3_soundWorkBufferSize(8));
    return 1;
}

typedef signed char s8;

s32 x3_soundSlotStatus(s32);
void x3_xglSleep(void);

/* Resets the sound slots, waits until slots 0 and 1 report status 0, then clears work sources 0 to 3. Always returns 1.
 */
s32 x3_soundWaitAndInitSlots(void) {
    s32 soundSlotIndex;
    s32 workSourceCount;
    s32 statusOrSource; /* kept shared: slot status in the first loop, work source in the second */

    soundSlotIndex = 0;
    x3_soundSlotsReset();
    do {
        while ((statusOrSource = x3_soundSlotStatus(soundSlotIndex)) != 0) {
            x3_xglSleep();
        }
        soundSlotIndex += 1;
    } while (soundSlotIndex < 2);
    workSourceCount = 0;
    statusOrSource = 0;
    do {
        workSourceCount += 1;
        x3_soundWorkSource(statusOrSource, 0, 0);
        statusOrSource = workSourceCount;
    } while (workSourceCount < 4);
    return 1;
}

s32 x3_gameIdFileLoad();

/* The entry jumpPointNearest returns: the id at +0x12 is what gameIdFileLoad takes. */
typedef struct SefSlotEffectRecord {
    unsigned char unmodeled_00[0x12];
    s16 id; /* +0x12 */
} SefSlotEffectRecord;

struct SefSlotEffectRecord *x3_jumpPointNearest();
typedef struct SlotActorCounters {
    unsigned char unmodeled_00[0x6C4];
    s32 groundAttribute; /* +0x6C4: attribute of the ground under the actor; 0x100 plus an exit number marks a place
                            exit */
} SlotActorCounters;

/* The slot object RgDispModelFindByKey(kind) finds (stride 0x230, owner rg_dispmodel.c). */
typedef struct SlotObject {
    s32 flags; /* +0x00: bit 9 (0x200) makes playerEnemyContact return 0 */
    unsigned char unmodeled_04[0x24 - 0x04];
    SlotActorCounters *actor; /* +0x24 */
    unsigned char unmodeled_28[0x40 - 0x28];
    f32 position[4]; /* +0x40 */
    unsigned char unmodeled_50[0x200 - 0x50];
    s32 handle; /* +0x200 */
} SlotObject;

SlotObject *x3_RgDispModelFindByKey();

/* Preloads the place behind the nearest exit: when loop flag 0x400000 is clear, finds the player slot object, takes the
 * jump point nearest its position and loads that point's id with gameIdFileLoad (mode 1). */
void x3_jumpPointPreload(void) {
    SlotObject *slotObject;
    SefSlotEffectRecord *effectRecord;

    if (!(gGameLoopRuntime.loopFlags & 0x400000)) {
        slotObject = x3_RgDispModelFindByKey(0);
        if (slotObject != 0) {
            effectRecord = x3_jumpPointNearest(slotObject->position);
            if (effectRecord != 0) {
                x3_gameIdFileLoad(effectRecord->id, 1);
            }
        }
    }
}

typedef struct EntryMarkerRecord {
    unsigned char unmodeled_00[0x12];
    s16 nextPlaceNumber; /* +0x12 */
    s16 nextEntryMarker; /* +0x14 */
} EntryMarkerRecord;

EntryMarkerRecord *x3_jumpPointFind(s32 valueIndex);

/* Leaves the place by an exit. Standing on a ground attribute whose high bits are not 0x100 clears subFlags bit 0x10.
 * Otherwise the jump point record of the exit (attribute low byte + 1) is looked up: none found sets subFlags bit 0x10,
 * one found clears it and requests the place change to it. */
void x3_playerExitTriangleCheck(void) {
    SlotObject *playerSlot;
    EntryMarkerRecord *nextMarkerRecord;
    s32 currentSubFlags;

    playerSlot = x3_RgDispModelFindByKey(0);
    if (playerSlot == 0) {
        return;
    }
    if ((playerSlot->actor->groundAttribute & ~0xFF) != 0x100) {
        gGameLoopRuntime.subFlags &= ~0x10;
        return;
    }
    nextMarkerRecord = x3_jumpPointFind((playerSlot->actor->groundAttribute & 0xFF) + 1);
    if (nextMarkerRecord == 0) {
        currentSubFlags = gGameLoopRuntime.subFlags;
        if ((currentSubFlags & 0x10) == 0) {
            gGameLoopRuntime.subFlags = currentSubFlags | 0x10;
        }
    } else {
        gGameLoopRuntime.subFlags &= ~0x10;
        x3_placeChangeRequest(nextMarkerRecord->nextPlaceNumber, nextMarkerRecord->nextEntryMarker);
        return;
    }
}

typedef struct DispModelState {
    unsigned char unmodeled_00[0x10];
    s32 state; /* +0x10 */
} DispModelState;

DispModelState *x3_RgDispModelFindByActor(s32 handle);

/* Enemy contact test: returns 1 when the player slot object exists without flag 0x200 (blinking) and the display model
 * found from its contact field has state 4, otherwise 0. */
s32 x3_playerEnemyContact(void) {
    SlotObject *slot;
    DispModelState *modelState;

    slot = x3_RgDispModelFindByKey(0);
    if (slot == 0) {
        return 0;
    }
    if (slot->flags & 0x200) {
        return 0;
    }
    modelState = x3_RgDispModelFindByActor(slot->handle);
    if (modelState == 0) {
        return 0;
    }
    return modelState->state == 4;
}

/* Returns 1 when START was pressed this frame while the soft reset combination (PAD_SOFT_RESET_HELD) is held, otherwise
 * 0. */
s32 x3_padStartAndSoftResetHeld(void) {
    unsigned short pressed;
    unsigned short held;

    pressed = x3_PadData[0].pressed;
    held = x3_PadData[0].held;
    if (pressed & PAD_START) {
        if ((held & PAD_SOFT_RESET_HELD) == PAD_SOFT_RESET_HELD) {
            return 1;
        }
    }
    return 0;
}

s32 x3_sefSpawnEffectFromRequest(void *setup);
void x3_sefEffectHandleRelease(s32);
s32 x3_fieldAiWarningOn(void);
void x3_sefRequestInitPlaced(void *setup);

/* Keeps the warning effect in step with fieldAiWarningOn(): spawns it when the bit is set and no handle is held,
 * releases the handle when the bit is clear. */
void x3_warningEffectUpdate(void) {
    s32 effectSetup[32];

    if (x3_fieldAiWarningOn() != 0) {
        gGameLoopRuntime.loopFlags |= LOOP_FLAG_WARNING_EFFECT;
    } else {
        gGameLoopRuntime.loopFlags &= ~LOOP_FLAG_WARNING_EFFECT;
    }
    if (gGameLoopRuntime.loopFlags & LOOP_FLAG_WARNING_EFFECT) {
        if (gGameLoopRuntime.effectHandle == 0) {
            x3_sefRequestInitPlaced(effectSetup);
            effectSetup[11] = 0x10064024;
            gGameLoopRuntime.effectHandle = x3_sefSpawnEffectFromRequest(effectSetup);
        }
    } else if (gGameLoopRuntime.effectHandle != 0) {
        x3_sefEffectHandleRelease(gGameLoopRuntime.effectHandle);
        gGameLoopRuntime.effectHandle = 0;
    }
}

/* Releases the warning effect handle, if one is held, and clears LOOP_FLAG_WARNING_EFFECT. */
void x3_warningEffectRelease(void) {
    s32 effectHandle;

    effectHandle = gGameLoopRuntime.effectHandle;
    gGameLoopRuntime.loopFlags &= ~LOOP_FLAG_WARNING_EFFECT;
    if (effectHandle != 0) {
        x3_sefEffectHandleRelease(effectHandle);
        gGameLoopRuntime.effectHandle = 0;
    }
}

s32 x3_gameSceneEndEnvironment();
s32 x3_gameSceneEndShutdown();
s32 x3_xglRenderClearFrame();
extern s16 x3_gPreviousPlaceNumbers[];

/* Requests a place change unless one is pending: the current slot moves to the previous fields, the new id and index
 * are stored and LOOP_FLAG_SLOT_CHANGE_PENDING is set. The change runs through gameRoutineReplace with
 * gameSceneEndShutdown when boot mode 2 returns to the previous slot 0, otherwise with gameSceneEndEnvironment. */
void x3_placeChangeRequest(s16 slotId, s16 slotIndex) {
    GameLoopBlock *loopRuntime;
    s32 loopFlags;
    s32 newFlags;

    loopRuntime = &gGameLoopRuntime;
    loopFlags = loopRuntime->loopFlags;
    if (loopFlags & LOOP_FLAG_SLOT_CHANGE_PENDING) {
        return;
    }
    newFlags = (loopFlags | LOOP_FLAG_SLOT_CHANGE_PENDING) & 0xDFFFFFFF;
    loopRuntime->previousPlaceNumber = loopRuntime->placeNumber;
    loopRuntime->previousEntryMarker = loopRuntime->entryMarker;
    loopRuntime->placeNumber = slotId;
    loopRuntime->entryMarker = slotIndex;
    loopRuntime->loopFlags = newFlags;
    if (newFlags & 0x10000000) {
        loopRuntime->loopFlags = newFlags & 0xEFFFFFFF;
        x3_xglRenderClearFrame();
    }
    if (x3_gGameBootMode == 2 && loopRuntime->previousPlaceNumber == x3_gPreviousPlaceNumbers[0]) {
        x3_gameRoutineReplace(x3_gameSceneEndShutdown, 0);
        return;
    }
    x3_gameRoutineReplace(x3_gameSceneEndEnvironment, 1);
}

/* Position variant of the place change request (placeChangeRequest): stores the position vector as the slot position,
 * sets the pending flags and starts the change with gameSceneEndEnvironment. */
void x3_placeChangeToPosition(s16 slotId, DoublewordVector4 *position) {
    GameLoopBlock *loopRuntime;
    s32 currentFlags;
    unsigned short previousSlotId;
    unsigned short previousSlotIndex;

    loopRuntime = &gGameLoopRuntime;
    currentFlags = loopRuntime->loopFlags;
    if (currentFlags & LOOP_FLAG_SLOT_CHANGE_PENDING) {
        return;
    }
    previousSlotId = loopRuntime->placeNumber;
    previousSlotIndex = loopRuntime->entryMarker;
    loopRuntime->previousPlaceNumber = previousSlotId;
    loopRuntime->loopFlags = (currentFlags | 0x800200) & 0xDFFFFFFF;
    loopRuntime->previousEntryMarker = previousSlotIndex;
    loopRuntime->placeNumber = slotId;
    loopRuntime->entryMarker = 0xFFFF;
    loopRuntime->entryPosition[0] = position->vector.x;
    loopRuntime->entryPosition[1] = position->vector.y;
    loopRuntime->entryPosition[2] = position->vector.z;
    loopRuntime->entryPosition[3] = position->vector.w;
    x3_gameRoutineReplace(x3_gameSceneEndEnvironment, 1);
}

/* Stores a battle request (called by the natives encount and encountBoss); it starts no effect. A positive mode sets
 * LOOP_FLAG_BATTLE_GROUP (the request names its own enemies); an audibleFlag of 0 sets LOOP_FLAG_BATTLE_NO_GAME_OVER (a
 * defeat does not end the game). */
void x3_battleRequestSet(s32 effectMode, s32 first, s32 second, s32 third, s32 audibleFlag) {
    gGameLoopRuntime.loopFlags = (gGameLoopRuntime.loopFlags | 0x10000) & 0xFFFDFF7F;
    if (effectMode > 0) {
        gGameLoopRuntime.loopFlags |= LOOP_FLAG_BATTLE_GROUP;
    }
    if (audibleFlag == 0) {
        gGameLoopRuntime.loopFlags |= LOOP_FLAG_BATTLE_NO_GAME_OVER;
    }
    gGameLoopRuntime.effectMode = effectMode;
    gGameLoopRuntime.param160 = first;
    gGameLoopRuntime.param164 = second;
    gGameLoopRuntime.param168 = third;
}

/* Sets LOOP_FLAG_ABORT, the abort flag: the place shuts down and the session ends. */
void x3_gameAbortRequest(void) {
    gGameLoopRuntime.loopFlags |= LOOP_FLAG_ABORT;
}

s32 x3_soundLayoutModeSelect(s32);
s32 x3_streamInstallPoll(s32);
s32 x3_gameLoopLoadFirstStream(s32);
s32 x3_sceneSetupPair();
s32 x3_minigameMainLoop();
s32 x3_xglCdLoadOverlay(s32);

/* Runs the minigame: loads overlay 4 and calls its main loop, loads overlay 2 back, clears the render frame, selects
 * song 0, re-initialises the sound work sources, polls the stream and restores the scene pair (minigameMainLoop is the
 * OV04 minigame loop, sceneSetupPair sets up the scene pair). */
void x3_minigameRun(void) {
    x3_xglCdLoadOverlay(4);
    x3_minigameMainLoop();
    x3_xglCdLoadOverlay(2);
    x3_xglRenderClearFrame();
    x3_soundLayoutModeSelect(0);
    x3_soundWorkSourcesInit();
    x3_streamInstallPoll(1);
    x3_gameLoopLoadFirstStream(1);
    x3_sceneSetupPair();
}

void x3_poolInit(s32 a, s32 b);
void x3_xglCdReadQueueClear(void);
void x3_xcLoadTablesReset(void);
void x3_memoryBanksReserve(s32 flag);
void x3_residentFileRequest(void);
void x3_clearSaveTables(void);
void x3_mapUnitTableClear(void);
void x3_stateBlockClear(void);
void x3_sbNativeOwnersReset(void);
void x3_gameLoopResetRpcState(void);
void x3_musicQueueReset(void);
void x3_soundCueResetAtSystemReset(void);
void x3_xglPadSetDefaults(void);
void x3_xglRenderClearDepth(void);
void x3_xglRenderLockClear(void);
void x3_xglPacketSetSendMode(s32 mode);
void x3_Vibration_Stop(void);
void x3_sefResetEffectSystem(void);
void x3_partyCostumesReset(void);
void x3_battleInit(void);
void x3_battleSendCommandAndWait(void);
void x3_menuAtlasLoadForStoryProgress(s32 flag);
void x3_systemMessageTableEnable(void);
extern unsigned char x3_gameEnterPadRepeatState[];
s32 x3_gameStartSavedPlacement();
s32 x3_gameStartRequestedMap();
s32 x3_gameStartDefaultMap();

/* Clears the render frame and the render lock, then starts the place change with gameEnterPadRepeatState. Returns the
 * result of that call. */
static inline s32 clearRenderThenSlotSet(void) {
    x3_xglRenderClearFrame();
    x3_xglRenderLockClear();
    return x3_gameRoutineReplace(x3_gameEnterPadRepeatState, 0);
}

/* Full runtime reset at boot or reset: re-initialises the pool, CD queue, tables, sound, pad, render and effect
 * systems, zeroes the game loop block, then starts the state chosen by gGameBootMode (0 default, 1 saved placement, 2
 * restored state, -1 and -2 clear the render and set the pad repeat slot). */
s32 x3_gameRuntimeFullReset(void) {
    GameLoopBlock *loopRuntime;

    x3_poolInit(0xE00000, 0x1200000);
    x3_xglCdReadQueueClear();
    x3_xcLoadTablesReset();
    x3_memoryBanksReserve(1);
    x3_soundWorkSourcesInit();
    x3_residentFileRequest();
    loopRuntime = &gGameLoopRuntime;
    memset(loopRuntime, 0, 0x200);
    loopRuntime->colorBlue = 0;
    loopRuntime->colorGreen = 0;
    loopRuntime->unk_017 = 0x80;
    loopRuntime->colorRed = 0;
    loopRuntime->musicKey = 0;
    x3_clearSaveTables();
    x3_mapUnitTableClear();
    x3_stateBlockClear();
    x3_sbNativeOwnersReset();
    x3_gameLoopResetRpcState();
    x3_musicQueueReset();
    x3_soundCueResetAtSystemReset();
    x3_xglPadSetDefaults();
    x3_soundLayoutModeSelect(0);
    x3_xglRenderClearDepth();
    x3_xglRenderLockClear();
    x3_xglPacketSetSendMode(0);
    x3_Vibration_Stop();
    x3_sefResetEffectSystem();
    x3_partyCostumesReset();
    x3_battleInit();
    x3_battleSendCommandAndWait();
    x3_menuAtlasLoadForStoryProgress(1);
    x3_systemMessageTableEnable();
    loopRuntime->displayFlags = 0;
    loopRuntime->loopFlags |= LOOP_FLAG_FRAME_ENABLED;
    loopRuntime->subFlags |= 0x10010000;
    x3_poolBlockWalkReport();
    switch (x3_gGameBootMode) {
    case 0:
    default: return x3_gameRoutineReplace(x3_gameStartDefaultMap, 0);
    case 1: return x3_gameRoutineReplace(x3_gameStartSavedPlacement, 0);
    case 2: return x3_gameRoutineReplace(x3_gameStartRequestedMap, 0);
    case -2:
    case -1: return clearRenderThenSlotSet();
    }
}

s16 x3_gPreviousPlaceNumbers[] = {0, 0};
unsigned char x3_gGameLoopRuntimeStorage[8] = {0};
