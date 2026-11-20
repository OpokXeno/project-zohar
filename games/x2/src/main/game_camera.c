#include "common.h"
#include "main/talk_natives.h"
#include "main/get_ladder.h"
#include "main/game_pause_disp.h"
#include "main/xgl_camera.h"
#include "main/pad.h"
#include "main/se_bank_load.h"
#include "main/game_data.h"
#include "main/game_map_object.h"
#include "main/game_camera.h"
#include "main/set_motion.h"
#include "main/xenoActor.h"
#include "main/xgl_font.h"
#include "main/xgl_2.h"
#include "main/sef.h"
#include "main/xgl_cd.h"
#include "main/msg_state.h"
#include "main/xgl_studio.h"
#include "main/get.h"
#include "main/undulate.h"
#include "main/elevator.h"
#include "main/uwamono_event_check.h"
#include "main/res_get_path.h"

/* Studio camera state of the game camera (xglStudioGetCamera2(0)->state). */
#define CAMERA_STATE_GAME 4
/* Frames the camera update waits at start (scratchpad phase). */
#define CAMERA_INITIAL_WAIT 40
/* Bits of gameWork.camera.flags. */
#define CAMERA_FLAG_DISABLED 0x8      /* the camera is not updated */
#define CAMERA_FLAG_TRACK_PLAYER 0x20 /* refresh the old player position and the track index */
#define CAMERA_FLAG_MODE_CHANGED 0x40 /* a new camera block was selected */
#define CAMERA_FLAG_SNAP 0x80         /* the slots are cleared and the camera jumps */
#define CAMERA_FLAG_VIEW_ONLY 0x200   /* only cameraApplyView runs */
/* Angles, in radians. */
#define CAMERA_PI 3.1415927f
#define CAMERA_TWO_PI 6.2831855f
#define CAMERA_HALF_PI 1.5707964f
/* Defaults of a camera record (cameraRangeSetDefaults). */
#define CAMERA_DEFAULT_PITCH (-0.39269909f)    /* -22.5 degrees */
#define CAMERA_DEFAULT_PERSPECTIVE 0.69813174f /* 40 degrees */
#define CAMERA_DEFAULT_DISTANCE 5.0f
#define CAMERA_CENTER_HEIGHT 1.2f /* the look-at offset above the anchor */
/* Camera types of a camera record, selected in cameraUpdateFrame. */
#define CAMERA_TYPE_FOLLOW 0 /* cameraUpdateFollow */
#define CAMERA_TYPE_RECORD 1 /* cameraUpdateFromRecord */
/* Probe modes of a camera record (CameraRecord.range.probeMode): zero pulls the camera in along the line of
   sight, anything else searches the orbit pitch. */
#define CAMERA_PROBE_MODE_SLIDE 33   /* the first probe slides (cameraProbeSlide) */
#define CAMERA_PROBE_MODE_RESLIDE 17 /* the found height is probed again with a slide */
/* The orbit pitch search of cameraSearchOrbitPitch. */
#define CAMERA_SEARCH_STEP_FINE 0.052359883f   /* 3 degrees */
#define CAMERA_SEARCH_STEP_COARSE 0.785398185f /* 45 degrees */
#define CAMERA_SEARCH_PITCH_DOWN (-1.57079637f)
#define CAMERA_SEARCH_TOLERANCE 0.01f
#define CAMERA_SEARCH_MAX_STEPS 60
/* uwamono records: 256 of them; kind MAP_KIND_ACTOR_STATIC is the player, MAP_KIND_PART a hand-held part of it. */
#define UWAMONO_RECORD_COUNT 256
/* Draw flags of a XenoActor (drawFlags). */
#define UWAMONO_DRAW_HIDDEN 0x4
/* uwamonoChangePlayerModel: the request that takes the key mapped from the current record, and the key flags. */
#define UWAMONO_KEY_FROM_CURRENT (-1000)
#define UWAMONO_KEY_MASK 0x7FFFFFFF
/* Keys 0x10000-0x13FFF are the characters on foot. */
#define UWAMONO_FOOT_KEY_FIRST 0x10000
#define UWAMONO_FOOT_KEY_COUNT 0x4000
/* The form value of a character on foot in record+0x338 (body radius 0.64); the E.S. form has UWAMONO_FORM_ES (5.0). */
#define UWAMONO_FORM_FOOT 1.0f
#define UWAMONO_FORM_ES 5.0f
/* Joints the player parts attach to: the foot pair, then the E.S. pair. */
#define UWAMONO_PART_JOINT_FOOT_0 80
#define UWAMONO_PART_JOINT_FOOT_1 81
#define UWAMONO_PART_JOINT_ES_0 10
#define UWAMONO_PART_JOINT_ES_1 7
/* UwamonoAttachIdTable (uwamonoAttachIdTable): eight entries of {lo, hi, id0, id1}. */
#define UWAMONO_ATTACH_ENTRY_WORDS 4
#define UWAMONO_ATTACH_TABLE_WORDS 32
#define UWAMONO_ATTACH_PARTS 2

/* gameWork.control and gameWork.camera.flags as union members (alias set 0). Lever: the camera flags mask in
   cameraAdvanceTracks and the control reads and the |= 0x400 of the ladder block keep their order only through
   this view; every other access uses the plain members. */
typedef struct {
    unsigned char unmodeled_000[8];
    union {
        int control;
    };
    unsigned char unmodeled_00C[0xC4];
    union {
        unsigned short flags;
    };
} GameWorkAlias0;

/* One camera record of cameraCfSlots (208 bytes): its flag is cleared and its index set to -1 by GameCameraReset. */
struct CameraRecord {
    unsigned char cameraType; /* +0x00: the camera type, copied to gameWork.camera.cameraType */
    unsigned char flag01;     /* +0x01: cleared by GameCameraReset */
    signed char surfaceGroup; /* +0x02: the surface group, -1 after GameCameraReset */
    unsigned char unmodeled_03[0xD];
    struct CameraSlot slot;   /* +0x10: the slot settings of this record */
    struct CameraRange range; /* +0x20: the range cleared by cameraRangeSetDefaults */
    unsigned char unmodeled_90[0x40];
};

/* File names of the map object resources (matumoto\\*.pxy models, *.txy textures, spline.dat, enemyorder.dat,
   treasurebox.dat, kowaremono.dat): the first argument of each GameResLoadName call in mapObjectResourcesLoad. */

/* Loads every map object resource named in mapObjectResourceNames (models, textures and data files), waiting for each
   CD read, and keeps entries 1 and 2 in uwamonoEventTable and uwamonoKeyRowTable. */
void x2_mapObjectResourcesLoad(void) {
    int i;

    for (i = 0; i < MAP_RESOURCE_COUNT; i++) {
        x2_GameResLoadName(x2_mapObjectResourceNames[i], &x2_mapObjectResources[i], 0, 0);
        while (x2_xglCdServiceIfPending() != 0) {
        }
    }
    x2_uwamonoEventTable = x2_mapObjectResources[MAP_RESOURCE_TREASURE_BOX];
    x2_uwamonoKeyRowTable = x2_mapObjectResources[MAP_RESOURCE_ENEMY_ORDER];
}

#include "shared.h"

/* 32 camera records (0x1A00 bytes), copied whole. */
typedef struct CameraSlotBlock {
    union {
        DoublewordAlignedVector4 quadwords[0x1A00 / 16];
        struct CameraRecord record[0x1A00 / 0xD0];
    };
} CameraSlotBlock;

/* 0x280 bytes of the camera slot table, copied with a runtime alignment test. */
typedef struct CameraSlotTable {
    int unmodeled_000[0x280 / 4];
} CameraSlotTable;

extern CameraSlotBlock x2_cameraCfSlots;
/* Three words each, cleared by GameCameraReset; their meaning is not established yet. */
typedef union CameraWords3 {
    int word[3];
    Vector4 v;
    int w[4];
} CameraWords3;

static MapCollisionObject cameraPlayerProbe;
static DoublewordAlignedVector4 cameraPlayerPositionOld;
static MapCollisionObject CamLookAt;
static CameraWords3 CamLookAtPos;
static MapCollisionObject cameraPositionProbe;
static CameraWords3 cameraProbePosition;
static CameraSlotBlock cameraCfSlotsSave;
extern CameraSlotTable x2_cameraSlotTable;
static CameraSlotTable cameraSlotTableSave;
static unsigned char cameraTrackIndexSave;

/* Saves the camera slot records, the slot table and the track index to their save blocks. */
void x2_GameCameraStateSave(void) {
    cameraCfSlotsSave = x2_cameraCfSlots;
    cameraSlotTableSave = x2_cameraSlotTable;
    cameraTrackIndexSave = x2_gameWork.camera.trackIndex;
}

/* A 128-bit GPR value: stored with sq. */
typedef unsigned int XglQuadword __attribute__((mode(TI)));

/* Restores the camera slot records, the slot table and the track index from their save blocks. */
void x2_GameCameraStateRestore(void) {
    int keptBit;

    x2_cameraCfSlots = cameraCfSlotsSave;
    x2_cameraSlotTable = cameraSlotTableSave;
    x2_cameraSetIndex(cameraTrackIndexSave);
    keptBit = x2_gameWork.control & 0x400;
    x2_gameWork.control &= ~0x400;
    x2_cameraUpdateFrame();
    x2_gameWork.control |= keptBit;
}

/* Gives a camera range its defaults: no anchor, the look-at height offset, the full angle limits, the default pitch and
   distance, and the default perspective. */
void x2_cameraRangeSetDefaults(struct CameraRange *range) {
    range->anchorIndex = -1;
    range->anchorSubIndex = -1;
    range->rangeMode = 1;
    range->rangeFlag = 1;
    range->offset.x = 0.0f;
    range->offset.y = CAMERA_CENTER_HEIGHT;
    range->offset.z = 0.0f;
    range->angleLimits.x = -CAMERA_HALF_PI;
    range->angleLimits.y = CAMERA_HALF_PI;
    range->angleLimits.z = -CAMERA_TWO_PI;
    range->angleLimits.w = CAMERA_TWO_PI;
    range->angles.x = CAMERA_DEFAULT_PITCH;
    range->angles.y = 0.0f;
    range->angles.w = CAMERA_DEFAULT_DISTANCE;
    range->cameraPosition.w = CAMERA_DEFAULT_PERSPECTIVE;
}

/* Puts the studio camera in the game state, parked far away at the default pitch and facing pi. */
void x2_cameraStudioReset(void) {
    XglCamera *camera;
    float parkX;
    float parkY;
    float parkZ;

    camera = x2_xglStudioGetCamera2(0);
    camera->state = CAMERA_STATE_GAME;
    parkX = 1000.0f;
    camera->travel.position.x = parkX;
    parkY = 1000.0f;
    camera->travel.position.y = parkY;
    parkZ = 1000.0f;
    camera->travel.position.z = parkZ;
    camera->travel.rotation.x = CAMERA_DEFAULT_PITCH;
    camera->travel.rotation.y = CAMERA_PI;
    camera->travel.rotation.z = 0.0f;
}


void x2_cameraInit(void) {
    float perspective;
    float startY;
    float startZ;

    x2_cameraStudioReset();
    memset(&x2_gameWork.camera.flags, 0, 432);
    x2_gameWork.camera.flags = 0x80;
    x2_cameraRangeSetDefaults(&x2_gameWork.camera.range);
    perspective = CAMERA_DEFAULT_PERSPECTIVE;
    startY = 3.0f;
    startZ = 10.0f;
    x2_gameWork.camera.to.position.w = perspective;
    do {
    } while (0);
    x2_gameWork.camera.range.cameraPosition.y = startY;
    x2_gameWork.camera.range.cameraPosition.z = startZ;
    x2_gameWork.camera.range.lookAt.z = 0.0f;
    do {
    } while (0);
    x2_gameWork.camera.from.position.w = perspective;
    do {
    } while (0);
    x2_gameWork.camera.range.cameraPosition.x = 0.0f;
    do {
    } while (0);
    x2_gameWork.camera.range.lookAt.x = 0.0f;
    x2_gameWork.camera.range.lookAt.y = 0.0f;
    do {
    } while (0);
}

/* One 20-byte entry of cameraSlotTable: two index bytes set to -1 and a word cleared by GameCameraReset. */
struct CameraSlotEntry {
    signed char indexA; /* +0x00 */
    signed char indexB; /* +0x01 */
    unsigned char unmodeled_02[0xA];
    int word0C; /* +0x0C */
    unsigned char unmodeled_10[0x4];
};

void x2_GameCameraReset(void) {
    struct CameraRecord *record;
    int i;

    x2_cameraInit();
    record = x2_cameraCfSlots.record;
    for (i = 31; i >= 0; i--) {
        memset(record, 0, 208);
        record->flag01 = 0;
        record->surfaceGroup = -1;
        x2_cameraRangeSetDefaults(&record->range);
        record++;
    }
    {
        struct CameraSlotEntry *entry = (struct CameraSlotEntry *)&x2_cameraSlotTable;
        signed char none = -1;
        int j;

        for (j = 31; j >= 0; j--) {
            entry->indexA = none;
            entry->indexB = none;
            entry->word0C = 0;
            entry++;
        }
    }
    CamLookAtPos.word[0] = 0;
    CamLookAtPos.word[1] = 0;
    CamLookAtPos.word[2] = 0;
    cameraProbePosition.word[0] = 0;
    cameraProbePosition.word[1] = 0;
    cameraProbePosition.word[2] = 0;
    x2_gameWork.camera.surfaceGroup = 0;
    x2_gameWork.camera.trackIndex = -1;
    x2_GameCameraChangeID(-1, 0, 0);
}

void x2_GameCameraChangeID(int surfaceGroup, int arg1, int arg2) {
    struct MapFixupEntry *probeBlock;

    if (x2_gameWork.camera.surfaceGroup == surfaceGroup && CamLookAt.block != 0 && cameraPositionProbe.block != 0) {
        return;
    }
    probeBlock = 0;
    if (surfaceGroup >= 0) {
        probeBlock = x2_UnduDataGetHeader(512, surfaceGroup);
        if (probeBlock == 0) {
            probeBlock = x2_UnduDataGetHeader(512, -1);
            surfaceGroup = -1;
        }
    } else {
        surfaceGroup = -1;
    }
    x2_gameWork.camera.surfaceGroup = surfaceGroup;
    x2_UnduParamInit(&CamLookAt);
    CamLookAt.recordSet = (MapRecordSet *)0x70000170;
    CamLookAt.block = probeBlock;
    CamLookAt.previousRecord = 0;
    CamLookAt.record = 0;
    CamLookAt.heightTolerance = 1000.0f;
    CamLookAt.flags = 0x802;
    x2_UnduParamInit(&cameraPositionProbe);
    cameraPositionProbe.recordSet = (MapRecordSet *)0x70000170;
    x2_gameWork.camera.flags |= CAMERA_FLAG_MODE_CHANGED;
    cameraPositionProbe.flags = 0x802;
    cameraPositionProbe.block = probeBlock;
    cameraPositionProbe.heightTolerance = 1000.0f;
    cameraPositionProbe.record = 0;
    cameraPositionProbe.previousRecord = 0;
}

void x2_cameraSetIndex(int index) {
    struct MapFixupEntry *block;

    if (index < 0) {
        index = x2_gameWork.camera.trackIndex;
    }
    for (;;) {
        x2_gameWork.camera.trackIndex = index;
        block = x2_UnduDataGetHeader(1536, index);
        cameraPlayerProbe.block = block;
        if (index < 0) {
            break;
        }
        if (block != 0) {
            break;
        }
        index = -1;
    }
    x2_gameWork.camera.flags |= CAMERA_FLAG_TRACK_PLAYER;
}

/* Stores the blend and ease modes when they are >= 0, zeroes the slot's progress, then the frames as a float and the
 * fraction (0, or 1.0 when the frames are 0). */
int x2_cameraSlotSetup(struct CameraSlot *slot, int blend_mode, int ease_mode, int frames) {
    if (blend_mode >= 0) {
        slot->blendMode = blend_mode;
    }
    if (ease_mode >= 0) {
        slot->easeMode = ease_mode;
    }
    slot->progress = 0.0f;
    slot->duration = x2_I2F(frames);
    if (frames == 0) {
        slot->fraction = 1.0f;
    } else {
        slot->fraction = 0.0f;
    }
}

/* Stores the blend and ease modes when they are >= 0, zeroes the slot's progress, then the frames as a float and the
 * fraction (0, or 1.0 when the frames are 0). */ int x2_cameraSlotSetup(struct CameraSlot *slot, int blend_mode, int ease_mode, int frames);

#define CAMERA_SLOT_MASK(slot) (1 << (slot))

/* Applies the slots in slot_mask (zero: every slot whose duration flag is set) and copies each slot's staged
   vectors to its applied fields; sets flag 0x10 when frames is nonzero. */
void x2_cameraApplySlots(int slot_mask, int blend_mode, int ease_mode, int frames) {
    if (slot_mask == 0) {
        if (x2_gameWork.camera.slot[0].duration != 0.0f) {
            slot_mask = CAMERA_SLOT_MASK(0);
        }
        if (x2_gameWork.camera.slot[1].duration != 0.0f) {
            slot_mask |= CAMERA_SLOT_MASK(1);
        }
        if (x2_gameWork.camera.slot[2].duration != 0.0f) {
            slot_mask |= CAMERA_SLOT_MASK(2);
        }
        if (x2_gameWork.camera.slot[3].duration != 0.0f) {
            slot_mask |= CAMERA_SLOT_MASK(3);
        }
        if (slot_mask == 0) {
            return;
        }
    }
    if (slot_mask & CAMERA_SLOT_MASK(0)) {
        x2_cameraSlotSetup(&x2_gameWork.camera.slot[0], blend_mode, ease_mode, frames);
        x2_gameWork.camera.from.lookAt.x = x2_gameWork.camera.range.lookAt.x;
        x2_gameWork.camera.from.lookAt.y = x2_gameWork.camera.range.lookAt.y;
        x2_gameWork.camera.from.lookAt.z = x2_gameWork.camera.range.lookAt.z;
    }
    if (slot_mask & CAMERA_SLOT_MASK(1)) {
        x2_cameraSlotSetup(&x2_gameWork.camera.slot[1], blend_mode, ease_mode, frames);
        x2_gameWork.camera.from.position.x = x2_gameWork.camera.range.cameraPosition.x;
        x2_gameWork.camera.from.position.y = x2_gameWork.camera.range.cameraPosition.y;
        x2_gameWork.camera.from.position.z = x2_gameWork.camera.range.cameraPosition.z;
        x2_gameWork.camera.from.angles.x = x2_gameWork.camera.range.angles.x;
        x2_gameWork.camera.from.angles.y = x2_gameWork.camera.range.angles.y;
        x2_gameWork.camera.from.angles.w = x2_gameWork.camera.range.angles.w;
        x2_gameWork.camera.fromOffset.x = x2_gameWork.camera.range.offset.x;
        x2_gameWork.camera.fromOffset.y = x2_gameWork.camera.range.offset.y;
        x2_gameWork.camera.fromOffset.z = x2_gameWork.camera.range.offset.z;
    }
    if (slot_mask & CAMERA_SLOT_MASK(2)) {
        x2_cameraSlotSetup(&x2_gameWork.camera.slot[2], blend_mode, ease_mode, frames);
        x2_gameWork.camera.from.position.w = x2_gameWork.camera.range.cameraPosition.w;
    }
    if (slot_mask & CAMERA_SLOT_MASK(3)) {
        x2_cameraSlotSetup(&x2_gameWork.camera.slot[3], blend_mode, ease_mode, frames);
        x2_gameWork.camera.from.lookAt.w = x2_gameWork.camera.range.lookAt.w;
    }
    if (frames != 0) {
        x2_gameWork.camera.flags |= CAMERA_FLAG_SLOTS_APPLIED;
    }
}

/* index below 4096 selects uwamonoRecords[index].actor; a larger value is the anchor pointer itself. */
struct XenoActor *x2_cameraAnchorGet(Vector4 *out, int index, int subIndex);

/* cameraUpdateFrame reads the actor pointer of the record body with alias set 0, which fixes the order of its stores.
 */
typedef union CameraAnchorHead {
    struct XenoActor *actor;
    void *body;
} CameraAnchorHead;

struct XenoActor *x2_cameraAnchorGet(Vector4 *out, int index, int subIndex) {
    struct XenoActor *anchor;

    if (index < 4096) {
        if (index < 0) {
            out->x = 0.0f;
            out->y = 0.0f;
            out->z = 0.0f;
            return 0;
        }
        anchor = x2_uwamonoRecords[index].body.actor;
    } else {
        anchor = (struct XenoActor *)index;
    }
    out->x = anchor->position.x;
    out->y = anchor->position.y;
    out->z = anchor->position.z;
    if (subIndex >= 0) {
        x2_XenoActorMulVector(anchor, subIndex, out, 1);
    }
    return anchor;
}

/* Moves position by offset. With a valid anchor and a unit offset.w, the offset is turned by the anchor's
   yaw and pitch first; otherwise it is added as it is. Returns the anchor. */
struct XenoActor *x2_cameraApplyAnchorOffset(Vector4 *position, int anchorIndex, int anchorSubIndex, Vector4 *offset) {
    Matrix4 matrix;
    struct XenoActor *node;

    node = x2_cameraAnchorGet(position, anchorIndex, anchorSubIndex);
    if (node != 0 && offset != 0 && offset->w == 1.0f) {
        x2_xglMatrixStackUnit();
        x2_xglMatrixStackRotY(node->rotation.y);
        x2_xglMatrixStackRotX(node->rotation.x);
        x2_xglMatrixStackTrans(offset);
        x2_xglMatrixStackSave(matrix);
        position->x += matrix[3][0];
        position->y += matrix[3][1];
        position->z += matrix[3][2];
    } else if (offset != 0) {
        position->x += offset->x;
        position->y += offset->y;
        position->z += offset->z;
    }
    return node;
}

/* Applies all four slots with the (0xF, 0, 3) index pair, then flags the state. */
void x2_cameraApplyAllSlots(int unusedArg) {
    x2_cameraApplySlots(0xF, 0, 3, 0xF);
    x2_gameWork.camera.allSlotsFlagB = 1;
    x2_gameWork.camera.flags |= CAMERA_FLAG_TRACK_PLAYER;
    x2_gameWork.camera.allSlotsFlagA = 1;
}

/* A key or sub-key of -1 matches nothing: both become -1 before the scan of 32 entries. */
/* A key or sub-key of -1 matches nothing: both become -1 before the scan of 32 entries. */
struct CameraKeyEntry *x2_cameraSlotFind(int key, int subKey) {
    struct CameraKeyEntry *entry;
    int index;

    entry = (struct CameraKeyEntry *)&x2_cameraSlotTable;
    if (key == -1 ? subKey != -1 : subKey == -1) {
        key = -1;
        subKey = -1;
    }
    for (index = 0; index < 32; index++) {
        if (entry->key == key) {
            if (entry->sub == subKey) {
                return entry;
            }
        }
        entry++;
    }
    return 0;
}

/* The scratchpad vectors GetCameraPos works in: the matrix stack saves its result to +0x50 and the point is read from
 * its row 3 (+0x80). */
typedef struct CameraOrbitScratch {
    unsigned char unmodeled_00[0x50];
    Matrix4 matrix; /* +0x50: the matrix stack's saved result; its row 3 is the point */
    Vector4 shift;  /* +0x90: the orbit distance on z */
    unsigned char unmodeled_a0[0x30];
    Vector4 origin; /* +0xD0 */
} CameraOrbitScratch;

void x2_GetCameraPos(Vector4 *position, Vector4 *offset, Vector4 *angles) {
    CameraOrbitScratch *scratch;
    float one;
    float angleZ;

    one = 1.0f;
    scratch = (CameraOrbitScratch *)0x70000000;
    *(int *)&scratch->shift.x = 0;
    *(int *)&scratch->shift.y = 0;
    do {
        angleZ = angles->w;
    } while (0);
    scratch->shift.w = one;
    scratch->shift.z = angleZ;
    scratch->origin.x = offset->x;
    scratch->origin.y = offset->y;
    scratch->origin.z = offset->z;
    scratch->origin.w = one;
    x2_xglMatrixStackUnit();
    x2_xglMatrixStackTrans(&scratch->origin);
    x2_xglMatrixStackRotY(angles->y);
    x2_xglMatrixStackRotX(angles->x);
    x2_xglMatrixStackTrans(&scratch->shift);
    x2_xglMatrixStackSave(scratch->matrix);
    position->x = scratch->matrix[3][0];
    position->y = scratch->matrix[3][1];
    position->z = scratch->matrix[3][2];
}

/* Writes the angles from `to` to `from`: x the pitch, y the yaw (plus pi), w the length of the difference. */
void x2_cameraAnglesBetween(Vector4 *angles, const Vector4 *from, const Vector4 *to) {
    float dx = from->x - to->x;
    float dy = from->y - to->y;
    float dz = from->z - to->z;

    angles->y = x2_xglAtan2(dx, dz) + CAMERA_PI;
    dx = dx * dx;
    dz = dz * dz;
    angles->x = x2_xglAtan2(dy, __builtin_sqrtf(dx + dz));
    angles->w = __builtin_sqrtf(dx + dy * dy + dz);
}

#include "quadword.h"
#include "vu0_macro.h"
#include "main/vibration.h"
#include "main/uwamono_record.h"
#include "main/runtime.h"
#include "main/init_uwamono_sys.h"
#include "main/ytachi_test.h"

void x2_cameraRangeSetDefaults(struct CameraRange *range);
extern float x2_cameraClearanceUpperLimit;
extern float x2_cameraClearanceLowerLimit;

/* Scratchpad block the move probe reads and writes: the probe's start point and its moving sample. */
typedef struct MoveProbeScratch {
    unsigned char unmodeled_000[0x150];
    Vector4 from;   /* +0x150: the probe start (position plus delta) */
    Vector4 sample; /* +0x160: the moving sample passed to UnduCheck */
} MoveProbeScratch;

float x2_cameraProbeSlideEpsilon = 0.0099999997764825821f;

/* Takes the probe height unless UnduCheck reported no hit. */
static inline void setProbeHeight(Vector4 *position, float hit) {
    if (hit != -1000.0f) {
        position->y = hit;
    }
}

float x2_cameraProbeSlide(Vector4 *position, const Vector4 *delta, void *result);

/* Moves position by delta with UnduCheck; when the probe stopped short horizontally it keeps probing with halved steps
   until the step is below 0.01 in x and z. Returns the last probe height (-1000 for no floor). */
float x2_cameraProbeSlide(Vector4 *position, const Vector4 *delta, void *result) {
    MoveProbeScratch *scratch;
    float hit;
    float dx;

    ((MoveProbeScratch *)0x70000000)->from.x = position->x + delta->x;
    ((MoveProbeScratch *)0x70000000)->from.y = position->y + delta->y;
    ((MoveProbeScratch *)0x70000000)->from.z = position->z + delta->z;
    hit = x2_UnduCheck(position, delta, result);
    scratch = (MoveProbeScratch *)0x70000000;
    if (hit != -1000.0f) {
        position->y = hit;
    }
    dx = scratch->from.x - position->x;
    if (x2_cameraProbeSlideEpsilon < __builtin_fabsf(dx) ||
        x2_cameraProbeSlideEpsilon < __builtin_fabsf(scratch->from.z - position->z)) {
        scratch->sample.x = dx * 0.5f;
        scratch->sample.y = (scratch->from.y - position->y) * 0.5f;
        scratch->sample.z = (scratch->from.z - position->z) * 0.5f;
        for (;;) {
            scratch->from.x = position->x;
            scratch->from.z = position->z;
            hit = x2_UnduCheck(position, &scratch->sample, result);
            setProbeHeight(position, hit);
            if (!(__builtin_fabsf(position->x - scratch->from.x) < __builtin_fabsf(scratch->sample.x)) &&
                !(__builtin_fabsf(position->z - scratch->from.z) < __builtin_fabsf(scratch->sample.z))) {
                continue;
            }
            scratch->sample.x *= 0.5f;
            scratch->sample.y *= 0.5f;
            scratch->sample.z *= 0.5f;
            if (0.01f > __builtin_fabsf(scratch->sample.x) && 0.01f > __builtin_fabsf(scratch->sample.z)) {
                break;
            }
        }
    }
    return hit;
}

/* Scratchpad block of cameraPullInAlongSight: lookAt is the look-at point, goal the wanted camera position and
   sight the vector from the look-at point to it. */
typedef struct SlopeProbeScratch {
    unsigned char unmodeled_000[0x30];
    Vector4 lookAt;
    unsigned char unmodeled_040[0x50];
    Vector4 probePosition;
    Vector4 probeDelta;
    Vector4 sight;
    Vector4 goal;
} SlopeProbeScratch;

static inline float slopeAlong(float base, float slope, float t) {
    return base + slope * t;
}

float x2_cameraClearanceUpperLimit = 0.05000000074505806f;
float x2_cameraClearanceLowerLimit = -0.05000000074505806f;

/* Pulls the camera in along the line of sight: probes from the last camera position toward the wanted one, and while
   the floor height at the end is outside the allowed clearance moves the goal along the look-at line down to that
   height (up to 16 times). */
void x2_cameraPullInAlongSight(void) {
    SlopeProbeScratch *scratch = (SlopeProbeScratch *)0x70000000;
    MapRecord *probeCleared;
    float lowerLimit;
    float upperLimit;
    float noHit;
    float clearance;
    float along;
    int i;

    Vu0SubVectorXYZ(&scratch->sight, &scratch->goal, &scratch->lookAt);
    probeCleared = cameraPositionProbe.record;
    if (probeCleared == 0) {
        QuadwordCopy(&scratch->probePosition, &cameraProbePosition);
        x2_mapBindAndSnapObject(&scratch->probePosition, &cameraPositionProbe);
        x2_UnduCheck(&scratch->probePosition, 0, &cameraPositionProbe);
        probeCleared = cameraPositionProbe.record;
    }
    noHit = -1000.0f;
    upperLimit = x2_cameraClearanceUpperLimit;
    lowerLimit = x2_cameraClearanceLowerLimit;
    for (i = 0; i < 16; i++) {
        float floorHeight;
        float goalX;
        float goalY;
        float goalZ;
        float riseToFloor;
        QuadwordCopy(&scratch->probePosition, &cameraProbePosition);
        Vu0SubVectorXYZ(&scratch->probeDelta, &scratch->goal, &cameraProbePosition);
        cameraPositionProbe.record = probeCleared;
        floorHeight = x2_cameraProbeSlide(&scratch->probePosition, &scratch->probeDelta, &cameraPositionProbe);
        if (floorHeight == noHit) {
            if (probeCleared == 0) {
                QuadwordCopy(&cameraProbePosition, &scratch->goal);
            }
            break;
        }
        clearance = floorHeight - scratch->goal.y;
        if (clearance < upperLimit && lowerLimit < clearance) {
            QuadwordCopy(&cameraProbePosition, &scratch->probePosition);
            break;
        }
        riseToFloor = floorHeight - scratch->lookAt.y;
        along = riseToFloor / scratch->sight.y;
        goalX = slopeAlong(scratch->lookAt.x, scratch->sight.x, along);
        goalY = slopeAlong(scratch->lookAt.y, scratch->sight.y, along);
        goalZ = slopeAlong(scratch->lookAt.z, scratch->sight.z, along);
        scratch->goal.x = goalX;
        scratch->goal.y = goalY;
        scratch->goal.z = goalZ;
    }
    QuadwordCopy(&scratch->goal, &cameraProbePosition);
}

static inline void copyVector(AlignedVector4 *destination, AlignedVector4 *source) {
    QuadwordCopy(destination, source);
}

/* The scratchpad block cameraSearchOrbitPitch works in (0x70000000). */
typedef struct CameraSearchScratch {
    struct CameraRecord *record; /* +0x00: the active camera record */
    unsigned char unmodeled_04[0xC];
    struct XenoActor *actor; /* +0x10: the actor the camera follows */
    unsigned char unmodeled_14[0x1C];
    AlignedVector4 lookAt; /* +0x30 */
    unsigned char unmodeled_40[0x50];
    AlignedVector4 delta;    /* +0x90 */
    AlignedVector4 probe;    /* +0xA0 */
    AlignedVector4 orbit;    /* +0xB0: pitch, yaw, -, distance */
    AlignedVector4 position; /* +0xC0 */
} CameraSearchScratch;

/* Searches the orbit pitch (up to CAMERA_SEARCH_MAX_STEPS steps, halving and reversing the step when the floor height
   crosses the camera height) for a camera position that stands on the floor; the result is left in cameraProbePosition.
 */
void x2_cameraSearchOrbitPitch(void) {
    CameraSearchScratch *scratch;
    float floorHeight;
    float pitchStep;
    float pitch;
    float error;
    int flip;
    int iteration;

    scratch = (CameraSearchScratch *)0x70000000;
    scratch->orbit.y = scratch->record->range.angles.y;
    scratch->orbit.w = scratch->record->range.angles.w;
    if (cameraPositionProbe.record == 0) {
        *(int *)&scratch->orbit.x = 0;
        x2_GetCameraPos((AlignedVector4 *)&cameraProbePosition, &scratch->lookAt, &scratch->orbit);
        x2_mapBindAndSnapObject((AlignedVector4 *)&cameraProbePosition, &cameraPositionProbe);
        x2_UnduCheck((AlignedVector4 *)&cameraProbePosition, 0, &cameraPositionProbe);
        scratch->orbit.x = scratch->actor->position.x;
        x2_GetCameraPos(&scratch->position, &scratch->lookAt, &scratch->orbit);
        Vu0SubVectorXYZ(&scratch->probe, &scratch->position, (AlignedVector4 *)&cameraProbePosition);
        x2_cameraProbeSlide((AlignedVector4 *)&cameraProbePosition, &scratch->probe, &cameraPositionProbe);
    }

    pitch = scratch->record->range.angles.x;
    scratch->orbit.x = pitch;
    x2_GetCameraPos(&scratch->position, &scratch->lookAt, &scratch->orbit);
    pitchStep = CAMERA_SEARCH_STEP_FINE;
    QuadwordCopy(&scratch->probe, (AlignedVector4 *)&cameraProbePosition);
    Vu0SubVectorXYZ(&scratch->delta, &scratch->position, (AlignedVector4 *)&cameraProbePosition);
    cameraPositionProbe.flags |= 0x1000;
    if (scratch->record->range.probeMode == CAMERA_PROBE_MODE_SLIDE) {
        floorHeight = x2_cameraProbeSlide(&scratch->probe, &scratch->delta, &cameraPositionProbe);
    } else {
        floorHeight = x2_UnduCheck(&scratch->probe, &scratch->delta, &cameraPositionProbe);
    }

    if (floorHeight != -1000.0f) {
        if (scratch->delta.y < floorHeight) {
            pitchStep = -pitchStep;
        }
    } else {
        pitch = CAMERA_SEARCH_PITCH_DOWN;
        scratch->orbit.x = pitch;
        pitchStep = CAMERA_SEARCH_STEP_COARSE;
        QuadwordCopy(&scratch->probe, &scratch->lookAt);
        QuadwordCopy(&scratch->position, &scratch->probe);
        cameraPositionProbe.flags |= 0x1000;
        floorHeight = x2_UnduCheck(&scratch->probe, 0, &cameraPositionProbe);
        if (floorHeight == -1000.0f) {
            pitch = 0.0f;
            scratch->orbit.x = pitch;
            x2_GetCameraPos(&scratch->probe, &scratch->lookAt, &scratch->orbit);
            pitchStep = -CAMERA_SEARCH_STEP_COARSE;
            QuadwordCopy(&scratch->position, &scratch->probe);
            cameraPositionProbe.flags |= 0x1000;
            floorHeight = x2_UnduCheck(&scratch->probe, 0, &cameraPositionProbe);
        }
    }

    if (floorHeight == -1000.0f) {
        copyVector((AlignedVector4 *)&cameraProbePosition, &scratch->actor->velocity);
    } else {
        flip = 1;
        *(int *)&scratch->delta.x = 0;
        *(int *)&scratch->delta.y = 0;
        *(int *)&scratch->delta.z = 0;
        QuadwordCopy((AlignedVector4 *)&cameraProbePosition, &scratch->probe);
        iteration = 0;
        while (iteration < CAMERA_SEARCH_MAX_STEPS) {
            error = floorHeight - scratch->position.y;
            if (error < CAMERA_SEARCH_TOLERANCE && -CAMERA_SEARCH_TOLERANCE < error) {
                x2_xglPointLength(&scratch->probe, &scratch->lookAt);
                if (scratch->record->range.probeMode == CAMERA_PROBE_MODE_RESLIDE) {
                    scratch->delta.x = (scratch->probe.x + scratch->delta.x) -
                                       ((AlignedVector4 *)(AlignedVector4 *)&cameraProbePosition)->x;
                    scratch->delta.y = (floorHeight + scratch->delta.y) -
                                       ((AlignedVector4 *)(AlignedVector4 *)&cameraProbePosition)->y;
                    scratch->delta.z = (scratch->probe.z + scratch->delta.z) -
                                       ((AlignedVector4 *)(AlignedVector4 *)&cameraProbePosition)->z;
                    cameraPositionProbe.flags |= 0x1000;
                    x2_cameraProbeSlide((AlignedVector4 *)&cameraProbePosition, &scratch->delta, &cameraPositionProbe);
                } else {
                    QuadwordCopy((AlignedVector4 *)&cameraProbePosition, &scratch->probe);
                    ((AlignedVector4 *)(AlignedVector4 *)&cameraProbePosition)->y = floorHeight;
                }
                break;
            }
            pitch = pitch + pitchStep;
            scratch->orbit.x = pitch;
            x2_GetCameraPos(&scratch->position, &scratch->lookAt, &scratch->orbit);
            Vu0SubVectorXYZ(&scratch->delta, &scratch->position, &scratch->probe);
            floorHeight = x2_UnduCheck(&scratch->probe, &scratch->delta, &cameraPositionProbe);
            if (floorHeight == -1000.0f) {
                if (flip == 1) {
                    pitchStep = -pitchStep * 0.5f;
                }
                flip = 0;
            } else {
                if (((floorHeight - scratch->position.y) < 0.0f && pitchStep < 0.0f) ||
                    (0.0f < (floorHeight - scratch->position.y) && 0.0f < pitchStep)) {
                    flip = 0;
                }
                if (flip == 0) {
                    pitchStep = -pitchStep * 0.5f;
                }
                flip = 1;
            }
            iteration = iteration + 1;
        }
        if (iteration >= CAMERA_SEARCH_MAX_STEPS) {
            copyVector((AlignedVector4 *)&cameraProbePosition, &scratch->position);
        }
    }
    QuadwordCopy(&scratch->position, (AlignedVector4 *)&cameraProbePosition);
}

struct CameraScratch {
    struct CameraRecord *record; /* +0x00: the camera record pointer */
    unsigned char unmodeled_04[0x04];
    XglCamera *camera; /* +0x08 */
    int anchorIndex;   /* +0x0C */
    unsigned char unmodeled_10[0x08];
    unsigned char moved; /* +0x18 */
    unsigned char seen;  /* +0x19 */
    unsigned char unmodeled_1A[0x02];
    float step; /* +0x1C */
    unsigned char unmodeled_20[0x10];
    Vector4 lookAt; /* +0x30 */
    unsigned char unmodeled_40[0x50];
    Vector4 angles; /* +0x90 */
    unsigned char unmodeled_A0[0x20];
    Vector4 position; /* +0xC0 */
};

/* The scratchpad block the camera update functions share. The functions below also reach single words of it as
   *(float *)0x700000xx: each such access loads the 0x7000 base again, as the original does, where a CAMERA_PAD field
   shares one base register. */
#define CAMERA_PAD ((struct CameraScratch *)0x70000000)

extern int cameraPositionProbeGround[];
/* Writes the angles from `to` to `from`: x the pitch, y the yaw (plus pi), w the length of the difference. */ void
x2_cameraAnglesBetween(Vector4 *angles, const Vector4 *from, const Vector4 *to);
void x2_cameraPullInAlongSight(void);
void x2_cameraSearchOrbitPitch(void);

/* Camera type follow: the look-at point is the anchor plus the offset, the camera position the orbit around it (angles
   of the record), floor-probed when the position probe has a block, with the record's lock axes overriding the result;
   stores the position, look-at and the angles between them. */
void x2_cameraUpdateFollow(void) {
    struct CameraScratch *scratch;
    struct CameraRecord *record;
    float lookAtX;
    float lookAtY;
    float lookAtZ;

    scratch = (struct CameraScratch *)0x70000000;
    x2_cameraApplyAnchorOffset(&scratch->lookAt, scratch->anchorIndex, -1, &x2_gameWork.camera.range.offset);
    scratch->lookAt.w = 1.0f;
    lookAtX = scratch->lookAt.x;
    x2_gameWork.camera.range.lookAt.x = lookAtX;
    lookAtY = scratch->lookAt.y;
    x2_gameWork.camera.range.lookAt.y = lookAtY;
    lookAtZ = scratch->lookAt.z;
    x2_gameWork.camera.range.lookAt.z = lookAtZ;
    x2_GetCameraPos(&scratch->position, &scratch->lookAt, &scratch->record->range.angles);
    if (cameraPositionProbeGround[0] != 0) {
        if (scratch->record->range.probeMode == 0) {
            x2_cameraPullInAlongSight();
        } else {
            x2_cameraSearchOrbitPitch();
        }
    }
    record = scratch->record;
    if (record->range.lockX != 0) {
        CAMERA_PAD->position.x = record->range.cameraPosition.x;
    }
    if (record->range.lockY != 0) {
        CAMERA_PAD->position.y = record->range.cameraPosition.y;
    }
    if (record->range.lockZ != 0) {
        CAMERA_PAD->position.z = record->range.cameraPosition.z;
    }
    x2_cameraAnglesBetween(&scratch->angles, &scratch->lookAt, &scratch->position);
    x2_gameWork.camera.range.angles.x = CAMERA_PAD->angles.x;
    x2_gameWork.camera.range.angles.y = *(float *)0x70000094;
    x2_gameWork.camera.range.angles.w = *(float *)0x7000009C;
    /* The Vector4Elements union: the original orders these three stores with alias set 0. */
    ((Vector4Elements *)&cameraProbePosition)->vector.x = *(float *)0x700000C0;
    ((Vector4Elements *)&cameraProbePosition)->vector.y = *(float *)0x700000C4;
    x2_gameWork.camera.range.cameraPosition.x = *(float *)0x700000C0;
    x2_gameWork.camera.range.cameraPosition.y = *(float *)0x700000C4;
    x2_gameWork.camera.range.cameraPosition.z = ((Vector4Elements *)&cameraProbePosition)->vector.z = *(float *)0x700000C8;
    x2_gameWork.camera.range.cameraPosition.w = scratch->record->range.cameraPosition.w;
    x2_gameWork.camera.range.lookAt.w = scratch->record->range.lookAt.w;
}

/* Copies the record's anchor vectors into gameWork when cameraPlayerProbe.block is set, applies the anchor offset when
   the record has an anchor, and writes the angles from the staged vector to gameWork. */
void x2_cameraUpdateFromRecord(void) {
    struct CameraRecord *record;
    Vector4 anchorPosition;
    float stageX;
    float stageY;
    float stageZ;

    if (cameraPlayerProbe.block != 0) {
        record = CAMERA_PAD->record;
        x2_gameWork.camera.range.cameraPosition.x = record->range.cameraPosition.x;
        x2_gameWork.camera.range.cameraPosition.y = record->range.cameraPosition.y;
        x2_gameWork.camera.range.cameraPosition.z = record->range.cameraPosition.z;
        x2_gameWork.camera.range.lookAt.x = record->range.lookAt.x;
        x2_gameWork.camera.range.lookAt.y = record->range.lookAt.y;
        x2_gameWork.camera.range.lookAt.z = record->range.lookAt.z;
        x2_gameWork.camera.range.cameraPosition.w = record->range.cameraPosition.w;
        x2_gameWork.camera.range.lookAt.w = record->range.lookAt.w;
    } else {
        record = CAMERA_PAD->record;
    }
    ((Vector4Elements *)&cameraProbePosition)->vector.x = x2_gameWork.camera.range.cameraPosition.x;
    ((Vector4Elements *)&cameraProbePosition)->vector.y = x2_gameWork.camera.range.cameraPosition.y;
    ((Vector4Elements *)&cameraProbePosition)->vector.z = x2_gameWork.camera.range.cameraPosition.z;
    if (record->range.anchorIndex >= 0) {
        x2_cameraApplyAnchorOffset(&anchorPosition, record->range.anchorIndex, record->range.anchorSubIndex,
                                &x2_gameWork.camera.range.offset);
        x2_gameWork.camera.range.lookAt.x = anchorPosition.x;
        x2_gameWork.camera.range.lookAt.y = anchorPosition.y;
        x2_gameWork.camera.range.lookAt.z = anchorPosition.z;
    }
    (CAMERA_PAD->lookAt.x) = x2_gameWork.camera.range.lookAt.x;
    (*(float *)0x70000034) = x2_gameWork.camera.range.lookAt.y;
    (*(float *)0x70000038) = x2_gameWork.camera.range.lookAt.z;
    x2_cameraAnglesBetween(&CAMERA_PAD->angles, &CAMERA_PAD->lookAt, &cameraProbePosition.v);
    x2_gameWork.camera.range.angles.x = *(float *)0x70000090;
    x2_gameWork.camera.range.angles.y = *(float *)0x70000094;
    x2_gameWork.camera.range.angles.w = *(float *)0x7000009C;
}

/* Stages the current camera position and the anchor-adjusted look-at point for cameraApplyView (scratchpad +0x30). */
void x2_cameraStageLookAt(void) {
    Vector4 anchorPosition;
    int anchorIndex;

    cameraProbePosition.v.x = x2_gameWork.camera.range.cameraPosition.x;
    cameraProbePosition.v.y = x2_gameWork.camera.range.cameraPosition.y;
    cameraProbePosition.v.z = x2_gameWork.camera.range.cameraPosition.z;
    anchorIndex = x2_gameWork.camera.range.anchorIndex;
    if (anchorIndex >= 0) {
        x2_cameraApplyAnchorOffset(&anchorPosition, anchorIndex, x2_gameWork.camera.range.anchorSubIndex,
                                &x2_gameWork.camera.range.offset);
        x2_gameWork.camera.range.lookAt.x = anchorPosition.x;
        x2_gameWork.camera.range.lookAt.y = anchorPosition.y;
        x2_gameWork.camera.range.lookAt.z = anchorPosition.z;
    }
    CAMERA_PAD->lookAt.x = x2_gameWork.camera.range.lookAt.x;
    *(float *)0x70000034 = x2_gameWork.camera.range.lookAt.y;
    *(float *)0x70000038 = x2_gameWork.camera.range.lookAt.z;
}

/* Classifies angle against the arc from limits[0] to limits[1] (both wrapped into [0, 2pi)): -1 inside the arc,
   otherwise the index of the nearer limit (1 before the midpoint of the excluded arc, 0 after it). */
int x2_cameraAngleLimitIndex(float *limits, float angle) {
    float fromMin;
    float arcSpan;
    float excludedMidpoint;

    fromMin = angle - limits[0];
    arcSpan = limits[1] - limits[0];
    if (CAMERA_TWO_PI < fromMin) {
        do {
            fromMin -= CAMERA_TWO_PI;
        } while (CAMERA_TWO_PI < fromMin);
    }
    if (fromMin < 0.0f) {
        do {
            fromMin += CAMERA_TWO_PI;
        } while (fromMin < 0.0f);
    }
    if (CAMERA_TWO_PI < arcSpan) {
        do {
            arcSpan -= CAMERA_TWO_PI;
        } while (CAMERA_TWO_PI < arcSpan);
    }
    if (arcSpan < 0.0f) {
        do {
            arcSpan += CAMERA_TWO_PI;
        } while (arcSpan < 0.0f);
    }
    if (fromMin < arcSpan) {
        return -1;
    }
    excludedMidpoint = arcSpan * 0.5f + CAMERA_PI;
    if (fromMin < excludedMidpoint) {
        return 1;
    }
    return 0;
}

/* Clamps the view yaw and pitch to the record's angle limits (looking at the nearest limit when outside), then
   recomputes the look-at point from the position, angles and distance; flags in scratchpad +0x18 whether the look-at
   point moved by more than 0.1. */
void x2_cameraClampAngles(int afterCommit) {
    Vector4 back;
    Vector4 eye;
    Matrix4 matrix;
    float yaw;
    float pitch;
    float yawDelta;
    float depth;
    float tanYaw;
    float shift;
    int limitIndex;
    int moved;

    if (afterCommit == 0 || x2_gameWork.camera.range.rangeMode != 0) {
        yaw = x2_gameWork.camera.range.angles.y;
        pitch = x2_gameWork.camera.range.angles.x;
        yawDelta = yaw;
        limitIndex = x2_cameraAngleLimitIndex(&(CAMERA_PAD->record)->range.angleLimits.z, yaw);
        if (limitIndex >= 0) {
            yaw = (&(CAMERA_PAD->record)->range.angleLimits.z)[limitIndex];
            depth = x2_gameWork.camera.range.lookAt.z - x2_gameWork.camera.range.cameraPosition.z;
            tanYaw = x2_xglSin(yaw) / x2_xglCos(yaw);
            x2_gameWork.camera.range.lookAt.x = x2_gameWork.camera.range.cameraPosition.x + depth * tanYaw;
            x2_cameraAnglesBetween(&CAMERA_PAD->angles, &x2_gameWork.camera.range.lookAt,
                                &x2_gameWork.camera.range.cameraPosition);
            x2_gameWork.camera.range.angles.x = CAMERA_PAD->angles.x;
            pitch = x2_gameWork.camera.range.angles.x;
            x2_gameWork.camera.range.angles.y = CAMERA_PAD->angles.y;
            x2_gameWork.camera.range.angles.w = CAMERA_PAD->angles.w;
        }
        yawDelta = yaw - yawDelta;
        while (yawDelta < -CAMERA_PI) {
            yawDelta = yawDelta + CAMERA_TWO_PI;
        }
        while (CAMERA_PI < yawDelta) {
            yawDelta = yawDelta - CAMERA_TWO_PI;
        }
        if (yawDelta < -CAMERA_HALF_PI || CAMERA_HALF_PI < yawDelta) {
            pitch = CAMERA_PI - pitch;
        }
        limitIndex = x2_cameraAngleLimitIndex(&(CAMERA_PAD->record)->range.angleLimits.x, pitch);
        if (limitIndex >= 0) {
            pitch = (&(CAMERA_PAD->record)->range.angleLimits.x)[limitIndex];
        }
        x2_gameWork.camera.range.angles.x = pitch;
        x2_gameWork.camera.range.angles.y = yaw;
        eye.x = x2_gameWork.camera.range.cameraPosition.x;
        eye.y = x2_gameWork.camera.range.cameraPosition.y;
        back.z = -x2_gameWork.camera.range.angles.w;
        eye.z = x2_gameWork.camera.range.cameraPosition.z;
        back.x = 0.0f;
        back.y = 0.0f;
        back.w = 1.0f;
        eye.w = 1.0f;
        x2_xglMatrixStackUnit();
        x2_xglMatrixStackTrans(&eye);
        x2_xglMatrixStackRotY(yaw);
        x2_xglMatrixStackRotX(pitch);
        x2_xglMatrixStackTrans(&back);
        x2_xglMatrixStackSave(matrix);
        moved = 0;
        shift = x2_gameWork.camera.range.lookAt.x - matrix[3][0];
        if (shift < -0.1f || 0.1f < shift) {
            moved = 1;
        }
        shift = x2_gameWork.camera.range.lookAt.y - matrix[3][1];
        if (shift < -0.1f || 0.1f < shift) {
            moved = 1;
        }
        shift = x2_gameWork.camera.range.lookAt.z - matrix[3][2];
        if (shift < -0.1f || 0.1f < shift) {
            moved = 1;
        }
        CAMERA_PAD->moved = moved;
        x2_gameWork.camera.range.lookAt.x = matrix[3][0];
        x2_gameWork.camera.range.lookAt.y = matrix[3][1];
        x2_gameWork.camera.range.lookAt.z = matrix[3][2];
    }
}

/* Once the slots are applied (CAMERA_FLAG_SLOTS_APPLIED), copies the current position, look-at, perspective, roll and
   angles to the "to" targets of the slot transition; while allSlotsFlagB is set it also re-bases the anchor offset on
   the anchor joint and root. Returns 1 when it ran, 0 otherwise. */
int x2_cameraCommitSlots(void) {
    GameWork *state = &x2_gameWork;
    Vector4 jointPosition;
    Vector4 rootPosition;

    if ((state->camera.flags & CAMERA_FLAG_SLOTS_APPLIED) != 0) {
        float anchorX;
        float anchorY;
        float anchorZ;

        state->camera.to.lookAt.x = state->camera.range.lookAt.x;
        state->camera.to.lookAt.y = state->camera.range.lookAt.y;
        state->camera.to.lookAt.z = state->camera.range.lookAt.z;
        state->camera.to.lookAt.w = state->camera.range.lookAt.w;
        state->camera.to.position.x = state->camera.range.cameraPosition.x;
        state->camera.to.position.y = state->camera.range.cameraPosition.y;
        state->camera.to.position.z = state->camera.range.cameraPosition.z;
        state->camera.to.position.w = state->camera.range.cameraPosition.w;
        state->camera.to.angles.x = state->camera.range.angles.x;
        state->camera.to.angles.y = state->camera.range.angles.y;
        state->camera.to.angles.w = state->camera.range.angles.w;
        if (state->camera.allSlotsFlagB != 0) {
            x2_cameraApplyAnchorOffset(&jointPosition, state->camera.range.anchorIndex, state->camera.range.anchorSubIndex,
                                    0);
            x2_cameraApplyAnchorOffset(&rootPosition, state->camera.range.anchorIndex, -1, 0);
            anchorX = (state->camera.anchorBase[0] + rootPosition.x) - jointPosition.x;
            anchorY = (state->camera.anchorBase[1] + rootPosition.y) - jointPosition.y;
            anchorZ = (state->camera.anchorBase[2] + rootPosition.z) - jointPosition.z;
            state->camera.fromOffset.x = anchorX;
            state->camera.range.offset.x = anchorX;
            state->camera.fromOffset.y = anchorY;
            state->camera.range.offset.y = anchorY;
            state->camera.fromOffset.z = anchorZ;
            state->camera.range.offset.z = anchorZ;
            if (state->camera.range.rangeMode != 0) {
                if (CAMERA_PAD->seen != 0 && CAMERA_PAD->moved == 0) {
                    if (state->camera.anchorLocked == 0) {
                        state->camera.slot[0].duration = 0.0f;
                    }
                }
            }
            x2_gameWork.camera.allSlotsFlagB = 0;
        }
        return 1;
    }
    return 0;
}

float x2_cameraEase(u8 mode, float time, float duration) {
    float scale;
    float half;
    float doubled;
    float rate;

    if (duration == 0.0f) {
        return 1.0f;
    }
    scale = 1.0f / duration;
    switch (mode) {
    case 1:
        doubled = scale + scale;
        half = duration * 0.5f;
        if (time <= half) {
            rate = time * doubled;
            rate = rate * rate * rate * rate * 0.5f;
        } else {
            rate = 1.0f - (time - half) * doubled;
            rate = 1.0f - rate * rate * rate * rate * 0.5f;
        }
        break;
    case 2:
        rate = time * scale;
        rate = rate * rate;
        break;
    case 3:
        rate = 1.0f - time * scale;
        rate = 1.0f - rate * rate;
        break;
    case 0:
    default: rate = time * scale; break;
    }
    if (rate < 0.0f) {
        rate = 0.0f;
    }
    if (rate > 1.0f) {
        rate = 1.0f;
    }
    return rate;
}

/* Linear interpolation from `from` to `to` by `fraction`. */
float x2_cameraLerpFloat(float from, float to, float fraction) {
    return ((to - from) * fraction) + from;
}

/* Interpolates an angle from `from` to `to` by `fraction` along the shorter way round the circle. */
float x2_cameraLerpAngle(float from, float to, float fraction) {
    to = to - from;
    if (to > 3.14159265f) {
        do {
            to -= 6.2831853f;
        } while (to > 3.14159265f);
    }
    if (to < -3.14159265f) {
        do {
            to += 6.2831853f;
        } while (to < -3.14159265f);
    }
    return from + to * fraction;
}

/* VU0 linear interpolation of two vectors into destination, by fraction. */
void x2_cameraLerpVector(Vector4 *destination, const Vector4 *from, const Vector4 *to, float fraction) {
    __asm__ __volatile__("lqc2 vf4, 0(%0)\n\t"
                         "lqc2 vf2, 0(%1)\n\t"
                         "lqc2 vf1, 0(%2)\n\t"
                         "qmtc2.ni %3, vf3\n\t"
                         "vsub.xyz vf4, vf2, vf1\n\t"
                         "vmulx.xyz vf2, vf4, vf3x\n\t"
                         "vadd.xyz vf4, vf2, vf1\n\t"
                         "sqc2 vf4, 0(%0)"
                         :
                         : "r"(destination), "r"(to), "r"(from), "r"(fraction)
                         : "memory");
}

/* Advances the wave one frame and returns its offset: rising from -value to value over the first half of the
   period, falling back over the second; zero once no cycles remain. */
float x2_cameraWaveStep(struct CameraWave *wave) {
    float result = 0.0f;
    float doubled;
    int half;
    unsigned int period;
    unsigned int phase;

    if (wave->remaining == 0) {
        return result;
    }
    phase = wave->phase + 1;
    wave->phase = phase;
    period = wave->period;
    if ((unsigned short)phase >= period) {
        wave->phase = 0;
    }
    if (wave->hold != 0) {
        wave->hold = wave->hold - 1;
    } else {
        wave->remaining = wave->remaining - 1;
        wave->value = wave->value - wave->step;
        if (wave->value < 0.0f) {
            wave->value = 0.0f;
        }
    }
    half = wave->period >> 1;
    doubled = wave->value + wave->value;
    if (wave->phase < half) {
        result = (doubled * x2_I2F(wave->phase)) / x2_I2F(half) - wave->value;
    } else {
        result = wave->value - (doubled * x2_I2F(wave->phase - half)) / x2_I2F(half);
    }
    return result;
}

float x2_cameraEase(u8 mode, float time, float duration);
/* Interpolates an angle from `from` to `to` by `fraction` along the shorter way round the circle. */ float
x2_cameraLerpAngle(float from, float to, float fraction);
/* The scratchpad word at 0x70000010 (a union, so its access is alias set 0) holds the pointer to the camera travel
 * block. */
typedef union CameraTravelPad {
    CameraTravel *p;
} CameraTravelPad;
extern float x2_cameraSwaySpringScale;
extern float x2_cameraSwayNoiseScale;

/* Eases the four camera slots by the frame delta, copies finished vectors into the applied set and drives the
   three shake waves through the scratchpad block; the camera move runs last. */
float x2_cameraSwaySpringScale = 0.029999999329447746f;
float x2_cameraSwayNoiseScale = 9.9999997473787516e-05f;

extern const float x2_playerInitialRadius;
extern const float x2_playerInitialHeightReach;
extern const float x2_humanFormRadius;
extern const float x2_humanFrameScale;
extern const float x2_esModelScale;
extern const float x2_esFrameScale;

void x2_cameraAdvanceTracks(float *tracks) {
    float e;
    float r1;
    float r2;
    float r3;
    float r4;
    float t1;
    float t2;
    float p2;
    float p3;
    float k1;
    float k2;
    float lim2;
    float d2;
    CameraTravelPad *scratch;
    float lim3;
    float d3;
    float cy;
    float cz;

    scratch = (CameraTravelPad *)0x70000010;
    if (x2_gameWork.camera.slot[0].progress < x2_gameWork.camera.slot[0].duration) {
        x2_gameWork.camera.slot[0].progress += CAMERA_PAD->step;
        x2_gameWork.camera.slot[0].fraction =
            x2_cameraEase((unsigned char)x2_gameWork.camera.slot[0].easeMode, x2_gameWork.camera.slot[0].progress,
                       x2_gameWork.camera.slot[0].duration);
        x2_cameraLerpVector(&x2_gameWork.camera.range.lookAt, &x2_gameWork.camera.from.lookAt, &x2_gameWork.camera.to.lookAt,
                         x2_gameWork.camera.slot[0].fraction);
    }

    if (x2_gameWork.camera.slot[1].progress < x2_gameWork.camera.slot[1].duration) {
        x2_gameWork.camera.slot[1].progress += CAMERA_PAD->step;
        e = x2_cameraEase((unsigned char)x2_gameWork.camera.slot[1].easeMode, x2_gameWork.camera.slot[1].progress,
                       x2_gameWork.camera.slot[1].duration);
        x2_gameWork.camera.slot[1].fraction = e;
        if (x2_gameWork.camera.slot[1].blendMode == 0) {
            x2_cameraLerpVector(&x2_gameWork.camera.range.cameraPosition, &x2_gameWork.camera.from.position,
                             &x2_gameWork.camera.to.position, e);
            x2_cameraAnglesBetween(&CAMERA_PAD->angles, &x2_gameWork.camera.range.lookAt,
                                &x2_gameWork.camera.range.cameraPosition);
            x2_gameWork.camera.range.angles.x = CAMERA_PAD->angles.x;
            x2_gameWork.camera.range.angles.y = CAMERA_PAD->angles.y;
            x2_gameWork.camera.range.angles.w = CAMERA_PAD->angles.w;
        } else {
            x2_gameWork.camera.range.angles.x =
                x2_cameraLerpAngle(x2_gameWork.camera.from.angles.x, x2_gameWork.camera.to.angles.x, e);
            x2_gameWork.camera.range.angles.y =
                x2_cameraLerpAngle(x2_gameWork.camera.from.angles.y, x2_gameWork.camera.to.angles.y, e);
            x2_gameWork.camera.range.angles.w =
                x2_cameraLerpFloat(x2_gameWork.camera.from.angles.w, x2_gameWork.camera.to.angles.w, e);
            x2_GetCameraPos(&x2_gameWork.camera.range.cameraPosition, &x2_gameWork.camera.range.lookAt,
                         &x2_gameWork.camera.range.angles);
        }
        x2_cameraLerpVector(&x2_gameWork.camera.range.offset, &x2_gameWork.camera.fromOffset, (Vector4 *)tracks,
                         x2_gameWork.camera.slot[1].fraction);
    }

    p2 = x2_gameWork.camera.slot[2].progress;
    lim2 = x2_gameWork.camera.slot[2].duration;
    if (p2 < lim2) {
        float next2 = p2 + CAMERA_PAD->step;
        x2_gameWork.camera.slot[2].progress = next2;
        d2 = x2_cameraEase((unsigned char)x2_gameWork.camera.slot[2].easeMode, next2, lim2);
        x2_gameWork.camera.slot[2].fraction = d2;
        x2_gameWork.camera.range.cameraPosition.w = x2_cameraLerpFloat(
            x2_gameWork.camera.from.position.w, x2_gameWork.camera.to.position.w, x2_gameWork.camera.slot[2].fraction);
        p2 = next2;
    }

    p3 = x2_gameWork.camera.slot[3].progress;
    lim3 = x2_gameWork.camera.slot[3].duration;
    if (p3 < lim3) {
        float next3 = p3 + CAMERA_PAD->step;
        x2_gameWork.camera.slot[3].progress = next3;
        d3 = x2_cameraEase((unsigned char)x2_gameWork.camera.slot[3].easeMode, next3, lim3);
        x2_gameWork.camera.slot[3].fraction = d3;
        x2_gameWork.camera.range.lookAt.w = x2_cameraLerpAngle(x2_gameWork.camera.from.lookAt.w, x2_gameWork.camera.to.lookAt.w,
                                                         x2_gameWork.camera.slot[3].fraction);
        p3 = next3;
    }

    if (x2_gameWork.camera.slot[0].progress >= x2_gameWork.camera.slot[0].duration) {
        x2_gameWork.camera.slot[0].fraction = 1.0f;
        x2_gameWork.camera.from.lookAt.x = x2_gameWork.camera.range.lookAt.x;
        x2_gameWork.camera.from.lookAt.y = x2_gameWork.camera.range.lookAt.y;
        x2_gameWork.camera.from.lookAt.z = x2_gameWork.camera.range.lookAt.z;
        x2_gameWork.camera.slot[0].progress = 0.0f;
        x2_gameWork.camera.slot[0].duration = 0.0f;
    }

    if (x2_gameWork.camera.slot[1].progress >= x2_gameWork.camera.slot[1].duration) {
        x2_gameWork.camera.slot[1].fraction = 1.0f;
        x2_gameWork.camera.from.position.x = x2_gameWork.camera.range.cameraPosition.x;
        x2_gameWork.camera.from.position.y = x2_gameWork.camera.range.cameraPosition.y;
        x2_gameWork.camera.from.position.z = x2_gameWork.camera.range.cameraPosition.z;
        x2_gameWork.camera.from.angles.x = x2_gameWork.camera.range.angles.x;
        x2_gameWork.camera.from.angles.y = x2_gameWork.camera.range.angles.y;
        x2_gameWork.camera.from.angles.w = x2_gameWork.camera.range.angles.w;
        ((GameWorkAlias0 *)&x2_gameWork)->flags = ((GameWorkAlias0 *)&x2_gameWork)->flags & 0xffef;
        x2_gameWork.camera.slot[1].progress = 0.0f;
        x2_gameWork.camera.slot[1].duration = 0.0f;
        x2_gameWork.camera.range.offset.x = tracks[0];
        x2_gameWork.camera.range.offset.y = tracks[1];
        x2_gameWork.camera.range.offset.z = tracks[2];
    }

    if (p2 >= lim2) {
        x2_gameWork.camera.slot[2].fraction = 1.0f;
        x2_gameWork.camera.from.position.w = x2_gameWork.camera.range.cameraPosition.w;
        x2_gameWork.camera.slot[2].progress = 0.0f;
        x2_gameWork.camera.slot[2].duration = 0.0f;
    }

    if (p3 >= lim3) {
        x2_gameWork.camera.slot[3].fraction = 1.0f;
        x2_gameWork.camera.from.lookAt.w = x2_gameWork.camera.range.lookAt.w;
        x2_gameWork.camera.slot[3].progress = 0.0f;
        x2_gameWork.camera.slot[3].duration = 0.0f;
    }

    *(int *)0x700000C0 = 0;
    *(int *)0x700000C4 = 0;
    *(int *)0x700000C8 = 0;
    if (x2_gameWork.camera.shakeFlags != 0) {
        CAMERA_PAD->position.x = x2_cameraWaveStep(&x2_gameWork.camera.waves[0]);
        *(float *)0x700000C4 = x2_cameraWaveStep(&x2_gameWork.camera.waves[1]);
        *(float *)0x700000C8 = x2_cameraWaveStep(&x2_gameWork.camera.waves[2]);
        if (x2_gameWork.camera.waves[0].remaining == 0) {
            x2_gameWork.camera.shakeFlags &= 0xFE;
        }
        if (x2_gameWork.camera.waves[1].remaining == 0) {
            x2_gameWork.camera.shakeFlags &= 0xFD;
        }
        if (x2_gameWork.camera.waves[2].remaining == 0) {
            x2_gameWork.camera.shakeFlags &= 0xFB;
        }
        if ((x2_gameWork.camera.shakeFlags & 0x8) != 0) {
            r1 = x2_xglFRand();
            r2 = x2_xglFRand();
            k1 = x2_cameraSwaySpringScale;
            k2 = x2_cameraSwayNoiseScale;
            t1 = -(x2_gameWork.camera.sway[0] + x2_gameWork.camera.sway[2]) * ((r1 - 1.0f) * k1) + (r2 - 1.5f) * k2;
            r3 = x2_xglFRand();
            r4 = x2_xglFRand();
            t2 = -(x2_gameWork.camera.sway[1] + x2_gameWork.camera.sway[3]) * ((r3 - 1.0f) * k1) + (r4 - 1.5f) * k2;
            x2_gameWork.camera.sway[2] += t1;
            x2_gameWork.camera.sway[0] += x2_gameWork.camera.sway[2];
            CAMERA_PAD->position.x += x2_gameWork.camera.sway[0];
            x2_gameWork.camera.sway[3] += t2;
            x2_gameWork.camera.sway[1] += x2_gameWork.camera.sway[3];
            CAMERA_PAD->position.y += x2_gameWork.camera.sway[1];
        }
    }

    scratch->p->position.x = x2_gameWork.camera.range.cameraPosition.x;
    cy = x2_gameWork.camera.range.cameraPosition.y;
    scratch->p->position.y = cy;
    cz = x2_gameWork.camera.range.cameraPosition.z;
    scratch->p->position.z = cz;
    {
        CameraTravel *q = scratch->p;
        q->fov = x2_gameWork.camera.range.cameraPosition.w;
        q->chase_position.x = x2_gameWork.camera.range.lookAt.x;
    }
    scratch->p->chase_position.y = x2_gameWork.camera.range.lookAt.y;
    scratch->p->chase_position.z = x2_gameWork.camera.range.lookAt.z;
    scratch->p->rotation.z = x2_gameWork.camera.range.lookAt.w + CAMERA_PAD->position.z;
    x2_cameraAnglesBetween(&CAMERA_PAD->angles, &scratch->p->chase_position, &scratch->p->position);
    scratch->p->rotation.y = *(float *)0x70000094 + *(float *)0x700000C0;
    scratch->p->rotation.x = *(float *)0x70000090 + *(float *)0x700000C4;
    QuadwordCopy(&scratch->p->chase_reference, &scratch->p->chase_position);
    x2_xglCameraMove(*(XglCamera **)0x70000008);
}

/* The ground probe block at cameraPlayerProbe: a MapCollisionObject followed by the record index the probe was last
 * mapped to. */
void x2_cameraUpdateFollow(void);
void x2_cameraUpdateFromRecord(void);
int x2_cameraCommitSlots(void);

/* The scratchpad block cameraUpdateFrame works in (0x70000000). */
typedef struct CameraFrameScratch {
    struct CameraRecord *record; /* +0x00: the active camera record */
    struct CameraSlot *slot;     /* +0x04: the slot settings in use */
    XglCamera *camera;           /* +0x08 */
    struct XenoActor *anchor;    /* +0x0C: the actor the camera follows */
    void *travel;                /* +0x10: &camera->travel */
    short phase;                 /* +0x14 */
    unsigned char unmodeled_16[2];
    unsigned char anchorLocked;  /* +0x18 */
    unsigned char anchorMatched; /* +0x19: the record anchors the current anchor index */
    unsigned char unmodeled_1a[2];
    float step; /* +0x1C: the frame step, camera->unknown_5f4 (0 while paused) */
    unsigned char unmodeled_20[0x3C - 0x20];
    float scale; /* +0x3C */
    unsigned char unmodeled_40[0xC0 - 0x40];
    Vector4 delta; /* +0xC0: the anchor move of this frame */
} CameraFrameScratch;

void x2_cameraUpdateFrame(void) {
    XglCamera *camera;
    MapCollisionObject *probe;
    struct XenoActor *anchor;
    struct CameraRecord *record;
    struct CameraSlot *slot;
    struct CameraKeyEntry *entry;
    int control;
    int flags;
    int recordIndex;
    int previous;
    unsigned char anchorReady;
    float ret;
    CameraFrameScratch *scratch = (CameraFrameScratch *)0x70000000;

    if (!(x2_gameWork.camera.flags & CAMERA_FLAG_DISABLED)) {
        if (x2_gameWork.camera.flags & CAMERA_FLAG_VIEW_ONLY) {
            x2_cameraApplyView();
            return;
        }
        scratch->phase = CAMERA_INITIAL_WAIT;
        camera = x2_xglStudioGetCamera2(0);
        scratch->camera = camera;
        if (camera->state != CAMERA_STATE_GAME) {
            return;
        }
        control = x2_gameWork.control;
        scratch->travel = &camera->travel;
        scratch->step = camera->unknown_5f4;
        if (control & CONTROL_PAUSED) {
            scratch->step = 0.0f;
        }
        scratch->anchorMatched = 0;
        scratch->scale = 1.0f;
        x2_gameWork.camera.shakeFlags = 0;
        scratch->anchor = ((CameraAnchorHead *)&x2_uwamonoRecords[x2_uwamonoCurrentIndex].body)->actor;
        if (!(control & 0x400)) {
            if (control & CONTROL_MAP_LOADED) {
                x2_cameraStudioReset();
                x2_gameWork.camera.flags |= CAMERA_FLAG_SNAP;
            } else {
                flags = x2_gameWork.camera.flags;
                if (flags & CAMERA_FLAG_SNAP) {
                    x2_gameWork.camera.flags =
                        flags | (CAMERA_FLAG_SNAP | CAMERA_FLAG_MODE_CHANGED | CAMERA_FLAG_TRACK_PLAYER);
                    x2_gameWork.camera.recordIndex = 0;
                    probe = &cameraPlayerProbe;
                    x2_UnduParamInit(probe);
                    probe->recordSet = (MapRecordSet *)0x70000170;
                    probe->flags = 0x800;
                    x2_cameraSetIndex(-1);
                    x2_gameWork.camera.surfaceGroup = 0;
                    x2_GameCameraChangeID(-1, 0, 0);
                    flags = x2_gameWork.camera.flags;
                }
                if (flags & CAMERA_FLAG_TRACK_PLAYER) {
                    x2_cameraSetIndex(-1);
                    cameraPlayerPositionOld = (scratch->anchor)->position;
                    x2_gameWork.camera.flags &= 0xFFDF;
                    x2_gameWork.camera.recordIndex = -1;
                    CamLookAt.record = 0;
                    cameraPositionProbe.record = 0;
                    cameraPlayerProbe.record = 0;
                }
                recordIndex = 0;
                {
                    MapCollisionObject *probe = &cameraPlayerProbe;
                    if (probe->block != 0) {
                        anchor = scratch->anchor;
                        Vu0SubVector(&scratch->delta, &anchor->position, &cameraPlayerPositionOld);
                        ret = x2_UnduCheck(&cameraPlayerPositionOld, &scratch->delta, probe);
                        recordIndex = (unsigned char)probe->kind + 1;
                        if (__builtin_fabsf(cameraPlayerPositionOld.y - ret) > 4.0f) {
                            probe->flags |= 0x1000;
                        }
                    }
                }
                record = &x2_cameraCfSlots.record[recordIndex];
                scratch->record = record;
                scratch->slot = &record->slot;
                previous = x2_gameWork.camera.recordIndex;
                if (previous != recordIndex) {
                    x2_gameWork.camera.previousRecordIndex = x2_gameWork.camera.recordIndex;
                    x2_gameWork.camera.recordIndex = recordIndex;
                    entry = x2_cameraSlotFind(previous, (signed char)recordIndex);
                    if (entry != 0) {
                        scratch->slot = &entry->slot;
                        anchorReady = x2_gameWork.camera.range.rangeMode = entry->anchorReady;
                    } else {
                        record = scratch->record;
                        anchorReady = x2_gameWork.camera.range.rangeMode = (unsigned char)record->range.rangeMode;
                    }
                    x2_GameCameraChangeID((signed char)scratch->record->surfaceGroup, 0, 0);
                    if (x2_gameWork.camera.allSlotsFlagA == 0) {
                        slot = scratch->slot;
                        x2_cameraApplySlots(0xF, slot->blendMode, slot->easeMode, (int)slot->duration);
                        if (x2_gameWork.camera.range.anchorIndex != -1) {
                            record = scratch->record;
                            if (x2_gameWork.camera.range.anchorIndex == record->range.anchorIndex &&
                                !(*(long long *)&record->range.lockX & 0xFFFFFF)) {
                                scratch->anchorMatched = 1;
                            }
                        }
                    }
                    record = scratch->record;
                    if (x2_gameWork.camera.cameraType != record->cameraType) {
                        x2_gameWork.camera.previousCameraType = x2_gameWork.camera.cameraType;
                        x2_gameWork.camera.cameraType = record->cameraType;
                        *(XglQuadword *)x2_gameWork.camera.typeState = 0;
                        x2_gameWork.camera.cameraSubType = 0;
                    }
                    x2_gameWork.camera.range = record->range;
                    x2_gameWork.camera.range.rangeMode = anchorReady;
                    x2_gameWork.camera.allSlotsFlagB = 1;
                }
                if (x2_gameWork.camera.flags & CAMERA_FLAG_SNAP) {
                    x2_gameWork.camera.slot[0].duration = 0.0f;
                    x2_gameWork.camera.flags &= 0xFFEF;
                    x2_gameWork.camera.slot[1].duration = 0.0f;
                    x2_gameWork.camera.slot[2].duration = 0.0f;
                    x2_gameWork.camera.slot[3].duration = 0.0f;
                }
                switch (x2_gameWork.camera.cameraType) {
                case CAMERA_TYPE_FOLLOW:
                    x2_cameraUpdateFollow();
                    x2_cameraClampAngles(0);
                    if (x2_cameraCommitSlots() != 0) {
                        x2_cameraUpdateFollow();
                        x2_cameraClampAngles(1);
                    }
                    x2_cameraAdvanceTracks((float *)&scratch->record->range.offset);
                    break;
                case CAMERA_TYPE_RECORD:
                    x2_cameraUpdateFromRecord();
                    x2_cameraClampAngles(0);
                    if (x2_cameraCommitSlots() != 0) {
                        x2_cameraUpdateFromRecord();
                        x2_cameraClampAngles(1);
                    }
                    x2_cameraAdvanceTracks((float *)&scratch->record->range.offset);
                    break;
                }
                x2_cameraApplyAnchorOffset(&x2_gameWork.camera.anchorOffset, x2_gameWork.camera.range.anchorIndex, -1, 0);
                x2_gameWork.camera.anchorBase[0] = x2_gameWork.camera.range.lookAt.x - x2_gameWork.camera.anchorOffset.x;
                x2_gameWork.camera.anchorBase[1] = x2_gameWork.camera.range.lookAt.y - x2_gameWork.camera.anchorOffset.y;
                x2_gameWork.camera.anchorBase[2] = x2_gameWork.camera.range.lookAt.z - x2_gameWork.camera.anchorOffset.z;
                x2_gameWork.camera.anchorLocked = scratch->anchorLocked;
                if (x2_gameWork.camera.range.rangeFlag != 0) {
                    x2_gameWork.camera.range.northAngle = scratch->camera->travel.rotation.y;
                }
                x2_gameWork.camera.allSlotsFlagA = 0;
                x2_gameWork.camera.flags &= 0xFF3F;
            }
        }
    }
}

/* Pending child indices of the robo change (two ints, -1 when none); no symbol recovered yet. */
extern int x2_uwamonoPartIndices[];

/* Key ranges, 68 bytes each: lo at +0x00, hi at +0x04, value at +0x24; no symbol recovered yet. */
typedef struct UwamonoKeyRange {
    int lo;
    int hi;
    unsigned char unmodeled_08[0x20 - 0x08];
    int mapped; /* +0x20: the id the block-A search maps a key to */
    int value;
    unsigned char unmodeled_28[0x44 - 0x28];
} UwamonoKeyRange;

/* The key range table, read as words by uwamonoChangePlayerModel (fields in enum UwamonoKeyField). */
extern int x2_uwamonoKeyRangeTable[10 * 17];

void x2_cameraStageLookAt(void);
/* Eases the four camera slots by the frame delta, copies finished vectors into the applied set and drives the three
 * shake waves through the scratchpad block; the camera move runs last. */ void x2_cameraAdvanceTracks(float *tracks);

/* Publishes the studio camera to the scratchpad block, then runs the view update only while the camera is in
   CAMERA_STATE_GAME; the scratchpad camera pointer is read back after the calls because they may have rewritten it. */
void x2_cameraApplyView(void) {
    XglCamera *camera;
    CameraFrameScratch *scratch = (CameraFrameScratch *)0x70000000;

    scratch->record = 0;
    scratch->phase = CAMERA_INITIAL_WAIT;
    camera = x2_xglStudioGetCamera2(0);
    scratch->camera = camera;
    if (camera->state != CAMERA_STATE_GAME) {
        return;
    }
    scratch->travel = &camera->travel;
    scratch->step = camera->unknown_5f4;
    scratch->scale = 1.0f;
    if ((x2_gameWork.control & CONTROL_PAUSED) != 0) {
        *(int *)&scratch->step = 0;
    }
    x2_cameraStageLookAt();
    x2_cameraAdvanceTracks(&x2_gameWork.camera.range.offset.x);
    x2_xglCameraMove(scratch->camera);
}

/* The attachment table uwamonoAttachIdTable: eight entries of four words {lo, hi, id0, id1}; the entry applies to the
   model ids lo..hi and names the two part models that go with it, ids of -1 are unused. */
extern unsigned char x2_playerSlotSkipHeaderFlag;
extern unsigned int x2_uwamonoAttachIdTable[UWAMONO_ATTACH_TABLE_WORDS];

/* Loads model modelId into path slot `slot`, then the part models the attachment table lists for that model id. */
void x2_resPlayerSlotLoadWithParts(int slot, unsigned int modelId) {
    unsigned int headerFlag = 0;
    int entry;
    int part;

    if (x2_playerSlotSkipHeaderFlag == 0) {
        headerFlag = 0x80000000;
    }
    x2_playerSlotSkipHeaderFlag = 0;
    x2_resPlayerSlotUpdate(slot);
    x2_resPlayerSlotLoadID(slot, headerFlag | modelId, 0);
    for (entry = 0; entry < UWAMONO_ATTACH_TABLE_WORDS; entry += UWAMONO_ATTACH_ENTRY_WORDS) {
        if (modelId >= x2_uwamonoAttachIdTable[entry] && modelId <= x2_uwamonoAttachIdTable[entry + 1]) {
            for (part = 0; part < UWAMONO_ATTACH_PARTS; part++) {
                if (x2_uwamonoAttachIdTable[entry + 2 + part] != -1) {
                    x2_resPlayerSlotLoadID(slot, headerFlag | x2_uwamonoAttachIdTable[entry + 2 + part], 0);
                }
            }
            return;
        }
    }
}

/* Loads three model ids into the three path slots: an id that resPlayerSlotFindByOwner finds already resident keeps its
   slot; then every free slot takes the first pending id, which resPlayerSlotLoadWithParts loads with its parts. */
void x2_resPlayerSlotsLoadModels(int modelId0, int modelId1, int modelId2) {
    unsigned int pending[3];
    unsigned int routed[3];
    int residentSlot;
    int source;
    int slot;
    int candidate;

    pending[0] = modelId0;
    pending[1] = modelId1;
    pending[2] = modelId2;
    routed[0] = 0;
    routed[1] = 0;
    routed[2] = 0;
    for (source = 0; source < 3; source++) {
        residentSlot = x2_resPlayerSlotFindByOwner(pending[source]);
        if (residentSlot >= 0) {
            routed[residentSlot] = pending[source];
            pending[source] = 0;
        }
    }
    for (slot = 0; slot < 3; slot++) {
        if (routed[slot] == 0) {
            for (candidate = 0; candidate < 3; candidate++) {
                if (pending[candidate] != 0) {
                    x2_resPlayerSlotLoadWithParts(slot, pending[candidate]);
                    routed[slot] = pending[candidate];
                    pending[candidate] = 0;
                    break;
                }
            }
        }
    }
}

/* Attaches the player's part records (uwamonoPartIndices) to the player actor: on foot to joints 80 and 81 (the first
   shown, the second hidden), in the E.S. form released and re-attached to joints 10 and 7; then applies the key range
   value to the actor. */
void x2_uwamonoAttachPlayerParts(void) {
    UwamonoRecord *record = &x2_uwamonoRecords[x2_uwamonoCurrentIndex];
    float form = record->form;
    UwamonoKeyRange *keyRange;
    int wordsLeft;

    if (form == UWAMONO_FORM_FOOT) {
        if (x2_uwamonoPartIndices[0] != -1) {
            x2_uwamonoRecords[x2_uwamonoPartIndices[0]].body.actor->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
            x2_uwamonoRecords[x2_uwamonoPartIndices[0]].body.actor->shadowType = 1;
            x2_XenoActorAttachChildToJoint(record->body.actor, x2_uwamonoRecords[x2_uwamonoPartIndices[0]].body.actor,
                                        UWAMONO_PART_JOINT_FOOT_0);
        }
        if (x2_uwamonoPartIndices[1] != -1) {
            x2_uwamonoRecords[x2_uwamonoPartIndices[1]].body.actor->drawFlags |= UWAMONO_DRAW_HIDDEN;
            x2_uwamonoRecords[x2_uwamonoPartIndices[1]].body.actor->shadowType = 1;
            x2_XenoActorAttachChildToJoint(record->body.actor, x2_uwamonoRecords[x2_uwamonoPartIndices[1]].body.actor,
                                        UWAMONO_PART_JOINT_FOOT_1);
        }
    } else {
        if (x2_uwamonoPartIndices[0] != -1) {
            x2_uwamonoRecords[x2_uwamonoPartIndices[0]].body.actor->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
            x2_XenoActorReleaseChild(record->body.actor, x2_uwamonoRecords[x2_uwamonoPartIndices[0]].body.actor);
            x2_XenoActorAttachChildToJoint(record->body.actor, x2_uwamonoRecords[x2_uwamonoPartIndices[0]].body.actor,
                                        UWAMONO_PART_JOINT_ES_0);
        }
        if (x2_uwamonoPartIndices[1] != -1) {
            x2_uwamonoRecords[x2_uwamonoPartIndices[1]].body.actor->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
            x2_XenoActorReleaseChild(record->body.actor, x2_uwamonoRecords[x2_uwamonoPartIndices[1]].body.actor);
            x2_XenoActorAttachChildToJoint(record->body.actor, x2_uwamonoRecords[x2_uwamonoPartIndices[1]].body.actor,
                                        UWAMONO_PART_JOINT_ES_1);
        }
    }
    for (wordsLeft = 153, keyRange = (UwamonoKeyRange *)x2_uwamonoKeyRangeTable; wordsLeft >= 0;
         wordsLeft -= 17, keyRange++) {
        if (keyRange->lo <= record->key && record->key <= keyRange->hi) {
            x2_XenoActorSetInitCode(record->body.actor, keyRange->value);
        }
    }
}

/* Key ranges: 10 records of 17 words each; no symbol recovered yet. */
enum UwamonoKeyField {
    KEY_LO = 0,
    KEY_HI = 1,
    KEY_COLOR_A = 2, /* 3 words: copied to uwamonoKeyColorA */
    KEY_COLOR_B = 5, /* 3 words: copied to uwamonoKeyColorB */
    KEY_MAPPED = 8,  /* the id the block-A search maps a key to */
    KEY_VALUE = 9,
    KEY_LEVEL_B = 10, /* 3 words: copied to uwamonoSearchEventTable */
    KEY_LEVEL_A = 13, /* 3 words: copied to uwamonoSquareWaitTable */
    KEY_EFFECT = 16,
    KEY_RANGE_WORDS = 17
};
extern unsigned int x2_uwamonoAttachIdTable[32];
extern int x2_uwamonoPartIndices[];
extern short x2_uwamonoKeyEffectId;
extern short x2_uwamonoSquareWaitTable[3];
extern short x2_uwamonoSearchEventTable[3];
extern unsigned char x2_uwamonoKeyColorA[3];
extern unsigned char x2_uwamonoKeyColorB[3];
int sceCdSync(int mode);

/* Changes the player model (key = request without the high bit; UWAMONO_KEY_FROM_CURRENT takes the key mapped from the
   current record): loads the model, creates or updates the player record (kind 4), re-creates its part records, copies
   the colors and levels of the key range, starts its effect and sets the ES or walking scale values. */
void x2_uwamonoChangePlayerModel(int request) {
    int key = request & UWAMONO_KEY_MASK;
    int partCount = 0;
    int slot;
    int currentIndex;
    int playerIndex;
    int i;
    int n;
    int j;
    int m;
    int q;
    int recordIndex;
    void *modelParams;
    unsigned short effectId;
    UwamonoRecord *record;

    while (x2_xglCdServiceIfPending() != 0) {
    }
    if (key == UWAMONO_KEY_FROM_CURRENT) {
        int recKey = x2_uwamonoRecords[x2_uwamonoCurrentIndex].key;

        for (i = 0; i < 10 * KEY_RANGE_WORDS; i += KEY_RANGE_WORDS) {
            if (recKey < x2_uwamonoKeyRangeTable[i + KEY_LO] || x2_uwamonoKeyRangeTable[i + KEY_HI] < recKey) {
                continue;
            }
            key = x2_uwamonoKeyRangeTable[i + KEY_MAPPED];
            break;
        }
    }
    x2_uwamonoCurrentIndex = -1;
    x2_uwamonoPartIndices[0] = -1;
    x2_uwamonoPartIndices[1] = -1;
    for (recordIndex = 0; recordIndex < UWAMONO_RECORD_COUNT; recordIndex++) {
        if (x2_uwamonoRecords[recordIndex].kind == MAP_KIND_ACTOR_STATIC) {
            x2_uwamonoCurrentIndex = recordIndex;
        }
        if (x2_uwamonoRecords[recordIndex].kind == MAP_KIND_PART && partCount < UWAMONO_ATTACH_PARTS) {
            x2_uwamonoPartIndices[partCount] = recordIndex;
            partCount++;
        }
    }
    slot = x2_resPlayerSlotFindByOwner(key);
    if (slot < 0) {
        x2_resPlayerSlotUpdate(0);
        slot = 0;
    }
    currentIndex = x2_uwamonoCurrentIndex;
    if (currentIndex == -1) {
        x2_resPlayerSlotLoadID(slot, key, 0);
        playerIndex = x2_uwamonoCreateRecord(0, MAP_KIND_ACTOR_STATIC, key, -1, -1);
        x2_uwamonoCurrentIndex = playerIndex;
        record = &x2_uwamonoRecords[playerIndex];
    } else {
        record = &x2_uwamonoRecords[currentIndex];
        record->flags |= 0x2;
        {
            struct XenoActor *actor = record->body.actor;

            if (request == actor->kind) {
                return;
            }
            x2_resPlayerSlotLoadID(slot, key, &modelParams);
            {
                int *values = modelParams;

                actor->rsrc[XAct_Rsrc_MDL] = values[0];
                actor->rsrc[XAct_Rsrc_TEX] = values[1];
                actor->rsrc[XAct_Rsrc_XHR] = values[2];
                actor->rsrc[XAct_Rsrc_XAP] = values[4];
                actor->rsrc[XAct_Rsrc_EntryTableC] = values[3];
            }
            x2_XenoActorAllocMatrices(actor);
            x2_XenoActorSetBlendFrames(actor, 4.0f);
            x2_XenoActorSetMode(actor, 0);
            record->body.actor = actor;
            actor->kind = key;
            record->key = key;
        }
    }

    x2_uwamonoLadderState.state = 0;
    record->flags |= 0x2;
    record->body.actor->collision.radius = x2_playerInitialRadius;
    record->motion = 1;
    record->body.actor->radius = x2_playerInitialRadius;
    record->extent.x = x2_playerInitialRadius;
    record->body.actor->collision.probeEnabled = 1;
    if ((unsigned int)(key - UWAMONO_FOOT_KEY_FIRST) < UWAMONO_FOOT_KEY_COUNT) {
        record->form = UWAMONO_FORM_FOOT;
    } else {
        record->form = UWAMONO_FORM_ES;
    }

    x2_gameWork.control &= ~CONTROL_SCRIPTED;
    x2_gameWork.playerParams[0][0] = 6.0f;
    x2_gameWork.playerParams[1][0] = x2_playerInitialHeightReach;
    x2_gameWork.playerParams[4][0] = 1.0f;
    x2_gameWork.playerParams[3][0] = 1.0f;
    x2_gameWork.playerParams[2][0] = 1.0f;
    x2_gameWork.climbFrames = 15;

    for (i = 0; i < UWAMONO_ATTACH_PARTS; i++) {
        if (x2_uwamonoPartIndices[i] != -1) {
            x2_uwamonoReleaseRecord(x2_uwamonoPartIndices[i]);
            x2_uwamonoPartIndices[i] = -1;
        }
    }

    for (i = 0; i < UWAMONO_ATTACH_TABLE_WORDS; i += UWAMONO_ATTACH_ENTRY_WORDS) {
        if (key < (int)x2_uwamonoAttachIdTable[i] || (int)x2_uwamonoAttachIdTable[i + 1] < key) {
            continue;
        }
        for (j = 0; j < UWAMONO_ATTACH_PARTS; j++) {
            int id = (int)x2_uwamonoAttachIdTable[i + 2 + j];

            if (id != -1) {
                x2_resPlayerSlotLoadID(slot, id, 0);
                x2_uwamonoPartIndices[j] = x2_uwamonoCreateRecord(j + 1, MAP_KIND_PART, id, -1, -1);
            }
        }
        break;
    }

    x2_uwamonoAttachPlayerParts();
    x2_uwamonoKeyColorA[0] = x2_uwamonoKeyColorA[1] = x2_uwamonoKeyColorA[2] = 0xFF;

    for (i = 0; i < 10 * KEY_RANGE_WORDS; i += KEY_RANGE_WORDS) {
        int effectFlags;

        if (x2_uwamonoKeyRangeTable[i + KEY_LO] > key || x2_uwamonoKeyRangeTable[i + KEY_HI] < key) {
            continue;
        }
        x2_uwamonoKeyColorA[0] = x2_uwamonoKeyRangeTable[i + KEY_COLOR_A + 0];
        x2_uwamonoKeyColorA[1] = x2_uwamonoKeyRangeTable[i + KEY_COLOR_A + 1];
        x2_uwamonoKeyColorA[2] = x2_uwamonoKeyRangeTable[i + KEY_COLOR_A + 2];
        x2_uwamonoKeyColorB[0] = x2_uwamonoKeyRangeTable[i + KEY_COLOR_B + 0];
        x2_uwamonoKeyColorB[1] = x2_uwamonoKeyRangeTable[i + KEY_COLOR_B + 1];
        x2_uwamonoKeyColorB[2] = x2_uwamonoKeyRangeTable[i + KEY_COLOR_B + 2];
        x2_uwamonoSearchEventTable[0] = x2_uwamonoKeyRangeTable[i + KEY_LEVEL_B + 0];
        x2_uwamonoSearchEventTable[1] = x2_uwamonoKeyRangeTable[i + KEY_LEVEL_B + 1];
        x2_uwamonoSearchEventTable[2] = x2_uwamonoKeyRangeTable[i + KEY_LEVEL_B + 2];
        x2_uwamonoSquareWaitTable[0] = x2_uwamonoKeyRangeTable[i + KEY_LEVEL_A + 0];
        x2_uwamonoSquareWaitTable[1] = x2_uwamonoKeyRangeTable[i + KEY_LEVEL_A + 1];
        x2_uwamonoSquareWaitTable[2] = x2_uwamonoKeyRangeTable[i + KEY_LEVEL_A + 2];
        x2_XenoActorSetInitCode(record->body.actor, x2_uwamonoKeyRangeTable[i + KEY_VALUE]);
        effectId = x2_uwamonoKeyRangeTable[i + KEY_EFFECT];
        effectFlags = 0x10000001;
        x2_uwamonoKeyEffectId = (short)effectId;
        x2_sefStartEffectKeyDefault(0, (((int)((unsigned int)effectId << 16)) >> 4) | effectFlags);
        sceCdSync(0);
    }

    if (record->form == UWAMONO_FORM_FOOT) {
        x2_gameWork.frameScale = x2_humanFrameScale;
        record->body.actor->collision.radius = x2_humanFormRadius;
        record->body.actor->radius = x2_humanFormRadius;
        record->extent.x = x2_humanFormRadius;
        record->scale.z = 1.0f;
        record->scale.y = 1.0f;
        record->scale.x = 1.0f;
    } else {
        x2_gameWork.frameScale = x2_esFrameScale;
        record->body.actor->collision.radius = 4.0f;
        record->body.actor->radius = 4.0f;
        record->extent.x = 4.0f;
        record->scale.z = x2_esModelScale;
        record->scale.y = x2_esModelScale;
        record->scale.x = x2_esModelScale;
        x2_gameWork.playerParams[0][0] = 20.0f;
        x2_gameWork.playerParams[1][0] = 1.0f;
    }
    x2_UnlockMapUnit();
    x2_seFootBanksLoad();
}

#define NULL ((void *)0)

extern int x2_uwamonoSquareEventCount;
extern int x2_uwamonoSquareMode;
extern short x2_uwamonoKeyEffectId;
extern signed char x2_uwamonoMovingFlag;
static float cameraNorthAngle;
static SefEffectRecord *uwamonoSearchEffectHandle;
extern float x2_uwamonoSlopeFactorTable[];
extern unsigned char x2_uwamonoSlopeDirectionTable[];
extern MapCollisionObject x2_uwamonoProbeTemplate;

/* Per key range (KEY_LEVEL_A of uwamonoKeyRangeTable, copied by the model change): the wait counts of the SQUARE attack
 * on a map object, which uwamonoSquareWaitCount counts down. uwamonoSearchEventTable holds the event counts. */
short x2_uwamonoSquareWaitTable[3] = {-1, -1, -1};

short x2_uwamonoSearchEventTable[3] = {-1, -1, -1};

/* The first record other than owner (a talk or player record, not blocked) whose radius sphere, scaled by reachScale,
   reaches point (the owner position when null), or -1. */
int x2_uwamonoFindOverlapRecord(int owner, AlignedVector4 *point, float reachScale);
int x2_uwamonoPushOutOfActor(int index, struct XenoActor *actor);
void x2_uwamonoPickTarget(short index);

#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define UWAMONO_IS_FOOT(actor) ((unsigned int)((actor)->kind - 0x10000) < 0x4000)
/* Stick directions snap to 16 sectors: pi/8 per sector, offset by half a sector. */
#define EIGHTH_TURN 0.39269909f
#define EIGHTH_TURN_HALF 0.19634955f
#define QUARTER_TURN_FLOAT 0.78539819f /* pi/4 as the original float constant */
/* Draw flags of a XenoActor (drawFlags): UWAMONO_DRAW_HIDDEN is defined at the top of the file. */
#define UWAMONO_DRAW_TRANSLUCENT 0x08000000
/* Record keys: the character model range starts at 0x10000; 0x10026 is the model of Jin (jin00). */
#define UWAMONO_KEY_JIN 0x10026
#define UWAMONO_KEY_IN(key, first, count) ((unsigned int)((key) - (first)) < (count))
/* Ground status classes of XenoActor.status. */
#define GROUND_SLOPE 0x10000
/* Map jump area class: uwamonoSendEvent 3 (RES_MAP_KEY_JUMP in res_get_path.c). */
#define GROUND_MAP_JUMP 0x100
#define GROUND_ELEVATOR 0x200

/* Candidate target points (10 entries; runtime_enepc.c views the same table as float rows) and their reach. */
extern Vector4 x2_enepcLookAtPointTable[];

/*
 * Picks the target of a map object: the nearest point in reach first, then
 * the script target, then a nearby object that can be targeted.
 */
void x2_uwamonoPickTarget(short index) {
    UwamonoState *motions = x2_uwamonoRecords[index].body.motions;
    float nearest = 1000.0f;
    short found = -1;
    int scriptTarget;
    int nearby;
    int i;

    for (i = 0; i < 10; i++) {
        float distance = x2_Get_Distance(&x2_enepcLookAtPointTable[i], &x2_uwamonoRecords[index].position);

        if (x2_enepcLookAtReachTable[i] != 0.0f && distance <= x2_enepcLookAtReachTable[i] && distance < nearest) {
            nearest = distance;
            found = i;
        }
    }
    if (found != -1) {
        x2_Actor_LookAt_Set(index, 2, -1, &x2_enepcLookAtPointTable[found]);
        x2_Actor_LookAt(index);
        return;
    }
    x2_Actor_LookAt_Release(index, 2);
    if (motions->targetPriority == 3) {
        x2_Actor_LookAt(index);
        return;
    }
    if (x2_gameWork.control & CONTROL_SCRIPTED) {
        x2_Actor_LookAt_Release(index, 0);
        return;
    }
    scriptTarget = x2_uwamonoFindSelected();
    if (scriptTarget != -1) {
        x2_Actor_LookAt_Set(index, 0, scriptTarget, NULL);
        x2_Actor_LookAt(index);
        return;
    }
    x2_Actor_LookAt_Release(index, 0);
    nearby = x2_Get_MostNear_Actor(index);
    if (nearby == -1) {
        x2_Actor_LookAt_Release(index, 1);
        return;
    }
    if (x2_uwamonoRecords[nearby].flags & 2) {
        x2_Actor_LookAt_Set(index, 1, nearby, NULL);
        x2_Actor_LookAt(index);
        return;
    }
    /* The original tests the result here: the call is a jal + jr, not a tail call. */
    if (x2_Actor_LookAt_Release(index, 1)) {
        return;
    }
}

/*
 * Per-frame control of the player's map object: part fade, input, walk
 * motions, talk/search targets, jumps, ground status and the move probe, then
 * copies the result to the record and to the part actors.
 */
void x2_uwamonoPlayerUpdate(void) {
    /* record and the indexed uwamonoRecords[uwamonoCurrentIndex] reads below are the same object; the mix
       is kept for the original code generation. */
    UwamonoRecord *record = &x2_uwamonoRecords[x2_uwamonoCurrentIndex];
    struct XenoActor *actor = x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor;
    struct XenoActor *partActors[2];
    Vector4 unused; /* Kept: the original builds this (0, 0, 0, 1) vector and never reads it. */
    Vector4 elevator;
    AlignedVector4 old;
    float speed;
    float frameScale;
    int i;
    int onFoot;
    int moving;
    int walk;
    int target;
    int stick_x;
    int stick_y;
    unsigned int status;

    if (x2_uwamonoPartIndices[0] != -1) {
        partActors[0] = x2_uwamonoRecords[x2_uwamonoPartIndices[0]].body.actor;
    } else {
        partActors[0] = NULL;
    }
    if (x2_uwamonoPartIndices[1] != -1) {
        partActors[1] = x2_uwamonoRecords[x2_uwamonoPartIndices[1]].body.actor;
    } else {
        partActors[1] = NULL;
    }
    actor->previous.vector.x = actor->position.x;
    actor->previous.vector.y = actor->position.y;
    actor->previous.vector.z = actor->position.z;
    actor->previous.vector.w = actor->position.w;
    actor->moved = 0;
    for (i = 0; i < 2; i++) {
        if (partActors[i] != NULL) {
            partActors[i]->moved = 0;
            partActors[i]->radius = actor->radius;
            partActors[i]->previous.vector.x = actor->position.x;
            partActors[i]->previous.vector.y = actor->position.y;
            partActors[i]->previous.vector.z = actor->position.z;
            partActors[i]->previous.vector.w = actor->position.w;
        }
    }
    if (x2_gameWork.control & CONTROL_PAUSED) {
        return;
    }
    if (x2_xglStudioGetCamera2(0)->state != 4) {
        return;
    }
    if (x2_gameWork.fadeTimer != 0) {
        if (--x2_gameWork.fadeTimer <= 0) {
            record->transparency = 0.0f;
            x2_gameWork.fadeTimer = 0;
            actor->alpha = 1.0f;
            actor->drawFlags &= ~UWAMONO_DRAW_TRANSLUCENT;
            if (partActors[0] != NULL) {
                partActors[0]->alpha = 1.0f;
                partActors[0]->drawFlags &= ~UWAMONO_DRAW_TRANSLUCENT;
            }
            if (partActors[1] != NULL) {
                partActors[1]->alpha = 1.0f;
                partActors[1]->drawFlags &= ~UWAMONO_DRAW_TRANSLUCENT;
            }
        } else if (x2_gameWork.fadeTimer % 2 == 0 || x2_gameWork.fadeTimer >= 23) {
            actor->drawFlags |= UWAMONO_DRAW_TRANSLUCENT;
            actor->alpha = (100.0f - record->transparency) / 100.0f;
            if (partActors[0] != NULL) {
                partActors[0]->drawFlags |= UWAMONO_DRAW_TRANSLUCENT;
                partActors[0]->alpha = (100.0f - record->transparency) / 100.0f;
            }
            if (partActors[1] != NULL) {
                partActors[1]->drawFlags |= UWAMONO_DRAW_TRANSLUCENT;
                partActors[1]->alpha = (100.0f - record->transparency) / 100.0f;
            }
        } else {
            actor->alpha = 1.0f;
            actor->drawFlags &= ~UWAMONO_DRAW_TRANSLUCENT;
            if (partActors[0] != NULL) {
                partActors[0]->alpha = 1.0f;
                partActors[0]->drawFlags &= ~UWAMONO_DRAW_TRANSLUCENT;
            }
            if (partActors[1] != NULL) {
                partActors[1]->alpha = 1.0f;
                partActors[1]->drawFlags &= ~UWAMONO_DRAW_TRANSLUCENT;
            }
        }
    }
    if (x2_Ladder_Main() == 0) {
        speed = 0.0f;
        frameScale = x2_gameWork.frameScale;
        if (x2_uwamonoSquareWaitCount >= 0 && record->key == UWAMONO_KEY_JIN) {
            if (actor->mode == 5 && actor->motion[0].frame >= 18.0f) {
                /* The original calls it twice in a row (and ShowPart below the same). */
                x2_XenoActorHidePart(partActors[0], "jin_saya_tuka");
                x2_XenoActorHidePart(partActors[0], "jin_saya_tuka");
            }
            if (record->key == UWAMONO_KEY_JIN && actor->mode == 5 && actor->motion[0].frame >= 50.0f) {
                x2_XenoActorShowPart(partActors[0], "jin_saya_tuka");
                x2_XenoActorShowPart(partActors[0], "jin_saya_tuka");
            }
        }
        if (x2_uwamonoSquareEventCount != -1 && --x2_uwamonoSquareEventCount == -1 && x2_uwamonoSquareMode < 6 &&
            x2_uwamonoSquareMode >= 3) {
            target = x2_uwamonoFindSelected();
            if (target != -1) {
                x2_uwamonoSendEvent(1, x2_uwamonoRecords[target].id, 0);
                if (x2_uwamonoRecords[target].flags & 0x40000) {
                    x2_uwamonoTriggerRecord(target);
                    x2_UnlockMapUnit();
                }
            }
        }
        if (x2_uwamonoSquareWaitCount >= 0) {
            x2_uwamonoSquareWaitCount--;
        }
        /* JP: ウェイト %3d
         * EN: Wait %3d */
        x2_xglFontDebugPrintf(8, 0x40, "\xa5\xa6\xa5\xa7\xa5\xa4\xa5\xc8 %3d", x2_uwamonoSquareWaitCount);
        if (x2_uwamonoSquareWaitCount == -1) {
            x2_uwamonoSquareWaitCount = 0;
            if (x2_uwamonoSquareMode < 6) {
                if (x2_uwamonoSquareMode >= 3) {
                    x2_XenoActorSetBlendFramesB(actor, 4.0f);
                    x2_XenoActorSetSelector(actor, 0);
                    x2_gameWork.control &= ~CONTROL_MAP_ATTACK;
                }
            }
            x2_uwamonoSquareMode = -1;
            if (UWAMONO_IS_FOOT(actor)) {
                /* do/while(0) with break: kept for the original branch layout (same in the blocks below). */
                do {
                    if (UWAMONO_KEY_IN(record->key, 0x10025, 7)) {
                        if (partActors[0] != NULL) {
                            partActors[0]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                        }
                        if (partActors[1] != NULL) {
                            partActors[1]->drawFlags |= UWAMONO_DRAW_HIDDEN;
                        }
                        break;
                    }
                    if (UWAMONO_KEY_IN(record->key, 0x10015, 6)) {
                        if (partActors[0] != NULL) {
                            partActors[0]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                        }
                        if (partActors[1] != NULL) {
                            partActors[1]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                        }
                        break;
                    }
                    if (partActors[0] != NULL) {
                        partActors[0]->drawFlags |= UWAMONO_DRAW_HIDDEN;
                    }
                    if (partActors[1] != NULL) {
                        partActors[1]->drawFlags |= UWAMONO_DRAW_HIDDEN;
                    }
                } while (0);
            }
            if (!(x2_gameWork.control & CONTROL_SCRIPTED) || (x2_gameWork.control & CONTROL_REPLAYED)) {
                float x;
                float y;
                float angle;
                float step;
                int pressure;
                int analog;

                if (x2_gameWork.control & CONTROL_REPLAYED) {
                    stick_x = x2_gameWork.replayStickX;
                    stick_y = x2_gameWork.replayStickY;
                    actor->collision.kind = x2_gameWork.replayStatus;
                } else {
                    /* D-pad pressure and the left analog stick (scaled to the same range): the one with
                       the larger magnitude wins, opposite signs cancel. */
                    pressure = x2_PadData[0].horizontalPressure;
                    analog = x2_PadData[0].leftX * 2;
                    if (pressure != 0 && analog != 0 && (pressure ^ analog) < 0) {
                        stick_x = 0;
                    } else if (pressure < 0 || analog < 0) {
                        stick_x = MIN(pressure, analog);
                    } else {
                        stick_x = MAX(pressure, analog);
                    }
                    pressure = x2_PadData[0].verticalPressure;
                    analog = x2_PadData[0].leftY * 2;
                    if (pressure != 0 && analog != 0 && (pressure ^ analog) < 0) {
                        stick_y = 0;
                    } else if (pressure < 0 || analog < 0) {
                        stick_y = MIN(pressure, analog);
                    } else {
                        stick_y = MAX(pressure, analog);
                    }
                    x2_gameWork.replayStickX = stick_x;
                    x2_gameWork.replayStickY = stick_y;
                    x2_gameWork.replayStatus = actor->collision.kind;
                }
                if (stick_x == 0 && stick_y == 0) {
                    cameraNorthAngle = x2_gameWork.camera.range.northAngle;
                }
                x = x2_I2F(stick_x);
                y = x2_I2F(stick_y);
                speed = __builtin_sqrtf(x * x + y * y);
                if (speed > 256.0f) {
                    speed = 256.0f;
                }
                angle = x2_Get_Decimal_Surplus_for_Radius(
                    floorf((atan2f(x, y) + EIGHTH_TURN_HALF) / EIGHTH_TURN) * EIGHTH_TURN + cameraNorthAngle);
                if (speed > 0.0f) {
                    actor->direction.y = angle;
                }
                if ((x2_PadData[0].held & PAD_R2) && speed > 191.0f) {
                    speed = 191.0f;
                }
                step = speed * frameScale;
                actor->velocity.x += x2_xglSin(actor->direction.y) * step;
                actor->velocity.z += x2_xglCos(actor->direction.y) * step;
            }
            if (!(x2_gameWork.control & CONTROL_SCRIPTED)) {
                do {
                    if (speed <= 0.0f) {
                        actor->motion[0].speed = 1.0f;
                        walk = 0;
                        break;
                    }
                    if (speed < 192.0f) {
                        actor->motion[0].speed = speed * 2.6f / 192.0f;
                        walk = 1;
                        break;
                    }
                    walk = 2;
                    actor->motion[0].speed = speed * (1.0f / 256.0f);
                } while (0);
                if (actor->mode != walk && (walk != 0 || actor->mode != 3) && (walk != 0 || actor->mode != 4) &&
                    (walk != 0 || actor->mode != 5)) {
                    actor->flags &= ~2;
                    if (x2_uwamonoMovingFlag != 0) {
                        x2_XenoActorSetBlendLocal(actor);
                    }
                    x2_XenoActorCheckMode(actor, x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.motions->walk[walk]);
                    x2_XenoActorSetBlendFrames(actor, 4.0f);
                    /* moving and onFoot are kept as locals: the original goes through them for its code generation. */
                    moving = 1;
                    onFoot = UWAMONO_IS_FOOT(actor);
                    x2_uwamonoMovingFlag = moving;
                    if (onFoot) {
                        for (i = 0; i < 2; i++) {
                            if (partActors[i] != NULL) {
                                x2_XenoActorSetBlendFrames(partActors[i], 4.0f);
                                x2_XenoActorSetBlendLocal(partActors[i]);
                                x2_XenoActorSetMode(partActors[i], walk);
                            }
                        }
                    }
                }
                target = x2_uwamonoFindTalkTarget(actor, 50.0f);
                /* JP: トーク対象 → %8d
                 * EN: Talk target -> %8d */
                x2_xglFontDebugPrintf(8, 0x20, "\xa5\xc8\xa1\xbc\xa5\xaf\xc2\xd0\xbe\xdd \xa2\xaa %8d", target);
                if (target != -1) {
                    if (x2_PadData[0].pressed & PAD_CIRCLE) {
                        UwamonoRecord *object = &x2_uwamonoRecords[target];

                        switch (object->kind) {
                        case 2:
                            if (UWAMONO_IS_FOOT(actor)) {
                                if (x2_uwamonoRecords[target].openerKind == 0) {
                                    x2_uwamonoSetPairMode(target, 0);
                                }
                            } else if (x2_uwamonoRecords[target].openerKind == 2) {
                                x2_uwamonoSetPairMode(target, 0);
                            }
                            x2_uwamonoStartPairMove(target, 5, 30);
                            break;
                        case 1: {
                            struct XenoActor *other = x2_uwamonoRecords[target].body.actor;

                            if (UWAMONO_KEY_IN(other->kind, 0x10000, 0x8000) && x2_msgWindowInUse() == 0) {
                                x2_talkSetResult(object->id);
                                x2_mapObjectSetActive(record, object);
                                x2_XenoActorSetBlendLocal(record->body.actor);
                                x2_XenoActorSetMode(record->body.actor, 0);
                            }
                            break;
                        }
                        }
                    } else if (x2_uwamonoRecords[target].flags & 0x800) {
                        if (x2_msgWindowInUse() == 0) {
                            x2_talkSetResult(x2_uwamonoRecords[target].id);
                        }
                    } else {
                        x2_mapObjectSetActive(record, NULL);
                    }
                } else {
                    x2_mapObjectSetActive(record, NULL);
                }
                if (walk == 2) {
                    x2_Enemy_FindByEar(x2_uwamonoCurrentIndex, &x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor->position);
                }
                if (walk != 0) {
                    x2_uwamonoMoveSelection(0);
                }
                if (!(x2_gameWork.control & CONTROL_SCRIPTED) && !(x2_gameWork.control & CONTROL_MAP_ATTACK) &&
                    x2_uwamonoSquareEventCount == -1) {
                    if (x2_PadData[0].pressed & PAD_L1) {
                        x2_uwamonoMoveSelection(1);
                    }
                    if (x2_PadData[0].pressed & PAD_R1) {
                        x2_uwamonoMoveSelection(-1);
                    }
                    if (x2_PadData[0].pressed & PAD_SQUARE) {
                        int searched;
                        int jumpMode;

                        searched = x2_uwamonoFindSelected();
                        if (searched != -1 && (x2_uwamonoRecords[searched].flags & 0x20000)) {
                            x2_gameWork.control |= CONTROL_MAP_ATTACK;
                            x2_uwamonoSendEvent(0, x2_uwamonoRecords[searched].id, 0);
                            actor->direction.y = x2_Get_Angle(&actor->position, &x2_uwamonoRecords[searched].position);
                            actor->rotation.y =
                                x2_Get_Cursol_by_Reduce_Speed_Angle_Loop(actor->rotation.y, actor->direction.y, 4.0f);
                            /* The smoothed value above is overwritten at once; the call stays for the original code. */
                            actor->rotation.y = x2_Get_Angle(&actor->position, &x2_uwamonoRecords[searched].position);
                            x2_XenoActorSetBlendFrames(actor, 0.0f);
                            x2_uwamonoMovingFlag = 0;
                            x2_XenoActorSetMode(actor, x2_uwamonoRecords[searched].level + 3);
                            actor->requested_mode = 0;
                            x2_uwamonoSquareWaitCount = x2_uwamonoSquareWaitTable[x2_uwamonoRecords[searched].level];
                            x2_uwamonoSquareEventCount = x2_uwamonoSearchEventTable[x2_uwamonoRecords[searched].level];
                            if (UWAMONO_IS_FOOT(actor)) {
                                for (i = 0; i < 2; i++) {
                                    if (partActors[i] != NULL) {
                                        x2_XenoActorSetBlendFrames(partActors[i], 0.0f);
                                        x2_XenoActorSetBlendLocal(partActors[i]);
                                        x2_XenoActorSetMode(partActors[i], x2_uwamonoRecords[searched].level + 3);
                                        partActors[i]->flags |= 2;
                                    }
                                }
                                do {
                                    if (UWAMONO_KEY_IN(record->key, 0x10025, 7)) {
                                        if (partActors[0] != NULL) {
                                            partActors[0]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                                        }
                                        if (partActors[1] != NULL) {
                                            partActors[1]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                                        }
                                        break;
                                    }
                                    if (UWAMONO_KEY_IN(record->key, 0x10015, 6)) {
                                        if (partActors[0] != NULL) {
                                            partActors[0]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                                        }
                                        if (partActors[1] != NULL) {
                                            partActors[1]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                                        }
                                        break;
                                    }
                                    if (partActors[0] != NULL) {
                                        partActors[0]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                                    }
                                    if (partActors[1] != NULL) {
                                        partActors[1]->drawFlags |= UWAMONO_DRAW_HIDDEN;
                                    }
                                } while (0);
                                x2_seVoiceStartDefault(x2_uwamonoRecords[searched].level * 3 + x2_Get_Rnd(0, 2) + 0x07000001);
                                x2_seVoiceStartDefault(x2_uwamonoRecords[searched].level + 0x0700000B);
                                uwamonoSearchEffectHandle = x2_sefCreateEffectCf(
                                    (x2_uwamonoKeyEffectId << 12) | (x2_uwamonoRecords[searched].level + 1) | 0x10000000, 0,
                                    0);
                            } else if (x2_uwamonoRecords[searched].level == 0) {
                                x2_seVoiceStartDefault(0x0700000B);
                                uwamonoSearchEffectHandle =
                                    x2_sefCreateEffectCf((x2_uwamonoKeyEffectId << 12) | 0x10000001, 0, 0);
                            } else {
                                x2_seVoiceStartDefault(0x0700000C);
                                uwamonoSearchEffectHandle =
                                    x2_sefCreateEffectCf((x2_uwamonoKeyEffectId << 12) | 0x10000002, 0, 0);
                            }
                            x2_sefSetRecordOwner(uwamonoSearchEffectHandle, actor);
                            x2_sefSetRecordValues(uwamonoSearchEffectHandle, partActors[0], partActors[1], 0);
                            /* jumpMode is kept as a local for the original code generation. */
                            jumpMode = x2_uwamonoRecords[searched].level + 3;
                            actor->motion[0].speed = 1.0f;
                            x2_uwamonoSquareMode = jumpMode;
                            x2_XenoActorSetBlendFramesB(actor, 4.0f);
                            x2_XenoActorSetSelector(actor, 5);
                            x2_Vibration_Set_Weak(4);
                        }
                    }
                }
            }
        }
        status = actor->collision.kind;
        if ((status & 0xFFFF0000) == GROUND_SLOPE) {
            float angle;
            float distance;
            unsigned int slope = status & 0xF0F;

            if (!(slope & 0xF00)) {
                float factor;

                if (slope & 8) {
                    GameWorkSlope *entry = &x2_gameWork.slopes[slope & 7];
                    float push = frameScale * entry->push * 256.0f;

                    actor->velocity.x += entry->x * push;
                    actor->velocity.z += entry->z * push;
                    factor = entry->speed;
                } else {
                    factor = x2_uwamonoSlopeFactorTable[slope & 3];
                }
                angle = actor->direction.y;
                distance = frameScale * ((factor - 1.0f) * speed);
            } else {
                angle = x2_I2F(x2_uwamonoSlopeDirectionTable[slope >> 8]) * QUARTER_TURN_FLOAT;
                distance = frameScale * x2_uwamonoSlopeFactorTable[slope & 3] * 256.0f;
            }
            actor->velocity.x += x2_xglSin(angle) * distance;
            actor->velocity.z += x2_xglCos(angle) * distance;
        }
        if ((actor->collision.kind & ~0xFF) == GROUND_ELEVATOR) {
            x2_elvGetPosition(actor->collision.kind & 0xF, 0, &elevator);
            actor->velocity.x += elevator.x;
            actor->velocity.z += elevator.z;
        }
        if (!(x2_gameWork.control & CONTROL_SCRIPTED)) {
            actor->rotation.y = x2_Get_Cursol_by_Reduce_Speed_Angle_Loop(actor->rotation.y, actor->direction.y, 4.0f);
        }
        actor->collision.flags = (actor->collision.flags & ~7) | 0x302;
        if (!(x2_uwamonoRecords[x2_uwamonoCurrentIndex].flags & 0x04000000)) {
            float height;

            old = actor->position;
            height = x2_UnduCheck(&actor->position, &actor->velocity, &actor->collision);
            actor->velocity.x = actor->position.x - old.x;
            actor->velocity.z = actor->position.z - old.z;
            if (height != -1000.0f) {
                if ((actor->collision.bits & 0x10) && actor->velocity.y != 0.0f) {
                    actor->velocity.y = -0.011f;
                }
                if (actor->position.y < height ||
                    (actor->velocity.y == 0.0f && actor->position.y - actor->collision.heightTolerance < height)) {
                    actor->position.y = height;
                    actor->velocity.y = 0.0f;
                } else {
                    actor->position.y += actor->velocity.y;
                    actor->velocity.y += -0.011f;
                }
            } else {
                actor->velocity.x = 0.0f;
                actor->velocity.y = 0.0f;
                actor->velocity.z = 0.0f;
            }
        }
        x2_HitCheckMapUnitWithNyuru(actor);
        target = x2_uwamonoFindOverlapRecord(x2_uwamonoCurrentIndex, 0, 1.0f);
        if (target != -1) {
            x2_uwamonoPushOutOfActor(x2_uwamonoCurrentIndex, x2_uwamonoRecords[target].body.actor);
        }
        actor->velocity.x = actor->velocity.z = 0.0f;
        if (!(((GameWorkAlias0 *)&x2_gameWork)->control & CONTROL_MAP_LOADED) &&
            (actor->collision.kind & ~0x1F) == GROUND_MAP_JUMP) {
            if (!(x2_gameWork.control & 0x420)) {
                x2_gameWork.control |= 0x400;
                x2_uwamonoSendEvent(3, (actor->collision.kind & 0x1F) + 1, 0);
            }
            ((GameWorkAlias0 *)&x2_gameWork)->control |= 0x400;
        } else {
            x2_gameWork.control &= ~0x400;
        }
    } else {
        if (UWAMONO_IS_FOOT(actor)) {
            do {
                if (UWAMONO_KEY_IN(record->key, 0x10025, 7)) {
                    if (partActors[0] != NULL) {
                        partActors[0]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                    }
                    if (partActors[1] != NULL) {
                        partActors[1]->drawFlags |= UWAMONO_DRAW_HIDDEN;
                    }
                    break;
                }
                if (UWAMONO_KEY_IN(record->key, 0x10015, 6)) {
                    if (partActors[0] != NULL) {
                        partActors[0]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                    }
                    if (partActors[1] != NULL) {
                        partActors[1]->drawFlags &= ~UWAMONO_DRAW_HIDDEN;
                    }
                    break;
                }
                if (partActors[0] != NULL) {
                    partActors[0]->drawFlags |= UWAMONO_DRAW_HIDDEN;
                }
                if (partActors[1] != NULL) {
                    partActors[1]->drawFlags |= UWAMONO_DRAW_HIDDEN;
                }
            } while (0);
        }
    }
    x2_UnduParamInit(&x2_uwamonoProbeTemplate);
    x2_uwamonoProbeTemplate.block = actor->collision.block;
    x2_UnduCheck(&actor->position, NULL, &x2_uwamonoProbeTemplate);
    record->position = actor->position;
    record->rotation = actor->rotation;
    if (UWAMONO_IS_FOOT(actor)) {
        for (i = 0; i < 2; i++) {
            if (partActors[i] != NULL) {
                partActors[i]->position = actor->position;
                partActors[i]->rotation = actor->rotation;
                partActors[i]->direction = actor->direction;
                partActors[i]->scale = actor->scale;
                partActors[i]->vector70 = actor->vector70;
                partActors[i]->vector80 = actor->vector80;
                partActors[i]->velocity = actor->velocity;
                partActors[i]->radius = actor->radius;
            }
        }
    }
    unused.x = unused.y = unused.z = 0.0f;
    unused.w = 1.0f;
    x2_uwamonoPickTarget(x2_uwamonoCurrentIndex);
    x2_Check_EnemyFound();
    x2_Check_Locater(x2_uwamonoCurrentIndex);
    x2_uwamonoPlayerUpdateDummy();
}

/* The first record other than owner (a talk or player record, not blocked) whose radius sphere, scaled by reachScale,
   reaches point (the owner position when null), or -1. */
int x2_uwamonoFindOverlapRecord(int owner, AlignedVector4 *point, float reachScale) {
    UwamonoRecord *ownerRecord = &x2_uwamonoRecords[owner];
    struct XenoActor *ownerActor = ownerRecord->body.actor;
    AlignedVector4 *from = point ? point : &ownerActor->position;
    UwamonoState *motions = ownerRecord->body.motions;
    short other;

    for (other = 0; other < UWAMONO_RECORD_COUNT; other++) {
        float dx;
        float dz;
        float dist;
        float limit;

        int motionBlocked;

        if (x2_uwamonoRecords[other].kind != MAP_KIND_ACTOR && x2_uwamonoRecords[other].kind != MAP_KIND_ACTOR_STATIC) {
            continue;
        }
        motionBlocked = motions->flags & 1;
        if (motionBlocked && x2_uwamonoRecords[other].kind == MAP_KIND_ACTOR_STATIC) {
            continue;
        }
        if (owner == other || x2_uwamonoRecords[other].body.actor->radius == 0.0f ||
            (x2_uwamonoRecords[other].flags & 0x02000000) != 0) {
            continue;
        }
        if (x2_uwamonoRecordsOverlap(owner, other) == 0.0f) {
            continue;
        }
        dx = from->x - x2_uwamonoRecords[other].body.actor->position.x;
        dz = from->z - x2_uwamonoRecords[other].body.actor->position.z;
        dist = __builtin_sqrtf(dx * dx + dz * dz);
        limit = (ownerActor->radius + x2_uwamonoRecords[other].body.actor->radius) * reachScale;
        if (dist <= limit) {
            return other;
        }
    }
    return -1;
}

/* Pushes the mover out to touch the obstacle's circle (by the sum of the radii, at the angle between them). Returns 1
   when the new spot is free of other records and has floor, otherwise undoes the move and returns 0. */
int x2_uwamonoPushOutOfActor(int moverIndex, struct XenoActor *obstacle) {
    struct XenoActor *mover = x2_uwamonoRecords[moverIndex].body.actor;
    AlignedVector4 *moverPosition = &mover->position;
    float angle = x2_Get_Angle(moverPosition, &obstacle->position);
    float reach;
    AlignedVector4 goal;
    float groundHeight;

    moverPosition->x -= mover->velocity.x;
    mover->position.z -= mover->velocity.z;
    reach = mover->radius + obstacle->radius + 0.01f;
    goal.x = obstacle->position.x - reach * x2_xglSin(angle);
    reach = reach * x2_xglCos(angle);
    goal.z = obstacle->position.z - reach;
    mover->velocity.x = goal.x - mover->position.x;
    mover->velocity.z = goal.z - mover->position.z;
    mover->position.x += mover->velocity.x;
    mover->position.z += mover->velocity.z;
    if (x2_uwamonoFindOverlapRecord(moverIndex, 0, 1.0f) != -1) {
        moverPosition->x -= mover->velocity.x;
        mover->position.z -= mover->velocity.z;
        return 0;
    }
    if (x2_HitCheckMapUnit(mover) != -1) {
        moverPosition->x -= mover->velocity.x;
        mover->position.z -= mover->velocity.z;
        return 0;
    }
    groundHeight = x2_UnduCheck(moverPosition, 0, &mover->collision);
    if (groundHeight == -1000.0f) {
        moverPosition->x -= mover->velocity.x;
        mover->position.z -= mover->velocity.z;
        return 0;
    }
    mover->position.y = groundHeight;
    return 1;
}

/* The record at uwamonoCurrentIndex, or null while no record is selected (index below zero). */
void *x2_uwamonoCurrentRecord(void) {
    if (!(x2_uwamonoCurrentIndex >= 0)) {
        return 0;
    }
    return &x2_uwamonoRecords[x2_uwamonoCurrentIndex];
}

const float x2_playerInitialRadius = 0.639999986f;
const float x2_playerInitialHeightReach = 0.200000003f;
/* The names are inverted: humanFormRadius and humanFrameScale are the on-foot values (form 1.0), esModelScale and
   esFrameScale the E.S. values (form 5.0). */
const float x2_humanFormRadius = 0.639999986f;
const float x2_humanFrameScale = 0.000510000042f;
const float x2_esModelScale = 0.899999976f;
const float x2_esFrameScale = 0.00144500006f;

int x2_uwamonoSquareEventCount = -1;
int x2_uwamonoSquareMode = -1;
int x2_uwamonoCurrentIndex = -1;
int x2_uwamonoPartIndices[2] = {-1, -1};
unsigned char x2_uwamonoKeyUnusedByte = 0xff; /* no reader in this file */
short x2_uwamonoKeyEffectId = -1;
unsigned char x2_uwamonoKeyColorA[3] = {0xff, 0xff, 0xff};
unsigned char x2_uwamonoKeyColorB[3] = {0xff, 0xff, 0xff};
signed char x2_uwamonoMovingFlag = 0;
unsigned char x2_playerSlotSkipHeaderFlag = 0;

/* .data of this file, address order (0x2B7CF0-0x2B9CF8). */
CameraSlotBlock x2_cameraCfSlots = {0};

CameraSlotTable x2_cameraSlotTable = {{0}};

/* Pairs of 16-bit ids per word: a model id, then the two part models that go with it (see uwamonoAttachIdTable above).
 */
unsigned int x2_uwamonoAttachIdTable[UWAMONO_ATTACH_TABLE_WORDS] = {
    0x00010001, 0x00010006, 0x00010008, 0xFFFFFFFF, 0x00010009, 0x0001000D, 0x0001000E, 0xFFFFFFFF,
    0x0001000F, 0x00010014, 0xFFFFFFFF, 0xFFFFFFFF, 0x00010015, 0x0001001A, 0x00010032, 0x00010033,
    0x0001001B, 0x0001001F, 0x00010020, 0xFFFFFFFF, 0x00010022, 0x00010024, 0xFFFFFFFF, 0xFFFFFFFF,
    0x00010025, 0x00010029, 0x0001002A, 0x0001002B, 0x00014005, 0x00014005, 0x00014006, 0x00014007};

int x2_uwamonoKeyRangeTable[10 * 17] = {0x10001, 0x10006, 15, 16, 17, 0, 0, 0, 0x14005, 29, 9,  14, 49, 10, 15, 50, 306,
                                     0x10009, 0x1000d, 3,  4,  5,  0, 0, 0, 0x14005, 29, 9,  14, 49, 10, 15, 50, 304,
                                     0x1000f, 0x10014, 15, 16, 17, 0, 0, 0, 0x14005, 29, 9,  14, 49, 10, 15, 50, 303,
                                     0x10015, 0x1001a, 15, 16, 17, 0, 0, 0, 0x14005, 29, 9,  14, 49, 10, 15, 50, 305,
                                     0x1001b, 0x1001f, 15, 16, 17, 0, 0, 0, 0x14005, 29, 9,  14, 49, 10, 15, 50, 307,
                                     0x10022, 0x10024, 3,  4,  5,  0, 0, 0, 0x14005, 29, 9,  14, 49, 10, 15, 50, 301,
                                     0x10025, 0x10029, 15, 16, 17, 0, 0, 0, 0x14005, 29, 9,  14, 49, 10, 15, 50, 302,
                                     0x14002, 0x14002, 25, 26, 26, 0, 0, 0, 0x10023, 21, 14, 19, 19, 15, 20, 20, 401,
                                     0x14003, 0x14003, 25, 26, 26, 0, 0, 0, 0x10023, 19, 14, 19, 19, 15, 20, 20, 403,
                                     0x14005, 0x14005, 25, 26, 26, 0, 0, 0, 0x10023, 34, 14, 19, 19, 15, 20, 20, 402};

float x2_uwamonoSlopeFactorTable[4] = {0.5f, 1.0f, 2.0f, 3.0f};

unsigned char x2_uwamonoSlopeDirectionTable[16] = {0, 4, 2, 3, 0, 0, 1, 0, 6, 5, 0, 0, 7, 0, 0, 0};

MapCollisionObject x2_uwamonoProbeTemplate = {0};
