#include "common.h"
#include "main/fontWidth.h"
#include "main/systemMessageTable.h"
#include "main/fontQueue.h"
#include "main/xglFontDraw.h"
#include "main/xglFontEscape.h"
#include "main/xglCdReadQueue.h"
#include "main/xgl_font.h"
#include "main/padStatus.h"
#include "main/memPool.h"
#include "main/xc_decode.h"

extern void *x3_gControllerPictureBuffer;
extern s8 x3_gControllerPictureState;
s32 x3_completionRequestStart(void *buffer, s32 key, s32 doneFlag);
/* The completion flag of the controller picture load (the original's third argument of the request). */
#define CONTROLLER_PICTURE_DONE_FLAG 0x1000
/* The file key of mnu\ctrl.xtx. */
#define CONTROLLER_PICTURE_KEY 0x09010005
void x3_fontQueueOutline(u16 startX, u16 startY, u16 endX, u16 endY);
s32 x3_completionFlagsTest(s32 mask);

/* Starts the background load of the controller picture (key 0x09010005, mnu\ctrl.xtx; not a file-library function) when
 * none is pending: xcKeyBuildFilePath writes the file name for that key into path, the aligned size of the file
 * is read from it, a buffer is allocated from the memory pool and the read is requested; state 1 means the request is
 * in flight. */
void x3_controllerPictureLoadStart(void) {
    char path[0x80];
    s32 alignedSize;
    void *preloadBuffer;

    if ((x3_gControllerPictureState <= 0) && (x3_xcKeyBuildFilePath(path, CONTROLLER_PICTURE_KEY) != 0)) {
        alignedSize = x3_xglCdGetAlignedFileSize(path);
        if (alignedSize >= 0) {
            preloadBuffer = x3_memPoolAlloc(alignedSize);
            x3_gControllerPictureBuffer = preloadBuffer;
            if ((preloadBuffer != 0) &&
                (x3_completionRequestStart(preloadBuffer, CONTROLLER_PICTURE_KEY, CONTROLLER_PICTURE_DONE_FLAG) != 0)) {
                x3_gControllerPictureState = 1;
            }
        }
    }
}

/* Ends the controller picture load: while it is in flight (state 1) waits for its completion flag to clear, frees the
 * buffer and sets the state to 0. */
void x3_controllerPictureLoadRelease(void) {
    if (x3_gControllerPictureState == 1) {
        while (x3_completionFlagsTest(CONTROLLER_PICTURE_DONE_FLAG) != 0) {
            /* A loop of logic frames on the menu frame step. */
            x3_menuFrameStep();
        }
    }
    if (x3_gControllerPictureBuffer != 0) {
        x3_memPoolFree(x3_gControllerPictureBuffer);
        x3_gControllerPictureBuffer = 0;
    }
    x3_gControllerPictureState = 0;
}

/* Controller picture poll: while the load is in flight (state 1) and its completion flag is still set this returns 0;
 * once the flag clears it moves the state to 2 and returns 1. Any other state returns whether the preload is done
 * (state 2 or more). */
s32 x3_controllerPictureLoadPoll(void) {
    if (x3_gControllerPictureState == 1) {
        if (x3_completionFlagsTest(CONTROLLER_PICTURE_DONE_FLAG) == 0) {
            x3_gControllerPictureState = 2;
            return 1;
        }
        return 0;
    }
    return x3_gControllerPictureState >= 2;
}

/* Draws an L-shaped corner: a horizontal line along startY from startX to endX, then a vertical line at endX down to
 * endY; the corner is (endX, startY). Coordinates are masked to 16 bits. */
void x3_xglDrawCornerLines(s32 startX, s32 startY, s32 endX, s32 endY) {
    s32 cornerY;
    s32 cornerX;
    s32 bottomY;

    cornerY = startY & 0xFFFF;
    cornerX = endX & 0xFFFF;
    bottomY = endY & 0xFFFF;
    x3_fontQueueOutline(startX & 0xFFFF, cornerY, cornerX, cornerY);
    x3_fontQueueOutline(cornerX, cornerY, cornerX, bottomY);
}

/* Draws one controller guide card at origin: the title (and the icon, when there is one) above the subtitle line. The
 * card is a 1952 x 752 box, and its text is centred from the measured width of each string. */
void x3_controllerCardDraw(ScreenPoint *origin, const char *title, const char *subtitle, s32 buttonMask) {
    FontRect box;
    s32 textWidth;
    s32 textX;

    box.left = origin->x;
    box.top = origin->y;
    box.right = origin->x + 1952;
    box.bottom = origin->y + 752;
    x3_fontQueueColorState(0x73221E1D);
    x3_xglFontDrawBoxBlend(&box, 2, 0, 0);
    x3_fontQueueColorState(0x733A2827);
    x3_fontQueueSprite((origin->x + 48) & 0xFFFF, (origin->y + 64) & 0xFFFF, (origin->x + 1920) & 0xFFFF,
                    (origin->y + 352) & 0xFFFF);
    x3_xglFontPrintTitle();
    x3_xglFontPrintScaleEscape(14);
    x3_xglFontPrintShadowEffect(0, 0, 0);
    x3_xglFontSetColor(52, 89, 84);
    if (title != 0) {
        textWidth = x3_xglFontGetFormattedWidth(title);
        textX = ((origin->x - 28664) >> 4) - ((textWidth * 7) >> 4);
        x3_xglFontPrintIndexed(textX + 61, ((origin->y - 29176) >> 4) + 2, title);
        if (buttonMask != 0) {
            x3_fontQueueColorState(0x80808080);
            x3_xglFontQueueFlaggedRow(((textX << 4) + 29352) & 0xFFF8, (origin->y + 80) & 0xFFFF, buttonMask);
        }
    }
    x3_xglFontSetColor(98, 98, 98);
    if (subtitle != 0) {
        textWidth = x3_xglFontGetFormattedWidth(subtitle);
        x3_xglFontPrintIndexed(((origin->x - 28664) >> 4) - ((textWidth * 7) >> 4) + 61, ((origin->y - 29176) >> 4) + 23,
                            subtitle);
    }
}

/* Controller guide screen (not a loading screen): draws the controller picture (when loaded), its frame and eight
 * corner leader lines, then eleven captioned cards whose texts come from messageTextGet (titles 0x172-0x179, the last
 * four with a face button mask as icon). Nothing is drawn unless the picture is loaded or the font fades in. */
void x3_controllerScreenDraw(void) {
    GlyphRect frame;
    ScreenPoint pos;
    void *image;

    if (x3_gControllerPictureState != 2 && x3_xglFontGetAlphaScale() == 0) {
        return;
    }
    image = x3_gControllerPictureBuffer;
    x3_xglFontFlush();
    if (image != 0) {
        x3_xglFontQueueTextureBind((u8 *)image);
    }
    x3_fontQueueDepthTest(0);
    x3_xglFontDepthIndexAdd(2);
    x3_fontQueueColorState(0x80808080);
    frame.screenX = 0x78A8;
    frame.screenY = 0x7A18;
    frame.texU = 0;
    frame.texV = 0;
    frame.width = 0x1000;
    frame.height = 0xBB0;
    frame.clutOffset = 0x308;
    frame.unmodeled_E = 0;
    x3_xglFontQueueGlyphRect(&frame);
    x3_xglFontBindAtlas();
    x3_fontQueueDepthTest(1);
    x3_fontQueueColorState(0x80EC9B9A);
    x3_xglDrawCornerLines(0x7898, 0x7778, 0x7C38, 0x7B08);
    x3_xglDrawCornerLines(0x7898, 0x7A68, 0x7B88, 0x7BD8);
    x3_xglDrawCornerLines(0x7898, 0x8048, 0x7BD8, 0x7FB8);
    x3_xglDrawCornerLines(0x7898, 0x8628, 0x7DC8, 0x81E8);
    x3_xglDrawCornerLines(0x7898, 0x8918, 0x8208, 0x81E8);
    x3_xglDrawCornerLines(0x8758, 0x7778, 0x8378, 0x7B08);
    x3_xglDrawCornerLines(0x8758, 0x7A68, 0x8438, 0x7BD8);
    x3_xglDrawCornerLines(0x8758, 0x84A8, 0x8408, 0x7FC8);
    x3_fontQueueDepthTest(0);
    x3_xglFontDepthIndexAdd(2);
    pos.x = 0x70F8;
    pos.y = 0x75F8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x173), x3_messageTextGet(0x23), 0);
    pos.y = 0x78E8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x172), x3_messageTextGet(0x22), 0);
    pos.y = 0x7EC8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x176), x3_messageTextGet(0x27), 0);
    pos.y = 0x84A8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x177), x3_messageTextGet(0x27), 0);
    pos.y = 0x8798;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x178), x3_messageTextGet(0x28), 0);
    pos.x = 0x8758;
    pos.y = 0x75F8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x175), x3_messageTextGet(0x23), 0);
    pos.y = 0x78E8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x174), x3_messageTextGet(0x22), 0);
    pos.y = 0x7EC8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x179), x3_messageTextGet(0x1E), 0x20);
    pos.y = 0x81B8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x179), x3_messageTextGet(0x1F), 0x40);
    pos.y = 0x84A8;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x179), x3_messageTextGet(0x20), 0x10);
    pos.y = 0x8798;
    x3_controllerCardDraw(&pos, x3_messageTextGet(0x179), x3_messageTextGet(0x29), 0x80);
}

void *x3_gControllerPictureBuffer = 0;
s8 x3_gControllerPictureState = 0;
