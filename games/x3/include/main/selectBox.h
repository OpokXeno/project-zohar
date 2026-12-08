#ifndef INCLUDE_MAIN_SELECTBOX_H
#define INCLUDE_MAIN_SELECTBOX_H

typedef unsigned char u8;

typedef int s32;

typedef float f32;

/* Position block of an object: the origin (0x10/0x14) and the local and world coordinates (0x20-0x2C). */
struct ObjectPosition {
    u8 pad_00[0x10];
    f32 originX;
    f32 originY;
    u8 pad_18[0x8];
    f32 localX;
    f32 localY;
    f32 worldX;
    f32 worldY;
};

/* A selection box (the choice list of the Sel native). It is a draw list entry of kind 2, so its first two words and
 * its sort key place are those of a text step (TextStepHead). The text pointer replaces the 32-bit word of the
 * original, which held the address of the text. */
struct SelectBox {
    s32 boxFlags;  /* +0x00: bit 0 active, bit 1 fading in, bit 2 fading out */
    s32 drawKind;  /* +0x04: 2 */
    u8 unmodeled_08[0x8];
    f32 originX;   /* +0x10 */
    f32 originY;   /* +0x14 */
    u8 unmodeled_18[0x8];
    f32 posX;      /* +0x20 */
    f32 posY;      /* +0x24 */
    f32 posZ;      /* +0x28 */
    f32 posW;      /* +0x2C */
    u8 unmodeled_30[0x4];
    f32 scale;     /* +0x34 */
    f32 fadeLevel; /* +0x38 */
    s32 colorWord0; /* +0x3C */
    s32 colorWord1; /* +0x40 */
    char *text;    /* the text of the choices, one per line */
    signed char firstVisibleRow;
    signed char rowCount;
    signed char visibleRows;
    signed char cursorRow;
    f32 scroll;
    f32 scrollTarget;
    u8 unmodeled_tail[0xC];
};

void x3_selectBoxDrawEntry(void *drawEntry);

#endif /* INCLUDE_MAIN_SELECTBOX_H */
