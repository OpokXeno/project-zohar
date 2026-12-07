#include "common.h"

#include "main/buttonPicture.h"
#include "main/textStep.h"
#include "vu0_macro.h"
#include "x3_ui2d.h"

#include "main/xgl_matrix_stack.h"
/* A rotation as two float angles. */
typedef struct PointAngles {
    f32 angleX;
    f32 angleY;
} PointAngles;

void x3_pointRotateAtAngles(f32 *rotatedOffset, PointAngles *angles, f32 distance);

/* Places a point at distance and direction (angles) from basePosition: rotates the offset into a local vector, adds it
 * to the base position and stores the sum at outPosition. Not related to the button pictures. */
void x3_pointPlaceAtAngles(void *outPosition, void *basePosition, PointAngles *angles, f32 distance) {
    f32 rotatedOffset[4];

    x3_pointRotateAtAngles(&rotatedOffset[0], angles, distance);
    Vu0AddVector(outPosition, basePosition, rotatedOffset);
}


/* Rotates the point (0, 0, distance, 1) by angles->angleY and then by angles->angleX through the
 * matrix stack, and writes the transformed vector to rotatedOffset. */
void x3_pointRotateAtAngles(f32 *rotatedOffset, PointAngles *angles, f32 distance) {
    Vector4 point; /* a homogeneous point: x and y are zero, z is the input, w is 1 */

    point.z = distance;
    point.w = 1.0f;
    point.x = 0.0f;
    point.y = 0.0f;
    x3_xglMatrixStackUnit();
    x3_xglMatrixStackRotY(angles->angleY);
    x3_xglMatrixStackRotX(angles->angleX);
    x3_xglMatrixStackMulVector((Vector4 *)rotatedOffset, &point);
}

static ButtonPicture buttonPictureTable[BUTTON_PICTURE_COUNT];

/* Clears the whole button picture table, so every entry becomes free. */
void x3_buttonPictureTableInit(void) {
    memset(buttonPictureTable, 0, sizeof(buttonPictureTable));
}

/* Draws the button pictures of the text step owner whose text position lies between its window start and its cursor;
 * the fractions are multiplied by its width and height. Before the first picture the tests and the blend are set: the
 * alpha test never passes and a failing pixel still writes its red, green and blue (so the picture's alpha is left as
 * it was), the depth test always passes, and the blend is the normal one. */
void x3_buttonPictureAppendGifPackets(TextStep *owner) {
    f32 scaledOffset[2];
    ButtonPicture *picture;
    s32 pictureIndex;
    s32 needsHeader;

    needsHeader = 1;
    picture = buttonPictureTable;
    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++, picture++) {
        if (picture->key != owner) {
            continue;
        }
        if (picture->textPosition < owner->windowStart) {
            continue;
        }
        if (owner->cursor < picture->textPosition) {
            continue;
        }
        scaledOffset[0] = picture->placementOffset[0] * owner->offsetX;
        scaledOffset[1] = picture->placementOffset[1] * owner->offsetY;
        if (needsHeader) {
            x3_ui2d_test(1, 0, 0, 3, 0, 0, 1, 1);
            x3_ui2d_blend(0, 1, 0, 1, 0);
            needsHeader = 0;
        }
        x3_buttonPictureDraw(scaledOffset, picture->buttonNumber);
    }
}

/* Stores a new button picture (textPosition, buttonNumber, key and placement offset) in the first free entry;
 * does nothing when the table is full. */
void x3_buttonPictureAdd(const char *textPosition, s32 buttonNumber, TextStep *key, const f32 *placementOffset) {
    ButtonPicture *freePicture;

    freePicture = x3_buttonPictureFindFree();
    if (freePicture != 0) {
        freePicture->buttonNumber = buttonNumber;
        freePicture->key = key;
        freePicture->textPosition = textPosition;
        freePicture->placementOffset[0] = placementOffset[0];
        freePicture->placementOffset[1] = placementOffset[1];
    }
}

/* Clears every table entry whose key equals key. */
void x3_buttonPictureClearWindow(TextStep *key) {
    int pictureIndex;

    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++) {
        if (buttonPictureTable[pictureIndex].key == key) {
            memset(&buttonPictureTable[pictureIndex], 0, sizeof(ButtonPicture));
        }
    }
}

/* Number of free button pictures: BUTTON_PICTURE_COUNT minus the entries that have a key. */
s32 x3_buttonPictureCountFree(void) {
    s32 usedCount;
    s32 pictureIndex;
    ButtonPicture *picture;

    usedCount = 0;
    picture = buttonPictureTable;
    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++) {
        TextStep *entryKey = picture->key;

        picture += 1;
        if (entryKey != 0) {
            usedCount = usedCount + 1;
        }
    }
    return BUTTON_PICTURE_COUNT - usedCount;
}

/* First free button picture (no key), or 0 when the table is full. */
ButtonPicture *x3_buttonPictureFindFree(void) {
    s32 pictureIndex;
    ButtonPicture *picture;

    picture = buttonPictureTable;
    for (pictureIndex = 0; pictureIndex < BUTTON_PICTURE_COUNT; pictureIndex++) {
        if (picture->key == 0) {
            return picture;
        }
        picture++;
    }
    return 0;
}
