#ifndef INCLUDE_MAIN_BUTTONPICTURE_H
#define INCLUDE_MAIN_BUTTONPICTURE_H

#include "shared.h"

struct TextStep;

/* Number of entries in the button picture table. */
#define BUTTON_PICTURE_COUNT 20

/* One button picture: a button tag of a text step's text drawn as a picture of the button. */
typedef struct ButtonPicture {
    struct TextStep *key;     /* the text step the picture belongs to, null when the entry is free */
    s8 buttonNumber;          /* the picture index, 0 to 7 */
    const char *textPosition; /* the place of the tag in the text */
    f32 placementOffset[2];   /* x and y as a fraction of the window width and height */
} ButtonPicture;

void x3_buttonPictureTableInit(void);
/* Draws the pictures of a text step whose tags lie between its window start and its cursor. */
void x3_buttonPictureAppendGifPackets(struct TextStep *owner);
void x3_buttonPictureAdd(const char *textPosition, s32 buttonNumber, struct TextStep *key, const f32 *placementOffset);
void x3_buttonPictureClearWindow(struct TextStep *key);
s32 x3_buttonPictureCountFree(void);
ButtonPicture *x3_buttonPictureFindFree(void);

/* Draws one button picture of the menu atlas at a place in pixels inside the window (windowFrame.c), with the 2D
 * state the caller set (x3_ui2d.h). */
void x3_buttonPictureDraw(const f32 *position, s32 buttonNumber);

#endif /* INCLUDE_MAIN_BUTTONPICTURE_H */
