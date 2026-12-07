#include "common.h"

#include "shared.h"
#include "main/undulate.h"
#include "quadword.h"
typedef signed char s8;

typedef short s16;

typedef int s32;

typedef float f32;

/* Parameter block of a save point or terminal object, at +0x150 of the owner. */
typedef struct TerminalParams {
    unsigned short flags; /* +0x0: bit 0x1 set while the player is inside the emitter range */
    unsigned char unmodeled_02[0x4 - 0x2];
    unsigned int terminalRow; /* +0x4: row of gTerminalRingTable (16 bytes each) and screen selector (0 save, 1 U.M.N.
                                 scene list, 3 shop) */
    s32 voiceId;              /* +0x8: argument of shopOpenGuarded */
    unsigned char unmodeled_0C[0x10 - 0xC];
    s32 waitFrames;     /* +0x10: frames to wait before the voice step */
    f32 scale;          /* +0x14: flag-selected scale (1.0 or 5.0), broadcast into the spawn vector */
    s32 spawnCountdown; /* +0x18: counts down, reset to 30 */
    f32 rate;           /* +0x1C: scaled by gEmitterRateDecay each frame, clamped at gEmitterRateFloor */
} TerminalParams;

typedef struct TerminalState {
    unsigned char unmodeled_00[0x10];
    f32 scaleX; /* +0x10 */
    f32 scaleY; /* +0x14 */
    unsigned char unmodeled_18[0x4];
    f32 baseScale; /* +0x1C */
    unsigned char unmodeled_20[0x54 - 0x20];
    f32 accumulatedRate; /* +0x54: each frame gains terminalParams->rate */
    unsigned char unmodeled_58[0x80 - 0x58];
    AlignedVector4 scaleVector; /* +0x80: (s, s, s, 1.0) */
    unsigned char unmodeled_90[0x6A0 - 0x90];
    unsigned char collisionState[0xA];
    s16 terminalFlags;
    unsigned char unmodeled_6AC[0x7];
    s8 terminalMode;
    unsigned char unmodeled_6B4[0x8];
    MapRecordGroup *effectHandle;
    unsigned char unmodeled_6C0[0xC];
    f32 currentScale;
} TerminalState;

typedef struct TerminalOwner {
    s32 flags; /* +0x00: bit 0x100 follows the flag argument of terminalScaleSelect */
    unsigned char unmodeled_04[0x10 - 0x4];
    s32 typeKey; /* +0x10: 0x8000 selects the update in terminalScaleSelect */
    unsigned char unmodeled_14[0x24 - 0x14];
    TerminalState *terminalState; /* +0x24 */
    unsigned char unmodeled_28[0x4];
    s32 effectKind; /* +0x2C: the kind the effect was started with */
    unsigned char unmodeled_30[0x40 - 0x30];
    AlignedVector4 position; /* +0x40: copied into the spawn record */
    unsigned char unmodeled_50[0x60 - 0x50];
    AlignedVector4 rotation; /* +0x60: copied into the spawn record */
    unsigned char unmodeled_70[0x134 - 0x70];
    f32 halfScale; /* +0x134 */
    unsigned char unmodeled_138[0x150 - 0x138];
    TerminalParams terminalParams; /* +0x150 */
} TerminalOwner;

/* Restarts the effect of the terminal object with a new kind: resets its collision state, mode and scale. */
void x3_terminalRestartEffect(TerminalOwner *owner, s32 newEffectKind) {
    MapRecordGroup *newEffectHandle;
    TerminalState *terminalState;

    owner->effectKind = newEffectKind;
    terminalState = owner->terminalState;
    if (terminalState != 0) {
        /* kept: collisionState is the 10-byte head of the 0x30-byte MapCollisionObject the callee writes */
        x3_mapCollisionObjectInit((MapCollisionObject *)&terminalState->collisionState);
        terminalState->terminalMode = 3;
        terminalState->terminalFlags = 0;
        newEffectHandle = x3_mapRecordGroupFind(0x100, owner->effectKind);
        terminalState->currentScale = terminalState->baseScale;
        terminalState->effectHandle = newEffectHandle;
    }
}

/* Broadcasts the scale into (s, s, s, 1.0) with VU0. */
static inline void SetVectorUniform(Vector4 *destination, f32 value) {
    __asm__ __volatile__("mfc1 $8, %5\n"
                         "qmtc2 $8, vf1\n"
                         "vaddx.xyz vf2, vf0, vf1x\n"
                         "vmove.w vf2, vf0\n"
                         "sqc2 vf2, 0(%4)\n"
                         : "=m"(destination->x), "=m"(destination->y), "=m"(destination->z), "=m"(destination->w)
                         : "r"(destination), "f"(value)
                         : "$8");
}

/* Selects the small (1.0) or large (5.0) scale of the terminal object; only acts on owners whose typeKey is 0x8000. */
int x3_terminalScaleSelect(TerminalOwner *owner, s32 useLargeScale) {
    TerminalParams *terminalParams = &owner->terminalParams;
    TerminalState *terminalState = owner->terminalState;

    if (owner->typeKey != 0x8000) {
        return 0;
    }
    if (useLargeScale == 0) {
        terminalParams->scale = 1.0f;
    } else {
        terminalParams->scale = 5.0f;
    }
    owner->halfScale = terminalParams->scale * 0.5f;
    terminalState->scaleX = terminalState->scaleY = terminalState->baseScale = terminalParams->scale * 0.5f;
    SetVectorUniform(&terminalState->scaleVector, terminalParams->scale);
    if (useLargeScale == 0) {
        owner->flags &= ~0x100;
    } else {
        owner->flags |= 0x100;
    }
    return 1;
}

typedef struct EffectSpawn {
    unsigned char unmodeled_00[0x2C];
    u32 unk_2C; /* +0x2C: constant 0x10064025 */
    unsigned char unmodeled_30[0x40 - 0x30];
    AlignedVector4 position;
    AlignedVector4 rotation;
    AlignedVector4 scaleVector; /* (s, s, s, 1.0) */
    AlignedVector4 tableRow;
} EffectSpawn;

/* Spawn table rows of the effect of each terminal row: one (x, y, z, w) entry each. */
const AlignedVector4 x3_gTerminalRingTable[4] = {
    {1.0f, 1.0f, 0.300000012f, 1.0f},
    {0.200000003f, 1.0f, 0.300000012f, 1.0f},
    {0.699999988f, 0.200000003f, 1.79999995f, 1.0f},
    {0.300000012f, 0.600000024f, 1.79999995f, 1.0f},
};
void x3_sefRequestInitPlaced(EffectSpawn *effectObject);
void x3_sefSpawnEffectFromRequest(EffectSpawn *effectObject);

/* Spawns one ring effect record from the owner's position, rotation and scale. */
void x3_terminalSpawnRing(TerminalOwner *owner) {
    EffectSpawn spawn;
    TerminalParams *terminalParams;

    x3_sefRequestInitPlaced(&spawn);
    spawn.unk_2C = 0x10064025;
    terminalParams = &owner->terminalParams;
    __asm__ __volatile__("lq $8, 0(%1)\n"
                         "sq $8, 0(%0)\n"
                         :
                         : "r"(&spawn.position), "r"(&owner->position)
                         : "$8", "memory");
    QuadwordCopyT0(&spawn.rotation, &owner->rotation);
    __asm__ __volatile__("mfc1 $8, %1\n"
                         "qmtc2 $8, vf1\n"
                         "vaddx.xyz vf2, vf0, vf1x\n"
                         "vmove.w vf2, vf0\n"
                         "sqc2 vf2, 0(%0)\n"
                         :
                         : "r"(&spawn.scaleVector), "f"(terminalParams->scale)
                         : "$8", "memory");
    QuadwordCopyT0(&spawn.tableRow, &x3_gTerminalRingTable[terminalParams->terminalRow]);
    x3_sefSpawnEffectFromRequest(&spawn);
}

typedef struct PlayerObject {
    s32 flags; /* +0x0: bit 0x400000 checked by terminalUpdate */
    unsigned char unmodeled_04[0x40 - 0x4];
    AlignedVector4 position; /* +0x40: measured against the owner's position */
} PlayerObject;

extern s32 x3_gGameLoopRuntimeStorage[];
extern unsigned short gPadDataPressed[];
PlayerObject *x3_RgDispModelFindByKey(s32 mode);
f32 x3_MMathCalcDist(const Vector4 *fromPoint, const Vector4 *toPoint);
void x3_seVoiceStartDefault(unsigned int handle);
/* OV02: restores the HP and EP of every party unit to the maximum. */
void x3_battleEntriesResetToMax(void);
s32 x3_cameraCaptureOrRestoreSlots(s32 flag);
s32 x3_soundDriverSetOutputMode(s32 mode);
s32 x3_soundSlotSetLevelIfStill(s32 slot, s32 level);
s32 x3_saveScreenRun(s32 mode);
void x3_sceneListRun(void);
s32 x3_shopOpenGuarded(s32 voice);

/* Per-frame update of a save point or terminal object (not a sound emitter): while the player is in range it plays
 * sound 0x19, spins and spawns the ring effect (a save point, row 0, also restores the party HP and EP when the player
 * steps in), and on CIRCLE it opens the screen of its row (0 save screen, 1 U.M.N.
 * scene list, 3 shop). */
void x3_terminalUpdate(TerminalOwner *owner) {
    TerminalParams *terminalParams;
    PlayerObject *player;
    TerminalState *terminalState;

    terminalParams = &owner->terminalParams;
    player = x3_RgDispModelFindByKey(0);
    if (owner->halfScale < x3_MMathCalcDist(&player->position, &owner->position)) {
        terminalParams->flags &= 0xFFFE;
    } else {
        if ((terminalParams->flags & 1) == 0) {
            terminalParams->spawnCountdown = 0;
            terminalParams->rate = 0.6283185f;
            x3_seVoiceStartDefault(0x19);
            if (terminalParams->terminalRow == 0) {
                x3_battleEntriesResetToMax();
            }
        }
        terminalParams->flags |= 1;
    }
    if (terminalParams->flags & 1) {
        terminalParams->spawnCountdown -= 1;
        if (terminalParams->spawnCountdown <= 0) {
            x3_terminalSpawnRing(owner);
            terminalParams->spawnCountdown = 0x1E;
        }
    }
    terminalState = owner->terminalState;
    terminalState->accumulatedRate += terminalParams->rate;
    terminalParams->rate = terminalParams->rate * 0.95f;
    if (terminalParams->rate < 0.10471975f) {
        terminalParams->rate = 0.10471975f;
    }
    if (terminalParams->waitFrames != 0) {
        terminalParams->waitFrames -= 1;
        return;
    }
    if ((x3_gGameLoopRuntimeStorage[0] & 0x04000800) == 0 && (player->flags & 0x400000) != 0 &&
        (terminalParams->flags & 1) != 0 && (gPadDataPressed[0] & 0x20) != 0) {
        if (terminalParams->terminalRow == 0 || terminalParams->terminalRow == 3) {
            x3_cameraCaptureOrRestoreSlots(1);
            x3_soundDriverSetOutputMode(1);
            x3_soundSlotSetLevelIfStill(1, 1);
        }
        switch (terminalParams->terminalRow) {
        case 0: x3_saveScreenRun(0); break;
        case 1: x3_sceneListRun(); break;
        case 3: x3_shopOpenGuarded(terminalParams->voiceId); break;
        }
        if (terminalParams->terminalRow == 0 || terminalParams->terminalRow == 3) {
            x3_cameraCaptureOrRestoreSlots(0);
            x3_soundDriverSetOutputMode(0);
            x3_soundSlotSetLevelIfStill(1, 0);
        }
    }
}
