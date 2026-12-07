#include "common.h"
typedef int s32;
typedef unsigned char u8;
typedef signed char s8;
typedef short s16;
typedef unsigned short u16;
#include "main/xgl_pad.h"
#include "main/sceneStateBlock.h"

/* Slides planeGroup->y toward labelY by scale, from whichever side it starts; on arrival it snaps to labelY and
 * stops (scale 0). Returns 1 once it has arrived. */
s32 x3_planeGroupSlideToLabelY(PlaneGroup *planeGroup) {
    s32 arrived = 0;

    if (0.0f < planeGroup->scale) {
        f32 labelY = planeGroup->labelY;

        if (planeGroup->y < labelY) {
            planeGroup->y += planeGroup->scale;
        } else {
            planeGroup->y = labelY;
            planeGroup->scale = 0.0f;
            arrived = 1;
        }
    } else {
        f32 labelY = planeGroup->labelY;

        if (labelY < planeGroup->y) {
            planeGroup->y += planeGroup->scale;
        } else {
            planeGroup->y = labelY;
            planeGroup->scale = 0.0f;
            arrived = 1;
        }
    }
    return arrived;
}

extern void x3_xglCdFileRequestClear(s32 *request);
extern s32 x3_xglCdReadRecordPrepare(s32 *request);
extern void x3_xglCdWaitQueueDrain(s32 a, s32 b, s32 c);
extern s32 x3_memPoolAlloc(s32 size);
extern void x3_memPoolFree(s32 block);
extern void x3_xglJpegDecode(s32 *request);

/* Reads CD record cdRecordId into a 0x6E72-byte pool jpegBuffer and JPEG-decodes it into decodeDestination. Returns the
 * read result, or 0 when the pool allocation, the decodeDestination or the record read fails. */
s32 x3_xglJpegLoadRecord(s32 decodeDestination, s32 cdRecordId) {
    s32 jpegRequestWords[40];
    s32 jpegBuffer;
    s32 cdPrepareResult;

    jpegBuffer = x3_memPoolAlloc(0x6E72);
    if (jpegBuffer == 0) {
        x3_memPoolFree(0);
        return 0;
    }
    if (decodeDestination == 0) {
        x3_memPoolFree(jpegBuffer);
        return 0;
    }
    x3_xglCdFileRequestClear(&jpegRequestWords[8]);
    jpegRequestWords[9] = cdRecordId;
    jpegRequestWords[10] = jpegBuffer;
    jpegRequestWords[11] = 0;
    jpegRequestWords[8] = 0;
    cdPrepareResult = x3_xglCdReadRecordPrepare(&jpegRequestWords[8]);
    x3_xglCdWaitQueueDrain(0, 0, 0);
    if (cdPrepareResult == 0) {
        x3_memPoolFree(jpegBuffer);
        return 0;
    }
    memset(jpegRequestWords, 0, 0x20);
    jpegRequestWords[0] = jpegBuffer;
    jpegRequestWords[1] = decodeDestination;
    x3_xglJpegDecode(jpegRequestWords);
    return cdPrepareResult;
}

/* Menu pad snapshot at gMenuPad (pad 0, masked once per frame); the word at +0x04 is the repeated-buttons word. */
typedef struct MenuPad {
    u16 directionHeld;            /* +0x00 */
    u16 directionPressed;         /* +0x02 */
    u16 repeated;                 /* +0x04 */
    u16 previousDirectionPressed; /* +0x06 */
    u16 groupPressed;             /* +0x08 */
    u16 groupRepeated;            /* +0x0A */
    s8 rightStickX;               /* +0x0C */
    s8 rightStickY;               /* +0x0D */
    s8 leftStickX;                /* +0x0E */
    s8 leftStickY;                /* +0x0F */
} MenuPad;

extern MenuPad x3_gMenuPad[];

/* Returns the address of gMenuPad[0], the menu pad snapshot of pad 0. */
MenuPad *x3_menuPadGet(void) {
    return x3_gMenuPad;
}

/* Pad input mask applied to the five button words; -1 (reset) lets every bit through. */
static s16 sMenuPadMask;

/* Clears the menu pad snapshot gMenuPad[0] (sticks, held, pressed and repeated words) and sets sMenuPadMask (the pad
 * mask) to -1 so every button bit passes. */
void x3_menuPadReset(void) {
    sMenuPadMask = -1;
    x3_gMenuPad[0].leftStickY = 0;
    x3_gMenuPad[0].leftStickX = 0;
    x3_gMenuPad[0].rightStickY = 0;
    x3_gMenuPad[0].rightStickX = 0;
    x3_gMenuPad[0].previousDirectionPressed = 0;
    x3_gMenuPad[0].repeated = 0;
    x3_gMenuPad[0].directionPressed = 0;
    x3_gMenuPad[0].directionHeld = 0;
}

extern PadRecord x3_PadData[];

/* Copies pad 0 into the menu pad snapshot: the five button words masked by sMenuPadMask, the previous frame's pressed
 * word kept in previousDirectionPressed, and the stick values. */
void x3_menuPadUpdate(void) {
    u16 padMask = sMenuPadMask;
    u8 rightStickX = x3_PadData[0].rightX;
    u16 heldBits = x3_PadData[0].directionHeld & padMask;
    u16 pressedBits = x3_PadData[0].directionPressed & padMask;
    u16 repeatedBits = x3_PadData[0].directionRepeated & padMask;
    u16 groupPressedBits = x3_PadData[0].groupPressed & padMask;
    u16 groupRepeatedBits = x3_PadData[0].groupRepeated & padMask;
    u16 previousPressedBits = x3_gMenuPad[0].directionPressed;
    u8 leftStickX = x3_PadData[0].leftX;
    u8 rightStickY = x3_PadData[0].rightY;
    u8 leftStickY = x3_PadData[0].leftY;

    x3_gMenuPad[0].leftStickY = leftStickY;
    x3_gMenuPad[0].directionHeld = heldBits;
    x3_gMenuPad[0].directionPressed = pressedBits;
    x3_gMenuPad[0].repeated = repeatedBits;
    x3_gMenuPad[0].groupPressed = groupPressedBits;
    x3_gMenuPad[0].groupRepeated = groupRepeatedBits;
    x3_gMenuPad[0].rightStickX = rightStickX;
    x3_gMenuPad[0].rightStickY = rightStickY;
    x3_gMenuPad[0].leftStickX = leftStickX;
    x3_gMenuPad[0].previousDirectionPressed = previousPressedBits;
}

/* 1 when any bit of mask is in the held direction word (+0x00) of gMenuPad[0]. */
s32 x3_menuPadHeldTest(s32 mask) {
    return (x3_gMenuPad[0].directionHeld & mask) != 0;
}

/* 1 when any bit of mask is in the pressed direction word (+0x02) of gMenuPad[0]. */
s32 x3_menuPadPressedTest(s32 mask) {
    return (x3_gMenuPad[0].directionPressed & mask) != 0;
}

/* 1 when any bit of mask is in the repeated word (+0x04) of gMenuPad[0] (pressed or auto-repeating buttons). */
s32 x3_menuPadRepeatedTest(s32 mask) {
    return (x3_gMenuPad[0].repeated & mask) != 0;
}

/* Returns 1 when none of the buttons 0xF00F (direction keys and shoulder buttons) are held and a button of mask is
 * pressed. */
s32 x3_padCirclePressedAlone(s32 mask) {
    if ((x3_PadData[0].directionHeld & 0xF00F) == 0) {
        if ((x3_PadData[0].directionPressed & mask) != 0) {
            return 1;
        }
    }
    return 0;
}

MenuPad x3_gMenuPad[3];
