#include "common.h"
#include "shared.h"
#include <string.h>
#include "vu0_macro.h"
#include "quadword.h"
#include "engine/zgs_vec.h"
#include "x3_sb_ref.h"
#include "main/undulate.h"
#include "main/rg_dispmodel.h"
#include "main/fieldAiSlots.h"
#include "main/stageState.h"
#include "main/gameLoop.h"
#include "main/xgl_pad.h"
#include "main/m_math.h"
#include "main/sound_driver.h"
#include "main/sefEffectRuntime.h"
#include "main/characterResourceTable.h"
#include "main/sc_get.h"

/* The map units made here are the units of the table (rg_dispmodel.h): a door leaf (kind 0x100), a script effect
 * (0x4000), a map part on an elevator (0x2000) and a cast character (4). The block of each kind is a member of
 * RgDispModel.block (mapUnitKinds.h) and the unit's actor is RgDispModel.actor. The parts of the map model are the
 * rows of the sub scene of the game state block (names 112 bytes apart, matrices in the table after them). */

#define SLOT_FLAG_LARGE 0x100           /* large variant (x5 scale) */
#define SLOT_FLAG_EFFECT_STARTED 0x2000 /* the effect was started once */
#define SLOT_FLAG_FOLLOW_HEIGHT 0x10000 /* the model follows the target height */

#define ENTRY_FLAG_OPEN 0x1     /* the slot is open */
#define ENTRY_FLAG_MOVING 0x8   /* the open or close motion is running */
#define ENTRY_FLAG_NORMAL 0x100 /* trigger mask of a normal entry */
#define ENTRY_FLAG_LARGE 0x200  /* trigger mask of a large entry */

s32 x3_mapUnitFollowGround(RgDispModel *slot, f32 targetY);
s32 x3_mapUnitCollisionSet(RgDispModel *slot, s32 useAlternate);
void x3_mapUnitStateEdgeUpdate(RgDispModel *slot);

RgDispModel *x3_RgDispModelAlloc(s32 key);
XenoActor *x3_XenoActorAlloc(void);
f32 x3_MMathCalcLengthXZ(const Vector4 *);
void x3_slotSetValueSelector(s32 value, s32 mode);
void x3_slotApplyPendingFlags(s32 value);
s32 x3_slotBindingClaim(s32 channelId);

void x3_doorUpdate(RgDispModel *slot);
void x3_doorBindGround(RgDispModel *slot, s32 newResourceId);
void x3_doorCloseWhenFar(RgDispModel *slot);
s32 x3_doorMotionStart(RgDispModel *slot, unsigned int mode, s32 startVoice);

/* Creates one leaf of a door (kind 0x100) from a part of the map model (native setNumber argument 3, with argument 4
 * the native makes a second leaf with key + 1 and links the two): copies the part matrix, sets the default parameters
 * (reach 1.5, extents 1.5 x 2.25 x 0.25, five times larger with the E.S. sounds and trigger mask for parts not named
 * "door_c"), creates the box actor and binds it to the ground. */
int x3_doorLeafCreate(TableSlotRequest *request) {
    GameStateBlock *stateBlock;
    RgDispModel *slot;
    DoorKindBlock *entry;
    XenoActor *model;
    stateBlock = x3_stateBlockGet();
    if (request->index < 0 || request->index >= stateBlock->subSceneRecordCount) {
        return 0;
    }
    slot = x3_RgDispModelAlloc(request->resourceId);
    if (slot == 0) {
        return 0;
    }
    entry = &slot->block.door;
    slot->lookupKey = request->resourceId;
    slot->spawnKind = 0x100;
    slot->update = x3_doorUpdate;
    entry->name = (const char *)(stateBlock->subSceneRecords + request->index * 112);
    entry->tableIndex = request->index;
    slot->halfScale0 = 1.5f;
    entry->matrix =
        (Matrix4 *)((u8 *)stateBlock->subSceneData + stateBlock->subSceneData->matrixTableOffset) + request->index;
    QuadwordCopyMatrixT0(entry->localMatrix, entry->matrix);
    entry->extents.x = 1.5f;
    entry->extents.y = 2.25f;
    entry->extents.z = 0.25f;
    entry->extents.w = 0.75f;
    entry->triggerRadius = slot->halfScale0 * 3.0f;
    entry->angle = 1.5f;
    entry->rate = 20;
    entry->flags = 0;
    entry->mode = 0;
    entry->rateCopy = 0;
    if (strncmp(entry->name, "door_c", 6) == 0) {
        entry->voiceA = 0x60;
        entry->voiceB = 0x61;
        entry->flags |= ENTRY_FLAG_NORMAL;
    } else {
        slot->halfScale0 *= 5.0f;
        slot->modelFlags |= SLOT_FLAG_LARGE;
        entry->flags |= ENTRY_FLAG_LARGE;
        /* the extents times 5 on all four lanes: mfc1 $8 / qmtc2 $8, $vf2 / lqc2 $vf1 / vmulx.xyzw $vf1, $vf1, $vf2x /
         * sqc2 $vf1 */
        zgs_vec_store(&entry->extents, zgs_vec_scale(zgs_vec_load(&entry->extents), 5.0f));
        entry->triggerRadius *= 5.0f;
        entry->angle *= 5.0f;
        entry->voiceA = 0x62;
        entry->voiceB = 0x63;
    }
    model = x3_XenoActorAlloc();
    slot->actor = model;
    if (model == 0) {
        x3_mapUnitRelease(slot);
        return 0;
    }
    model->shape = 1;
    QuadwordCopyT0(&model->extents, &entry->extents);
    model->extents.w = x3_MMathCalcLengthXZ(&model->extents) * 0.5f;
    /* the position is the translation row of the part matrix with w = 1:
     *   lqc2 $vf1, 0x30(matrix) / vmove.w $vf1, $vf0 / sqc2 $vf1, position */
    zgs_vec_store(&model->position, zgs_vec_with_w(zgs_vec_row(*entry->matrix, 3), 1.0f));
    x3_MMathCalcAngleMatrixZ((Vector4 *)&model->rotation, entry->matrix);
    MapUnitSetOne(&model->scale);
    QuadwordCopyT0(&slot->position, &model->position);
    QuadwordCopyT0(&slot->rotation, &model->rotation);
    x3_MMathRotateMatrixY(&entry->localMatrix, &entry->localMatrix, -model->rotation.y);
    x3_MMathRotateMatrixX(&entry->localMatrix, &entry->localMatrix, -model->rotation.x);
    x3_doorBindGround(slot, -1);
    slot->modelId = x3_slotBindingClaim(x3_sb_ref(model));
    x3_slotSetValueSelector(slot->modelId, 0);
    x3_slotApplyPendingFlags(slot->modelId);
    return 1;
}

/* Ground binder of kind 0x100 (doors, bits 0, class 3): resets the collision object of the actor, binds the ground mesh
 * of the given keep id and saves the radius. */
void x3_doorBindGround(RgDispModel *slot, s32 newResourceId) {
    f32 playRate;
    MapRecordGroup *playerHandle;
    s32 resourceId;
    XenoActor *model;

    resourceId = newResourceId;
    slot->id = resourceId;
    model = slot->actor;
    if (model != 0) {
        x3_mapCollisionObjectInit(model->collision);
        model->collision->wallClass = 3;
        model->collision->bits = 0;
        playerHandle = x3_mapRecordGroupFind(0x100, slot->id);
        playRate = model->extents.w;
        model->collision->radius = playRate;
        model->collision->block = playerHandle;
    }
}

void x3_doorMotionStep(RgDispModel *slot);
void x3_doorPadEventPost(RgDispModel *slot);
void x3_doorOpenOnPad(RgDispModel *slot);

/* Door frame (map-units.md The door frame): while a motion runs it steps the motion, otherwise it needs the player
 * (with a matching size), tests the action button (doorPadEventPost), and unless door flag 2 is set closes an open door
 * when the player is far (doorCloseWhenFar) or opens a closed one on the button (doorOpenOnPad). */
void x3_doorUpdate(RgDispModel *slot) {
    DoorKindBlock *entry;
    RgDispModel *leader;
    s32 mask;

    entry = &slot->block.door;
    if (entry->flags & ENTRY_FLAG_MOVING) {
        x3_doorMotionStep(slot);
        return;
    }
    leader = x3_RgDispModelFindByKey(0);
    if (leader == 0) {
        return;
    }
    mask = (leader->modelFlags & SLOT_FLAG_LARGE) ? ENTRY_FLAG_LARGE : ENTRY_FLAG_NORMAL;
    if ((entry->flags & mask) == 0) {
        return;
    }
    x3_doorPadEventPost(slot);
    if (entry->flags & 0x2) {
        return;
    }
    if (entry->flags & ENTRY_FLAG_OPEN) {
        x3_doorCloseWhenFar(slot);
    } else {
        x3_doorOpenOnPad(slot);
    }
}

/* Steps the running door motion by one frame: mode 0 slides the door along the local X axis, mode 1 turns it around Y
 * (switching its collision child off once it has opened), mode 2 slides it along Y, the position goes through
 * mapUnitSetPosition. */
void x3_doorMotionStep(RgDispModel *slot) {
    AlignedVector4 offset;
    DoorKindBlock *entry = &slot->block.door;
    if (--entry->rateCopy <= 0) {
        entry->flags &= ~ENTRY_FLAG_MOVING;
    }
    switch (entry->mode) {
    case 0:
        /* the offset starts as the coprocessor's zero vector (sqc2 $vf0: 0, 0, 0, 1) */
        Vu0SetOrigin(&offset);
        offset.x = entry->ratio;
        x3_MMathApplyMatrix((Vector4 *)&offset, entry->matrix, (Vector4 *)&offset);
        x3_mapUnitSetPosition(slot, &offset);
        break;
    case 1:
        x3_MMathRotateMatrixY(entry->matrix, entry->matrix, entry->ratio);
        if (entry->flags & ENTRY_FLAG_MOVING) {
            break;
        }
        if (entry->flags & ENTRY_FLAG_OPEN) {
            x3_mapUnitCollisionSet(slot, 0);
        }
        break;
    case 2:
        Vu0SetOrigin(&offset);
        offset.y = entry->ratio;
        x3_MMathApplyMatrix((Vector4 *)&offset, entry->matrix, (Vector4 *)&offset);
        x3_mapUnitSetPosition(slot, &offset);
        break;
    }
}

f32 x3_actorFacingError(XenoActor *state, const Vector4 *vector);
s32 x3_sbEventMessagePost(s32 mode, s32 count, s32 flag);

/* Posts event 6 to the place script with the smaller key of the two leaves when the player operates the door: the door
 * is closed and still, the action button is pressed (or door flag 4 is set), the player is within reach and faces the
 * door within 60 degrees, and slot flag 0x800 is clear. */
void x3_doorPadEventPost(RgDispModel *slot) {
    RgDispModel *leader;
    DoorKindBlock *entry;
    XenoActor *leaderModel;
    Vector4 *position;
    f32 distance;
    s32 slotLimit;
    u16 padFlags;
    s32 partnerLimit;

    entry = &slot->block.door;
    leader = x3_RgDispModelFindByKey(0);
    padFlags = x3_padGetPortData(0)->pressed;
    if ((entry->flags & (ENTRY_FLAG_OPEN | ENTRY_FLAG_MOVING)) || (!(entry->flags & 0x4) && !(padFlags & 0x20))) {
        return;
    }
    position = (Vector4 *)&slot->position;
    distance = x3_MMathCalcDist(position, &leader->position);
    leaderModel = leader->actor;
    if (slot->halfScale0 < distance - leaderModel->extents.x) {
        return;
    }
    if (1.04719758f < x3_actorFacingError(leaderModel, position)) {
        return;
    }
    if (slot->modelFlags & 0x800) {
        return;
    }
    slotLimit = slot->lookupKey;
    if (slot->partnerModel != 0) {
        partnerLimit = slot->partnerModel->lookupKey;
        if (partnerLimit < slotLimit) {
            slotLimit = partnerLimit;
        }
    }
    x3_sbEventMessagePost(6, slotLimit, 0);
}

/* Opens both leaves of the door when the action button is pressed (or door flag 4 is set) with the player in reach and
 * facing the door. */
void x3_doorOpenOnPad(RgDispModel *slot) {
    DoorKindBlock *entry;
    RgDispModel *leader;
    XenoActor *leaderModel;
    unsigned short padPressed;
    f32 distance;

    entry = &slot->block.door;
    leader = x3_RgDispModelFindByKey(0);
    padPressed = x3_padGetPortData(0)->pressed;
    if ((entry->flags & 0x4) == 0 && (padPressed & 0x20) == 0) {
        return;
    }
    distance = x3_MMathCalcDist(&slot->position, &leader->position);
    leaderModel = leader->actor;
    if (slot->halfScale0 < distance - leaderModel->extents.x) {
        return;
    }
    if (1.04719758f < x3_actorFacingError(leaderModel, &slot->position)) {
        return;
    }
    x3_doorMotionStart(slot, 0, 1);
    x3_doorMotionStart(slot->partnerModel, 0, 0);
}

/* Closes both leaves of the door once the player is farther than the closing distance from both. */
void x3_doorCloseWhenFar(RgDispModel *slot) {
    DoorKindBlock *entry;
    RgDispModel *leader;

    entry = &slot->block.door;
    leader = x3_RgDispModelFindByKey(0);
    if (x3_MMathCalcDist(&slot->position, &leader->position) < entry->triggerRadius) {
        return;
    }
    if (slot->partnerModel != 0) {
        if (x3_MMathCalcDist(&slot->partnerModel->position, &leader->position) < entry->triggerRadius) {
            return;
        }
    }
    x3_doorMotionStart(slot, 1, 1);
    x3_doorMotionStart(slot->partnerModel, 1, 0);
}

/* Starts the opening (mode 0) or closing (mode 1) motion of a door leaf (step = amount / frames) and plays its sound,
 * returns 0 for a null unit. */
s32 x3_doorMotionStart(RgDispModel *slot, unsigned int mode, s32 startVoice) {
    DoorKindBlock *entry;

    if (slot == 0) {
        return 0;
    }
    entry = &slot->block.door;
    switch (mode) {
    case 0: {
        s32 flags;
        s32 rate;
        f32 ratio;

        flags = entry->flags;
        if ((flags & ENTRY_FLAG_MOVING) == 0) {
            if ((flags & ENTRY_FLAG_OPEN) == 0) {
                rate = entry->rate;
                entry->flags = flags | (ENTRY_FLAG_OPEN | ENTRY_FLAG_MOVING);
                entry->rateCopy = rate;
                ratio = zgs_console_div(entry->angle, (f32)rate);
                entry->ratio = ratio;
                if (startVoice != 0) {
                    x3_seVoiceStartDefault(entry->voiceA);
                }
            }
        }
        break;
    }
    case 1: {
        s32 flags;
        s32 rate;
        f32 ratio;

        flags = entry->flags;
        if ((flags & ENTRY_FLAG_MOVING) == 0) {
            if ((flags & ENTRY_FLAG_OPEN) != 0) {
                rate = entry->rate;
                ratio = zgs_console_div(-entry->angle, (f32)rate);
                entry->flags = (flags & ~ENTRY_FLAG_OPEN) | ENTRY_FLAG_MOVING;
                entry->rateCopy = rate;
                entry->ratio = ratio;
                if (entry->mode == mode) {
                    x3_mapUnitCollisionSet(slot, mode);
                }
                if (startVoice != 0) {
                    x3_seVoiceStartDefault(entry->voiceB);
                }
            }
        }
        break;
    }
    }
    return 1;
}

/* Finishes the door motion at once (native openDoor with now set): applies the full move or turn and marks it done. */
s32 x3_doorMotionFinish(RgDispModel *slot) {
    AlignedVector4 point;
    DoorKindBlock *entry;
    s32 result;

    result = 0;
    if (slot != 0) {
        entry = &slot->block.door;
        entry->flags = (entry->flags & ~ENTRY_FLAG_MOVING) | ENTRY_FLAG_OPEN;
        switch (entry->mode) {
        case 0:
            Vu0SetOrigin(&point);
            point.x = entry->angle;
            x3_MMathApplyMatrix((Vector4 *)&point, entry->matrix, (Vector4 *)&point);
            x3_mapUnitSetPosition(slot, &point);
            break;
        case 1:
            x3_MMathRotateMatrixY(entry->matrix, entry->matrix, entry->angle);
            x3_mapUnitCollisionSet(slot, 0);
            break;
        case 2:
            Vu0SetOrigin(&point);
            point.y = entry->angle;
            x3_MMathApplyMatrix((Vector4 *)&point, entry->matrix, (Vector4 *)&point);
            x3_mapUnitSetPosition(slot, &point);
            break;
        }
        result = 1;
    }
    return result;
}

void x3_scriptEffectUpdate(RgDispModel *slot);
void x3_scriptEffectRelease(RgDispModel *slot);

/* Creates a script effect (kind 0x4000): places a visual effect looked up from the request (argument 3 is the effect
 * file name, argument 4 the key of another unit whose actor it follows) as a unit the objx natives can move, releases
 * the unit when the effect cannot be started. */
int x3_effectSlotCreate(ScriptEffectRequest *request) {
    SefSpawnRequest query;
    RgDispModel *slot = x3_RgDispModelAlloc(request->id);
    RgDispModel *source;
    s32 lookup;
    void *started;

    if (slot == 0) {
        return 0;
    }
    {
        ScriptEffectKindBlock *channel = &slot->block.scriptEffect;
        slot->spawnKind = 0x4000;
        slot->lookupKey = request->id;
        slot->update = x3_scriptEffectUpdate;
        channel->sourceId = request->sourceId;
        channel->variantId = request->variantId;
        slot->release = x3_scriptEffectRelease;
        x3_sefRequestInitPlaced(&query);
        query.effectKey = channel->variantId;
        lookup = channel->sourceId;
        if (lookup >= 0) {
            source = x3_RgDispModelFindByKey(lookup);
            if (source) {
                if (source->actor != 0) {
                    query.sourceActor = source->actor;
                }
            }
        }
        started = x3_sefSpawnEffectFromRequest(&query);
        channel->effectObject = (struct SefEffectObject *)started;
        if (started == 0) {
            x3_mapUnitRelease(slot);
            return 0;
        }
        return 1;
    }
}

void x3_sefEffectHandleRelease(struct SefEffectObject *effectObject);

/* Release handler of a script effect (kind 0x4000): frees the effect when its handle is set. */
void x3_scriptEffectRelease(RgDispModel *slot) {
    struct SefEffectObject *playingHandle;

    playingHandle = slot->block.scriptEffect.effectObject;
    if (playingHandle != 0) {
        x3_sefEffectHandleRelease(playingHandle);
    }
}

s32 x3_sefEffectIsAlive(struct SefEffectObject *effectObject);

/* Update handler of a script effect (kind 0x4000): releases the unit as soon as its effect has ended. */
void x3_scriptEffectUpdate(RgDispModel *slot) {
    if (x3_sefEffectIsAlive(slot->block.scriptEffect.effectObject) == 0) {
        x3_mapUnitRelease(slot);
    }
}

void x3_elevatorPartUpdate(RgDispModel *slot);
void x3_elevatorBind(s32 resourceId, s32 variant, RgDispModel *slot);

/* Creates a map part on an elevator (kind 0x2000): a 1 x 1 x 1 box actor at the part matrix, a copy of the part matrix
 * and the empty update handler, elevatorBind then binds it to map flag slot n (1 to 8), which moves it. */
s32 x3_elevatorPartCreate(TableSlotRequest *request) {
    GameStateBlock *stateBlock;
    RgDispModel *slot;
    XenoActor *model;
    MapPartKindBlock *table;
    SceneData *header;
    Matrix4 *entry;
    Matrix4 *source;
    Matrix4 *matrix;
    stateBlock = x3_stateBlockGet();
    if (request->index < 0 || request->index >= stateBlock->subSceneRecordCount) {
        return 0;
    }
    slot = x3_RgDispModelAlloc(request->resourceId);
    if (slot == 0) {
        return 0;
    }
    slot->update = x3_elevatorPartUpdate;
    slot->lookupKey = request->resourceId;
    slot->spawnKind = 0x2000;
    table = &slot->block.mapPart;
    table->tableIndex = request->index;
    table->variant = request->variant;
    header = stateBlock->subSceneData;
    entry = (Matrix4 *)((u8 *)header + header->matrixTableOffset) + request->index;
    table->matrix = entry;
    matrix = &slot->block.mapPart.localMatrix;
    QuadwordCopyMatrixT0(matrix, entry);
    model = x3_XenoActorAlloc();
    slot->actor = model;
    if (model == 0) {
        x3_mapUnitRelease(slot);
        return 0;
    }
    model->shape = 1;
    /* the extents (1, 1, 1, 1): vmaxw.xyzw vf1, vf0, vf0w / sqc2 vf1, extents */
    MapUnitSetOne(&model->extents);
    model->extents.w = x3_MMathCalcLengthXZ(&model->extents) * 0.5f;
    source = table->matrix;
    /* the position is the translation row of the part matrix with w = 1:
     *   lqc2 vf1, 48(source) / vmove.w vf1w, vf0w / sqc2 vf1, position */
    zgs_vec_store(&model->position, zgs_vec_with_w(zgs_vec_row(*source, 3), 1.0f));
    x3_MMathCalcAngleMatrixZ((Vector4 *)&model->rotation, source);
    /* the scale (1, 1, 1, 1) */
    MapUnitSetOne(&model->scale);
    QuadwordCopyT0(&slot->position, &model->position);
    QuadwordCopyT0(&slot->rotation, &model->rotation);
    x3_MMathRotateMatrixY(matrix, matrix, -model->rotation.y);
    x3_MMathRotateMatrixX(matrix, matrix, -model->rotation.x);
    x3_elevatorBind(request->resourceId, request->variant, slot);
    return 1;
}

/* Update handler of the map parts on an elevator (kind 0x2000): does nothing. */
void x3_elevatorPartUpdate(RgDispModel *slot) {}

void x3_castCharacterBindGround(RgDispModel *slot, s32 newResourceId);
void x3_castCharacterRelease(RgDispModel *slot);
s32 x3_saveWordTestBit(s32 index, s32 flag);
/* The row of the encounter code table as this file reads it: the third value holds the respawn flags. */
typedef struct EncounterCodeRow {
    s16 nativeCode;
    s16 characterId;
    s16 flags; /* +0x04 */
} EncounterCodeRow;

const EncounterCodeRow *x3_encounterCodeFind(s32 index);
s32 x3_characterInfoHasFlag800(s32 variant);
void *x3_poolBlockFindByTag(void *previousPayload, int fieldNumber, int expected, int mask);
int x3_poolBlockTagWordGet(void *payloadAddr, int fieldNumber);
s32 x3_motionPackKeyFieldGet(s32 value);
s32 x3_motionPackKeyBattleGet(s32 value);
s32 x3_actorModelLoad(XenoActor *model, s32 value);
s32 x3_actorModelSectionELoad(XenoActor *model, s32 value, s32 flags);
s32 x3_XenoActorRebuildBuffers(XenoActor *model);
void x3_XenoActorSetBlendFrames(XenoActor *model, f32 value);
void x3_XenoActorSetMode(XenoActor *model, int mode);
void x3_slotRecordOpen(s32 handle, s32 a1, s32 a2, s32 a3);
void x3_slotRecordFlushNoop(void);
void x3_slotRecordOpenAt(s32 handle, s32 a1, s32 a2, s32 a3);

void x3_castCharacterUpdate(RgDispModel *slot);

/* Returns flags bit 2 when current differs from reference, otherwise flags bit 1. */
static inline s32 pickFlagBit(s16 flags, s32 current, s32 reference) {
    if (current != reference) {
        return flags & 2;
    }
    return flags & 1;
}

/* Creates a character from the cast table (kind 4, field enemies come through here with an encounter code): returns 1
 * without creating anything when the enemy was beaten and its respawn flags do not allow it, otherwise builds the unit
 * with its actor (draw flags and size depend on the 0x100 flag), returns 0 when the pool or the model is exhausted. */
int x3_castCharacterCreate(CastCharacterRequest *request) {
    GameStateBlock *stateBlock = x3_stateBlockGet();
    RgDispModel *slot;
    XenoActor *model;
    s32 flagBit;
    const CharacterResourceEntry *resourceWords;
    s32 created;
    if (request->sourceId != 0) {
        flagBit = (x3_gGameLoopRuntimeStorage.loopFlags >> 21) & 1;
        if (x3_saveWordTestBit(request->sourceId, flagBit)) {
            if (!pickFlagBit(x3_encounterCodeFind(request->sourceId)->flags, flagBit, 0)) {
                request->result = 0;
                created = 1;
                return created;
            }
        }
    }
    slot = x3_RgDispModelAlloc(request->slotResourceId);
    if (slot == 0) {
        return 0;
    }
    slot->modelFlags |= (SLOT_FLAG_FOLLOW_HEIGHT | 0x20);
    if (x3_characterInfoHasFlag800(request->variantId)) {
        slot->modelFlags |= SLOT_FLAG_LARGE;
    } else {
        slot->modelFlags |= 0x80;
    }
    {
        CastCharacterKindBlock *channel = &slot->block.castCharacter;
        slot->unk_130 = 0;
        slot->lookupKey = request->slotResourceId;
        slot->spawnKind = 4;
        channel->sourceId = request->sourceId;
        slot->update = x3_castCharacterUpdate;
        slot->release = x3_castCharacterRelease;
        channel->variantId = request->variantId;
        channel->playingHandle = -1;
        resourceWords = x3_characterResourceGet(channel->variantId);
        if (resourceWords == 0) {
            channel->resourceA = x3_poolBlockTagWordGet(x3_poolBlockFindByTag(0, 1, 0xCF010100, -1), 0);
            channel->resourceB = x3_poolBlockTagWordGet(x3_poolBlockFindByTag(0, 1, 0xCF010300, -1), 0);
            channel->resourceC = x3_poolBlockTagWordGet(x3_poolBlockFindByTag(0, 1, 0xCF020000, -1), 0);
        } else {
            channel->resourceA = resourceWords->modelKey;
            channel->resourceB = x3_motionPackKeyFieldGet(resourceWords->modelKey);
            channel->resourceC = x3_motionPackKeyBattleGet(channel->resourceA);
        }
        model = x3_XenoActorAlloc();
        slot->actor = model;
        if (model == 0) {
            x3_mapUnitRelease(slot);
            return 0;
        }
        model->drawFlags |= 0x24008;
        model->drawFlags |= (x3_gGameLoopRuntimeStorage.displayFlags & 2) ? 0x8000 : 0;
        model->drawFlags |= (x3_gGameLoopRuntimeStorage.displayFlags & 4) ? 0x4000000 : 0;
        if (stateBlock->committedRecord.sceneKind != 3) {
            model->resetFlags |= 0x8000;
        }
        model->shadowKind = 1;
        model->shadowStrength = stateBlock->shadowStrength;
        model->unmodeled_12c = 1.5f;
        model->unmodeled_0f8 = 0;
        /* the extents, the position and the rotation start as the coprocessor's zero vector (sqc2 $vf0: 0, 0, 0, 1) */
        zgs_vec_store(&model->extents, zgs_vec_origin());
        model->shape = 0;
        model->extents.x = model->extents.w = (slot->modelFlags & SLOT_FLAG_LARGE) ? 4.5f : 0.64f;
        model->extents.y = (slot->modelFlags & SLOT_FLAG_LARGE) ? 8.0f : 1.5f;
        zgs_vec_store(&model->position, zgs_vec_origin());
        zgs_vec_store(&model->rotation, zgs_vec_origin());
        /* the scale (1, 1, 1, 1): vmaxw.xyzw $vf1, $vf0, $vf0w / sqc2 $vf1, scale */
        MapUnitSetOne(&model->scale);
        x3_actorModelLoad(model, channel->resourceA);
        x3_actorModelSectionELoad(model, channel->resourceB, 0);
        x3_XenoActorRebuildBuffers(model);
        x3_XenoActorSetBlendFrames(model, 12.0f);
        x3_XenoActorSetMode(model, 0);
        x3_castCharacterBindGround(slot, -1);
        slot->modelId = x3_slotBindingClaimFirst(model);
        x3_slotRecordOpen(slot->modelId, 0, 0, 1);
        x3_slotRecordFlushNoop();
        x3_slotRecordOpenAt(slot->modelId, 0, 7, 0x28);
        x3_slotRecordFlushNoop();
        x3_slotSetValueSelector(slot->modelId, 0);
        x3_slotApplyPendingFlags(slot->modelId);
        created = 1;
        request->result = created;
        return created;
    }
}

/* Ground binder of kind 4 (characters, bits 0x2112, class 2): resets the collision object of the actor, binds the
 * ground mesh and saves the radius. */
void x3_castCharacterBindGround(RgDispModel *slot, s32 newResourceId) {
    f32 playRate;
    MapRecordGroup *playerHandle;
    s32 resourceId;
    XenoActor *model;

    resourceId = newResourceId;
    slot->id = resourceId;
    model = slot->actor;
    if (model != 0) {
        x3_mapCollisionObjectInit(model->collision);
        model->collision->bits = 0x2112;
        model->collision->wallClass = 2;
        playerHandle = x3_mapRecordGroupFind(0x100, slot->id);
        playRate = model->extents.x;
        model->collision->radius = playRate;
        model->collision->block = playerHandle;
    }
}

/* Cuts every running stun of a cast character with at most 300 frames left down to 2 frames (called when the field
 * resumes after a battle), returns how many were cut. */
s32 x3_castCharacterStunsCut(void) {
    RgDispModel *slot;
    CastCharacterKindBlock *channel;
    s32 armedCount;

    armedCount = 0;
    slot = 0;
    while ((slot = x3_RgDispModelNextByKind(4, slot)) != 0) {
        channel = &slot->block.castCharacter;
        if ((slot->modelFlags & SLOT_FLAG_EFFECT_STARTED) != 0) {
            if (channel->stunCountdown < 301) {
                channel->stunCountdown = 2;
                armedCount++;
            }
        }
    }
    return armedCount;
}

/* Release handler of kind 4: frees the stun effect handle and clears it. */
void x3_castCharacterRelease(RgDispModel *slot) {
    CastCharacterKindBlock *channel;
    struct SefEffectObject *auxEffectHandle;

    channel = &slot->block.castCharacter;
    auxEffectHandle = channel->stunEffect;
    if (auxEffectHandle != 0) {
        x3_sefEffectHandleRelease(auxEffectHandle);
        channel->stunEffect = 0;
    }
}

int x3_castCharacterAppearEffect(RgDispModel *slot);
void x3_sefHandleSetPosition(struct SefEffectObject *effect, const void *vector);
void x3_slotClearResetPath(s32 handle);
void x3_scGroundEffectUpdate(RgDispModel *slot);
f32 x3_slotGetScale(s32 handle);

/* Update handler of kind 4: on the wake bit 0x40 clears bits 0x48, switches the collision child on and plays the
 * appearance effect, then follows the ground, runs the stun countdown (freeing the effect and resuming the path at 0)
 * and updates the edge flags. */
void x3_castCharacterUpdate(RgDispModel *slot) {
    CastCharacterKindBlock *channel;
    struct SefEffectObject *auxEffectHandle;

    channel = &slot->block.castCharacter;
    if ((slot->modelFlags & 0x40) != 0) {
        slot->modelFlags &= ~0x48;
        x3_mapUnitCollisionSet(slot, 1);
        x3_castCharacterAppearEffect(slot);
    }
    x3_mapUnitFollowGround(slot, x3_slotGetScale(slot->modelId));
    if ((slot->modelFlags & SLOT_FLAG_EFFECT_STARTED) != 0) {
        x3_sefHandleSetPosition(channel->stunEffect, &slot->position);
        channel->stunCountdown -= 1;
        if (channel->stunCountdown <= 0) {
            auxEffectHandle = channel->stunEffect;
            slot->modelFlags &= ~SLOT_FLAG_EFFECT_STARTED;
            if (auxEffectHandle != 0) {
                x3_sefEffectHandleRelease(auxEffectHandle);
                channel->stunEffect = 0;
            }
            x3_slotClearResetPath(slot->modelId);
        }
    }
    x3_mapUnitStateEdgeUpdate(slot);
    x3_scGroundEffectUpdate(slot);
}

/* Plays the appearance effect of a cast character: effect 0x1006401D for a large (E.S.) unit or 0x1006401C otherwise,
 * at the position and rotation of the unit. */
int x3_castCharacterAppearEffect(RgDispModel *slot) {
    SefSpawnRequest query;

    x3_sefRequestInitPlaced(&query);
    query.effectKey = (slot->modelFlags & SLOT_FLAG_LARGE) ? 0x1006401D : 0x1006401C;
    QuadwordCopyT0(&query.vector40, &slot->position);
    QuadwordCopyT0(&query.vector50, &slot->rotation);
    x3_sefSpawnEffectFromRequest(&query);
    return 0;
}
