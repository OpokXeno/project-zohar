#include "common.h"
#include "main/menuPad.h"
typedef int s32;
typedef unsigned char u8;
typedef signed char s8;
typedef short s16;
typedef unsigned short u16;
#include "main/xgl_pad.h"
#include "main/sceneStateBlock.h"
#include "main/memPool.h"
#include "main/xglCdReadQueue.h"
#include "main/xgl_jpeg.h"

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

/* Reads CD record recordPath into a 0x6E72-byte pool jpegBuffer and JPEG-decodes it into decodeDestination. Returns the
 * read result, or 0 when the pool allocation, the decodeDestination or the record read fails. Port: the original kept the
 * request as words of a stack array and gave the record as a number in the path word, the request and the decode control
 * are typed records now. */
s32 x3_xglJpegLoadRecord(void *decodeDestination, const char *recordPath) {
    CdFileRequest request;
    JpegDecodeControl decodeControl;
    void *jpegBuffer;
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
    x3_xglCdFileRequestClear(&request);
    request.path = recordPath;
    request.fileBuffer = jpegBuffer;
    request.callback = 0;
    request.channel = 0;
    cdPrepareResult = x3_xglCdReadRecordPrepare(&request);
    x3_xglCdWaitQueueDrain(0, 0, 0);
    if (cdPrepareResult == 0) {
        x3_memPoolFree(jpegBuffer);
        return 0;
    }
    memset(&decodeControl, 0, sizeof(decodeControl));
    decodeControl.jpegBytes = jpegBuffer;
    decodeControl.decodedBuffer = decodeDestination;
    x3_xglJpegDecode(&decodeControl);
    return cdPrepareResult;
}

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