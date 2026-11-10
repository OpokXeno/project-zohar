#include "main/xgl_pad.h"

#define PAD_REPEAT_MASK 0xf00c
#define PAD_REPEAT_DELAY 8
#define PAD_REPEAT_INTERVAL 1
#define PAD_DEFAULT_DEAD_ZONE 64
#define PAD_AXIS_THRESHOLD 32

extern XglPadRecord x1_PadData[2];
static unsigned char PadDmaBuffer[0x200];
static unsigned char act_align_0[6];

void x1_xglPadSetRepeat(int port, unsigned short mask, int delay, int interval);
