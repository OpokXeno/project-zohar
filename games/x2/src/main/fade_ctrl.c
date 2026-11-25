#include "common.h"
#include "shared.h"
#include "main/xgl_render.h"
#include "main/fade_ctrl.h"
#include "main/gr_screen.h"
#include "ov01/sb_vm.h"
#include "ov01/sb_natives.h"

/* Fade record. fadeStartIn/fadeStartColorAlpha copy current into start, set target and
 * delta = (target - start) / totalFrames (fadeDeltaVector) and install fadeUpdate as the hook.
 * While active, fadeUpdate passes current to fadeApplyColor every frame and, unless skipAnimate
 * is set, adds delta to current; when elapsed reaches totalFrames it copies target into current,
 * applies it once more, clears active and the hook. fadeSetColor/fadeReset set color directly;
 * fadeStartIn/fadeStartOut fade color between opaque and transparent. */
typedef struct FadeState {
    int active;      /* +0x00 */
    Vector4 start;   /* +0x04 */
    Vector4 current; /* +0x14 */
    Vector4 target;  /* +0x24 */
    Vector4 color;   /* +0x34 */
    Vector4 delta;   /* +0x44 */
    int elapsed;     /* +0x54 */
    int totalFrames; /* +0x58 */
    int skipAnimate; /* +0x5C */
} FadeState;

extern FadeState x2_fadeState;
/* The fade's place among the callbacks of the frame's last pass (x2_sRender.fade_update_callback): fadeUpdate
 * while a fade runs. */
static void fadeUpdateCallback(XglPacket *packet) {
    (void)packet;
    x2_fadeUpdate();
}
void x2_fadeApplyColor(float red, float green, float blue, float alpha);

/* Resets the fade: black, fully opaque, no fade in progress. */
void x2_fadeReset(void) {
    memset(&x2_fadeState, 0, sizeof(x2_fadeState));
    x2_fadeState.color.x = 0.0f;
    x2_fadeState.color.y = 0.0f;
    x2_fadeState.color.z = 0.0f;
    x2_fadeState.color.w = 255.0f;
    x2_fadeState.current = x2_fadeState.color;
    x2_xglRenderGlobalFadeInit();
    x2_fadeApplyColor(x2_fadeState.color.x, x2_fadeState.color.y, x2_fadeState.color.z, x2_fadeState.color.w);
    x2_sRender.fade_update_callback = 0;
}

void x2_fadeDeltaVector(Vector4 *dst, const Vector4 *minuend, const Vector4 *subtrahend, int divisor);
extern int x2_fadeSuppressFlags;

/* Per-frame fade hook: applies current, steps it by delta until totalFrames have elapsed, then
 * snaps to target, applies once more and uninstalls itself. */
void x2_fadeUpdate(void) {
    int elapsed;

    if (x2_fadeState.active) {
        x2_fadeApplyColor(x2_fadeState.current.x, x2_fadeState.current.y, x2_fadeState.current.z, x2_fadeState.current.w);
        if (!x2_fadeState.skipAnimate) {
            x2_fadeState.current.x += x2_fadeState.delta.x;
            x2_fadeState.current.y += x2_fadeState.delta.y;
            x2_fadeState.current.z += x2_fadeState.delta.z;
            x2_fadeState.current.w += x2_fadeState.delta.w;
            elapsed = x2_fadeState.elapsed + 1;
            x2_fadeState.elapsed = elapsed;
            if (elapsed >= x2_fadeState.totalFrames) {
                x2_fadeState.active = 0;
                x2_fadeState.current = x2_fadeState.target;
                x2_fadeApplyColor(x2_fadeState.current.x, x2_fadeState.current.y, x2_fadeState.current.z, x2_fadeState.current.w);
                x2_sRender.fade_update_callback = 0;
            }
        }
    }
    if (x2_fadeSuppressFlags) {
        x2_xglRenderGlobalFadeSet(0.0f, 0.0f, 0.0f, 0.0f);
        x2_fadeSuppressFlags = 0;
    }
}

/* Sets the fade colour (opaque) directly and installs the update hook. */
void x2_fadeSetColor(float red, float green, float blue) {
    x2_fadeState.active = 1;
    x2_fadeState.color.x = red;
    x2_fadeState.color.y = green;
    x2_fadeState.color.z = blue;
    x2_fadeState.color.w = 255.0f;
    x2_sRender.fade_update_callback = fadeUpdateCallback;
}

/* Fades in over frames: from the opaque fade colour to the transparent one. */
void x2_fadeStartIn(int frames) {
    x2_fadeState.current.w = 255.0f;
    x2_fadeState.current.x = x2_fadeState.color.x;
    x2_fadeState.current.y = x2_fadeState.color.y;
    x2_fadeState.current.z = x2_fadeState.color.z;
    x2_fadeState.active = 1;
    x2_fadeState.start = x2_fadeState.current;
    x2_fadeState.target = x2_fadeState.color;
    x2_fadeState.target.w = 0.0f;
    x2_fadeDeltaVector(&x2_fadeState.delta, &x2_fadeState.target, &x2_fadeState.start, frames);
    x2_fadeState.totalFrames = frames;
    x2_fadeState.elapsed = 0;
    x2_sRender.fade_update_callback = fadeUpdateCallback;
}

/* Fades out over frames: from the transparent fade colour to the opaque one. */
void x2_fadeStartOut(int frames) {
    x2_fadeState.current.w = 0.0f;
    x2_fadeState.current.x = x2_fadeState.color.x;
    x2_fadeState.current.y = x2_fadeState.color.y;
    x2_fadeState.current.z = x2_fadeState.color.z;
    x2_fadeState.active = 1;
    x2_fadeState.start = x2_fadeState.current;
    x2_fadeState.target = x2_fadeState.color;
    x2_fadeState.target.w = 255.0f;
    x2_fadeDeltaVector(&x2_fadeState.delta, &x2_fadeState.target, &x2_fadeState.start, frames);
    x2_fadeState.totalFrames = frames;
    x2_fadeState.elapsed = 0;
    x2_sRender.fade_update_callback = fadeUpdateCallback;
}

/* Fades over frames from the current colour to red/green/blue, keeping the current alpha. */
void x2_fadeStartColor(int frames, float red, float green, float blue) {
    x2_fadeState.start = x2_fadeState.current;
    x2_fadeState.active = 1;
    x2_fadeState.target.x = red;
    x2_fadeState.target.y = green;
    x2_fadeState.target.z = blue;
    x2_fadeState.target.w = x2_fadeState.current.w;
    x2_fadeDeltaVector(&x2_fadeState.delta, &x2_fadeState.target, &x2_fadeState.start, frames);
    x2_fadeState.totalFrames = frames;
    x2_fadeState.elapsed = 0;
    x2_sRender.fade_update_callback = fadeUpdateCallback;
}

/* Fades over frames from red/green/blue at the current alpha to red/green/blue/alpha. */
void x2_fadeStartColorAlpha(int frames, float red, float green, float blue, float alpha) {
    x2_fadeState.current.x = red;
    x2_fadeState.current.y = green;
    x2_fadeState.current.z = blue;
    x2_fadeState.active = 1;
    x2_fadeState.start = x2_fadeState.current;
    x2_fadeState.target.x = red;
    x2_fadeState.target.y = green;
    x2_fadeState.target.z = blue;
    x2_fadeState.target.w = alpha;
    x2_fadeDeltaVector(&x2_fadeState.delta, &x2_fadeState.target, &x2_fadeState.start, frames);
    x2_fadeState.totalFrames = frames;
    x2_fadeState.elapsed = 0;
    x2_sRender.fade_update_callback = fadeUpdateCallback;
}

/* Ends any fade: a zero-frame start, the update hook cleared, transparent black. */
void x2_fadeClear(void) {
    x2_fadeStartIn(0);
    x2_sRender.fade_update_callback = 0;
    x2_xglRenderGlobalFadeSet(0.0f, 0.0f, 0.0f, 0.0f);
}

/* dst = minuend - subtrahend, component-wise. */
void x2_fadeSubVector(Vector4 *dst, const Vector4 *minuend, const Vector4 *subtrahend) {
    dst->x = minuend->x - subtrahend->x;
    dst->y = minuend->y - subtrahend->y;
    dst->z = minuend->z - subtrahend->z;
    dst->w = minuend->w - subtrahend->w;
}

/* dst = (minuend - subtrahend) / divisor; a divisor of 0 leaves the difference. */
void x2_fadeDeltaVector(Vector4 *dst, const Vector4 *minuend, const Vector4 *subtrahend, int divisor) {
    float scale;

    x2_fadeSubVector(dst, minuend, subtrahend);
    if (divisor != 0) {
        scale = (float)divisor;
        dst->x = zgs_console_div(dst->x, scale);
        dst->y = zgs_console_div(dst->y, scale);
        dst->z = zgs_console_div(dst->z, scale);
        dst->w = zgs_console_div(dst->w, scale);
    }
}

/* Sends a colour given in 0..255 units to xglRenderGlobalFadeSet as 0..1 floats, unless fadeSuppressFlags is set. */
void x2_fadeApplyColor(float red, float green, float blue, float alpha) {
    if (x2_fadeSuppressFlags == 0) {
        x2_xglRenderGlobalFadeSet(red / 255.0f, green / 255.0f, blue / 255.0f, alpha / 255.0f);
    }
}

/* Fade record (.data), zero until the first fade starts. */
FadeState x2_fadeState = {0};

/* The short names of fadeCommandTable (.sdata 0x69DC90-0x69DCA0, address order). */
int x2_fadeSuppressFlags = 0;
char x2_fadeNativeNameFadeout[8] = "Fadeout";
char x2_fadeNativeNameFadein[8] = "Fadein";

/* fadeColorSet: sets the fade colour from three script arguments (fadeSetColor). */
int x2_fadeColorSet(SbThread *call) {
    float color[3];
    int i;

    if (x2_VM_PLUGIN_CNT_GET(call) != 3) {
        return 0;
    }
    for (i = 0; i < 3; i++) {
        color[i] = (float)x2_vmArgGet(call, i + 1);
    }
    x2_fadeSetColor(color[0], color[1], color[2]);
    return 1;
}

/* Fadein: the overlay alpha fades from 255 to 0 over the frame count (fadeStartIn). */
int x2_Fadein(SbThread *call) {
    int frames;

    if (x2_VM_PLUGIN_CNT_GET(call) != 1) {
        return 0;
    }
    frames = x2_vmArgGet(call, 1);
    x2_fadeStartIn(frames);
    return 1;
}

/* Fadeout: the overlay alpha fades from 0 to 255 over the frame count (fadeStartOut). */
int x2_Fadeout(SbThread *call) {
    int frames;

    if (x2_VM_PLUGIN_CNT_GET(call) != 1) {
        return 0;
    }
    frames = x2_vmArgGet(call, 1);
    x2_fadeStartOut(frames);
    return 1;
}

/* Colorfade: fades the colour to red, green, blue over the frame count (fadeStartColor). */
int x2_Colorfade(SbThread *call) {
    float red;
    float green;
    float blue;
    int frames;

    if (x2_VM_PLUGIN_CNT_GET(call) != 4) {
        return 0;
    }
    red = (float)x2_vmArgGet(call, 1);
    green = (float)x2_vmArgGet(call, 2);
    blue = (float)x2_vmArgGet(call, 3);
    frames = x2_vmArgGet(call, 4);
    x2_fadeStartColor(frames, red, green, blue);
    return 1;
}

/* Five-argument fade: colour and alpha over the frame count (fadeStartColorAlpha). */
int x2_ColorfadeAlpha(SbThread *call) {
    float red;
    float green;
    float blue;
    float alpha;
    int frames;

    if (x2_VM_PLUGIN_CNT_GET(call) != 5) {
        return 0;
    }
    red = (float)x2_vmArgGet(call, 1);
    green = (float)x2_vmArgGet(call, 2);
    blue = (float)x2_vmArgGet(call, 3);
    alpha = (float)x2_vmArgGet(call, 4);
    frames = x2_vmArgGet(call, 5);
    x2_fadeStartColorAlpha(frames, red, green, blue, alpha);
    return 1;
}

extern SbNativeMethod x2_fadeCommandTable[];

/* Registers the fade script commands (command table fadeCommandTable, module name "Samplefade"). */
void x2_fadeRegisterCommands(void) {
    x2_sbNativeOwnerAdd("Samplefade", x2_fadeCommandTable);
}

/* The long names of fadeCommandTable (.rodata 0x68D270-0x68D2A0, address order). */
const char x2_fadeNativeNameColorfade2[16] = "Colorfade2";
const char x2_fadeNativeNameColorfade[16] = "Colorfade";
const char x2_fadeNativeNameColorSet[16] = "ColorSet";

SbNativeMethod x2_fadeCommandTable[6] = {
    {x2_fadeNativeNameColorSet, x2_fadeColorSet},     {x2_fadeNativeNameFadein, x2_Fadein},
    {x2_fadeNativeNameFadeout, x2_Fadeout},           {x2_fadeNativeNameColorfade, x2_Colorfade},
    {x2_fadeNativeNameColorfade2, x2_ColorfadeAlpha}, {0, 0},
};
