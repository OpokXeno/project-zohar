/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_MOVESCRIPT_H
#define INCLUDE_OV02_MOVESCRIPT_H

/* The move scripts of ov02/movescript, the original's movescript.euc.c (also driven by tu074, tu075 and tu078). Member
 * names starting with p or n and "MVS" are those of its asserts. */

#include "shared.h"

/* The move script motions, in the order of gMoveScriptMotionNames. */
typedef enum MoveScriptMotion {
    MVS_MOTION_STAND,
    MVS_MOTION_FRONT,
    MVS_MOTION_BACK,
    MVS_MOTION_RIGHT,
    MVS_MOTION_LEFT,
    MVS_MOTION_UP,
    MVS_MOTION_DOWN,
    MVS_MOTION_ATTACKEND,
    MVS_MOTION_COUNT
} MoveScriptMotion;

/* The height difference of the two ends of a move, as moveScriptDiffHeightGet returns it. */
#define MVS_DIFFHEIGHT_DOWN (-1)
#define MVS_DIFFHEIGHT_NONE 0
#define MVS_DIFFHEIGHT_UP 1

/* One move script (0xC bytes). Positions, directions and motions are keys in the file's three key tables. */
typedef struct MoveScript {
    unsigned char nTotalFrame;        /* +0x00 */
    unsigned char attackEndFrame;     /* +0x01: 0 when the script has none */
    unsigned char baseDistance;       /* +0x02: moveScriptSetRange divides MoveScriptParam.distance by it */
    unsigned char positionKeyCount;   /* +0x03 */
    unsigned char directionKeyCount;  /* +0x04 */
    unsigned char motionKeyCount;     /* +0x05 */
    unsigned short positionKeyIndex;  /* +0x06 */
    unsigned short directionKeyIndex; /* +0x08 */
    unsigned short motionKeyIndex;    /* +0x0A */
} MoveScript;

/* The 0x18-byte parameter block (pParam) moveScriptParamInit fills; tu078 builds one on the stack and hands it to
 * moveScriptStart. */
typedef struct MoveScriptParam {
    int baseBlockId;           /* 0x00: moveScriptBufferGet; moveScriptStart asserts it as pHeader */
    int selectFlags;           /* 0x04: moveScriptStart's script choice tests bits 1..3 */
    int category;              /* 0x08: -1..10 */
    const Vector4 *pPos;       /* 0x0C */
    const Vector4 *pTargetPos; /* 0x10 */
    float distance;            /* 0x14 */
} MoveScriptParam;

/* MoveScriptParam.selectFlags: bit 0 is set for an odd current unit; these two follow RoboAttackSeq.moveSelectBit1 and
 * RoboAttackSeq.moveSelectBit3; the bits are named by number because their effect on the script choice is unknown. */
#define MVS_SELECT_BIT_1 0x2
#define MVS_SELECT_BIT_3 0x8

/* One move script player (pPl), 0x130 bytes. */
typedef struct MoveScriptPlayer {
    Vector4 position;       /* 0x00: copy of *pParam->pPos */
    Vector4 targetPosition; /* 0x10: copy of *pParam->pTargetPos */
    Vector4 lookRotation;   /* 0x20: from position to targetPosition */
    Matrix4 lookMatrix;     /* 0x30: the matrix of position and lookRotation.y */
    Matrix4 inverseMatrix;  /* 0x70 */
    Vector4 vectors[4];     /* 0xB0: copies of gDefaultSpringOffset until moveScriptUpdateVectors */
    float mirrorSign; /* 0xF0: when negative, moveScriptMotionAtFrameGet exchanges motions 4 and 5 (mirrored move) */
    unsigned char unmodeled_F4[0x100 - 0xF4];
    float scriptWeight;              /* 0x100: cleared by moveScriptSetRange */
    MoveScript *pScripts;            /* 0x104: first script of the base block, set by blockResolveFourOffsets */
    signed char *positionKeys;       /* 0x108 */
    signed char *directionKeys;      /* 0x10C */
    const unsigned char *motionKeys; /* 0x110: MoveScript.motionKeyCount (frame, motion) byte pairs */
    const MoveScript *pMVS;          /* 0x114 */
    int category;                    /* 0x118: the category of the chosen script */
    int scriptIndex;                 /* 0x11C: index of the chosen script within its category */
    float currentFrame;              /* 0x120 */
    int motion;                      /* 0x124: MoveScriptMotion */
    int attackEnded;                 /* 0x128 */
    int enabled;                     /* 0x12C: moveScriptIsEnable (the assert's MVSIsEnable) */
} MoveScriptPlayer;

int x3_moveScriptClampHeight(Vector4 *position);
int x3_moveScriptCategoryGet(unsigned int bit);
void x3_moveScriptParamInit(MoveScriptParam *pParam, int category, int selectFlags, const Vector4 *pPos,
                         const Vector4 *pTargetPos, float distance);
void x3_moveScriptPlayerReset(MoveScriptPlayer *pPl);
int x3_moveScriptStart(MoveScriptPlayer *pPl, const MoveScriptParam *pParam);
void x3_moveScriptAdvance(MoveScriptPlayer *pPl, float frames);
int x3_moveScriptIsEnable(MoveScriptPlayer *pPl);
int x3_moveScriptIsFinished(MoveScriptPlayer *pPl);
int x3_moveScriptIsAttackEnded(MoveScriptPlayer *pPl);
void x3_moveScriptUpdateVectors(MoveScriptPlayer *pPl, const Vector4 *position, const Vector4 *rotation,
                             const Vector4 *targetPosition);
int x3_moveScriptDiffHeightGet(float difference);
int x3_moveScriptPositionFromKeys(MoveScriptPlayer *pPl, Vector4 *out);
int x3_moveScriptRotationFromKeys(MoveScriptPlayer *pPl, Vector4 *out);
int x3_moveScriptChooseMotion(MoveScriptPlayer *pPl, int *motionIndex);

#endif /* INCLUDE_OV02_MOVESCRIPT_H */
