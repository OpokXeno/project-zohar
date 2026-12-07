/* header_harvest: hand-maintained (no TU of the harvest generates it; the sources include it directly). */
#ifndef INCLUDE_OV04_MAIN_CALLS_H
#define INCLUDE_OV04_MAIN_CALLS_H

#include "shared.h"
#include "main/nml_model_set.h"
#include "main/fontQueue.h"
#include "main/poolBlock.h"
#include "main/control_entry.h"
#include "main/textStep.h"
#include "main/xgl_2.h"
#include "main/xeno_actor_motion.h"
#include "main/xgl_matrix_stack.h"
#include "main/xgl_render.h"

struct XenoActor;

extern XglRenderStateBlock x3_gRenderStateBlock;

Vector4 *x3_MMathNormalizeVector2(Vector4 *outVector, const Vector4 *inputVector);

int x3_seVoiceStartDriver(int voice);
void x3_XenoActorRelease(struct XenoActor *actor);
/* Finds the payload of a loaded resource file; *payload points at its header. */
int x3_xcLocatePayload(void *payload, void *source);
void x3_XenoActorResetSolverBodies(struct XenoActor *actor);
void x3_gsLetterboxFadeSet(s32 enabled);
void x3_gsMenuDimFadeSet(s32 enabled);

void x3_pxySetColorScale(Vector4 *color);
void x3_xglMatrixStackRotZ(float angle);
void x3_xglMatrixStackScale(const Vector4 *vector);
void x3_nmlModelSetLight(XglLightSet *storedFlag);
void x3_nmlModelSetStencil(int stencil);
void x3_nmlModelSetTransparency(float transparency);
void x3_nmlModelSetZwrite(int zwrite);
void x3_nmlModelSetDrawMatrix(Matrix4 matrix);
void x3_nmlModelSetTexture(TxyBlock *block);
void x3_pxySetAnimTime(float time);
int x3_pxySubmitModel(PxyModelHeader *modelHeader);

void x3_textStepSetVisibility(TextStep *textStep, f32 secondaryScale);

struct XenoActor *x3_XenoActorAlloc(void);
void x3_XenoActorPushMatrix(struct XenoActor *actor);

int x3_xglCdGetFileSize(const char *path);

int sceRemove(const char *path);
int sceOpen(const char *path, int flags, ...);
int sceWrite(int descriptor, const void *data, unsigned int size);
int sceClose(int descriptor);


float x3_I2F(int integer);
float x3_xglSin(float angle);
float x3_xglCos(float angle);
void x3_cameraSetPosition(const Vector4 *lookAtPos);
void x3_cameraComputeAngles(Vector4 *fromPos);
void x3_gsLetterboxFadeDraw(void);
void x3_gsMenuDimFadeDraw(void);
void x3_xglRenderClearFrame(void);
void x3_xglFontQueueTextureBind(u8 *fontBuffer);
void x3_xglFontSetDepthIndex(int index);
void x3_xglFontSetColorScale(u8 colorScale);
int x3_xglFontGetDepthIndex(void);
void x3_xglDirectQueueSubmitRef(void);
void x3_xglDirectQueueDefer(int sendFlag, int key);
void x3_itemNotice(s32 movieSlotId, s32 movieSlotByteOffset, s32 movieFlagValue);
void x3_textStepBeginClose(TextStep *step, s32 mode);
s32 x3_xglCdReadQueueClear(void);
s32 x3_poolInit(s32, s32);
void x3_xcLoadTablesReset(void);
void x3_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval);
void x3_xglPacketInitDoubleBuffer(u32 packetBase, u32 packetHalfSize, float reservePercent);
unsigned char *x3_XenoActorPoolInitDefault(void);
void x3_tiGlobalCollClearHandle(void);
void x3_xglCullingMapClear(void);
void x3_xglRenderIoBegin(void);
void x3_xglRenderClearDepth(void);
void x3_xglRenderDispEnvFlagSet(void);
void x3_xglRenderGlobalFadeReset(void);
void x3_xglRenderLockClear(void);
void x3_xglStudioReset(void);
void x3_xglStudioMainCameraInit(void);
unsigned short x3_xglFontGetFlags(void);
void x3_xglCameraInit(XglCamera *camera);
void x3_xglCameraMove(XglCamera *camera);
void x3_xglCameraSetPadPort(XglCamera *camera, int port);
void x3_setCurrentStudio(s32 studio_index);
void x3_messageSystemBegin(void);
void x3_messageSystemShutdown(void);
void x3_messageSystemStep(void);
void x3_gsLetterboxFadeClear(void);
void x3_gsMenuDimFadeClear(void);
u8 x3_stateExchangeOn(void);
u8 x3_stateExchangeOff(void);
void x3_pxyEnableFlag8(void);
s32 x3_soundEffectReturnSet(s32 volume);
void x3_soundWorkSource(s32 soundSlot, s32 packetData, s32 packetSize);
void x3_soundLayoutModeSelect(int value);
u32 x3_soundWorkBufferSize(u32 count);
void x3_XenoActorDoit(void);
void x3_XenoActorDisp(void);
void x3_Vibration_Stop(void);
void x3_cameraSyncMove(void);
void x3_xglFontSetFlags(int fontFlags);
void x3_globalFadeStart(s32 fadeFrames);
int x3_xglCdServiceIfPending(void);
void x3_seBankInstall(int id, void *bankAddress);
int x3_seBankBusy(int id);
void x3_stepStateSetRectFixed(TextStep *textStep, f32 left, f32 top, f32 right, f32 bottom);
void x3_textStepSetPosition(void *textStep, Vector4 *position);
void x3_textStepUpdateFrame(void *textStep);
void x3_textStepInitDefaults(TextStep *step);
void x3_blendStateSetModeFlag(TextStep *step, int flag);
void x3_stepStateSetup(TextStep *step, char *text, int mode);
void x3_textStepSetSortKey(TextStep *step, f32 scale);
void x3_textStepGetScaledOffset(f32 *width, f32 *height, TextStep *step);
void x3_textStepSetColourText(TextStep *step, int tag);

#endif
