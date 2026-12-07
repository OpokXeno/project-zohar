/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_PXY_PACKET_STATE_H
#define INCLUDE_MAIN_PXY_PACKET_STATE_H

#include "shared.h"
#include "main/nml_model_set.h"
#include "main/xgl_direct_queue.h"

/* One quadword of a GIF packet, as four words (the tag) or as two register-data pairs. */
typedef union GifQword {
    u32 tagWords[4];
    u64 reg[2];
    float floats[4];
} GifQword;

#define SPR_CURRENT_PXY (*(PxyDrawPacket **)(SCRATCHPAD_BASE + 0x10))
#define SPR_PXY_CHANNEL (*(PxyPart **)(SCRATCHPAD_BASE + 0x1C))

/* The direct queue buffer and count are defined in pxy_packet_state.c. */

void x3_nmlModelDirectSend(int key, void *packetData, int qwc);

extern XglDirectQueueEntry *x3_xglDirectQueueBuffer;
extern int x3_xglDirectQueueCount;

/* Functions of src/main/pxy_packet_state.c used by other TUs. */

void x3_pxyPacketUploadUnpack(void *unpackData, u32 quadwordCount, s32 vifAddress);
void x3_nmlPacketGsInit(void);
void x3_pxyPacketSetUploadVector(const Vector4 *source);
/* Advances the break-up rotation unless paused and stores the textures-off flag (flag is the draw flag 0x40). */
void x3_pxyPacketStepRotation(s32 flag);
void x3_xglPacketAddVifFlushIrq(void);
void x3_nmlPacketAddGsFlush(void);
void x3_nmlPacketAddGsFlushWide(void);
void x3_nmlPacketClrMatrixCache(void);
void x3_nmlPacketClrModelCache(void);
void x3_nmlPacketClrTextureCache(void);
void x3_pxyPacketResetCount(void);
s32 x3_pxyPacketGetCount(void);
void x3_pxyPacketEnterPlainMode(void);
void x3_pxyPacketSetModeFlagThree(s32 modeThreeEnabled);
void x3_pxyPacketSetModeFlagFour(s32 modeFourEnabled);
void x3_pxyPacketSelectMode(PxyDrawPacket *packet);
/* Marks the second pass (the part strength pass) with 1. */
void x3_pxyPacketSetSecondPass(s32 cacheValue);
/* Sets the alpha test reference of the next model (default 0x75). */
void x3_pxyPacketSetAlphaRef(s32 pendingIndex);
/* Pauses (nonzero) the break-up rotation. */
void x3_pxyPacketSetRotationPaused(s32 pendingValue);
void x3_pxyPacketEnablePending(void);
void x3_pxyPacketDisablePending(void);
/* Uploads the GIF tag templates to VU1; the untextured set when alternate is nonzero. */
void x3_pxyPacketUploadGifTemplates(s32 alternate);
void x3_pxyDrawPartData(void);
void *x3_xglPacketReserve(int quadwordCount);
void x3_xglPacketAddRefFlagged(void *refDmaBytes, u32 qwc, u32 refControlBits);
float x3_xglPacketUsedPercentBySize(void);
float x3_xglPacketUsedPercentByCursor(void);
void x3_pxyPacketUploadModelState(s32 mode, PxyDrawPacket *packet);
void x3_pxyPacketUploadMatrices(void);
void x3_pxyPacketUploadFlagsAndFade(s32 flags);
void x3_pxyPacketUploadFlagsWithStrength(s32 flags, u8 value);
void x3_pxyPacketUploadPartStyle(void);
s32 x3_pxyPacketGetSecondPass(void);
void x3_pxyPacketUploadBoneMatrices(void);
void x3_pxyPacketUploadTextureFog(void);
void x3_pxyPacketQueueDefaultDrawState(void);
void x3_pxyPacketQueueCameraScissor(void);
void x3_pxyPacketQueueShadowFade(u32 frameBase, PxyDrawPacket *packet);
void x3_pxyDrawCircleShadowQuad(PxyDrawPacket *packet);

#endif
