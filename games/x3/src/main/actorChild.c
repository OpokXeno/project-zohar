#include "common.h"
#include "main/rg_dispmodel.h"
#include "main/undulate.h"
#include "main/srs.h"
#include "main/xc_decode.h"
#include "main/xenoActor.h"

#include "x3_sb_ref.h"

typedef unsigned char u8;

typedef int s32;

typedef float f32;

void x3_invisibleActorUpdate(RgDispModel *model);
void x3_invisibleActorBindGround(RgDispModel *self, s32 handleId);
RgDispModel *x3_RgDispModelAlloc(s32 key);
XenoActor *x3_XenoActorAlloc(void);
s32 x3_slotBindingClaim(s32 channelId);
void x3_slotSetValueSelector(s32 value, s32 mode);
void x3_slotApplyPendingFlags(s32 value);

/* Creates the invisible actor unit (kind 0x80): a map unit with an actor but no model (a cylinder of 0.64 x 1.5 at the
 * origin), the no-op update handler, ground binding through invisibleActorBindGround and a registration in the stream
 * binding table; returns 0 when no slot or actor is free. */
s32 x3_invisibleActorCreate(s32 *slotRequest) {
    RgDispModel *owner;
    XenoActor *actor;
    s32 spawnKind;
    f32 actorExtent;
    s32 handleId;

    owner = x3_RgDispModelAlloc(*slotRequest);
    if (owner == 0) {
        return 0;
    }

    spawnKind = *slotRequest;
    owner->spawnKind = 128;
    owner->update = x3_invisibleActorUpdate;
    owner->lookupKey = spawnKind;
    actor = x3_XenoActorAlloc();
    owner->actor = actor;
    if (actor == 0) {
        x3_mapUnitRelease(owner);
        return 0;
    }
    /* The vector unit's constant register (0, 0, 0, 1) is stored to the extents, the position and the rotation, and
     * its w spread over all four fields (1, 1, 1, 1) to the scale. */
    actor->extents.x = 0.0f;
    actor->extents.y = 0.0f;
    actor->extents.z = 0.0f;
    actor->extents.w = 1.0f;
    actor->unmodeled_004 = 0;
    actorExtent = 0.64f;
    actor->extents.x = actorExtent;
    actor->extents.y = 1.5f;
    actor->extents.w = actorExtent;
    actor->position.x = 0.0f;
    actor->position.y = 0.0f;
    actor->position.z = 0.0f;
    actor->position.w = 1.0f;
    actor->rotation.x = 0.0f;
    actor->rotation.y = 0.0f;
    actor->rotation.z = 0.0f;
    actor->rotation.w = 1.0f;
    actor->scale.x = 1.0f;
    actor->scale.y = 1.0f;
    actor->scale.z = 1.0f;
    actor->scale.w = 1.0f;
    handleId = -1;
    x3_invisibleActorBindGround(owner, handleId);
    /* Port: the binding keeps a 32-bit word for its object. The original stored the actor's address there, the port
     * stores its reference number (x3_sb_ref). */
    owner->modelId = x3_slotBindingClaim(x3_sb_ref(actor));
    x3_slotSetValueSelector(owner->modelId, 0);
    x3_slotApplyPendingFlags(owner->modelId);
    return 1;
}

/* Ground binder of kind 0x80 (invisible actors, bits 0x103, class 3): stores the id and, when the unit has an actor,
 * rebuilds its collision object with the actor's radius as the radius of the owner. */
void x3_invisibleActorBindGround(RgDispModel *self, s32 handleId) {
    f32 baseScale;
    MapRecordGroup *groundMesh;
    XenoActor *actor;

    self->id = handleId;
    actor = self->actor;
    if (actor != 0) {
        x3_mapCollisionObjectInit(actor->collision);
        actor->collision[0].bits = 0x103;
        actor->collision[0].wallClass = 3;
        groundMesh = x3_mapRecordGroupFind(0x100, self->id);
        baseScale = actor->radius;
        actor->collision[0].radius = baseScale;
        actor->collision[0].block = groundMesh;
    }
}

/* The update handler of the invisible actor: does nothing. */
void x3_invisibleActorUpdate(RgDispModel *model) {
    (void)model;
}

void *x3_poolBlockFindByTag(void *fromBlock, s32 fieldNumber, s32 wantedValue, s32 fieldMask);
s32 x3_poolBlockTagWordGet(void *payloadAddr, s32 fieldNumber);
/* Finds the resource of the payload block and stores its four section pointers (model, texture, hierarchy and the
 * fourth section) where marked present. */
s32 x3_actorModelLocate(XenoActor *self, void *payloadBlock);

/* Gives an actor its model: looks the resource key up in the resource pool (tag 1 first, then tag 0) and stores the
 * four sections in the resource set (entries 0, 1, 2 and 11, at +0x504, +0x508, +0x50C and +0x530 on the console). */
s32 x3_actorModelLoad(XenoActor *self, s32 blockValue) {
    void *handle;

    self->rsrc[XAct_Rsrc_MDL] = 0;
    self->rsrc[XAct_Rsrc_TEX] = 0;
    self->rsrc[XAct_Rsrc_XHR] = 0;
    self->rsrc[XAct_Rsrc_EntryTableC] = 0;
    if (blockValue == 0) {
        return 1;
    }
    handle = x3_poolBlockFindByTag(0, 1, blockValue, -1);
    if (handle == 0) {
        handle = x3_poolBlockFindByTag(0, 0, blockValue, -1);
        if (handle == 0) {
            return 0;
        }
    }
    if (x3_poolBlockTagWordGet(handle, 0) == 0) {
        return 0;
    }
    return x3_actorModelLocate(self, handle);
}

typedef struct PayloadSection {
    s32 sectionOffset; /* from the payload sectionTable */
    s32 present;       /* nonzero when the section is stored */
} PayloadSection;

typedef struct PayloadBlock {
    PayloadSection section[4];
} PayloadBlock;

/* Finds the resource without storing it: reads the section table of the payload block and stores each present section
 * pointer (absent sections stay 0). */
s32 x3_actorModelLocate(XenoActor *self, void *payloadBlock) {
    PayloadBlock *sectionTable;

    self->rsrc[XAct_Rsrc_MDL] = 0;
    self->rsrc[XAct_Rsrc_TEX] = 0;
    self->rsrc[XAct_Rsrc_XHR] = 0;
    self->rsrc[XAct_Rsrc_EntryTableC] = 0;
    if (x3_xcLocatePayload(&sectionTable, payloadBlock) == 0) {
        return 0;
    }
    if (sectionTable->section[0].present != 0) {
        self->rsrc[XAct_Rsrc_MDL] = (u8 *)sectionTable + sectionTable->section[0].sectionOffset;
    }
    if (sectionTable->section[1].present != 0) {
        self->rsrc[XAct_Rsrc_TEX] = (u8 *)sectionTable + sectionTable->section[1].sectionOffset;
    }
    if (sectionTable->section[2].present != 0) {
        self->rsrc[XAct_Rsrc_XHR] = (u8 *)sectionTable + sectionTable->section[2].sectionOffset;
    }
    if (sectionTable->section[3].present != 0) {
        self->rsrc[XAct_Rsrc_EntryTableC] = (u8 *)sectionTable + sectionTable->section[3].sectionOffset;
    }
    return 1;
}


/* Adds the motion table of slot 0 (resource entry 4, +0x514 on the console) from a second resource and, when flag is
 * set, starts the loading of the textures that its section 1 needs (srsStartResourceLoad). */
s32 x3_actorModelSectionELoad(XenoActor *self, s32 blockValue, s32 flag) {
    PayloadBlock *sectionTable;
    void *handle;

    self->rsrc[XAct_Rsrc_XAP] = 0;
    if (blockValue == 0) {
        return 1;
    }
    handle = x3_poolBlockFindByTag(0, 1, blockValue, -1);
    if (handle == 0) {
        handle = x3_poolBlockFindByTag(0, 0, blockValue, -1);
        if (handle == 0) {
            return 0;
        }
    }
    if (x3_poolBlockTagWordGet(handle, 0) == 0) {
        return 0;
    }
    if (x3_xcLocatePayload(&sectionTable, handle) == 0) {
        return 0;
    }
    if (sectionTable->section[0].present != 0) {
        self->rsrc[XAct_Rsrc_XAP] = (u8 *)sectionTable + sectionTable->section[0].sectionOffset;
    }
    if (flag == 0) {
        return 1;
    }
    if (sectionTable->section[1].present != 0) {
        x3_srsStartResourceLoad((u8 *)sectionTable + sectionTable->section[1].sectionOffset, 0);
    }
    return 1;
}
