#include "common.h"
#include "shared.h"
#include "main/battleCamShotShared.h"
#include "main/sb_vm.h"

s32 x3_vmArgGet(SbThread *vm, s32 index);
float dptofp(double value);
double dpmul(double lhs, double rhs);

/* JP: スクリCam
 * EN: most likely "script camera" (スクリプト): the name of the script shot buffer. */
const char x3_gScriptCamNameText[16] = "\xa5"
                                    "\xb9"
                                    "\xa5"
                                    "\xaf"
                                    "\xa5"
                                    "\xea"
                                    "Cam";

/* The script shot buffer: 0x180 bytes of float records that the bcam natives append to. */
#define BATTLE_RECORD_FLOATS 96
static f32 gBattleRecordBuffer[BATTLE_RECORD_FLOATS];

/* The script shot as a shot entry (the stream is the buffer), and the list that holds it. The original kept the entry
 * as two words after the buffer and the list as a word that pointed at them. */
static CamShotEntry gBattleRecordEntry = {gBattleRecordBuffer, x3_gScriptCamNameText};
static CamShotEntry *const gBattleTextCandidates[2] = {&gBattleRecordEntry, 0};

#define gBattleRecordBufferBase gBattleRecordBuffer

static f32 *gBattleRecordCursor;

/* Clears the 0x180-byte battle record buffer and points the record cursor at its base. */
void x3_battleRecordReset(void) {
    memset(gBattleRecordBuffer, 0, sizeof(gBattleRecordBuffer));
    gBattleRecordCursor = gBattleRecordBufferBase;
}

/* Returns 1 once the record cursor has reached byte offset 0x16C of the buffer, else 0. */
s32 x3_battleRecordIsFull(void) {
    f32 *cursor;
    f32 *threshold;
    cursor = gBattleRecordCursor;
    threshold = gBattleRecordBufferBase + 0x16C / sizeof(f32);
    if (cursor < threshold) {
        return 0;
    }
    return 1;
}


/* VM native "AB" of the bcam table: sets the two actor slots of the shot (slot A, slot B) with battleSetActorSlots. */
s32 x3_bcamSetActorSlots(SbThread *vm, int *status) {
    s32 actorSlotA;
    s32 actorSlotB;

    actorSlotA = x3_vmArgGet(vm, 1);
    actorSlotB = x3_vmArgGet(vm, 2);
    x3_battleSetActorSlots(actorSlotA, actorSlotB);
    return 1;
}

void x3_camShotReset(void);
void x3_camShotSuspend(void);
f32 *x3_battleRecordAdvance(f32 *recordCursor);

/* "Start" native of the bcam table: submits the script shot for the two actor slots, clears the record buffer, suspends
 * other shot requests, then appends a type 2 record with the shot flags. */
s32 x3_bcamStart(SbThread *vm, int *status) {
    f32 cameraArg;
    f32 *recordCursor;

    if (x3_battleRecordIsFull() != 0) {
        return 1;
    }
    x3_camShotReset();
    x3_camShotSubmitRandom(gBattleTextCandidates, x3_gBattleModeActors.firstActorSlot, x3_gBattleModeActors.secondActorSlot);
    x3_battleRecordReset();
    x3_camShotSuspend();
    *gBattleRecordCursor = 2.0f;
    cameraArg = x3_vmArgGet(vm, 1);
    recordCursor = gBattleRecordCursor;
    recordCursor[1] = cameraArg;
    gBattleRecordCursor = x3_battleRecordAdvance(recordCursor);
    return 1;
}


/* The number of payload words after the header word of each record type. */
static const s32 x3_gBattleRecordPayloadWords[8] = {0, 1, 1, 4, 4, 2, 1, 0};

/* Returns the cursor past the record at recordCursor: a type id 1..9 skips the header word and
 * gBattleRecordPayloadWords[id] payload words; other ids return the cursor unchanged. */
f32 *x3_battleRecordAdvance(f32 *recordCursor) {
    f32 recordTypeId;

    recordTypeId = recordCursor[0];
    if (!(!(recordTypeId <= 0.0f) && !(recordTypeId >= 10.0f))) {
        return recordCursor;
    }
    return recordCursor + x3_gBattleRecordPayloadWords[(s32)recordTypeId] + 1;
}

/* "Pos" native of the bcam table: appends a type 4 record, the eye point (blend between actors A and B, x, y, z), each
 * value scaled by 0.01. */
s32 x3_bcamPos(SbThread *vm, int *status) {
    f32 cameraArg;
    f32 *recordCursor;
    f32 *recordHead;
    f32 *fieldCursor;
    double percentScale;

    if (x3_battleRecordIsFull() != 0) {
        return 1;
    }
    recordHead = gBattleRecordCursor;
    *recordHead = 4.0f;
    cameraArg = x3_vmArgGet(vm, 1);
    percentScale = 0.01;
    fieldCursor = gBattleRecordCursor;
    fieldCursor[1] = dptofp(dpmul(cameraArg, percentScale));
    cameraArg = x3_vmArgGet(vm, 2);
    fieldCursor = gBattleRecordCursor;
    fieldCursor[2] = dptofp(dpmul(cameraArg, percentScale));
    cameraArg = x3_vmArgGet(vm, 3);
    fieldCursor = gBattleRecordCursor;
    fieldCursor[3] = dptofp(dpmul(cameraArg, percentScale));
    cameraArg = x3_vmArgGet(vm, 4);
    recordCursor = gBattleRecordCursor;
    recordCursor[4] = dptofp(dpmul(cameraArg, percentScale));
    gBattleRecordCursor = x3_battleRecordAdvance(recordCursor);
    return 1;
}

/* "Look" native of the bcam table: appends a type 3 record, the look-at point (blend, x, y, z), each value scaled by
 * 0.01. */
s32 x3_bcamLook(SbThread *vm, int *status) {
    f32 cameraArg;
    f32 *recordCursor;
    f32 *recordHead;
    f32 *fieldCursor;
    double percentScale;

    if (x3_battleRecordIsFull() != 0) {
        return 1;
    }
    recordHead = gBattleRecordCursor;
    *recordHead = 3.0f;
    cameraArg = x3_vmArgGet(vm, 1);
    percentScale = 0.01;
    fieldCursor = gBattleRecordCursor;
    fieldCursor[1] = dptofp(dpmul(cameraArg, percentScale));
    cameraArg = x3_vmArgGet(vm, 2);
    fieldCursor = gBattleRecordCursor;
    fieldCursor[2] = dptofp(dpmul(cameraArg, percentScale));
    cameraArg = x3_vmArgGet(vm, 3);
    fieldCursor = gBattleRecordCursor;
    fieldCursor[3] = dptofp(dpmul(cameraArg, percentScale));
    cameraArg = x3_vmArgGet(vm, 4);
    recordCursor = gBattleRecordCursor;
    recordCursor[4] = dptofp(dpmul(cameraArg, percentScale));
    gBattleRecordCursor = x3_battleRecordAdvance(recordCursor);
    return 1;
}

/* "Cvr" native of the bcam table: appends a type 5 record, a move (curve, frames), stored as given. */
s32 x3_bcamCvr(SbThread *vm, int *status) {
    f32 *recordCursor;
    f32 cameraArg;

    if (x3_battleRecordIsFull() != 0) {
        return 1;
    }
    *gBattleRecordCursor = 5.0f;
    gBattleRecordCursor[1] = x3_vmArgGet(vm, 1);
    cameraArg = x3_vmArgGet(vm, 2);
    recordCursor = gBattleRecordCursor;
    recordCursor[2] = cameraArg;
    gBattleRecordCursor = x3_battleRecordAdvance(recordCursor);
    return 1;
}

/* "RotZ" native of the bcam table: appends a type 6 record, the roll: hundredths of a degree turned into radians (x
 * 0.01, x pi/180). */
s32 x3_bcamRotZ(SbThread *vm, int *status) {
    f32 cameraArg;
    f32 *recordCursor;
    f32 *recordHead;

    if (x3_battleRecordIsFull() != 0) {
        return 1;
    }
    recordHead = gBattleRecordCursor;
    *recordHead = 6.0f;
    cameraArg = x3_vmArgGet(vm, 1);
    recordCursor = gBattleRecordCursor;
    recordCursor[1] = dptofp(dpmul(dpmul(cameraArg, 0.01), 0.017453279346227646));
    gBattleRecordCursor = x3_battleRecordAdvance(recordCursor);
    return 1;
}

/* "Wait" native of the bcam table: appends a type 1 record, the number of frames to wait, while the buffer has room. */
s32 x3_bcamWait(SbThread *vm, int *status) {
    f32 cameraArg;
    f32 *recordCursor;

    if (x3_battleRecordIsFull() == 0) {
        *gBattleRecordCursor = 1.0f;
        cameraArg = x3_vmArgGet(vm, 1);
        recordCursor = gBattleRecordCursor;
        recordCursor[1] = cameraArg;
        gBattleRecordCursor = x3_battleRecordAdvance(recordCursor);
    }
    return 1;
}

void x3_battleCameraRecordSetScale(s32 scaleMode, f32 scaleA, f32 scaleB, f32 scaleC, f32 scaleD, f32 scaleE);

/* "Over" native of the bcam table: fills the closing view record with battleCameraRecordSetScale: pitch and yaw
 * (hundredths of a degree, to radians), the position x, y, z (/ 100) and the mode from argument 6. */
s32 x3_bcamOver(SbThread *vm, int *status) {
    f32 pitch;
    f32 yaw;
    f32 x;
    f32 y;
    f32 z;

    pitch = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 1), 0.01), 0.017453279346227646));
    yaw = dptofp(dpmul(dpmul((f32)x3_vmArgGet(vm, 2), 0.01), 0.017453279346227646));
    x = dptofp(dpmul((f32)x3_vmArgGet(vm, 3), 0.01));
    y = dptofp(dpmul((f32)x3_vmArgGet(vm, 4), 0.01));
    z = dptofp(dpmul((f32)x3_vmArgGet(vm, 5), 0.01));
    x3_battleCameraRecordSetScale(x3_vmArgGet(vm, 6), pitch, yaw, x, y, z);
    return 1;
}

void x3_camShotEnd(void);

/* "Overcam" native of the bcam table: ends the scene and enters the closing view (camShotEnd). */
s32 x3_bcamOvercam(SbThread *vm, int *status) {
    x3_camShotEnd();
    return 1;
}

void x3_actorSlotSetRadius(s32 actorSlot, f32 radius);

/* "Def" native of the bcam table: sets the radius (argument 2, / 100) of actor slot 0..7 through actorSlotSetRadius;
 * another slot returns 0. */
s32 x3_bcamDef(SbThread *vm, int *status) {
    s32 actorSlot;
    f32 radius;

    actorSlot = x3_vmArgGet(vm, 1);
    if (actorSlot < 0) {
        return 0;
    }
    if (actorSlot >= 8) {
        return 0;
    }
    radius = x3_vmArgGet(vm, 2);
    radius = dptofp(dpmul(radius, 0.01));
    x3_actorSlotSetRadius(actorSlot, radius);
    return 1;
}

void x3_camShotIndexEnable(void);

/* "SoroMode" native of the bcam table: lets the index shots play for enemy slots (camShotIndexEnable). */
s32 x3_bcamSoroMode(SbThread *vm, int *status) {
    x3_camShotIndexEnable();
    return 1;
}

SbNativeMethod x3_gBcamNativeMethods[12] = {
    {"AB", x3_bcamSetActorSlots, 2},  {"Start", x3_bcamStart, 1}, {"Pos", x3_bcamPos, 4},
    {"Look", x3_bcamLook, 4},         {"Cvr", x3_bcamCvr, 2},     {"RotZ", x3_bcamRotZ, 1},
    {"Wait", x3_bcamWait, 1},         {"Over", x3_bcamOver, 6},   {"Overcam", x3_bcamOvercam, 0},
    {"Def", x3_bcamDef, 2},           {"SoroMode", x3_bcamSoroMode, 0}, {0, 0, 0},
};

s32 x3_sbNativeOwnerAdd(const char *name, SbNativeMethod *methods);

/* Registers the "bcam" native owner with the gBcamNativeMethods table. */
void x3_cameraRegisterBcamNatives(void) {
    x3_sbNativeOwnerAdd("bcam", x3_gBcamNativeMethods);
}

/* Returns the stream of the script shot (the record buffer). */
f32 *x3_bcamShotBufferBase(void) {
    return gBattleRecordBuffer;
}
