#ifndef INCLUDE_MAIN_NML_MODEL_SET_H
#define INCLUDE_MAIN_NML_MODEL_SET_H

#include "shared.h"
#include "main/pxy_packet_state.h"
#include "main/xgl_light.h"
#include "x2_draw.h"

/* Functions of src/main/nml_model_set.c that other files call. */

union Matrix; /* main/xgl_2.h */

/* A plane or angle row as pxySetClipPlaneMasked reads it: words 0..2 are compared as integers. */
typedef union PxyRowBits {
    Vector4Elements row;
    u32 words[4];
} PxyRowBits;

/* The rotation of pxySetClipPlaneWithAngle: its two floats become the z and w of the angle row. */
typedef struct PxyAngle {
    float rotX;
    float rotY;
} PxyAngle;

void x2_nmlModelConstruct(void);
void x2_pxyRequestTextureCopyPass(void);
void x2_pxySkipOverlayDraw(void);
void x2_pxySetHideMask(void *value);
void x2_pxySetSecondPartMask(void *value);
void x2_nmlModelSetParent(PxyHeader *value);
void x2_nmlModelSetStencilAlpha(long long value);
int x2_pxyGlowPendingGet(void);
void x2_nmlModelSetDrawMatrix(Matrix4 matrix);
void x2_nmlModelSetStencil(int enabled);
/* The port's: queues a draw function where the original's nmlModelDirectSend queued a packet of the same key (its
 * group (key % 12) >> 1, played for camera 0 as an unflagged packet is). The flush calls draw(user) at the place it
 * sent the packet, so the draw lands in the frame between the model draws as the packet did. user must stay valid
 * until then: memory of x2_nml_frame_alloc. Nothing is queued once the flush of the frame is done. */
void x2_nmlModelDirectDraw(int key, void (*draw)(void *user), void *user);
/* The same for 2D draws: x2_draw_primitives with the state and vertices given (copied), or a strip of the render
 * services' vertices (zr_2d_strip), drawn when the group of key is played. */
void x2_nmlModelDirectPrimitives(int key, const ZrState *state, int kind, const X2DrawVertex *vertices, int count,
                                 int width, int height);
void x2_nmlModelDirectStrip(int key, const ZrState *state, const Zr2dVertex *vertices, int count);
/* PORT, for the debug detectors: entries in use of a queue of the library and its limit. */
int x2_nmlModelQueueUsage(int queue, int *limit);
void x2_pxySetDefaultLight(XglLightSet *light);
void x2_nmlModelSetGlobalFogDist(float fogNear, float fogFar, float fogMin, float fogMax);
void x2_nmlModelSetGlobalFogCol(Vector4 *value);
/* PORT: the global fog as the models take it (the colour and the parameters that
 * x2_nmlModelSetGlobalFogDist makes), read and written as they are, and the frame's default light. */
void x2_nmlModelGlobalFogGet(Vector4 *color, Vector4 *para);
void x2_nmlModelGlobalFogPut(const Vector4 *color, const Vector4 *para);
const XglLightSet *x2_pxyDefaultLight(void);
/* The colour scale of the frame (x2_pxySetColorScale), which the flush gives the models. */
extern Vector4 x2_pxyGlobalColor;
void x2_xglDirectionFromAngles(Vector4 *direction, const Vector4 *rotation);
void x2_pxySetMode4Flag(void);
void x2_pxyRequestOverlayPass(void);
void x2_nmlModelFlushClear(void);
void x2_nmlModelSetDropPass(void);
void x2_nmlModelSetFogCol(Vector4 *position);
void x2_nmlModelSetFogDist(float fogNear, float fogFar, float fogMin, float fogMax);
void x2_nmlModelSetHumanModel(void);
void x2_nmlModelSetRenderLevel(int flags);
void x2_nmlModelSetScale(const Vector4 *src);
void x2_nmlModelSetShadowMapEntry(void);
void x2_nmlModelSetSortOffset(float value);
void x2_nmlModelSetTexMapCircle(void);
void x2_nmlModelSetTexProreal(void);
void x2_nmlModelSetTexture(TxyBlock *block);
void x2_nmlModelSetTransparency(float value);
void x2_nmlModelSetZwrite(int enabled);
void x2_pxyAbortModel(void);
void x2_pxyAddClipPlanePair(PxyRowBits *plane, PxyRowBits *angle);
void x2_pxyBeginFrame(void);
/* PORT: keeps the frame settings that the logic of a logic frame gave the library, and gives them
 * again in a draw run between two logic frames (x2_StepDrawRun), before it draws. */
void x2_pxyFrameSettingsKeep(void);
void x2_pxyFrameSettingsAgain(void);
int x2_pxyFindEntryIndex(PxyHeader *header, const char *name);
void x2_pxyFlush(void);
void *x2_pxyGetEntry(PxyHeader *header, int index);
int x2_pxyIsModelHidden(void);
void x2_pxyLatchActorState(void (*value)(int, int));
void x2_pxyRequestForcedVisibility(void);
void x2_pxyResetLightToDefault(void);
float x2_pxyInterpolateKeys(int count, Vector4Elements *keyframes, float time, float weight);
void x2_pxySetAnimTime(float value);
void x2_pxySetCameraEnable(int index, int value);
void x2_pxySetClipPlaneMasked(PxyRowBits *plane, PxyRowBits *angle, int count, float x, float y, float z, u32 *mask);
void x2_pxySetClipPlaneWithAngle(Vector4Elements *plane, Vector4Elements *angle, PxyAngle *rotation);
void x2_pxySetColorIndexSource(u8 *colorIndex);
void x2_pxySetColorScale(Vector4 *value);
void x2_pxySetDrawCallback(void (*callback)(int));
void x2_pxySetFocus(float first, float second);
void x2_pxySetFogWhite(void);
void x2_pxySetFreezeAnimation(void);
void x2_pxySetJointMatrices(union Matrix *joints, union Matrix *global);
void x2_pxySetLightCopy(XglLightSet *light);
void x2_pxySetLightPtr(XglLightSet *light);
void x2_pxySetMode3Flag(int enabled);
void x2_pxySetModelPosition(Vector4 *position);
void x2_pxySetMotionGlobalMatrices(union Matrix *global);
void x2_pxySetPartMatrices(union Matrix *matrices);
void x2_pxySetShadowCasterMode(int value);
void x2_pxySetShadowFirstPass(void);
void x2_pxySetShadowHeightRange(float first, float second);
void x2_pxySetShadowMode(int mode, float a, float b, float c);
void x2_pxySetShadowUploadFlag(void);
void x2_pxySetSourceDrawPass(void);
void x2_pxySetTexMapDropAll(void);
int x2_pxySubmitModel(PxyHeader *header);
void x2_xglRenderFrameBeginFlushEIrq(void);
void x2_xglRenderFrameEndFlushEIrq(void);

#endif /* INCLUDE_MAIN_NML_MODEL_SET_H */
