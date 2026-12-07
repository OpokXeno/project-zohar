/* The screen filters, the slot records that run them, the glow and fade steps of gifState and gifFade: the functions
 * other files call. */
#ifndef INCLUDE_MAIN_FILTER_H
#define INCLUDE_MAIN_FILTER_H

#include "shared.h"

typedef struct XglPacket XglPacket;
struct DrawEnvRecord;

/* The six words of the fixed record's payload (x3_slotFixedRecordSetPayload). */
typedef struct SlotPayload {
    s32 words[6];
} SlotPayload;

/* filter.c: the draw record and the page draws other files use. */
struct DrawEnvRecord *x3_drawEnvGetRecord(void);
void x3_drawEnvSendRecordPacket(void);
void x3_drawEnvSendWorkDisplayArea(void);
void x3_drawRectOnPageColour(s32 pageId, u32 color, s32 startX, s32 startY, s32 endX, s32 endY);
void x3_drawAreaSetWindow(s32 blendFix, s32 blendMode, s32 sourceLeft, s32 sourceTop, s32 sourceRight, s32 sourceBottom,
                          s32 destinationLeft, s32 destinationTop, s32 destinationRight, s32 destinationBottom);
void x3_drawAreaSetExtended(s32 sourcePage, s32 sourceWidth, s32 sourceFormat, s32 targetPage, s32 targetWidth,
                            s32 targetFormat, s32 blendFix, s32 blendMode, s32 sourceLeft, s32 sourceTop,
                            s32 sourceRight, s32 sourceBottom, s32 destinationLeft, s32 destinationTop,
                            s32 destinationRight, s32 destinationBottom);
void x3_xglSetPacketBudgetMargin(f32 offsetAmount);

/* filter.c: the slot records. The setup words go in as a pointer to 15 words. */
void x3_slotSystemInit(void);
void x3_slotSendFrame(XglPacket *packet);
void x3_slotSetFixedValue(XglPacket *packet);
s32 x3_slotSetupMode0(s32 slotIndex, s32 setupValue, const void *setup);
s32 x3_slotSetupMode1(s32 slotIndex, s32 setupValue, const void *setup);
s32 x3_slotUpdateMode0(s32 slotIndex, s32 updateValue, const void *setup);
s32 x3_slotUpdateMode1(s32 slotIndex, s32 updateValue, const void *setup);
void x3_slotPoolSendKeep(s32 id, s32 subId, const s32 *sendParams);
void x3_slotPoolSendOnce(s32 id, s32 subId, const s32 *sendParams);
void x3_slotReleaseChecked(s32 slotIndex, s32 forceRelease);
void x3_slotReleaseAllPools(void);
void x3_slotReleasePoolHooks(void);
void x3_slotReleaseSlot1(void);
/* Releases the five fixed slots gFixedSlots[0..4]. */
void x3_slotReleaseFixedSlots(void);
void x3_slotSetAllPaused(s32 isEnabled);
void x3_slotFixedRecordSetPayload(const SlotPayload *src);
s32 x3_slotTransitionFramesLeft(void);
s32 x3_slotGlobalFadeFramesLeft(void);
void x3_slotHookNoop(void);

/* filter.c: the transitions. Each takes the caller's command words. */
void x3_filterCrossFadeStart(const s32 *sendParams);
void x3_filterWipeStart(const s32 *sendParams);
void x3_filterGlobalFadeAwayStart(const s32 *sendParams);
void x3_filterGlobalFadeInStart(const s32 *sendParams);
void x3_filterPrevFadeAwayStart(const s32 *sendParams);
void x3_filterPrevFadeStayStart(const s32 *sendParams);
void x3_filterPrevFadeInStart(const s32 *sendParams);
void x3_filterPrevFadeOutStart(const s32 *sendParams);
void x3_filterCutInStart(void);
s32 x3_filterCutInCapturing(void);
s32 x3_filterCutInIdle(void);

/* gifState.c: the screen modes and the glow. */
void x3_gifStateReset(void);
void x3_gifStateSetTimings(int echoPattern, int echoAlphaBase, int echoPassCount);
void x3_gifStateResetTimings(void);
void x3_gifStateUpdateGlowCallback(void);
void x3_gifStateDrawEchoBlur(XglPacket *packet);
void x3_gifStateModeDraw(XglPacket *packet);
void x3_gifStateDrawRadialBlur(XglPacket *packet);
void x3_gifStateDrawRing(XglPacket *packet);
void x3_gifStateDrawCameraQuad(XglPacket *packet);
void x3_gifStateDrawJitterGrid(XglPacket *packet);
void x3_gifStateDrawFadeQuad(XglPacket *packet);
void x3_gifStateDrawNone(XglPacket *packet);

/* gifFade.c */
void x3_gifFadeFrameCallback(XglPacket *packet);

#endif /* INCLUDE_MAIN_FILTER_H */
