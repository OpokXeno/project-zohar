/*
 * OV02 original TU 43: 0x00a8ee98..0x00a8fb00 (20 functions)
 */
#include "common.h"
#include "main/battle_shared.h"
#include "ov02/battle_data_records.h"
#include "main/xc_decode.h"
#include "main/control_entry.h"
#include "main/xglCdReadQueue.h"
#include "ov02/battle_model_load.h"
#include "ov02/battleMapRecord.h"
#include "ov02/battle_sound_slots.h"
#include "ov02/calc_hit.h"
#include "ov02/robo.h"
#include "main/xenoActor.h"
#include "ov02/unit_motion.h"
#include "ov02/calc.h"

/* Pool block tags (tag word 1) of the battle model blocks: the kind in the high bits, the slot or weapon index added
 * at the use. Each one is looked up with the same value it is stored with. */
#define POOL_TAG_MAP_MODEL 0xCF010001
#define POOL_TAG_UNIT_BODY 0xCF010100
#define POOL_TAG_UNIT_MOTION 0xCF020000
#define POOL_TAG_UNIT_WEAPON 0xCF010200
#define POOL_TAG_PRELOAD_BODY 0xCF040000
#define POOL_TAG_PRELOAD_MOTION 0xCF040100

/* Staging buffers of the action model: actionModelLoad writes them, actionModelBind reads them back. */
#define ACTION_MODEL_BUFFER 0x980000
#define ACTION_TEMPLATE_BUFFER 0xA19000

s32 x3_unitChildModelBind(BattleUnit *battleUnit, s32 childIndex, void *childBlock);

static struct SbImageHeader *gSbScriptImageHandle;
unsigned char *x3_sbNativeBufferGet(s32 nativeBufferId);

/* Caches the script image header, which the battle natives keep in native buffer 1. */
void x3_sbScriptImageInit(void) {
    gSbScriptImageHandle = 0;
    gSbScriptImageHandle = (struct SbImageHeader *)x3_sbNativeBufferGet(1);
}

extern void *x3_poolBlockAlloc(s32 size);

extern int x3_poolBlockTagWordSet(void *payloadAddr, int fieldNumber, int storedWord);

/* Allocates and tags the battle model blocks: one map block, then for each of the three unit slots a body block,
 * a motion block and two weapon blocks. Stops at the first failed allocation. */
void x3_battleModelBlocksAlloc(void) {
    void *poolBlock;
    s32 unitSlot;
    s32 weapon;

    poolBlock = x3_poolBlockAlloc(0x120000);
    if (poolBlock == 0) {
        return;
    }
    x3_poolBlockTagWordSet(poolBlock, 1, POOL_TAG_MAP_MODEL);
    x3_poolBlockTagWordSet(poolBlock, 0, 0);
    for (unitSlot = 0; unitSlot < 3; unitSlot++) {
        poolBlock = x3_poolBlockAlloc(0x70800);
        if (poolBlock == 0) {
            return;
        }
        x3_poolBlockTagWordSet(poolBlock, 1, unitSlot + POOL_TAG_UNIT_BODY);
        x3_poolBlockTagWordSet(poolBlock, 0, 0);
        poolBlock = x3_poolBlockAlloc(0xB0000);
        if (poolBlock == 0) {
            return;
        }
        x3_poolBlockTagWordSet(poolBlock, 1, unitSlot + POOL_TAG_UNIT_MOTION);
        x3_poolBlockTagWordSet(poolBlock, 0, 0);
        for (weapon = 0; weapon < 2; weapon++) {
            poolBlock = x3_poolBlockAlloc(0x10000);
            if (poolBlock == 0) {
                return;
            }
            x3_poolBlockTagWordSet(poolBlock, 1, unitSlot * 16 + POOL_TAG_UNIT_WEAPON + weapon);
            x3_poolBlockTagWordSet(poolBlock, 0, 0);
        }
    }
}

void *x3_poolBlockFindByTag();

/* Loads the battle map model of a battle handle into the map block, unless its key is already resident. */
void x3_battleMapModelLoad(s32 battleHandleIndex) {
    XcLoadCommand cmd;
    void *poolBlock;

    poolBlock = x3_poolBlockFindByTag(0, 1, POOL_TAG_MAP_MODEL, -1);
    if (poolBlock == 0) {
        return;
    }
    cmd.buffer = poolBlock;
    cmd.channel = 0;
    cmd.completionCallback = 0;
    cmd.key = x3_mapModelKeyMake(battleHandleIndex);
    cmd.flags = 0;
    if (x3_poolBlockFindByTag(0, 0, cmd.key, -1) != 0) {
        return;
    }
    x3_xcLoadFile(&cmd);
    x3_poolBlockTagWordSet(cmd.buffer, 0, cmd.key);
}

int x3_xcLocatePayload(void *payload, void *source);

int x3_XenoActorRebuildBuffers(struct XenoActor *actor);

/* Binds the resident map model to the actor of a map record: sets its resource pointers, the optional extra resource
 * and rebuilds the buffers. Returns 1 when bound, 0 when the map block or its payload is missing. */
s32 x3_battleMapModelBind(struct BattleMapRecord *mapRecord) {
    XcPayloadLinks *payloadLinks;
    XcPayloadLinks *links;
    XenoActor *actor;
    s32 resource;
    s32 found;

    resource = x3_poolBlockFindByTag(0, 1, POOL_TAG_MAP_MODEL, -1);
    if (resource == 0) {
        return resource;
    }
    actor = mapRecord->actor;
    found = x3_xcLocatePayload(&payloadLinks, (void *)resource);
    if (found == 0) {
        return found;
    }
    links = payloadLinks;
    actor->rsrc[0] = (u8 *)links + links->firstOffset;
    actor->rsrc[1] = (u8 *)links + links->secondOffset;
    if (links->fourthPresent > 0) {
        x3_soundSlotLoadEvent((u8 *)links + links->fourthOffset);
    }
    x3_XenoActorRebuildBuffers(actor);
    return 1;
}

/* Battle handle index to the map model key (type 01). */
s32 x3_mapModelKeyMake(s32 battleHandleIndex) {
    return battleHandleIndex + 0x01010000;
}

/* Kinds below 0x12 load their models now; higher kinds only preload their textures. */
void x3_actionDispatchByKind(s32 actionKind, s32 actionValue) {
    if (actionKind < 0x12) {
        x3_unitModelLoad(actionKind, actionValue);
        return;
    }
    x3_unitModelPreload(actionKind, actionValue);
}

/* Loads the unit models of a kind immediately. */
void x3_actionDispatchDefault(s32 unitKind, s32 unitSlot) {
    x3_unitModelLoad(unitKind, unitSlot);
}

/* Loads the body and motion blocks of a unit kind and its weapon textures into their tagged pool blocks, skipping the
 * keys that are already resident. */
void x3_unitModelLoad(s32 unitKind, s32 unitSlot) {
    XcLoadCommand loadRequest;
    BattleStats *battleStats;
    void *poolBlock;
    s32 weaponId;
    s32 weapon;

    loadRequest.channel = 0;
    loadRequest.completionCallback = 0;
    loadRequest.flags = 0;
    poolBlock = x3_poolBlockFindByTag(0, 1, unitSlot + POOL_TAG_UNIT_BODY, -1);
    if (poolBlock == 0) {
        return;
    }
    loadRequest.buffer = poolBlock;
    loadRequest.key = x3_unitBodyFileKeyGet(unitKind);
    if (x3_poolBlockFindByTag(0, 0, loadRequest.key, -1) != loadRequest.buffer) {
        x3_xcLoadFile(&loadRequest);
        x3_poolBlockTagWordSet(loadRequest.buffer, 0, loadRequest.key);
    }
    poolBlock = x3_poolBlockFindByTag(0, 1, unitSlot + POOL_TAG_UNIT_MOTION, -1);
    if (poolBlock == 0) {
        return;
    }
    loadRequest.buffer = poolBlock;
    loadRequest.key = x3_unitMotionFileKeyGet(unitKind);
    if (x3_poolBlockFindByTag(0, 0, loadRequest.key, -1) != loadRequest.buffer) {
        x3_xcLoadFile(&loadRequest);
        x3_poolBlockTagWordSet(loadRequest.buffer, 0, loadRequest.key);
    }
    for (weapon = 0; weapon < 4; weapon++) {
        battleStats = x3_battleEntrySlot(unitKind);
        if (battleStats != 0) {
            weaponId = battleStats->weapons[weapon];
            if (weaponId != 0) {
                poolBlock = x3_poolBlockFindByTag(0, 1, unitSlot * 16 + POOL_TAG_UNIT_WEAPON + weapon, -1);
                if (poolBlock == 0) {
                    return;
                }
                loadRequest.key = x3_weaponModelFileKeyGet(weaponId);
                if (loadRequest.key != 0) {
                    loadRequest.buffer = poolBlock;
                    if (x3_poolBlockFindByTag(0, 0, loadRequest.key, -1) != loadRequest.buffer) {
                        x3_xcLoadFile(&loadRequest);
                        x3_poolBlockTagWordSet(loadRequest.buffer, 0, loadRequest.key);
                    }
                }
            }
        }
    }
}

/* Preloads the body and motion textures of an action kind into the pool and tags them with the preload tags. */
void x3_unitModelPreload(s32 actionKind, s32 actionValue) {
    XcLoadCommand command;
    s32 offset;
    s32 texKey;
    void *poolBlock;

    offset = actionValue - 3;
    command.channel = 0;
    command.completionCallback = 0;
    command.flags = 0;
    texKey = x3_unitBodyFileKeyGet(actionKind);
    if (x3_poolBlockFindByTag(0, 0, texKey, -1) == 0 && x3_xglCdReadQueueContains(3, texKey) == 0) {
        command.key = texKey;
        poolBlock = x3_xcLoadToPool(&command);
        if (poolBlock == 0) {
            return;
        }
        x3_poolBlockTagWordSet(poolBlock, 1, offset + POOL_TAG_PRELOAD_BODY);
    }
    texKey = x3_unitMotionFileKeyGet(actionKind);
    if (x3_poolBlockFindByTag(0, 0, texKey, -1) == 0 && x3_xglCdReadQueueContains(3, texKey) == 0) {
        command.key = texKey;
        poolBlock = x3_xcLoadToPool(&command);
        if (poolBlock == 0) {
            return;
        }
        x3_poolBlockTagWordSet(poolBlock, 1, offset + POOL_TAG_PRELOAD_MOTION);
    }
}

extern unsigned char x3_gCharacterFaceTable[];

void x3_srsStartResourceLoad(u8 *resource, s32 flag);

s32 x3_poolBlockTagWordGet(s32 poolBlock, s32 fieldNumber);

/* Binds a resident unit kind to a battle unit: the body and motion payloads go to the unit's motion actor, its resident
 * weapon models to the child actors, and the sound slot is assigned. Returns 0 when a payload is missing. */
s32 x3_unitModelBind(BattleUnit *battleUnit, s32 unitKind) {
    XcPayloadLinks *bodyPayload;
    XcPayloadLinks *bodyLinks;
    XcPayloadLinks *motionPayload;
    XenoActor *actor;
    void *bodyBlock;
    void *motionBlock;
    s32 weaponId;
    s32 altTexBase;
    void *weaponBlock;
    s32 tblSlot;
    s32 weapon;
    u8 *extraResource;

    bodyBlock = x3_poolBlockFindByTag(0, 0, x3_unitBodyFileKeyGet(unitKind), -1);
    if (bodyBlock == 0) {
        return 0;
    }
    motionBlock = x3_poolBlockFindByTag(0, 0, x3_unitMotionFileKeyGet(unitKind), -1);
    if (motionBlock == 0) {
        return 0;
    }
    actor = battleUnit->motionActor;
    if (x3_xcLocatePayload(&bodyPayload, bodyBlock) == 0) {
        return 0;
    }
    bodyLinks = bodyPayload;
    extraResource = 0;
    actor->rsrc[0] = (u8 *)bodyLinks + bodyLinks->firstOffset;
    actor->rsrc[1] = (u8 *)bodyLinks + bodyLinks->secondOffset;
    actor->rsrc[2] = (u8 *)bodyLinks + bodyLinks->thirdOffset;
    if (bodyLinks->fourthPresent != 0) {
        extraResource = (u8 *)bodyLinks + bodyLinks->fourthOffset;
    }
    actor->rsrc[11] = extraResource;
    if (x3_xcLocatePayload(&motionPayload, motionBlock) == 0) {
        return 0;
    }
    actor->rsrc[4] = (u8 *)motionPayload + motionPayload->firstOffset;
    actor->rsrc[9] = x3_gCharacterFaceTable;
    x3_unitResetMotion(battleUnit);
    if (motionPayload->secondPresent > 0) {
        x3_srsStartResourceLoad((u8 *)motionPayload + motionPayload->secondOffset, 0);
    }
    if (unitKind < BATTLE_UNIT_COUNT) {
        tblSlot = battleUnit->stats->tblSlot;
        for (weapon = 0; weapon < 4; weapon++) {
            weaponId = battleUnit->stats->weapons[weapon];
            if (weaponId != 0) {
                altTexBase = x3_weaponModelFileKeyGet(weaponId);
                if (altTexBase != 0) {
                    weaponBlock = x3_poolBlockFindByTag(0, 1, tblSlot * 16 + weapon + POOL_TAG_UNIT_WEAPON, -1);
                    if (weaponBlock != 0 && x3_poolBlockTagWordGet(weaponBlock, 0) == altTexBase) {
                        x3_unitChildModelBind(battleUnit, weapon, weaponBlock);
                    }
                }
            }
        }
    }
    if (motionPayload->thirdPresent > 0) {
        x3_unitSoundSlotAssign(battleUnit, (u8 *)motionPayload + motionPayload->thirdOffset);
    }
    return 1;
}

struct XenoActor;

s32 x3_XenoActorAttachChildToJoint(struct XenoActor *parent, struct XenoActor *child, s32 jointId);

/* Binds a payload to child actor index of a unit and attaches the child to the unit's motion actor at the joint of
 * that index. Returns 1 when the payload is valid, 0 otherwise. */
s32 x3_unitChildModelBind(BattleUnit *battleUnit, s32 childIndex, void *childBlock) {
    XenoActor *child;
    XcPayloadLinks *childPayload;
    XcPayloadLinks *links;
    s32 attached;
    unsigned char *resourceData;

    child = battleUnit->children[childIndex];
    attached = x3_xcLocatePayload(&childPayload, childBlock);
    if (attached != 0) {
        links = childPayload;
        resourceData = 0;
        child->rsrc[0] = (unsigned char *)links + links->firstOffset;
        child->rsrc[1] = (unsigned char *)links + links->secondOffset;
        if (links->thirdPresent != 0) {
            resourceData = ((unsigned char *)links + links->thirdOffset);
        }
        child->rsrc[2] = resourceData;
        resourceData = 0;
        if (links->fourthPresent != 0) {
            resourceData = ((unsigned char *)links + links->fourthOffset);
        }
        child->rsrc[11] = resourceData;
        resourceData = 0;
        if (links->fifthPresent != 0) {
            resourceData = ((unsigned char *)links + links->fifthOffset);
        }
        child->rsrc[4] = resourceData;
        x3_unitResetActor(child);
        x3_XenoActorAttachChildToJoint(battleUnit->motionActor, child, battleUnit->stats->joints[childIndex]);
        attached = 1;
    }
    return attached;
}

s32 *x3_characterResourceGet(s32 unitKind);

/* Body file key of a unit kind: the first word of its entry in the cast table. Not a texture. */
s32 x3_unitBodyFileKeyGet(s32 unitKind) {
    return *x3_characterResourceGet(unitKind);
}

/* Motion file key of a unit kind: the second word of its entry in the cast table. Not a texture number. */
s32 x3_unitMotionFileKeyGet(s32 unitKind) {
    return x3_characterResourceGet(unitKind)[1];
}

s32 *x3_weaponModelKeyAt(s32 id);

/* Weapon model file key of a weapon id: the first word of its slot. Not a texture. */
s32 x3_weaponModelFileKeyGet(s32 id) {
    return *x3_weaponModelKeyAt(id);
}

/* Loads the action model file of kind 3, 4 or 5 into the action staging buffer; kind 5 with a template also loads
 * the template file. Other kinds load nothing. */
void x3_actionModelLoad(s32 actionKind, s32 actionValue) {
    XcLoadCommand cmd;
    s32 keyOffset;

    switch (actionKind) {
    case 3: cmd.key = 0x030100E2; break;
    case 4: cmd.key = 0x0301013A; break;
    case 5: cmd.key = 0x030100AD; break;
    default: return;
    }

    keyOffset = actionValue - 1;
    cmd.buffer = (void *)ACTION_MODEL_BUFFER;
    cmd.key += keyOffset;
    cmd.channel = 0;
    cmd.completionCallback = 0;
    cmd.flags = 0;

    x3_xcLoadFile(&cmd);

    if (actionKind == 5 && x3_battleSpecialEntryGet(actionValue)->templateId != 0) {
        cmd.buffer = (void *)ACTION_TEMPLATE_BUFFER;
        cmd.key = *x3_weaponModelKeyAt(x3_battleSpecialEntryGet(actionValue)->templateId);
        x3_xcLoadFile(&cmd);
    }
}

/* Binds the action model in the staging buffer to a unit: sets the model resource of the motion actor and of the
 * weapon children, starts the second payload and, for kind 5 with a template, binds and hides the template child. */
s32 x3_actionModelBind(BattleUnit *battleUnit, s32 actionKind, s32 id) {
    XcPayloadLinks *modelLinks;
    u8 *modelData;
    s32 i;
    XenoActor *child;

    if (x3_xcLocatePayload(&modelLinks, (void *)ACTION_MODEL_BUFFER) == 0) {
        return 0;
    }
    if (modelLinks->firstPresent > 0) {
        modelData = (u8 *)modelLinks + modelLinks->firstOffset;
        child = battleUnit->motionActor;
        child->rsrc[5] = modelData;
        for (i = 0; i < 4; i++) {
            if (battleUnit->stats->weapons[i] != 0 && x3_weaponModelFileKeyGet(battleUnit->stats->weapons[i]) != 0) {
                child = battleUnit->children[i];
                child->rsrc[5] = modelData;
            }
        }
    }
    if (modelLinks->secondPresent > 0) {
        x3_srsStartResourceLoad((u8 *)modelLinks + modelLinks->secondOffset, 1);
    }
    if (actionKind == 5) {
        if (x3_battleSpecialEntryGet(id)->templateId != 0) {
            if (x3_unitChildModelBind(battleUnit, 3, (void *)ACTION_TEMPLATE_BUFFER) == 0) {
                return 0;
            }
            x3_unitResetActor(battleUnit->children[3]);
            battleUnit->children[3]->drawFlags |= ACTOR_STATE_HIDDEN;
        }
    }
    if (modelLinks->thirdPresent > 0) {
        x3_soundSlotSystemInit();
        x3_soundSlotStateSet((u8 *)modelLinks + modelLinks->thirdOffset);
    }
    return 1;
}

/* Loads the script image of a battle handle into the cached script image block. */
void x3_scriptImageLoad(s32 battleHandleIndex) {
    XcLoadCommand command;

    command.channel = 0;
    command.buffer = gSbScriptImageHandle;
    command.key = x3_handleMakeType06(battleHandleIndex);
    command.completionCallback = 0;
    command.flags = 0;
    x3_xcLoadFile(&command);
}

/* Battle handle index to the script image key (type 06). */
s32 x3_handleMakeType06(s32 battleHandleIndex) {
    return battleHandleIndex + 0x06010000;
}

/* Returns the cached script image header. */
struct SbImageHeader *x3_sbScriptImageGet(void) {
    return gSbScriptImageHandle;
}

int x3_xglCdReadQueuedCount(int mode);

/* Loads the data section table file, then waits until the CD read queue is empty. */
void x3_battleDataSectionsLoad(void) {
    XcLoadCommand command;

    command.buffer = x3_battleDataSectionTable;
    command.key = 0x06010045;
    command.channel = 0;
    command.completionCallback = 0;
    command.flags = 0;
    x3_xcLoadFile(&command);
    while (x3_xglCdReadQueuedCount(3) != 0) {
        x3_xglSleep();
    }
}

/* .bss: the uninitialized data of this file, in address order. */
static struct SbImageHeader *gSbScriptImageHandle;
u64 x3_gMenuUnitKeys[16];
