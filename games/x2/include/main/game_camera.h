#ifndef INCLUDE_MAIN_GAME_CAMERA_H
#define INCLUDE_MAIN_GAME_CAMERA_H

#include "main/game_data.h"
#include "main/xenoActor.h"
#include "main/ytachi_test.h"
#include "shared.h"

/* Types used by the map object code (game_camera.c, runtime_*); the actor itself is struct XenoActor of
 * main/xenoActor.h. */

/* Bit of gameWork.camera.flags that cameraApplySlots sets when it starts a transition. */
#define CAMERA_FLAG_SLOTS_APPLIED 0x10

/* One 20-byte entry of cameraSlotTable: the signed key and sub-key cameraSlotFind matches. */
struct CameraKeyEntry {
    signed char key;           /* +0x00 */
    signed char sub;           /* +0x01 */
    unsigned char anchorReady; /* +0x02 */
    unsigned char unmodeled_03;
    struct CameraSlot slot; /* +0x04 */
};

/* The camera records of cameraCfSlots and the entries of cameraSlotTable. */
#define CAMERA_RECORD_COUNT 32
#define CAMERA_KEY_ENTRY_COUNT 32

/* One camera record of cameraCfSlots (0xD0 bytes in the original): GameCameraReset clears it, sets its surface group
 * to -1 and gives its range the defaults. */
struct CameraRecord {
    unsigned char cameraType; /* +0x00: the camera type, copied to gameWork.camera.cameraType */
    unsigned char flag01;     /* +0x01: cleared by GameCameraReset */
    signed char surfaceGroup; /* +0x02: the surface group, -1 after GameCameraReset */
    unsigned char unmodeled_03[0xD];
    struct CameraSlot slot;   /* +0x10: the slot settings of this record */
    struct CameraRange range; /* +0x20: the range cleared by cameraRangeSetDefaults */
    unsigned char unmodeled_90[0x40];
};

/* Functions of src/main/game_camera.c that other files call. */

void x2_cameraApplySlots(int slot_mask, int index_a, int index_b, int enable_flag);
void x2_cameraInit(void);
void x2_cameraApplyView(void);
void x2_mapObjectResourcesLoad(void);
void x2_GameCameraStateSave(void);
void x2_GameCameraStateRestore(void);
void x2_GameCameraReset(void);
void x2_GameCameraChangeID(int mode, int arg1, int arg2);
void x2_cameraSetIndex(int index);
/* An anchor index below 4096 selects uwamonoRecords[index].actor; a larger value is the actor's address itself
 * (CameraRange.anchorIndex). */
struct XenoActor *x2_cameraAnchorGet(Vector4 *out, int index, int subIndex);
struct XenoActor *x2_cameraApplyAnchorOffset(Vector4 *position, int anchorIndex, int anchorSubIndex,
                                             Vector4 *offset);
void x2_cameraApplyAllSlots(int unusedArg);
struct CameraKeyEntry *x2_cameraSlotFind(int key, int subKey);
void x2_GetCameraPos(Vector4 *position, Vector4 *offset, Vector4 *angles);
void x2_cameraAnglesBetween(Vector4 *angles, const Vector4 *from, const Vector4 *to);
void x2_cameraUpdateFrame(void);
void x2_resPlayerSlotsLoadModels(int modelId0, int modelId1, int modelId2);
void x2_uwamonoAttachPlayerParts(void);
void x2_uwamonoChangePlayerModel(int request);
void x2_uwamonoPlayerUpdate(void);
/* PORT: the player's own step for a picture at the part r of the logic frame (below 1): the move
 * that the logic frame made, made again from where the logic frame found the player with the stick
 * as it is now, and shown for the player and its parts (x2_XenoActorStepPlace). */
void x2_uwamonoPlayerStepShow(float r);
/* PORT: the pose check of the player (X2_STEP_POSE): at the start of logic frame logic, the step of
 * the logic frame before made again at the part reached with that logic frame's stick must be its
 * step to the bit. */
void x2_uwamonoPlayerStepAudit(unsigned long long logic, float reached);
int x2_uwamonoFindOverlapRecord(int owner, AlignedVector4 *point, float reachScale);
/* The record of uwamonoCurrentIndex (a UwamonoRecord), or 0 when there is none. */
void *x2_uwamonoCurrentRecord(void);

#endif /* INCLUDE_MAIN_GAME_CAMERA_H */
