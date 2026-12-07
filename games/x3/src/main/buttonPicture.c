#include "common.h"

typedef int s32;

typedef float f32;

typedef signed char s8;

/* Number of entries in the button picture table gButtonPictureTable. */
#define BUTTON_PICTURE_COUNT 20

typedef struct {
    unsigned char placementBytes[8];
} PicturePlacementBytes;

/* One button picture entry (a button name in the text replaced by a picture), 0x20 bytes, in the table at
 * gButtonPictureTable (BUTTON_PICTURE_COUNT entries). */
struct ButtonPicture {
    s32 key;         /* +0x00: the text step the picture belongs to, 0 when the entry is free */
    s8 buttonNumber; /* +0x04: the button number (picture index 0 to 7) */
    unsigned char unk_05[0x3];
    s32 textPosition; /* +0x08: position of the tag in the text (a pointer value, not a frame count) */
    unsigned char unk_0C[0x4];
    PicturePlacementBytes placementOffset; /* +0x10: x and y as a fraction of the window width and height */
    unsigned char unk_18[0x8];
};

/* A rotation as two float angles: angleX at +0x00, angleY at +0x04. */
typedef struct PointAngles {
    f32 angleX;
    f32 angleY;
} PointAngles;

void x3_pointRotateAtAngles(f32 *rotatedOffset, PointAngles *angles, f32 distance);

/* Places a point at distance and direction (angles) from basePosition: rotates the offset into a local vector, adds it
 * to the base position with VU0 vadd and stores the sum at outPosition. Not related to the button pictures. */
void x3_pointPlaceAtAngles(void *outPosition, void *basePosition, PointAngles *angles, f32 distance) {
    f32 rotatedOffset[4];

    x3_pointRotateAtAngles(&rotatedOffset[0], angles, distance);
    __asm__ __volatile__("lqc2 vf20, 0(%0)" : : "r"(basePosition) : "memory");
    __asm__ __volatile__("lqc2 vf21, 0(%0)" : : "r"(rotatedOffset) : "memory");
    __asm__ __volatile__("vadd.xyzw vf20, vf20, vf21" : : : "memory");
    __asm__ __volatile__("sqc2 vf20, 0(%0)" : : "r"(outPosition) : "memory");
}

s32 x3_xglMatrixStackMulVector();
s32 x3_xglMatrixStackRotX(f32);
s32 x3_xglMatrixStackRotY(f32);
s32 x3_xglMatrixStackUnit();

/* A homogeneous point: x and y are zero, z is the input, w is 1. */
struct HomogeneousPoint {
    /* 0x00 */ s32 x;
    /* 0x04 */ s32 y;
    /* 0x08 */ f32 z;
    /* 0x0C */ f32 w;
};

/* Rotates the point (0, 0, distance, 1) by angles->angleY and then by angles->angleX through the
 * matrix stack, and writes the transformed vector to rotatedOffset. */
void x3_pointRotateAtAngles(f32 *rotatedOffset, PointAngles *angles, f32 distance) {
    struct HomogeneousPoint point;

    point.z = distance;
    point.w = 1.0f;
    point.x = 0;
    point.y = 0;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(angles->angleY);
    x3_xglMatrixStackRotX(angles->angleX);
    x3_xglMatrixStackMulVector(rotatedOffset, &point.x);
}

extern struct ButtonPicture x3_gButtonPictureTable[BUTTON_PICTURE_COUNT];

/* Clears the whole button picture table, so every entry becomes free. */
void x3_buttonPictureTableInit(void) {
    memset(x3_gButtonPictureTable, 0, sizeof(x3_gButtonPictureTable));
}

typedef struct TextStepView {
    unsigned char unmodeled_00[0x10];
    f32 windowWidth;  /* +0x10 */
    f32 windowHeight; /* +0x14 */
    unsigned char unmodeled_18[0x38];
    unsigned int pageStart;      /* +0x50 */
    unsigned int cursorPosition; /* +0x54 */
} TextStepView;

typedef struct PicturePlacement {
    f32 x;
    f32 y;
} PicturePlacement;

typedef union GifRecord {
    struct {
        x3_u64 gifData;
        x3_u64 gifRegister;
    } gifRegisterWrite;
} GifRecord;

void x3_buttonPictureDraw(GifRecord *records, s32 *count, f32 *offset, s32 buttonNumber);

/* Appends GIF packets for the button pictures of the text step owner whose text position lies between its page start
 * and its cursor (+0x50, +0x54); the fractions are multiplied by its width and height (+0x10, +0x14). The first match
 * writes a TEST_1 and an ALPHA_1 header; each match then goes through buttonPictureDraw. */
void x3_buttonPictureAppendGifPackets(GifRecord *gifPackets, s32 *gifPacketCount, TextStepView *owner) {
    f32 scaledOffset[2];
    struct ButtonPicture *picture;
    s32 pictureIndex;
    s32 needsHeader;

    needsHeader = 1;
    picture = x3_gButtonPictureTable;
    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++, picture++) {
        if (picture->key != (s32)owner) {
            continue;
        }
        if (picture->textPosition < owner->pageStart) {
            continue;
        }
        if (owner->cursorPosition < picture->textPosition) {
            continue;
        }
        scaledOffset[0] = ((PicturePlacement *)&picture->placementOffset)->x * owner->windowWidth;
        scaledOffset[1] = ((PicturePlacement *)&picture->placementOffset)->y * owner->windowHeight;
        if (needsHeader) {
            gifPackets[*gifPacketCount].gifRegisterWrite.gifRegister = 0x47; /* GS_TEST_1 */
            gifPackets[*gifPacketCount].gifRegisterWrite.gifData = 0x33001;
            *gifPacketCount = *gifPacketCount + 1;
            gifPackets[*gifPacketCount].gifRegisterWrite.gifRegister = 0x42; /* GS_ALPHA_1 */
            gifPackets[*gifPacketCount].gifRegisterWrite.gifData = 0x44;
            *gifPacketCount = *gifPacketCount + 1;
            needsHeader = 0;
        }
        x3_buttonPictureDraw(gifPackets, gifPacketCount, scaledOffset, picture->buttonNumber);
    }
}

void *x3_buttonPictureFindFree();

/* Stores a new button picture (textPosition, buttonNumber, key and placement offset) in the first free entry;
 * does nothing when the table is full. */
void x3_buttonPictureAdd(s32 textPosition, s32 buttonNumber, s32 key, PicturePlacementBytes *placementOffset) {
    struct ButtonPicture *freePicture;

    freePicture = x3_buttonPictureFindFree();
    if (freePicture != 0) {
        freePicture->buttonNumber = buttonNumber;
        freePicture->key = key;
        freePicture->textPosition = textPosition;
        freePicture->placementOffset = *placementOffset;
    }
}

/* Clears every table entry whose key equals key. */
void x3_buttonPictureClearWindow(int key) {
    int pictureIndex;

    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++) {
        if (x3_gButtonPictureTable[pictureIndex].key == key) {
            memset(&x3_gButtonPictureTable[pictureIndex], 0, sizeof(struct ButtonPicture));
        }
    }
}

/* Number of free button pictures: BUTTON_PICTURE_COUNT minus the entries whose key is nonzero. */
s32 x3_buttonPictureCountFree(void) {
    s32 entryKey;
    s32 usedCount;
    s32 pictureIndex;
    struct ButtonPicture *picture;

    usedCount = 0;
    picture = x3_gButtonPictureTable;
    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++) {
        entryKey = picture->key;
        picture += 1;
        if (entryKey != 0) {
            usedCount = usedCount + 1;
        }
    }
    return BUTTON_PICTURE_COUNT - usedCount;
}

/* First free button picture (key 0), or 0 when the table is full. X2 homolog buttonPictureFindFree (text_tag.c). */
void *x3_buttonPictureFindFree(void) {
    s32 pictureIndex;
    struct ButtonPicture *picture;

    picture = x3_gButtonPictureTable;
    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++) {
        if (picture->key == 0) {
            return picture;
        }
        picture++;
    }
    return 0;
}

/* .bss: the button picture table, read by the asm functions too, so it stays a global. */
struct ButtonPicture x3_gButtonPictureTable[BUTTON_PICTURE_COUNT];
