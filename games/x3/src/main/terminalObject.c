#include "common.h"

#include "shared.h"
#include "main/undulate.h"
#include "quadword.h"
#include "vu0_macro.h"
#include "main/rg_dispmodel.h"
#include "main/gameLoop.h"
#include "main/xgl_pad.h"
#include "main/m_math.h"
#include "main/sound_driver.h"
#include "main/sefEffectRuntime.h"

#include "main/game_camera.h"
/* The owner of the object is the map unit (RgDispModel) and its terminal block is block.terminal. The state of the
 * object is the unit's actor: the scale of the terminal sits in the extents of the body, the spin angle in the y of the
 * rotation and the scale vector in the scale of the actor. The effect handle and the current scale of the terminal
 * were laid over the collision object of the actor: they are its mesh (block) and its radius, and the flags and the
 * mode of the terminal its bits and its wall class. */

/* Restarts the effect of the terminal object with a new kind: resets its collision state, mode and scale. */
void x3_terminalRestartEffect(RgDispModel *owner, s32 newEffectKind) {
    MapRecordGroup *newEffectHandle;
    XenoActor *terminalState;

    owner->id = newEffectKind;
    terminalState = owner->actor;
    if (terminalState != 0) {
        x3_mapCollisionObjectInit(terminalState->collision);
        terminalState->collision->wallClass = 3;
        terminalState->collision->bits = 0;
        newEffectHandle = x3_mapRecordGroupFind(0x100, owner->id);
        terminalState->collision->radius = terminalState->extents.w;
        terminalState->collision->block = newEffectHandle;
    }
}

/* Selects the small (1.0) or large (5.0) scale of the terminal object, only acts on owners whose typeKey is 0x8000. */
int x3_terminalScaleSelect(RgDispModel *owner, s32 useLargeScale) {
    TerminalKindBlock *terminalParams = &owner->block.terminal;
    XenoActor *terminalState = owner->actor;

    if (owner->spawnKind != 0x8000) {
        return 0;
    }
    if (useLargeScale == 0) {
        terminalParams->scale = 1.0f;
    } else {
        terminalParams->scale = 5.0f;
    }
    owner->halfScale0 = terminalParams->scale * 0.5f;
    terminalState->extents.x = terminalState->extents.y = terminalState->extents.w = terminalParams->scale * 0.5f;
    /* the scale vector (s, s, s, 1.0): the original broadcast the scalar through the coprocessor
     *   mfc1 $8, value / qmtc2 $8, vf1 / vaddx.xyz vf2, vf0, vf1x / vmove.w vf2, vf0 / sqc2 vf2, 0(destination) */
    MapUnitSetUniform(&terminalState->scale, terminalParams->scale);
    if (useLargeScale == 0) {
        owner->modelFlags &= ~0x100;
    } else {
        owner->modelFlags |= 0x100;
    }
    return 1;
}

/* Spawn table rows of the effect of each terminal row: one (x, y, z, w) entry each. */
const AlignedVector4 x3_gTerminalRingTable[4] = {
    {1.0f, 1.0f, 0.300000012f, 1.0f},
    {0.200000003f, 1.0f, 0.300000012f, 1.0f},
    {0.699999988f, 0.200000003f, 1.79999995f, 1.0f},
    {0.300000012f, 0.600000024f, 1.79999995f, 1.0f},
};

/* Spawns one ring effect record from the owner's position, rotation and scale. */
void x3_terminalSpawnRing(RgDispModel *owner) {
    SefSpawnRequest spawn;
    TerminalKindBlock *terminalParams;

    x3_sefRequestInitPlaced(&spawn);
    spawn.effectKey = 0x10064025;
    terminalParams = &owner->block.terminal;
    /* the position copy was a quadword load and store through $8 (lq $8, 0(source) / sq $8, 0(destination)) */
    QuadwordCopyT0(&spawn.vector40, &owner->position);
    QuadwordCopyT0(&spawn.vector50, &owner->rotation);
    /* the scale vector (s, s, s, 1.0), as in x3_terminalScaleSelect */
    MapUnitSetUniform(&spawn.vector60, terminalParams->scale);
    QuadwordCopyT0(&spawn.vector70, &x3_gTerminalRingTable[terminalParams->row]);
    x3_sefSpawnEffectFromRequest(&spawn);
}

/* OV02: restores the HP and EP of every party unit to the maximum. */
void x3_battleEntriesResetToMax(s32 reserved0, s32 reserved1);
s32 x3_saveScreenRun(s32 mode);
s32 x3_sceneListRun(void);
s32 x3_shopOpenGuarded(s32 voice);

/* Per-frame update of a save point or terminal object (not a sound emitter): while the player is in range it plays
 * sound 0x19, spins and spawns the ring effect (a save point, row 0, also restores the party HP and EP when the player
 * steps in), and on CIRCLE it opens the screen of its row (0 save screen, 1 U.M.N.
 * scene list, 3 shop). */
void x3_terminalUpdate(RgDispModel *owner) {
    TerminalKindBlock *terminalParams;
    RgDispModel *player;
    XenoActor *terminalState;

    terminalParams = &owner->block.terminal;
    player = x3_RgDispModelFindByKey(0);
    if (owner->halfScale0 < x3_MMathCalcDist(&player->position, &owner->position)) {
        terminalParams->flags &= 0xFFFE;
    } else {
        if ((terminalParams->flags & 1) == 0) {
            terminalParams->spawnCountdown = 0;
            terminalParams->rate = 0.6283185f;
            x3_seVoiceStartDefault(0x19);
            if (terminalParams->row == 0) {
                x3_battleEntriesResetToMax(0, 0);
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
    terminalState = owner->actor;
    terminalState->rotation.y += terminalParams->rate;
    terminalParams->rate = terminalParams->rate * 0.95f;
    if (terminalParams->rate < 0.10471975f) {
        terminalParams->rate = 0.10471975f;
    }
    if (terminalParams->waitFrames != 0) {
        terminalParams->waitFrames -= 1;
        return;
    }
    if ((x3_gGameLoopRuntimeStorage.loopFlags & 0x04000800) == 0 && (player->modelFlags & 0x400000) != 0 &&
        (terminalParams->flags & 1) != 0 && (x3_padGetPortData(0)->pressed & 0x20) != 0) {
        if (terminalParams->row == 0 || terminalParams->row == 3) {
            x3_cameraCaptureOrRestoreSlots(1);
            x3_soundDriverSetOutputMode(1);
            x3_soundSlotSetLevelIfStill(1, 1);
        }
        switch (terminalParams->row) {
        case 0: x3_saveScreenRun(0); break;
        case 1: x3_sceneListRun(); break;
        case 3: x3_shopOpenGuarded(terminalParams->voiceArgument); break;
        }
        if (terminalParams->row == 0 || terminalParams->row == 3) {
            x3_cameraCaptureOrRestoreSlots(0);
            x3_soundDriverSetOutputMode(0);
            x3_soundSlotSetLevelIfStill(1, 0);
        }
    }
}
