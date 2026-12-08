#include "common.h"
#include "shared.h"

#include "quadword.h"

#include "main/gifState.h"

GifStatusBlock x3_gifStatus = {0};

void x3_gifStateSetDepth(int depth);
void x3_gifStateSetBlurDirection(Vector4 *color);
void x3_gifStateSetModeParam(unsigned int subWindowIndex, int enabled);
void x3_gifStateSetDecrease(f32 decrease);
void x3_gifStateSetCenter(int centerX, int centerY);
void x3_gifStateSetEffectAlpha(int alphaType, int alpha);
void x3_gifStateSetFbp(int fbp);
void x3_gifStateSetBlur(int blur);

#define NML_WINDOW_COUNT 4

/* Sets the model multiply colour (a quadword copy). */
void x3_gifStateSetBlurDirection(Vector4 *color) {
    QuadwordCopy(&x3_gifStatus.blurDirection, color);
}

/* Sets the alpha type and the alpha value of the effect (gifStatus +0x0C/+0x10). */
void x3_gifStateSetEffectAlpha(int alphaType, int alpha) {
    x3_gifStatus.effectAlphaType = alphaType;
    x3_gifStatus.effectAlpha = alpha;
}

/* Sets the ratio step of the effect (gifStatus +0x24): the draw functions lower the ratio by it each frame. */
void x3_gifStateSetDecrease(f32 decrease) {
    x3_gifStatus.ratioStep = decrease;
}

/* Sets the centre of the effect (gifStatus +0x04/+0x08). */
void x3_gifStateSetCenter(int centerX, int centerY) {
    x3_gifStatus.centerX = centerX;
    x3_gifStatus.centerY = centerY;
}

/* Stores the Z of the camera quad (gifStatus +0x1C). */
void x3_gifStateSetDepth(int depth) {
    x3_gifStatus.depth = depth;
}

/* Stores the frame buffer base of the effect. */
void x3_gifStateSetFbp(int fbp) {
    x3_gifStatus.fbp = fbp;
}

/* Stores the blur amount of the effect. */
void x3_gifStateSetBlur(int blur) {
    x3_gifStatus.blur = blur;
}

/* Enables (non-zero) or disables sub-window subWindowIndex (0 to 3); other indices are ignored. */
void x3_gifStateSetModeParam(unsigned int subWindowIndex, int enabled) {
    if (subWindowIndex < NML_WINDOW_COUNT) {
        x3_gifStatus.modeParams[subWindowIndex] = enabled;
    }
}

/* Stores the value of sub-window subWindowIndex (0 to 3); other indices are ignored. */
void x3_gifStateSetModeFloatParam(u32 subWindowIndex, f32 subWindowValue) {
    if (subWindowIndex < NML_WINDOW_COUNT) {
        x3_gifStatus.modeFloatParams[subWindowIndex] = subWindowValue;
    }
}
