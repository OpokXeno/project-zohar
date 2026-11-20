#ifndef INCLUDE_MAIN_XGL_PACKET_SCRATCH_H
#define INCLUDE_MAIN_XGL_PACKET_SCRATCH_H

/* Functions of src/main/xgl_packet_scratch.c that other files call. */

int x2_xglClampInt(int value, int lower, int upper);
int x2_xglWrapIntRange(int value, int lower, int upper);
void x2_xglPacketScratchAddQuad(long long high, long long low);
void x2_xglPacketScratchBegin(void);
void x2_xglPacketScratchPatchTag(void);
void x2_xglPacketScratchAddDirect(void);

#endif /* INCLUDE_MAIN_XGL_PACKET_SCRATCH_H */
