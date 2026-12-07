#include "common.h"
#include "main/xgl_pad.h"
#include "main/cyclicValue.h"
#include "main/channelTableDebug.h"

typedef unsigned short u16;
typedef int s32;

/* Empty step callback for a debug channel row that has no value to step. */
void x3_cycleStepNoop(void) {}

/* Empty step callback for a debug channel row that has no value to step. */
void x3_cycleStepIdle(void) {}

/* The value of the debug channel row being edited: the word at +4 of its record. */
static int *cycleStepSelectedValue(void) {
    return x3_channelTableSelectedValue();
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x64]. */
void x3_cycleStepARange100(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x64);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x64]. */
void x3_cycleStepBRange100(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x64);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x80]. */
void x3_cycleStepARange128(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x80);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x80]. */
void x3_cycleStepBRange128(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x80);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0xFF]. */
void x3_cycleStepARange255(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0xFF);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0xFF]. */
void x3_cycleStepBRange255(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0xFF);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x168]. */
void x3_cycleStepARange360(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x168);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x168]. */
void x3_cycleStepBRange360(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x168);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x1C0]. */
void x3_cycleStepARange448(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x1C0);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x1C0]. */
void x3_cycleStepBRange448(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x1C0);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x200]. */
void x3_cycleStepARange512(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x200);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0x200]. */
void x3_cycleStepBRange512(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, 0, 0x200);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0x200, 0x200]. */
void x3_cycleStepASymRange512(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, -0x200, 0x200);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0x200, 0x200]. */
void x3_cycleStepBSymRange512(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, -0x200, 0x200);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0x100, 0x100]. */
void x3_cycleStepASymRange256(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, -0x100, 0x100);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0x100, 0x100]. */
void x3_cycleStepBSymRange256(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, -0x100, 0x100);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0x80, 0x7F]. */
void x3_cycleStepASymRange128(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, -0x80, 0x7F);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0xA while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0x80, 0x7F]. */
void x3_cycleStepBSymRange128(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0xA : 1, -0x80, 0x7F);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0x10 while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0xFFF, 0xFFF]. */
void x3_cycleStepASymRange4095(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0x10 : 1, -0xFFF, 0xFFF);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0x10 while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [-0xFFF, 0xFFF]. */
void x3_cycleStepBSymRange4095(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0x10 : 1, -0xFFF, 0xFFF);
}

/* Decrements the cyclic value at channelTableSelectedRecordGet() + 4 by 0x20 while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0xFFFF]. */
void x3_cycleStepARange65535(void) {
    x3_cyclicValueStepDown(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0x20 : 1, 0, 0xFFFF);
}

/* Increments the cyclic value at channelTableSelectedRecordGet() + 4 by 0x20 while SQUARE is held on pad 0 (bit 0x80 of
 * x3_padGetPortData(0)->held, the held halfword of port 0), else by 1, within [0, 0xFFFF]. */
void x3_cycleStepBRange65535(void) {
    x3_cyclicValueStepUp(cycleStepSelectedValue(), (x3_padGetPortData(0)->held & 0x80) ? 0x20 : 1, 0, 0xFFFF);
}