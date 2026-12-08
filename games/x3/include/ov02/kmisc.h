/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_OV02_KMISC_H
#define INCLUDE_OV02_KMISC_H

/* The key interpolation record of ov02/kmisc (BattleActor.vectorRows). */

#include "shared.h"

/* 0x30 bytes, cleared whole by vectorRowsZero. */
typedef struct VectorRows {
    Vector4 current; /* +0x00: starts as a copy of the initial vector */
    void *keys;      /* +0x10 */
    int keyCount;    /* +0x14 */
    float unk_18;    /* +0x18: cleared by vectorRowsInit */
    float scale;     /* +0x1C */
    int unk_20;      /* +0x20: set to 1 by vectorRowsInit */
    unsigned char unk_24[0x30 - 0x24];
} VectorRows;

/* One 8-byte entry of a key table. */
typedef struct ScalarKey {
    float time;
    float value;
} ScalarKey;

/* Catmull-Rom interpolation of the key values at time. Returns 0 when there is no segment. */
int x3_scalarKeysInterpolate(const ScalarKey *keys, int keyCount, float *valueOut, float time);
float x3_xglCameraGetFrameStep(void);
void x3_vectorRowsZero(VectorRows *rows);
void x3_vectorRowsInit(VectorRows *rows, void *keys, int keyCount, const Vector4 *initial, float scale);

/* Writes "directory\\file" into nameBuffer, cut to nameBufferSize. */
char *x3_formatCopyName(char *nameBuffer, s32 nameBufferSize, const char *directory, const char *file);

#endif
