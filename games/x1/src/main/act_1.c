#include "common.h"
#include "main/act_1.h"
#include "act_1.h"
#include "main/act_2.h"
#include "main/exm_2.h"
#include "main/game_init_camera.h"
#include "main/rsrc.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "quadword.h"
#include "x1_item_key.h"

/* PadData's pressed-button halfword layout as ACT_info reads it. */
typedef struct ActInfoPad {
    u8 pad_00[0x28];
    u16 half_28;
    u16 half_2a;
    u16 half_2c;
} ActInfoPad;

extern ActInfoPad x1_PadData;


static void x1_ACT_info(void);
extern void x1_LOOK_target_doit(void);

extern void x1_UnduParamInit(UnduParam *query);
extern void x1_EXM_InitMovedHair(Actor *x1_actor);
extern void x1_DB_params(const char *params);
#define ACT_MATRIX_SIZE sizeof(JntMatrix)            /* one 4x4 float joint matrix */
#define ACT_VALUE_RECORD_SIZE sizeof(JntTransformRecord) /* the sampled values of one joint */
#define ACT_MATRIX_HEAP_BOUND 0xC0000
#define ACT_MATRIX_HEAP_MAX 64
#define ACT_HEAP_ITEM_INACTIVE 0x8000 /* RsrcItem.flags of a released block (main/rsrc.c) */

/* The actor table. The records hold real pointers and stay outside the range of
 * script references: a Chr object names its actor by a peer handle
 * (x1_script_peers.h). */
Actor x1_actor[ACTOR_COUNT] = {0};

static RsrcManager *actMatrixHeap = 0;

static RsrcManager matrixHeap;

/* The memory of the joint matrix heap. It holds joint matrices, which need the
 * alignment of the vector library's matrices. */
static struct {
    unsigned char bytes[ACT_MATRIX_HEAP_BOUND];
} __attribute__((aligned(16))) actMatrix;

#define ACTOR_PIXEL_ALPHA_DEFAULT 117
#define ACTOR_BODY_RADIUS_DEFAULT 0.35f
#define ANIM_SLOT_FLAG_PAUSED 0x80000
#define ACT_INFO_PAGE_COUNT 3

static RsrcItem matrixHeapBlock[ACT_MATRIX_HEAP_MAX];

static ActInfoState actInfo;

/* Defined here, not with the data above: moving it before the functions that use it changes the original code or data
 * order. */
/*
 * ACT_info's text. actorEffectControl is the 16-byte control string ACT_info hands to
 * DB_params before any line (its first five bytes are 13, 2, 14, 2, 2, the
 * rest zero); the others are the format strings of its DB_println calls,
 * in order of first use (the three shortest, "%8.3f", "ANIM" and "MDL",
 * stay string literals in the code because they live in .sdata).
 */
/* Text: {effect 2}{effect params} */
const char x1_actorEffectControl[16] = "\r\002\016\002\002";

const char x1_actorIndexFormat[] = "ACT[%02x] %04x";

const char x1_actorFlagsFormat[] = "FLAGS %08x";

const char x1_actorPosRotLabel[] = "     POS      ROT";

const char x1_actorPositionValueFormat[] = "%8.3f %8.3f";

const char x1_actorSclLabel[] = "     SCL";

const char x1_actorMotionNumberFormat[] = "NO    %4d";

const char x1_actorSpeedFormat[] = "SPEED %8.3f";

const char x1_actorResourceFormat[] = "RSRC[%d] %p";

const char x1_modelPartCountFormat[] = "numParts %d";

const char x1_actorMinMaxLabel[] = "     MIN      MAX";

const char x1_actorCenterLabel[] = "  CENTER";

const char x1_actorParentFormat[] = "PARENT %d";

const char x1_actorChildFormat[] = "CHILD[%d] %d";

/*
 * Allocates the joint matrices, the previous joint matrices and, for kind 1
 * actors, the value record areas of self. A negative count uses the move's
 * matrixCount (1 without a move). Returns the count, or -1 when the matrix
 * heap is not set up.
 */
int x1_ACT_allocMatrix(Actor *self, int count) {
    unsigned char *block;
    int extra;
    JntHairIdSource *move;

    if (count < 0) {
        count = 1;
        move = self->move;
        if (move != 0) {
            count = move->channel_limit;
        }
    }
    if (actMatrixHeap == 0) {
        return -1;
    }
    if (count > 0) {
        extra = 0;
        if (self->kind == 1) {
            extra = count * ACT_MATRIX_SIZE;
        }
        block = x1_RSRC_allocOwner(actMatrixHeap, count * (2 * ACT_MATRIX_SIZE) + extra, self);
        if (block != 0) {
            self->jointMatrices = block;
            self->previousJointMatrices = block + count * ACT_MATRIX_SIZE;
            if (self->kind == 1) {
                block += count * (2 * ACT_MATRIX_SIZE);
                self->staticValueRecords = block;
                self->valueRecords = block + count * ACT_VALUE_RECORD_SIZE;
                memset(block, 0, count * ACT_MATRIX_SIZE);
            }
            x1_ACT_resetMatrix(self);
        }
    }
    return count;
}

/* Allocates blockCount joint matrices from the actor matrix heap under the number tag. */
void *x1_ACT_allocBlock(int tag, int blockCount) {
    return x1_RSRC_alloc(actMatrixHeap, blockCount * ACT_MATRIX_SIZE, tag);
}

/* Number of blocks of the matrix heap that are in use. A released block stays in the
 * heap's table, marked inactive, until an allocation takes it again. */
int x1_ACT_matrixHeapUsed(void) {
    int used = 0;
    int index;

    if (actMatrixHeap == 0) {
        return 0;
    }
    for (index = 0; index < actMatrixHeap->item_count; index++) {
        if ((actMatrixHeap->items[index].flags & ACT_HEAP_ITEM_INACTIVE) == 0) {
            used++;
        }
    }
    return used;
}

/*
 * Sets up the shared actor matrix heap that ACT_allocMatrix and ACT_allocBlock
 * use through actMatrixHeap: a resource arena over actMatrix with its own
 * table of ACT_MATRIX_HEAP_MAX items, which it clears.
 */
void x1_ACT_matrixInit(void) {
    matrixHeap.heap_bound = ACT_MATRIX_HEAP_BOUND;
    matrixHeap.item_capacity = ACT_MATRIX_HEAP_MAX;
    matrixHeap.item_count = 0;
    actMatrixHeap = &matrixHeap;
    matrixHeap.heap_origin = actMatrix.bytes;
    matrixHeap.items = matrixHeapBlock;
    matrixHeap.heap_cursor = actMatrix.bytes;
    memset(matrixHeapBlock, 0, sizeof(matrixHeapBlock));
}

/*
 * Sets up the matrix heap, then resets every actor entry to its initial state
 * and initializes the wind.
 */
void x1_ACT_init(void) {
    Actor *self;
    int index;
    int count;
    signed char *byte;
    void **resource;
    float (*quad)[4];

    x1_ACT_matrixInit();
    for (index = 0; index < ACTOR_COUNT; index++) {
        self = &x1_actor[index];
        self->flags = ACTOR_FLAGS_INITIAL;
        self->drawEnv.pixelAlpha = ACTOR_PIXEL_ALPHA_DEFAULT;
        self->state84 = 0;
        self->childCount = 0;
        self->inUseId = 0;
        self->update = 0;
        self->draw = 0;
        self->parent = 0;
        self->scale.x = 1.0f;
        self->scale.y = 1.0f;
        self->scale.z = 1.0f;
        self->scale.w = 1.0f;
        self->position.w = 1.0f;
        self->globalPosition.w = 1.0f;
        self->velocity.w = 0;
        self->acceleration.w = 0;
        self->drawEnv.flags = 0;
        self->drawEnv.renderLevel = 0;
        self->drawEnv.partAlphaCount = 0;
        self->drawEnv.cameraCullDistance = 0;
        self->sortOffset = 0;
        self->transitionFrames = 0;
        self->holdFrames = -1;
        self->humanKind = 0;
        self->attachmentCount = 0;
        self->attachmentIndex = -1;
        self->pauseCounter = 0;
        /* Clear the attachment flags, light colors, resource slots and child links. */
        byte = self->attachmentUsed + 7;
        count = 7;
        do {
            count -= 1;
            *byte = 0;
            byte -= 1;
        } while (count >= 0);
        quad = self->drawEnv.lightColor;
        count = 2;
        do {
            QuadwordZero(quad);
            count -= 1;
            quad += 1;
        } while (count >= 0);
        count = 10;
        resource = ACTOR_RESOURCES(self) + ACTOR_RESOURCE_COUNT - 1;
        do {
            count -= 1;
            *resource = 0;
            resource -= 1;
        } while (count >= 0);
        /* The original cleared the first four links. The childCount of 0 above made
         * the others unreachable. */
        for (count = 0; count < ACTOR_CHILD_MAX; count++) {
            self->children[count] = 0;
        }
        /* Reset the undulation and look-at state. */
        x1_UnduParamInit(&self->ground_query);
        self->windowId = 0;
        self->look_eye_control = 0;
        self->look_mode = 1;
        self->look_target = 0;
        QuadwordZero(&self->lookState[0]);
        QuadwordZero(&self->lookState[4]);
        QuadwordZero(&self->lookState[8]);
        self->look_speed = 1.0f;
        self->look_eye_speed = 1.0f;
        self->shadowClipScale = 1.0f;
        self->mapShadowPartCount = 0;
        x1_EXM_InitMovedHair(self);
        self->previous_joint_matrices = 0;
    }
    x1_ACT_clearAllPoseStates();
    x1_EXM_InitWind();
}

/*
 * Claims an actor entry for id. A slot of 0 or more picks that entry, -1 the
 * first free entry and -2 the last free one. Returns the entry, or 0 when no
 * entry is available.
 */
Actor *x1_ACT_create(int slot, int id) {
    Actor *self;
    int index;

    if (slot < 0) {
        if (slot == -1) {
            for (index = 0; index < ACTOR_COUNT; index++) {
                if (x1_actor[index].inUseId == 0) {
                    slot = index;
                    break;
                }
            }
        } else if (slot == -2) {
            for (index = ACTOR_COUNT - 1; index >= 0; index--) {
                if (x1_actor[index].inUseId == 0) {
                    slot = index;
                    break;
                }
            }
        }
    }
    if (slot < 0) {
        return 0;
    }
    if ((unsigned int)slot >= ACTOR_COUNT) {
        return 0;
    }
    self = &x1_actor[slot];
    /* The slot holds a new actor: its models get keys of their own. */
    x1_key_born(X1_KEY_ACTOR, slot);
    self->kind = id >> 16;
    self->flags = ACTOR_FLAGS_INITIAL;
    self->number = slot;
    self->inUseId = id;
    self->childCount = 0;
    self->scale.x = 1.0f;
    self->scale.y = 1.0f;
    self->scale.z = 1.0f;
    self->scale.w = 1.0f;
    self->parent = 0;
    self->draw = 0;
    if ((id & 0xf000) == 0) {
        self->shadow_kind = 4;
        self->shadowSize = 16;
    } else {
        self->shadow_kind = 1;
        self->shadowSize = 80;
    }
    /* The words that hold a pointer on this host are cleared whole: a store of their 32-bit view would
     * leave the upper half of an earlier pointer. */
    self->talk_method_name = 0;
    self->body_radius = ACTOR_BODY_RADIUS_DEFAULT;
    self->touch_method_name = 0;
    x1_EXM_InitMovedHair(self);
    self->previous_joint_matrices = 0;
    x1_ACT_clearPoseState(self);
    return self;
}

/* Returns the id an entry was created with, 0 for a free entry. */
short x1_ACT_getInUseId(Actor *self) {
    return self->inUseId;
}

/*
 * Full teardown of one actor entry (ACT_dispose2 with quick set to 0).
 * ActorAndResourceDispose tail-calls this.
 */
void x1_ACT_dispose(Actor *self) {
    x1_ACT_dispose2(self, 0);
}

/*
 * Releases one actor entry: retires its matrix-heap resources, detaches a
 * parent link and clears the in-use id, hooks and flags. A nonzero quick
 * leaves the resource slots as they are.
 */
void x1_ACT_dispose2(Actor *self, int quick) {
    Actor *parent;
    void **resource;
    int count;

    x1_RSRC_inactiveOwner(actMatrixHeap, self);
    parent = self->parent;
    if (parent != 0) {
        x1_ACT_resetParent(self, parent);
    }
    self->inUseId = 0;
    self->update = 0;
    self->draw = 0;
    self->flags = 0;
    x1_ACT_clearPoseState(self);
    if (!quick) {
        count = 10;
        resource = ACTOR_RESOURCES(self) + ACTOR_RESOURCE_COUNT - 1;
        do {
            count -= 1;
            *resource = 0;
            resource -= 1;
        } while (count >= 0);
    }
}

/*
 * Steps the shake/wind simulation, runs the debug actor printer, then draws
 * every in-use actor.
 */
void x1_ACT_draw(void) {
    Actor *x1_cursor;
    int remaining;

    remaining = ACTOR_COUNT - 1;
    x1_EXM_StepShakeWind();
    x1_ACT_info();
    x1_cursor = x1_actor;
    do {
        if (x1_cursor->inUseId != 0) {
            x1_ACT_modelDraw(x1_cursor);
        }
        remaining -= 1;
        x1_cursor += 1;
    } while (remaining >= 0);
    x1_ACT_stepAuditDraw();
}

/*
 * Flushes the active camera, resets the debug print origin with DB_reset(8, 8),
 * runs each in-use actor's update hook when it is set, then drives the look-at
 * target.
 */
void x1_ACT_update(void) {
    Actor *x1_cursor;
    int remaining;

    remaining = ACTOR_COUNT - 1;
    x1_xglStudioFlushActiveCamera();
    x1_DB_reset(8, 8);
    x1_cursor = x1_actor;
    do {
        if (x1_cursor->inUseId != 0) {
            if (x1_cursor->update != 0) {
                x1_cursor->update(x1_cursor);
            }
        }
        remaining -= 1;
        x1_cursor += 1;
    } while (remaining >= 0);
    x1_LOOK_target_doit();
}

/*
 * Runs the motion-pause update for each in-use, visible actor while every
 * animation slot carries the paused flag.
 */
void x1_ACT_pauseUpdate(void) {
    int index;

    x1_xglStudioFlushActiveCamera();
    for (index = 0; index < ACTOR_COUNT; index++) {
        x1_actor[index].animation.slot.flags |= ANIM_SLOT_FLAG_PAUSED;
    }
    for (index = 0; index < ACTOR_COUNT; index++) {
        if (x1_actor[index].inUseId != 0 && (x1_actor[index].flags & ACTOR_FLAG_HIDDEN) == 0) {
            x1_ACT_updateMotionPause(&x1_actor[index]);
        }
    }
    for (index = 0; index < ACTOR_COUNT; index++) {
        x1_actor[index].animation.slot.flags &= ~ANIM_SLOT_FLAG_PAUSED;
    }
}

/*
 * Debug actor printer, shown while actInfo.visible bit 0 is set and toggled by
 * SELECT with L2. The d-pad picks the actor (left/right) and page (up/down):
 * page 0 shows position, rotation, scale and animation, page 1 the non-null
 * resource pointers and model bounds, page 2 the parent and children.
 */
static void x1_ACT_info(void) {
    ActInfoPad *pad = &x1_PadData;
    ActInfoState *info = &actInfo;
    Actor *self;
    const ActModel *model;
    Actor *parent;
    unsigned int buttons;
    int index;

    /* The pad keeps its edges for the whole logic frame, so the toggle and the selection act on the
     * picture that holds the start of a logic frame only. */
    if (x1_StepDrawTick && (pad->half_28 & PAD_SELECT) != 0 && (pad->half_2a & PAD_L2) != 0) {
        info->visible ^= 1;
    }
    if ((info->visible & 1) == 0) {
        return;
    }
    buttons = x1_StepDrawTick ? pad->half_2c : 0;
    if ((buttons & PAD_RIGHT) != 0) {
        info->actorIndex += 1;
    }
    if ((buttons & PAD_LEFT) != 0) {
        info->actorIndex -= 1;
    }
    if ((buttons & PAD_UP) != 0) {
        info->page += 1;
    }
    if ((buttons & PAD_DOWN) != 0) {
        info->page -= 1;
    }
    /* Wrap the selection into range. */
    if (info->actorIndex < 0) {
        info->actorIndex = ACTOR_COUNT - 1;
    }
    if (info->actorIndex >= ACTOR_COUNT) {
        info->actorIndex = 0;
    }
    if (info->page < 0) {
        info->page = ACT_INFO_PAGE_COUNT - 1;
    }
    if (info->page >= ACT_INFO_PAGE_COUNT) {
        info->page = 0;
    }
    self = &x1_actor[info->actorIndex];
    /* Print the selected actor's header, then the lines of the current page. */
    x1_DB_reset(112, 32);
    x1_DB_params(x1_actorEffectControl);
    x1_DB_println(x1_actorIndexFormat, info->actorIndex, self->inUseId);
    switch (info->page) {
    case 0:
        x1_DB_println(x1_actorFlagsFormat, self->flags);
        x1_DB_println(x1_actorPosRotLabel);
        x1_DB_println(x1_actorPositionValueFormat, (double)self->position.x,
                   (double)(self->rotation.x / 3.1415927f * 180.0f));
        x1_DB_println(x1_actorPositionValueFormat, (double)self->position.y,
                   (double)(self->rotation.y / 3.1415927f * 180.0f));
        x1_DB_println(x1_actorPositionValueFormat, (double)self->position.z,
                   (double)(self->rotation.z / 3.1415927f * 180.0f));
        x1_DB_println(x1_actorSclLabel);
        x1_DB_println("%8.3f", (double)self->scale.x);
        x1_DB_println("%8.3f", (double)self->scale.y);
        x1_DB_println("%8.3f", (double)self->scale.z);
        x1_DB_println("ANIM");
        x1_DB_println(x1_actorMotionNumberFormat, self->animation.slot.currentDataId);
        x1_DB_println(x1_actorFlagsFormat, self->animation.slot.flags);
        x1_DB_println(x1_actorSpeedFormat, (double)(self->animation.slot.speed / (1.0f / 30.0f)));
        break;
    case 1:
        for (index = 0; index < ACTOR_RESOURCE_COUNT; index++) {
            if (ACTOR_RESOURCES(self)[index] != 0) {
                x1_DB_println(x1_actorResourceFormat, index, ACTOR_RESOURCES(self)[index]);
            }
        }
        model = self->modelResource;
        if (model != 0) {
            x1_DB_println("MDL");
            x1_DB_println(x1_modelPartCountFormat, model->numParts);
            x1_DB_println(x1_actorMinMaxLabel);
            x1_DB_println(x1_actorPositionValueFormat, (double)model->boxMin[0], (double)model->boxMax[0]);
            x1_DB_println(x1_actorPositionValueFormat, (double)model->boxMin[1], (double)model->boxMax[1]);
            x1_DB_println(x1_actorPositionValueFormat, (double)model->boxMin[2], (double)model->boxMax[2]);
            x1_DB_println(x1_actorCenterLabel);
            x1_DB_println("%8.3f", (double)model->center[0]);
            x1_DB_println("%8.3f", (double)model->center[1]);
            x1_DB_println("%8.3f", (double)model->center[2]);
            x1_DB_println("%8.3f", (double)model->center[3]);
        }
        break;
    case 2:
        parent = self->parent;
        if (parent != 0) {
            x1_DB_println(x1_actorParentFormat, parent->number);
        }
        if (self->childCount > 0) {
            for (index = 0; index < self->childCount; index++) {
                x1_DB_println(x1_actorChildFormat, index, self->children[index]->number);
            }
        }
        break;
    }
}
