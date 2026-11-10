#ifndef INCLUDE_MAIN_MDL_H
#define INCLUDE_MAIN_MDL_H

#include "shared.h"

typedef struct MdlPart MdlPart;

/*
 * The start of the model draw record that ACT_modelDrawSub passes (it lies in
 * the actor's record). The fields are those that MDL_create,
 * MDL_partsSetVisible and MDL_draw read or write. The gaps keep the bytes the
 * original had between them. The record is longer than this in the original
 * and this type does not describe the rest.
 *
 * The record lives in memory only and holds real pointers. The offsets in the
 * comments are the original's, where a pointer had 4 bytes.
 */
typedef struct MdlHandle {
    void *entry;                      /* +0x00: the model file. MDL_draw passes it to nmlModelEntry */
    u32 visibleParts[4];              /* +0x04..+0x13: one bit for each part */
    unsigned char unmodeled_14[0x2c]; /* +0x14..+0x3f */
    int partCount;                    /* +0x40 */
    unsigned char unmodeled_44[0x10]; /* +0x44..+0x53 */
    const char *texture;              /* +0x54: MDL_draw passes it to nmlModelSetTexture */
    MdlPart *parts;                   /* +0x58: the part table. MDL_create clears it */
    unsigned char unmodeled_5c[4];    /* +0x5c..+0x5f */
    Vector4 copiedData[4];            /* +0x60..+0x9f: four slots, MDL_create writes three */
} MdlHandle;

/* Functions and data used by other translation units. */
void x1_MDL_setVisible(MdlHandle *model, int partIndex, int visible);
int x1_MDL_setGroupVisible(MdlHandle *model, int group, int visible);
int x1_MDL_setNameVisible(MdlHandle *model, const int *name, int visible);
/*
 * MDL_partsSetVisible: defined in this TU (src/main/mdl.c) and called by
 * MDL_draw.
 */
extern void x1_MDL_partsSetVisible(MdlHandle *model);

#endif /* INCLUDE_MAIN_MDL_H */
