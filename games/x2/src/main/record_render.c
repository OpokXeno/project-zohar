#include "common.h"
#include "shared.h"
#include "main/xgl_packet_scratch.h"
#include "vu0_macro.h"
#include "main/record_render.h"
#include "main/gr_screen.h"
#include "main/oLib.h"
#include "main/xgl_2.h"
#include "main/gs_queue.h"
#include "x2_frame.h"
#include "main/xgl_thread.h"
#include "main/cfePlugIn.h"
#include <string.h>

/* Inclusive range test: lower <= value <= upper. */
int x2_xglIsInRange(int value, int lower, int upper) {
    return lower <= value && value <= upper;
}

typedef struct RecordBank {
    GsQueueContext records[10];
} RecordBank;

/* The three banks of ten draw records. */
#define RECORD_BANK_COUNT 3
#define RECORD_BANK_SLOTS 10
static RecordBank recordBanks[RECORD_BANK_COUNT];

void x2_recordRenderAll(XglPacket *packet);

/* PORT: the records of each bank as the request of the logic frame (the event scene's screen-effect
 * slots, x2_recordShowKeepBank) left them, and the logic frame plus one, 0 for none. */
static RecordBank recordShowBanks[RECORD_BANK_COUNT];
static unsigned long long recordShowLogic[RECORD_BANK_COUNT];

void x2_recordShowKeepBank(int bankIndex) {
    if (bankIndex < 0 || bankIndex >= RECORD_BANK_COUNT) {
        return;
    }
    recordShowBanks[bankIndex] = recordBanks[bankIndex];
    recordShowLogic[bankIndex] = x2_xglStepLogicFrame() + 1;
}

int x2_recordShowBankIntact(int bankIndex) {
    return bankIndex >= 0 && bankIndex < RECORD_BANK_COUNT &&
           recordShowLogic[bankIndex] == x2_xglStepPictureLogicFrame() + 1 &&
           memcmp(&recordShowBanks[bankIndex], &recordBanks[bankIndex], sizeof(RecordBank)) == 0;
}

/* Installs recordRenderAll as the render callback while any record is used, else removes it. The original scanned 30
 * banks although recordBanks holds 3, reading the type bytes of the memory after the banks (the actor pool); a
 * nonzero byte there only kept the callback installed, and recordRenderAll returns at once while no record is used,
 * so the scan here stops at the three banks. */
void x2_recordUpdateRenderHook(void) {
    int active;
    int slot;
    int bank;

    active = 0;
    for (slot = 0; slot < 10; slot++) {
        for (bank = 0; bank < RECORD_BANK_COUNT; bank++) {
            if (recordBanks[bank].records[slot].type != 0) {
                active = 1;
            }
        }
    }
    if (active == 0) {
        x2_sRender.final_packet_callback[6] = 0;
    } else {
        x2_sRender.final_packet_callback[6] = x2_recordRenderAll;
    }
}

void x2_recordClear(GsQueueContext *record);
/* The red, green and blue bits of a packed colour (alpha cleared). */
#define RECORD_RGB_MASK 0xFFFFFF

/* recordUpdatePaused (oLib.c) suspends the per-frame record updates; 1 while suspended. */

/*
 * Fills bank bankIndex (nothing happens unless it is below 3) with one of the record presets 0..24 (the second
 * argument, through jtbl_0068D630; any other value leaves the bank cleared): clears the bank's ten records, writes
 * the preset's records, then updates the render callback (recordUpdateRenderHook). Words no record arm names stay
 * params[] (all of types 7 and 16-19).
 */
void x2_recordSetPreset(int bankIndex, int preset, int depth, int *params) {
    int slot;
    GsQueueContext *records;
    GsQueueContext *record;

    if (bankIndex >= RECORD_BANK_COUNT) {
        return;
    }
    records = recordBanks[bankIndex].records;
    record = records;
    for (slot = 0; slot < 10; slot++) {
        x2_recordClear(record);
        record++;
    }
    switch (preset) {
    case 1:
        records[0].type = 4;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 2;
        records[0].u.queue.color = params[0];
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 1;
        records[0].u.queue.blend_kind = 0;
        records[0].u.gridFill.cellCount = params[1];
        break;
    case 2:
        records[0].type = 11;
        records[0].u.queue.frame = 2;
        records[0].u.queue.tex0 = 0;
        records[0].u.queue.color = 0x80FFFFFF;
        records[0].u.queue.z = 0x7FFFFFFF;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 1;
        records[0].u.queue.blend_kind = 0;
        records[0].u.presetQuad.positionPreset = 0;
        records[0].u.presetQuad.texture.top = 0;
        records[0].u.presetQuad.texture.left = 0;
        records[0].u.presetQuad.texture.right = 512;
        records[0].u.presetQuad.texture.bottom = 448;
        records[1].type = 12;
        records[1].u.queue.frame = 0;
        records[1].u.queue.tex0 = 2;
        records[1].u.queue.color = 0x80FFFFFF;
        records[1].u.queue.z = depth;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 1;
        records[1].u.queue.blend_kind = 0;
        records[1].u.presetUvQuad.screen.top = 0;
        records[1].u.presetUvQuad.screen.left = 0;
        records[1].u.presetUvQuad.screen.right = 512;
        records[1].u.presetUvQuad.screen.bottom = 448;
        records[1].u.presetUvQuad.texturePreset = 0;
        break;
    case 3:
        records[0].type = 2;
        records[0].u.queue.tex0 = 0;
        records[1].type = 17;
        records[1].u.queue.frame = 0;
        records[1].u.queue.tex0 = 2;
        records[1].u.queue.color = params[0];
        records[1].u.queue.z = depth;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 1;
        records[1].u.queue.blend_kind = params[1];
        records[1].u.params[7] = -params[3];
        records[1].u.params[8] = -params[2];
        records[1].u.params[9] = params[2] + 512;
        records[1].u.params[10] = params[3] + 448;
        records[1].u.params[11] = params[2];
        records[1].u.params[12] = -(params[2] >> 1);
        records[1].u.params[13] = params[3];
        records[1].u.params[14] = -(params[3] >> 1);
        records[1].u.params[15] = 8;
        break;
    case 4:
        records[0].type = 2;
        records[0].u.queue.tex0 = 0;
        records[1].type = 18;
        records[1].u.queue.frame = 0;
        records[1].u.queue.tex0 = 2;
        records[1].u.queue.color = params[0];
        records[1].u.queue.z = depth;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 1;
        records[1].u.queue.blend_kind = params[1];
        records[1].u.params[7] = params[5];
        records[1].u.params[8] = -params[3];
        records[1].u.params[9] = -params[4];
        records[1].u.params[10] = params[4] + 512;
        records[1].u.params[11] = params[3] + 448;
        records[1].u.params[15] = params[3];
        records[1].u.params[13] = 20;
        records[1].u.params[14] = params[2];
        records[1].u.params[12] = params[4];
        records[1].u.params[16] = 20;
        records[1].u.params[17] = params[2];
        records[1].u.params[18] = 7;
        break;
    case 5:
        records[0].type = 2;
        records[0].u.queue.tex0 = 0;
        records[1].type = 19;
        records[1].u.queue.frame = 0;
        records[1].u.queue.tex0 = 2;
        records[1].u.queue.color = params[0];
        records[1].u.queue.z = depth;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 1;
        records[1].u.queue.blend_kind = params[1];
        records[1].u.params[7] = params[4];
        records[1].u.params[8] = -7;
        records[1].u.params[9] = -7;
        records[1].u.params[10] = 519;
        records[1].u.params[11] = 455;
        records[1].u.params[12] = 256;
        records[1].u.params[13] = 224;
        records[1].u.params[14] = 0;
        records[1].u.params[15] = 360;
        records[1].u.params[16] = params[2];
        records[1].u.params[17] = 6;
        records[1].u.params[18] = params[3];
        records[1].u.params[19] = params[5];
        break;
    case 6:
        records[0].type = 19;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 1;
        records[0].u.queue.color = 0x10FFFFFF;
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 0;
        records[0].u.queue.blend_kind = 0;
        records[0].u.params[7] = 0x80FFFFFF;
        records[0].u.params[8] = -7;
        records[0].u.params[9] = -7;
        records[0].u.params[10] = 519;
        records[0].u.params[11] = 455;
        records[0].u.params[12] = 256;
        records[0].u.params[13] = 224;
        records[0].u.params[14] = 0;
        records[0].u.params[15] = (params[0] << 6);
        records[0].u.params[16] = 2;
        records[0].u.params[17] = 12;
        records[0].u.params[18] = params[1];
        records[0].u.params[19] = 14;
        break;
    case 7:
        records[0].type = 20;
        records[0].u.queue.frame = 2;
        records[0].u.queue.tex0 = 0;
        records[0].u.queue.color = 0x80FFFFFF;
        records[0].u.queue.z = 0xFFFFFFF;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 1;
        records[0].u.queue.blend_kind = 0;
        records[0].u.queue.screen.top = 0;
        records[0].u.queue.screen.left = 0;
        records[0].u.queue.screen.right = 512;
        records[0].u.queue.screen.bottom = 448;
        records[0].u.queue.texture.top = 0;
        records[0].u.queue.texture.left = 0;
        records[0].u.queue.texture.right = 512;
        records[0].u.queue.texture.bottom = 448;
        records[1].type = 20;
        records[1].u.queue.frame = 2;
        records[1].u.queue.tex0 = 0;
        records[1].u.queue.color = params[0];
        records[1].u.queue.z = 0xFFFFFFF;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 0;
        records[1].u.queue.blend_kind = 2;
        records[1].u.queue.screen.top = 0;
        records[1].u.queue.screen.left = 0;
        records[1].u.queue.screen.right = 512;
        records[1].u.queue.screen.bottom = 448;
        records[2].type = 13;
        records[2].u.queue.frame = 0;
        records[2].u.queue.tex0 = 2;
        records[2].u.queue.color = 0x40FFFFFF;
        records[2].u.queue.z = depth;
        records[2].u.queue.count = 1;
        records[2].u.queue.textured = 1;
        records[2].u.queue.blend_kind = 1;
        records[2].u.circle.screen.top = 0;
        records[2].u.circle.screen.left = 0;
        records[2].u.circle.screen.right = 512;
        records[2].u.circle.screen.bottom = 448;
        records[2].u.circle.texture.top = 0;
        records[2].u.circle.texture.left = 0;
        records[2].u.circle.texture.right = 512;
        records[2].u.circle.texture.bottom = 448;
        records[2].u.circle.radiusStep = 4;
        records[2].u.circle.ringCount = params[2];
        records[2].u.circle.endColor = (params[0] & RECORD_RGB_MASK);
        records[2].u.circle.startAngle = params[3];
        records[2].u.circle.segments = params[1];
        records[2].u.circle.centerDisabled = 0;
        break;
    case 8:
        records[0].type = 2;
        records[0].u.queue.tex0 = 0;
        records[1].type = 20;
        records[1].u.queue.frame = 2;
        records[1].u.queue.tex0 = 0;
        records[1].u.queue.color =
            (((((128 - params[1]) << 16) | (128 - params[1])) | ((128 - params[1]) << 8)) | 0x80000000);
        records[1].u.queue.z = 0xFFFFFFF;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 0;
        records[1].u.queue.blend_kind = 2;
        records[1].u.queue.screen.top = 0;
        records[1].u.queue.screen.left = 0;
        records[1].u.queue.screen.right = 512;
        records[1].u.queue.screen.bottom = 448;
        records[2].type = 20;
        records[2].u.queue.frame = 0;
        records[2].u.queue.tex0 = 0;
        records[2].u.queue.color = ((((params[2] << 16) | params[2]) | (params[2] << 8)) | 0x80000000);
        records[2].u.queue.z = 0xFFFFFFF;
        records[2].u.queue.count = 1;
        records[2].u.queue.textured = 0;
        records[2].u.queue.blend_kind = 2;
        records[2].u.queue.screen.top = 0;
        records[2].u.queue.screen.left = 0;
        records[2].u.queue.screen.right = 512;
        records[2].u.queue.screen.bottom = 448;
        records[3].type = 20;
        records[3].u.queue.frame = 0;
        records[3].u.queue.tex0 = 2;
        records[3].u.queue.color = 0x80FFFFFF;
        records[3].u.queue.z = 0xFFFFFFF;
        records[3].u.queue.count = 1;
        records[3].u.queue.textured = 1;
        records[3].u.queue.blend_kind = 1;
        records[3].u.queue.screen.top = 0;
        records[3].u.queue.screen.left = 0;
        records[3].u.queue.screen.right = 512;
        records[3].u.queue.screen.bottom = 448;
        records[3].u.queue.texture.top = 0;
        records[3].u.queue.texture.left = 0;
        records[3].u.queue.texture.right = 512;
        records[3].u.queue.texture.bottom = 448;
        break;
    case 9:
        records[0].type = 2;
        records[0].u.queue.tex0 = 0;
        records[1].type = 20;
        records[1].u.queue.frame = 2;
        records[1].u.queue.tex0 = 2;
        records[1].u.queue.color = 0x80808080;
        records[1].u.queue.z = 0xFFFFFFF;
        records[1].u.queue.count = params[1];
        records[1].u.queue.textured = 1;
        records[1].u.queue.blend_kind = 2;
        records[1].u.queue.screen.top = 0;
        records[1].u.queue.screen.left = 0;
        records[1].u.queue.screen.right = 512;
        records[1].u.queue.screen.bottom = 448;
        records[1].u.queue.texture.top = 0;
        records[1].u.queue.texture.left = 0;
        records[1].u.queue.texture.right = 512;
        records[1].u.queue.texture.bottom = 448;
        records[2].type = 20;
        records[2].u.queue.frame = 2;
        records[2].u.queue.tex0 = 2;
        records[2].u.queue.color = 0x80808080;
        records[2].u.queue.z = 0xFFFFFFF;
        records[2].u.queue.count = params[1];
        records[2].u.queue.textured = 1;
        records[2].u.queue.blend_kind = 1;
        records[2].u.queue.screen.top = 0;
        records[2].u.queue.screen.left = 0;
        records[2].u.queue.screen.right = 512;
        records[2].u.queue.screen.bottom = 448;
        records[2].u.queue.texture.top = 0;
        records[2].u.queue.texture.left = 0;
        records[2].u.queue.texture.right = 512;
        records[2].u.queue.texture.bottom = 448;
        records[3].type = 20;
        records[3].u.queue.frame = 0;
        records[3].u.queue.tex0 = 2;
        records[3].u.queue.color = params[0];
        records[3].u.queue.z = depth;
        records[3].u.queue.count = 1;
        records[3].u.queue.textured = 1;
        records[3].u.queue.blend_kind = 0;
        records[3].u.queue.screen.top = 0;
        records[3].u.queue.screen.left = 0;
        records[3].u.queue.screen.right = 512;
        records[3].u.queue.screen.bottom = 448;
        records[3].u.queue.texture.top = 0;
        records[3].u.queue.texture.left = 0;
        records[3].u.queue.texture.right = 512;
        records[3].u.queue.texture.bottom = 448;
        break;
    case 10:
        records[0].type = 20;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 2;
        records[0].u.queue.color = params[0];
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = params[1];
        records[0].u.queue.blend_kind = 0;
        records[0].u.queue.screen.top = 0;
        records[0].u.queue.screen.left = 0;
        records[0].u.queue.screen.right = 512;
        records[0].u.queue.screen.bottom = 448;
        records[0].u.queue.texture.top = 0;
        records[0].u.queue.texture.left = 0;
        records[0].u.queue.texture.right = 512;
        records[0].u.queue.texture.bottom = 448;
        break;
    case 11:
        records[0].type = 20;
        records[0].u.queue.frame = 2;
        records[0].u.queue.tex0 = 0;
        records[0].u.queue.color = 0x7FFFFFFF;
        records[0].u.queue.z = 0xFFFFFFF;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 1;
        records[0].u.queue.blend_kind = 0;
        records[0].u.queue.screen.top = 0;
        records[0].u.queue.screen.left = 0;
        records[0].u.queue.screen.right = 512;
        records[0].u.queue.screen.bottom = 448;
        records[0].u.queue.texture.top = 0;
        records[0].u.queue.texture.left = 0;
        records[0].u.queue.texture.right = 512;
        records[0].u.queue.texture.bottom = 448;
        records[1].type = 20;
        records[1].u.queue.frame = 0;
        records[1].u.queue.tex0 = 2;
        records[1].u.queue.color = params[0];
        records[1].u.queue.z = depth;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 1;
        records[1].u.queue.blend_kind = 0;
        records[1].u.queue.screen.top = params[1];
        records[1].u.queue.screen.left = params[1];
        records[1].u.queue.screen.right = params[1] + 512;
        records[1].u.queue.screen.bottom = params[1] + 448;
        records[1].u.queue.texture.top = 0;
        records[1].u.queue.texture.left = 0;
        records[1].u.queue.texture.right = 512;
        records[1].u.queue.texture.bottom = 448;
        break;
    case 12:
        records[0].type = 20;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 1;
        records[0].u.queue.color = params[0];
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 1;
        records[0].u.queue.blend_kind = 0;
        records[0].u.queue.screen.top = 0;
        records[0].u.queue.screen.left = 0;
        records[0].u.queue.screen.right = 512;
        records[0].u.queue.screen.bottom = 448;
        records[0].u.queue.texture.top = 0;
        records[0].u.queue.texture.left = 0;
        records[0].u.queue.texture.right = 512;
        records[0].u.queue.texture.bottom = 448;
        break;
    case 13:
        records[0].type = 8;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 0;
        records[0].u.queue.color = 0;
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 0;
        records[0].u.queue.blend_kind = 0;
        records[0].u.gradient.color0 = ((params[1] << 24) | params[0]);
        records[0].u.gradient.color1 = ((params[2] << 24) | params[0]);
        records[0].u.gradient.top = 0;
        records[0].u.gradient.left = 0;
        records[0].u.gradient.right = 512;
        records[0].u.gradient.bottom = 448;
        records[0].u.gradient.vertical = params[3];
        break;
    case 14: {
        int columns;
        int rows;
        int bottom;
        int top;
        int start;
        int end;
        int halfWidth;
        int halfHeight;

        columns = 9;
        rows = 6;
        bottom = -3;
        top = 451;
        start = -6;
        end = 515;
        halfWidth = (end - start) / columns / 2;
        halfHeight = (top - bottom) / rows / 2;
        records[0].type = 9;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 2;
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = params[4];
        records[0].u.queue.blend_kind = 0;
        records[0].u.turn.bottom = bottom;
        records[0].u.turn.top = top;
        records[0].u.turn.columns = columns;
        records[0].u.turn.rows = rows;
        records[0].u.turn.pivotY = halfHeight;
        records[0].u.turn.maxAngle = 90;
        switch (params[1]) {
        case 1:
            records[0].u.queue.color = params[0];
            records[0].u.turn.color = params[3];
            records[0].u.turn.startX = start;
            records[0].u.turn.endX = end;
            records[0].u.turn.pivotX = halfWidth;
            records[0].u.turn.endAngle[0] = params[2];
            records[0].u.turn.endAngle[1] = params[2];
            records[0].u.turn.endAngle[2] = params[2];
            records[0].u.turn.startAngle[0] = params[2] - 180;
            records[0].u.turn.startAngle[1] = params[2] - 180;
            records[0].u.turn.startAngle[2] = params[2] - 180;
            break;
        case 2:
            records[0].u.queue.color = params[0];
            records[0].u.turn.color = params[3];
            records[0].u.turn.startX = end;
            records[0].u.turn.endX = start;
            records[0].u.turn.pivotX = -halfWidth;
            records[0].u.turn.endAngle[0] = params[2];
            records[0].u.turn.endAngle[1] = params[2];
            records[0].u.turn.endAngle[2] = params[2];
            records[0].u.turn.startAngle[0] = params[2] - 180;
            records[0].u.turn.startAngle[1] = params[2] - 180;
            records[0].u.turn.startAngle[2] = params[2] - 180;
            break;
        }
        break;
    }
    case 15: {
        int columns;
        int rows;
        int top;
        int left;
        int right;
        int bottom;
        int halfWidth;
        int halfHeight;
        int angle;

        columns = 9;
        rows = 6;
        top = 0;
        left = 0;
        right = 512;
        bottom = 448;
        halfWidth = (right - left) / columns / 2;
        halfHeight = (bottom - top) / rows / 2;
        angle = params[2];
        records[0].type = 14;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 2;
        records[0].u.queue.color = params[0];
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = params[4];
        records[0].u.queue.blend_kind = 0;
        records[0].u.grid.endColor = params[3];
        records[0].u.grid.screen.top = top;
        records[0].u.grid.screen.left = left;
        records[0].u.grid.screen.right = right;
        records[0].u.grid.screen.bottom = bottom;
        records[0].u.grid.columns = columns;
        records[0].u.grid.rows = rows;
        records[0].u.grid.centerX = 228;
        records[0].u.grid.centerY = 187;
        records[0].u.grid.radius = 350;
        records[0].u.grid.startAngle[0] = angle;
        records[0].u.grid.startAngle[1] = angle;
        records[0].u.grid.startAngle[2] = angle;
        records[0].u.grid.endAngle[0] = angle - 180;
        records[0].u.grid.endAngle[1] = angle - 180;
        records[0].u.grid.endAngle[2] = angle - 180;
        records[0].u.grid.pivotX = halfWidth;
        records[0].u.grid.pivotY = halfHeight;
        records[0].u.grid.minAngle = 0;
        records[0].u.grid.maxAngle = 90;
        records[0].u.grid.invert = params[1];
        break;
    }
    case 16: {
        int phaseSpeed;

        phaseSpeed = (x2_recordUpdatePaused == 0) ? 184 : 180;
        records[0].type = 10;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 0;
        records[0].u.queue.color = (params[0] & RECORD_RGB_MASK);
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 0;
        records[0].u.queue.blend_kind = 0;
        records[0].u.ring.endColor = params[0];
        records[0].u.ring.centerX = 256;
        records[0].u.ring.centerY = 224;
        records[0].u.ring.radius = params[1];
        records[0].u.ring.innerRadius = 350;
        records[0].u.ring.phaseSpeed = phaseSpeed;
        records[0].u.ring.segments = 35;
        records[0].u.ring.amplitude = params[2];
        records[1].type = 10;
        records[1].u.queue.frame = 0;
        records[1].u.queue.tex0 = 0;
        records[1].u.queue.color = (params[0] & RECORD_RGB_MASK);
        records[1].u.queue.z = depth;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 0;
        records[1].u.queue.blend_kind = 0;
        records[1].u.ring.endColor = params[0];
        records[1].u.ring.centerX = 256;
        records[1].u.ring.centerY = 224;
        records[1].u.ring.radius = params[1];
        records[1].u.ring.innerRadius = 350;
        records[1].u.ring.phaseSpeed = phaseSpeed;
        records[1].u.ring.segments = 35;
        records[1].u.ring.amplitude = params[2];
        break;
    }
    case 17:
        records[0].type = 16;
        records[0].u.queue.frame = 0;
        records[0].u.queue.tex0 = 1;
        records[0].u.queue.color = params[0];
        records[0].u.queue.z = depth;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 1;
        records[0].u.queue.blend_kind = 0;
        records[0].u.params[7] = 0;
        records[0].u.params[8] = 0;
        records[0].u.params[9] = 512;
        records[0].u.params[10] = 448;
        records[0].u.params[11] = 0;
        records[0].u.params[12] = 0;
        records[0].u.params[13] = 512;
        records[0].u.params[14] = 448;
        records[0].u.params[15] = params[1];
        records[0].u.params[16] = params[2];
        records[0].u.params[17] = params[3];
        records[0].u.params[18] = params[4];
        records[0].u.params[19] = params[5];
        records[0].u.params[20] = 256;
        records[0].u.params[21] = 124;
        break;
    case 18:
        records[0].type = 20;
        records[0].u.queue.frame = 2;
        records[0].u.queue.tex0 = 0;
        records[0].u.queue.color = 0x7FFFFFFF;
        records[0].u.queue.z = 0x7FFFFFFF;
        records[0].u.queue.count = 1;
        records[0].u.queue.textured = 1;
        records[0].u.queue.blend_kind = 0;
        records[0].u.queue.screen.top = 0;
        records[0].u.queue.screen.left = 0;
        records[0].u.queue.screen.right = 512;
        records[0].u.queue.screen.bottom = 448;
        records[0].u.queue.texture.top = 0;
        records[0].u.queue.texture.left = 0;
        records[0].u.queue.texture.right = 512;
        records[0].u.queue.texture.bottom = 448;
        records[1].type = 20;
        records[1].u.queue.frame = 2;
        records[1].u.queue.tex0 = 0;
        records[1].u.queue.color = 0;
        records[1].u.queue.z = depth;
        records[1].u.queue.count = 1;
        records[1].u.queue.textured = 0;
        records[1].u.queue.blend_kind = 0;
        records[1].u.queue.screen.top = 0;
        records[1].u.queue.screen.left = 0;
        records[1].u.queue.screen.right = 512;
        records[1].u.queue.screen.bottom = 448;
        records[2].type = 15;
        records[2].u.queue.frame = 1;
        records[2].u.queue.tex0 = 1;
        records[2].u.queue.color = 0;
        records[3].type = 20;
        records[3].u.queue.frame = 0;
        records[3].u.queue.tex0 = 2;
        records[3].u.queue.color = params[0];
        records[3].u.queue.z = 0x7FFFFFFF;
        records[3].u.queue.count = 1;
        records[3].u.queue.textured = 1;
        records[3].u.queue.blend_kind = 0;
        records[3].u.queue.screen.top = params[1];
        records[3].u.queue.screen.left = params[1];
        records[3].u.queue.screen.right = params[1] + 512;
        records[3].u.queue.screen.bottom = params[1] + 448;
        records[3].u.queue.texture.top = 0;
        records[3].u.queue.texture.left = 0;
        records[3].u.queue.texture.right = 512;
        records[3].u.queue.texture.bottom = 448;
        records[4].type = 15;
        records[4].u.queue.frame = 0;
        break;
    case 20:
        records[0].type = 1;
        records[0].u.fade.stage = params[0];
        records[0].u.fade.alpha = params[1];
        records[0].u.fade.depth = depth;
        break;
    case 22:
        records[0].type = 2;
        records[0].u.queue.tex0 = 1;
        records[1].type = 5;
        records[1].u.fan.spread = params[0];
        records[1].u.fan.z = depth;
        break;
    case 21:
        records[0].type = 6;
        records[0].u.warp.alpha = params[0];
        records[0].u.warp.z = depth;
        break;
    case 19:
        records[0].type = 3;
        records[0].u.tunnel.step = params[0];
        records[0].u.tunnel.depth = depth;
        break;
    case 23:
        records[0].type = 7;
        records[0].u.params[0] = params[0];
        records[0].u.params[1] = depth;
        break;
    case 0:
    case 24: break;
    }
    x2_recordUpdateRenderHook();
}

/* Sets record slotIndex of bank bankIndex to type with its ten parameters, then updates the render callback. */
void x2_recordSetSlot(int bankIndex, int slotIndex, int type, int *params) {
    int i;

    recordBanks[bankIndex].records[slotIndex].type = type;
    for (i = 0; i < 10; i++) {
        recordBanks[bankIndex].records[slotIndex].u.params[i] = params[i];
    }
    x2_recordUpdateRenderHook();
}

/* Clears the ten records of bank bankIndex. */
void x2_recordClearBank(int bankIndex) {
    GsQueueContext *record;
    int slot;

    record = recordBanks[bankIndex].records;
    for (slot = 0; slot < RECORD_BANK_SLOTS; slot++) {
        x2_recordClear(record);
        record++;
    }
}

/* Clears the first three banks' records. */
void x2_recordClearBanks(void) {
    int bankIndex;

    bankIndex = 0;
    do {
        x2_recordClearBank(bankIndex);
        bankIndex += 1;
    } while (bankIndex < 3);
}

int x2_recordAnyUsed(void);
/* Draw handlers of record types 1..21. The handlers of types 1, 3, 5, 6 and 7 built their own packet in the original
 * and leave the packet argument unused. */
extern void (*x2_recordDrawHandlers[])(GsQueueContext *record, XglPacket *packet);

/*
 * The state the original set before the records: depth not written, textures clamped to the 512 x 448 picture,
 * bilinear sampling, the whole screen as the scissor. Each draw of the records sets those values in its own state
 * (gs_queue.c's batches and recordEmitBegin), so nothing is drawn here.
 */
static void recordEmitPreDraw(XglPacket *packet) {
    (void)packet;
    x2_gsQueueTexFilterKept(1);
}

/* After the records: the frame is the target again (a record may have drawn into the work page), and the picture
 * is kept for the records of the next frame that read the other picture buffer. */
static void recordEmitPostDraw(XglPacket *packet) {
    (void)packet;
    x2_gsPageKeepLast();
}

/* Calls the draw handler of every record of type 1..21 in the three banks between two fixed register blocks, then
 * clears the banks and removes itself as the render callback. */
/*
 * PORT: a draw run between two logic frames (x2_StepDrawRun) draws the records again as the logic
 * frame drew them. The draw of the logic frame keeps the records and the values that the draws of
 * the records move (the angles and phases of the patterns, the seeds, the random generator); the
 * draw run draws from the kept values and then puts back the values that the logic frame left.
 * In a picture that shows a part of the logic frame, the records that the event scene's slots
 * requested are written again just before the draw with the requests at the picture's moment
 * (x2_cfeStepShowSlots); what is kept for the draw runs is the logic frame's.
 */
extern signed char x2_recordGridCells[2500];
extern int x2_recordAngle;
extern int x2_recordTunnelRadius;
extern float x2_recordWarpAngle;
extern float x2_recordWarpVelocity;
extern float x2_quadWobblePhase;
extern int x2_randomSeed;
extern float x2_quadOrbitPhaseA;
extern float x2_quadOrbitPhaseB;
extern int x2_ringWaveAngle;

typedef struct RecordDrawValues {
    RecordBank banks[RECORD_BANK_COUNT];
    int paused;
    int angle;
    int tunnelRadius;
    float warpAngle;
    float warpVelocity;
    float wobblePhase;
    int randomSeed;
    float orbitPhaseA;
    float orbitPhaseB;
    int ringWaveAngle;
    signed char gridCells[sizeof(x2_recordGridCells)];
    unsigned long long rand;
    XglRenderPacketCallback hook;
} RecordDrawValues;

static RecordDrawValues recordTickValues;
static int recordTickValuesKept;

static void recordValuesSave(RecordDrawValues *values) {
    memcpy(values->banks, recordBanks, sizeof(recordBanks));
    values->paused = x2_recordUpdatePaused;
    values->angle = x2_recordAngle;
    values->tunnelRadius = x2_recordTunnelRadius;
    values->warpAngle = x2_recordWarpAngle;
    values->warpVelocity = x2_recordWarpVelocity;
    values->wobblePhase = x2_quadWobblePhase;
    values->randomSeed = x2_randomSeed;
    values->orbitPhaseA = x2_quadOrbitPhaseA;
    values->orbitPhaseB = x2_quadOrbitPhaseB;
    values->ringWaveAngle = x2_ringWaveAngle;
    memcpy(values->gridCells, x2_recordGridCells, sizeof(x2_recordGridCells));
    values->rand = x2_xglRandStateGet();
    values->hook = x2_sRender.final_packet_callback[6];
}

static void recordValuesLoad(const RecordDrawValues *values) {
    memcpy(recordBanks, values->banks, sizeof(recordBanks));
    x2_recordUpdatePaused = values->paused;
    x2_recordAngle = values->angle;
    x2_recordTunnelRadius = values->tunnelRadius;
    x2_recordWarpAngle = values->warpAngle;
    x2_recordWarpVelocity = values->warpVelocity;
    x2_quadWobblePhase = values->wobblePhase;
    x2_randomSeed = values->randomSeed;
    x2_quadOrbitPhaseA = values->orbitPhaseA;
    x2_quadOrbitPhaseB = values->orbitPhaseB;
    x2_ringWaveAngle = values->ringWaveAngle;
    memcpy(x2_recordGridCells, values->gridCells, sizeof(x2_recordGridCells));
    x2_xglRandStateSet(values->rand);
    x2_sRender.final_packet_callback[6] = values->hook;
}

static void recordRenderAllDraw(XglPacket *packet);

void x2_recordRenderAll(XglPacket *packet) {
    static RecordDrawValues after;

    if (x2_StepDrawRun) {
        if (recordTickValuesKept) {
            recordValuesSave(&after);
            recordValuesLoad(&recordTickValues);
            x2_cfeStepShowSlots();
            recordRenderAllDraw(packet);
            recordValuesLoad(&after);
        }
        return;
    }
    recordTickValuesKept = zstep_active();
    if (recordTickValuesKept) {
        recordValuesSave(&recordTickValues);
        x2_cfeStepShowSlots();
    }
    recordRenderAllDraw(packet);
}

/*
 * PORT: the records whose patterns are round or turn about the middle of the screen: the tunnel (3), the spread of the
 * screen (5), its turn (6), the ring (7), the waving ring (10), the circle (13), the turning quad (16), the orbits of
 * the grid (18) and its ripple (19). Spread over a wider picture they are enlarged as much downwards and upwards, so
 * that they keep their shapes (x2_gsPageRoundSet).
 */
static int recordRound(const GsQueueContext *record) {
    switch (record->type) {
    case 3:
    case 5:
    case 6:
    case 7:
    case 10:
    case 13:
    case 16:
    case 18:
    case 19: return 1;
    default: return 0;
    }
}

/*
 * PORT: where a record's draws lie in a wider picture. A copy of the picture drawn back over the whole screen, moved by
 * a few pixels or inset by the stage's size (type 1, the screen blur; type 2, a texture over the screen; type 20 over
 * the whole screen), keeps those distances in pixels and reaches the picture's edges (ZR_ANCHOR_COVER), as the
 * defocus layers that copy the picture do. The other records are spread over the picture's width (ZR_ANCHOR_FILL).
 */
static int recordAnchor(const GsQueueContext *record) {
    switch (record->type) {
    case 1:
    case 2: return ZR_ANCHOR_COVER;
    case 20:
        if (record->u.queue.screen.left <= 16 && record->u.queue.screen.right >= 0x200 - 16) {
            return ZR_ANCHOR_COVER;
        }
        return ZR_ANCHOR_FILL;
    default: return ZR_ANCHOR_FILL;
    }
}

static void recordRenderAllDraw(XglPacket *packet) {
    RecordBank *bank;
    GsQueueContext *record;
    int bankIndex;
    int slot;
    int type;

    bank = recordBanks;
    if (x2_recordAnyUsed() == 0) {
        return;
    }
    recordEmitPreDraw(packet);
    for (bankIndex = 0; bankIndex < RECORD_BANK_COUNT; bankIndex++) {
        record = bank->records;
        for (slot = 0; slot < 10; slot++) {
            type = record->type;
            switch (type) {
            case 1 ... 21:
                x2_gsPageAnchorSet(recordAnchor(record));
                x2_gsPageRoundSet(recordRound(record));
                /* The records that draw the picture with their own registers set its filter to nearest, and the
                 * batches after them inherit it. */
                if (type == 1 || type == 3 || type == 5 || type == 6 || type == 7) {
                    x2_gsQueueTexFilterKept(0);
                }
                x2_recordDrawHandlers[type - 1](record, packet);
                x2_gsPageRoundSet(0);
                x2_gsPageAnchorSet(ZR_ANCHOR_FILL);
                break;
            }
            record++;
        }
        bank++;
    }
    recordEmitPostDraw(packet);
    x2_recordClearBanks();
    x2_recordUpdatePaused = 0;
    x2_sRender.final_packet_callback[6] = 0;
}

/* True if any of the 30 records (3 banks of 10) has a nonzero first byte. */
int x2_recordAnyUsed(void) {
    int bankIndex;
    int slot;

    for (bankIndex = 0; bankIndex < RECORD_BANK_COUNT; bankIndex++) {
        for (slot = 0; slot < RECORD_BANK_SLOTS; slot++) {
            if (recordBanks[bankIndex].records[slot].type != 0) {
                return 1;
            }
        }
    }
    return 0;
}


/* Clears one record. */
void x2_recordClear(GsQueueContext *record) {
    memset(record, 0, sizeof(*record));
}

/* Sets recordUpdatePaused, the flag that suspends the per-frame record updates. */
void x2_recordPauseUpdates(void) {
    x2_recordUpdatePaused = 1;
}

/*
 * The draws of the record types 1, 3, 5, 6 and 7, which the original built as one packet of their own each: a
 * textured primitive (sprites, a triangle strip or a triangle fan) over the page the frame is drawn into, with one
 * of the picture's pages as its texture (gs_queue.c), Gouraud shaded and blended (Cs - Cd) * As + Cd.
 */

/* The primitives of recordEmitBegin. */
enum RecordPrim { RECORD_PRIM_SPRITE, RECORD_PRIM_TRISTRIP, RECORD_PRIM_TRIFAN };
/* The texture pages of recordEmitBegin: the other picture buffer (sRender.draw_buffer_base, the frame before) and
 * the work page (sRender.vram.work_buffer_base), as gs_queue.c numbers them. */
enum RecordTexturePage { RECORD_TEXTURE_DRAW_PAGE = X2_GS_PAGE_OTHER, RECORD_TEXTURE_WORK_PAGE = X2_GS_PAGE_WORK };

/* The vertices of one record draw at most: the tunnel's fan has 1 + 9 per ring, fewer than 12 rings. */
#define RECORD_EMIT_VERTEX_MAX 192

static struct {
    int valid;               /* the draw has a target and a texture */
    int prim;                /* RecordPrim */
    ZrState state;
    unsigned int color;      /* the colour of the vertices that follow */
    Zr2dVertex window[3];    /* the first vertex of the primitive and the last two */
    int entered;             /* vertices entered */
    Zr2dVertex out[RECORD_EMIT_VERTEX_MAX];
    int outCount;
} recordEmit;

/* Draws what the draw has gathered. */
static void recordEmitFlush(void) {
    ZrFrame *frame = x2_frame_current();
    int i;

    if (frame != 0 && recordEmit.valid && recordEmit.outCount > 0) {
        zr_2d_set_state(frame, &recordEmit.state);
        if (recordEmit.prim == RECORD_PRIM_SPRITE) {
            for (i = 0; i + 1 < recordEmit.outCount; i += 2) {
                zr_2d_sprite(frame, &recordEmit.out[i]);
            }
        } else {
            zr_2d_triangles(frame, recordEmit.out, recordEmit.outCount);
        }
    }
    recordEmit.outCount = 0;
}

static void recordEmitOut(const Zr2dVertex *vertices, int count) {
    int i;

    if (recordEmit.outCount + count > RECORD_EMIT_VERTEX_MAX) {
        recordEmitFlush();
    }
    for (i = 0; i < count; i++) {
        recordEmit.out[recordEmit.outCount++] = vertices[i];
    }
}

/*
 * Starts a draw: the frame's page as the target, the texture page read through its capture (gs_queue.c), nearest
 * sampling (the original's TEX1_1 0), the depth test "greater or equal" without depth write, and the blend
 * (Cs - Cd) * As + Cd with the vertex alpha (the page's own alpha does not take part).
 */
static void recordEmitBegin(int texturePage, int prim) {
    int slot;

    recordEmit.prim = prim;
    recordEmit.entered = 0;
    recordEmit.outCount = 0;
    recordEmit.color = 0x80808080u;
    recordEmit.valid = 0;
    if (!x2_gsPageTarget(X2_GS_PAGE_FRAME)) {
        return;
    }
    slot = x2_gsPageTexture(texturePage);
    if (slot < 0) {
        return;
    }
    x2_gsPageState(&recordEmit.state, slot, 0, 0);
    recordEmit.state.blend = ZR_BLEND_NORMAL;
    recordEmit.state.depth_test = ZR_DEPTH_GEQUAL;
    recordEmit.valid = 1;
}

/* The colour of the vertices that follow (red in the low byte, alpha in the high byte, 0x80 is 1). */
static void recordEmitColor(unsigned int color) {
    recordEmit.color = color;
}

/*
 * One vertex: the texel (u, v) of the page and the screen pixel (x, y), both kept to sixteenths as the original's
 * registers held them; z is the 24-bit depth (the byte above it was the fog, which the draw does not use). A vertex
 * with kick completes a primitive with the ones before it (a sprite with the last one, a strip triangle with the
 * last two, a fan triangle with the first one and the last one); one without only enters.
 */
static void recordEmitVertex(float u, float v, float x, float y, int z, int kick) {
    Zr2dVertex vertex;
    Zr2dVertex primitive[3];

    x2_gsPageVertex(&vertex, (int)((x + 1792.0f) * 16.0f) - (1792 << 4), (int)((y + 1824.0f) * 16.0f) - (1824 << 4),
                    (uint32_t)z, recordEmit.color, (int)(u * 16.0f), (int)(v * 16.0f));
    if (kick) {
        switch (recordEmit.prim) {
        case RECORD_PRIM_SPRITE:
            if (recordEmit.entered >= 1) {
                primitive[0] = recordEmit.window[2];
                primitive[1] = vertex;
                /* A sprite has the colour and depth of its second vertex. */
                primitive[0].rgba = vertex.rgba;
                primitive[0].z = vertex.z;
                recordEmitOut(primitive, 2);
            }
            break;
        case RECORD_PRIM_TRISTRIP:
            if (recordEmit.entered >= 2) {
                primitive[0] = recordEmit.window[1];
                primitive[1] = recordEmit.window[2];
                primitive[2] = vertex;
                recordEmitOut(primitive, 3);
            }
            break;
        default:
            if (recordEmit.entered >= 2) {
                primitive[0] = recordEmit.window[0];
                primitive[1] = recordEmit.window[2];
                primitive[2] = vertex;
                recordEmitOut(primitive, 3);
            }
            break;
        }
    }
    if (recordEmit.entered == 0) {
        recordEmit.window[0] = vertex;
    }
    recordEmit.window[1] = recordEmit.window[2];
    recordEmit.window[2] = vertex;
    /* A sprite starts again after its second corner. */
    recordEmit.entered = recordEmit.prim == RECORD_PRIM_SPRITE && kick && recordEmit.entered >= 1 ? 0 : recordEmit.entered + 1;
}

/* Ends the draw: what it gathered is drawn. */
static void recordEmitEnd(void) {
    recordEmitFlush();
}

void x2_recordStepAngle(int stage);
int x2_recordStageSize(int mode, int fallback);
int x2_recordStageColor(int mode, int alpha);
int x2_recordPulseColor(void);

/* Draw handler of record type 1 (recordDrawHandlers[0]): one full-screen 512x448 sprite whose texture rectangle is
   inset by the stage's size, in the stage's color; at stage 2 the sprite is drawn a second time in the pulsing
   color. */
void x2_screenBlurDraw(GsQueueContext *record, XglPacket *unused) {
    int stage;
    int alpha;
    int z;
    unsigned int color;
    int size;

    stage = record->u.fade.stage;
    alpha = record->u.fade.alpha;
    z = record->u.fade.depth;
    x2_recordStepAngle(stage);
    color = x2_recordStageColor(stage, alpha);
    size = x2_recordStageSize(stage, alpha);
    recordEmitBegin(RECORD_TEXTURE_DRAW_PAGE, RECORD_PRIM_SPRITE);
    recordEmitColor(color);
    /* The sprite covers the screen, (0, 0) to (512, 448). */
    recordEmitVertex(size, size, 0.0f, 0.0f, z, 1);
    recordEmitVertex(0x200 - size, 0x1C0 - size, 512.0f, 448.0f, z, 1);
    if (stage == 2) {
        color = x2_recordPulseColor();
        recordEmitColor(color);
        recordEmitVertex(size, size, 0.0f, 0.0f, z, 1);
        recordEmitVertex(0x200 - size, 0x1C0 - size, 512.0f, 448.0f, z, 1);
    }
    recordEmitEnd();
}

/* Mode selector: mode 0 and 2 return fallback, mode 1 returns 5, anything else returns 0. */
int x2_recordStageSize(int mode, int fallback) {
    switch (mode) {
    case 0:
    case 2: return fallback;
    case 1: return 5;
    default: return 0;
    }
}

int x2_recordAngle = 0;

/* Sprite color of stage mode: grey 0x808080 under alpha at stage 1, the fixed 0x40808080 (alpha 0x40, whatever alpha
   is) at stage 0, at stage 2 the alpha 80 + 5 * sin(recordAngle degrees) put into 0..127 by xglWrapIntRange; 0 for any
   other stage. */
int x2_recordStageColor(int mode, int alpha) {
    switch (mode) {
    case 1: return (alpha << 24) | 0x808080;
    case 0: return 0x40808080;
    case 2:
        alpha = x2_xglWrapIntRange((int)(sinf(ZGS_DOUBLE_TO_FLOAT(x2_recordAngle * 3.141592 / 180.0)) * 5.0f + 80.0f),
                                   0, 0x7F);
        return (alpha << 24) | 0x808080;
    default: return 0;
    }
}


/* Pulsing color: grey 0x808080 under the alpha 80 + 5 * cos(recordAngle degrees), put into 0..127 by
   xglWrapIntRange. */
int x2_recordPulseColor(void) {
    int alpha;

    alpha =
        x2_xglWrapIntRange((int)(cosf(ZGS_DOUBLE_TO_FLOAT(x2_recordAngle * 3.141592 / 180.0)) * 5.0f + 80.0f), 0, 0x7F);
    return (alpha << 24) | 0x808080;
}

/* At stage 2, while updates are not suspended, steps the angle recordAngle by 92 and wraps it into 0..360. */
void x2_recordStepAngle(int stage) {
    if (x2_recordUpdatePaused == 0 && stage == 2) {
        x2_recordAngle += 0x5C;
        x2_recordAngle = x2_xglWrapIntRange(x2_recordAngle, 0, 0x168);
    }
}

/* Draw handler of record type 2 (recordDrawHandlers[1]): draws the record's texture (its tex0 word) over the whole
   512x448 screen through a type 20 sprite record. */
void x2_screenTextureDraw(GsQueueContext *record, XglPacket *packet) {
    GsQueueContext sprite;

    sprite.type = 0x14;
    sprite.u.queue.frame = 2;
    sprite.u.queue.tex0 = record->u.queue.tex0;
    sprite.u.queue.color = 0x80FFFFFF;
    sprite.u.queue.z = 0x7FFFFFFF;
    sprite.u.queue.count = 1;
    sprite.u.queue.textured = 1;
    sprite.u.queue.blend_kind = 0;
    sprite.u.queue.screen.top = 0;
    sprite.u.queue.screen.left = 0;
    sprite.u.queue.screen.right = 0x200;
    sprite.u.queue.screen.bottom = 0x1C0;
    sprite.u.queue.texture.top = 0;
    sprite.u.queue.texture.left = 0;
    sprite.u.queue.texture.right = 0x200;
    sprite.u.queue.texture.bottom = 0x1C0;
    x2_spriteBatchDraw(&sprite, packet);
}

void x2_recordAdvanceRingRadius(int step);
void x2_recordRingPoint(float *point, float *clampedPoint, float angle, float radius);
float x2_recordTunnelDegToRad = 0.0174532887f;
int x2_recordTunnelRadius = 380;

/* Ring spacing of the type 3 tunnel, the radius its first ring is kept below and the radius its rings stop at. */
#define RECORD_TUNNEL_RING_SPACING 25
#define RECORD_TUNNEL_WRAP_RADIUS 406
#define RECORD_TUNNEL_END_RADIUS 620

/* Draw handler of record type 3 (recordDrawHandlers[2]): a triangle fan from the screen centre through octagonal rings
   of
   radius recordTunnelRadius, recordTunnelRadius + RECORD_TUNNEL_RING_SPACING, ... below RECORD_TUNNEL_END_RADIUS
   (recordAdvanceRingRadius advances recordTunnelRadius by the record's step); each ring vertex takes its texture
   coordinates from the point clamped to radius 224, at the record's depth. */
void x2_tunnelFanDraw(GsQueueContext *record, XglPacket *unused) {
    int z;
    int radius;
    int side;
    float point[2];
    float clampedPoint[2];

    z = record->u.tunnel.depth;
    x2_recordAdvanceRingRadius(record->u.tunnel.step);
    recordEmitBegin(RECORD_TEXTURE_DRAW_PAGE, RECORD_PRIM_TRIFAN);
    recordEmitColor(0x00808080);
    /* The centre of the fan: the screen centre (256, 224). */
    recordEmitVertex(256.0f, 224.0f, 256.0f, 224.0f, z, 1);
    recordEmitColor(0x23808080);
    /* The first vertex of a ring does not draw; recordTunnelDegToRad converts degrees to radians. */
    for (radius = x2_recordTunnelRadius; radius < RECORD_TUNNEL_END_RADIUS; radius += RECORD_TUNNEL_RING_SPACING) {
        x2_recordRingPoint(point, clampedPoint, 0.0f, radius);
        recordEmitVertex(clampedPoint[0], clampedPoint[1], point[0], point[1], z, 0);
        for (side = 1; side <= 8; side++) {
            x2_recordRingPoint(point, clampedPoint, side * 45 * x2_recordTunnelDegToRad, radius);
            recordEmitVertex(clampedPoint[0], clampedPoint[1], point[0], point[1], z, 1);
        }
    }
    recordEmitEnd();
}

/* point: the screen position at angle (radians) and radius around the screen centre (256, 224); clampedPoint: the
   same with the radius clamped to 224. */
void x2_recordRingPoint(float *point, float *clampedPoint, float angle, float radius) {
    float cosine;
    float sine;

    cosine = cosf(angle);
    sine = sinf(angle);
    point[0] = radius * cosine + 256.0f;
    point[1] = radius * sine + 224.0f;
    if (radius > 224.0f) {
        radius = 224.0f;
    }
    clampedPoint[0] = radius * cosine + 256.0f;
    clampedPoint[1] = radius * sine + 224.0f;
}

/* While updates are not suspended, advances recordTunnelRadius by step and steps it back below
 * RECORD_TUNNEL_WRAP_RADIUS one ring spacing at a time. */
void x2_recordAdvanceRingRadius(int step) {
    if (x2_recordUpdatePaused == 0) {
        x2_recordTunnelRadius += step;
        while (x2_recordTunnelRadius >= RECORD_TUNNEL_WRAP_RADIUS) {
            x2_recordTunnelRadius -= RECORD_TUNNEL_RING_SPACING;
        }
    }
}

/* Row length of the cell grid: 50 x 50 flags (cleared by recordGridReset), of which recordGridWidth
 * x recordGridHeight are in use; randomCellsDraw indexes a cell as column + row * 50. */
#define RECORD_GRID_SIDE 50

int x2_recordGridWidth = 15;
int x2_recordGridHeight = 15;
/* The cell flags, RECORD_GRID_SIDE x RECORD_GRID_SIDE, 1 for a set cell. */
extern signed char x2_recordGridCells[];

/*
 * Draw handler of record type 4 (recordDrawHandlers[3]): sets random free cells of the grid until cellCount (clamped to
 * 0..width * height) are set, or clears random set ones down to it, then draws each set cell as one sprite of
 * 512 / width x 448 / height pixels at the record's depth, count times.
 */
void x2_randomCellsDraw(GsQueueContext *record, XglPacket *packet) {
    Vector4 position;
    Vector4 kickPosition;
    int pass;
    int depth;
    int cellHeight;
    int cellWidth;
    int cellTotal;
    int cellCount;
    int count;
    int filled;
    int row;
    int column;
    int toSet;
    int toClear;

    cellTotal = x2_recordGridHeight * x2_recordGridWidth;
    cellCount = record->u.gridFill.cellCount;
    count = record->u.queue.count;
    depth = record->u.queue.z;
    if (cellCount < 0) {
        cellCount = 0;
    }
    if (cellCount > cellTotal) {
        cellCount = cellTotal;
    }
    filled = 0;
    for (row = 0; row < x2_recordGridHeight; row++) {
        for (column = 0; column < x2_recordGridWidth; column++) {
            if (x2_recordGridCells[column + row * RECORD_GRID_SIDE] == 1) {
                filled++;
            }
        }
    }
    toSet = cellCount - filled;
    toClear = filled - cellCount;
    for (column = 0; column < toSet; column++) {
        signed char *cell;
        int randomColumn;
        int randomRow;

        do {
            randomColumn = x2_xglSRand() % x2_recordGridWidth;
            randomRow = x2_xglSRand() % x2_recordGridHeight;
            cell = &x2_recordGridCells[randomColumn + randomRow * RECORD_GRID_SIDE];
        } while (*cell == 1);
        *cell = 1;
    }
    for (column = 0; column < toClear; column++) {
        signed char *cell;
        int randomColumn;
        int randomRow;

        do {
            randomColumn = x2_xglSRand() % x2_recordGridWidth;
            randomRow = x2_xglSRand() % x2_recordGridHeight;
            cell = &x2_recordGridCells[randomColumn + randomRow * RECORD_GRID_SIDE];
        } while (*cell == 0);
        *cell = 0;
    }
    cellWidth = 512 / x2_recordGridWidth;
    cellHeight = 448 / x2_recordGridHeight;
    x2_gsQueueBeginSprites(record);
    for (pass = 0; pass < count; pass++) {
        for (row = 0; row < x2_recordGridHeight; row++) {
            for (column = 0; column < x2_recordGridWidth; column++) {
                if (x2_recordGridCells[column + row * RECORD_GRID_SIDE] != 0) {
                    position.x = cellWidth * column;
                    position.y = cellHeight * row;
                    position.z = depth;
                    kickPosition.x = cellWidth * (column + 1);
                    kickPosition.y = cellHeight * (row + 1);
                    kickPosition.z = depth;
                    x2_gsQueueAddTexturedVertex(packet, &position, &position, record);
                    x2_gsQueueAddTexturedKickVertex(packet, &kickPosition, &kickPosition, record);
                }
            }
        }
    }
    x2_gsQueueFlush(packet);
}

/* Clears the cell grid and sets its width and height (cells across and down). */
void x2_recordGridReset(int width, int height) {
    memset(x2_recordGridCells, 0, RECORD_GRID_SIDE * RECORD_GRID_SIDE * sizeof(x2_recordGridCells[0]));
    x2_recordGridWidth = width;
    x2_recordGridHeight = height;
}

/* Number of cells in the grid: width * height. */
int x2_recordGridCellCount(void) {
    return x2_recordGridWidth * x2_recordGridHeight;
}

void x2_recordStepWarp(void);
void x2_recordWarpCorner(Vector4 *result, int x, int y);

/*
 * Draw handler of record type 5 (recordDrawHandlers[4]): draws the screen texture as a triangle fan around the screen
 * centre (256, 224). The four edge midpoints move out by an eighth of the record's spread, each corner
 * by spread along one axis and half of it along the other, a quarter turn further at each corner. The fan goes
 * around twice and closes at its first point. Z and fog take the record's z word.
 */
void x2_screenSpreadFanDraw(GsQueueContext *record, XglPacket *unused) {
    int spread;
    int z;
    int eighth;
    int lap;

    spread = record->u.fan.spread;
    z = record->u.fan.z;
    eighth = spread >> 3;
    recordEmitBegin(RECORD_TEXTURE_WORK_PAGE, RECORD_PRIM_TRIFAN);
    recordEmitColor(0x40808080);
    recordEmitVertex(256, 224, 256, 224, z, 1);
    for (lap = 0; lap < 2; lap++) {
        int half = spread >> 1;

        recordEmitVertex(512, 224, 512 + eighth, 224, z, 1);
        recordEmitVertex(512, 448, 512 + spread, 448 + half, z, 1);
        recordEmitVertex(256, 448, 256, 448 + eighth, z, 1);
        recordEmitVertex(0, 448, -half, 448 + spread, z, 1);
        recordEmitVertex(0, 224, -eighth, 224, z, 1);
        recordEmitVertex(0, 0, -spread, -half, z, 1);
        recordEmitVertex(256, 0, 256, -eighth, z, 1);
        recordEmitVertex(512, 0, 512 + half, -spread, z, 1);
    }
    recordEmitVertex(512, 224, 512 + eighth, 224, z, 1);
    recordEmitEnd();
}

/*
 * Draw handler of record type 6 (recordDrawHandlers[5]): draws the 512 x 448 screen texture as one triangle fan of its
   four
 * corners, each corner moved by recordWarpCorner, at the record's z.
 */
void x2_screenWarpDraw(GsQueueContext *record, XglPacket *unused) {
    Vector4 point;
    int alpha;
    int z;

    alpha = record->u.warp.alpha;
    z = record->u.warp.z;
    x2_recordStepWarp();
    recordEmitBegin(RECORD_TEXTURE_DRAW_PAGE, RECORD_PRIM_TRIFAN);
    /* Grey 0x808080 with the record's alpha. */
    recordEmitColor((unsigned int)(alpha << 24 | 0x808080));
    x2_recordWarpCorner(&point, 0, 0);
    recordEmitVertex(0, 0, point.x, point.y, z, 1);
    x2_recordWarpCorner(&point, 512, 0);
    recordEmitVertex(512, 0, point.x, point.y, z, 1);
    x2_recordWarpCorner(&point, 512, 448);
    recordEmitVertex(512, 448, point.x, point.y, z, 1);
    x2_recordWarpCorner(&point, 0, 448);
    recordEmitVertex(0, 448, point.x, point.y, z, 1);
    recordEmitEnd();
}

float x2_recordWarpAngle = -1.37f;
float x2_recordWarpVelocity = 0.07f;

/* Integrates recordWarpAngle by recordWarpVelocity and stops the motion once it crosses -1.0f. */
void x2_recordStepWarp(void) {
    float velocity;
    float next;

    if (x2_recordUpdatePaused != 0) {
        return;
    }

    velocity = x2_recordWarpVelocity;
    next = x2_recordWarpAngle + velocity;
    x2_recordWarpAngle = next;
    if (velocity > 0.0f) {
        if (next > -1.0f) {
            x2_recordWarpVelocity = 0.0f;
        }
    } else {
        if (next < -1.0f) {
            x2_recordWarpVelocity = 0.0f;
        }
    }
}

const AlignedVector4 x2_recordWarpCenter = {256.0f, 224.0f, 0.0f, 0.0f};
const AlignedVector4 x2_recordWarpScale = {1.0f, 1.0f, 0.0f, 1.0f};
float x2_recordWarpDegToRad = 0.0174532887f;

/* Rotates the point (x, y) about recordWarpCenter by recordWarpAngle * recordWarpDegToRad, scales it by
 * recordWarpScale and stores the resulting x and y in result. */
void x2_recordWarpCorner(Vector4 *result, int x, int y) {
    AlignedVector4 point = {x, y, 0.0f, 0.0f};
    AlignedVector4 center = x2_recordWarpCenter;
    AlignedVector4 scale = x2_recordWarpScale;
    AlignedVector4 offset;
    Matrix4 rotation;
    Matrix scaling;
    float angle;

    angle = x2_recordWarpAngle * x2_recordWarpDegToRad;
    x2_xglMatrixUnit(rotation);
    x2_xglMatrixUnit(scaling.rows);
    x2_xglMatrixRotZ(rotation, rotation, angle);
    x2_xglMatrixScale(&scaling, &scaling, &scale);
    Vu0SubVector(&offset, &point, &center);
    x2_xglVectorMulMat(&offset, rotation, &offset);
    x2_xglVectorMulMat(&offset, scaling.rows, &offset);
    Vu0AddVector(&offset, &offset, &center);
    result->x = offset.x;
    result->y = offset.y;
}

/* Points on the ring: 0..360 degrees in 18-degree steps. */
#define RING_STEPS 21
#define RING_STEP_DEGREES 18

void x2_recordStepRing(void);
int x2_recordRingInnerColor(void);
int x2_recordRingOuterColor(void);
void x2_recordRingStep(float angle, Vector4 *screenPoints, Vector4 *texturePoints);
float x2_recordRingDegToRad = 0.0174532887f;

/*
 * Draw handler of record type 7 (recordDrawHandlers[6]): draws a textured ring as one triangle strip: for every step an
 * inner vertex (recordRingInnerColor's colour) and an outer one (recordRingOuterColor), Z and fog 0x7FFFFFFF.
 */
void x2_ringStripDraw(GsQueueContext *unusedRecord, XglPacket *unused) {
    Vector4 screenPoints;
    Vector4 texturePoints;
    unsigned int innerColor;
    unsigned int outerColor;
    int step;
    int degrees;

    x2_recordStepRing();
    innerColor = x2_recordRingInnerColor();
    outerColor = x2_recordRingOuterColor();
    recordEmitBegin(RECORD_TEXTURE_DRAW_PAGE, RECORD_PRIM_TRISTRIP);
    degrees = 0;
    for (step = 0; step < RING_STEPS; step++) {
        x2_recordRingStep((float)degrees * x2_recordRingDegToRad, &screenPoints, &texturePoints);
        recordEmitColor(innerColor);
        recordEmitVertex(texturePoints.x, texturePoints.y, screenPoints.x, screenPoints.y, 0x7FFFFFFF, 1);
        recordEmitColor(outerColor);
        recordEmitVertex(texturePoints.z, texturePoints.w, screenPoints.z, screenPoints.w, 0x7FFFFFFF, 1);
        degrees += RING_STEP_DEGREES;
    }
    recordEmitEnd();
}

void x2_recordStepRing(void) {}

int x2_recordRingInnerColor(void) {
    return 0x40808080;
}

int x2_recordRingOuterColor(void) {
    return 0x40808080;
}

/*
 * One step of the ring for angle: texturePoints gets the texture coordinates around (256, 224), radius 150 in x/y
 * and 300 in z/w; screenPoints the screen positions, radius 150 in x/y and 350 in z/w.
 */
void x2_recordRingStep(float angle, Vector4 *screenPoints, Vector4 *texturePoints) {
    float textureSin;
    float textureCos;
    float screenSin;
    float screenCos;
    float radius;

    radius = 150.0f;
    textureSin = sinf(angle);
    textureCos = cosf(angle);
    texturePoints->x = textureCos * radius + 256.0f;
    texturePoints->y = textureSin * radius + 224.0f;
    texturePoints->z = textureCos * 300.0f + 256.0f;
    texturePoints->w = textureSin * 300.0f + 224.0f;
    screenSin = sinf(angle);
    screenCos = cosf(angle);
    screenPoints->x = screenCos * radius + 256.0f;
    screenPoints->y = screenSin * radius + 224.0f;
    screenPoints->z = screenCos * 350.0f + 256.0f;
    screenPoints->w = screenSin * 350.0f + 224.0f;
}

/* Data of this file. */
void (*x2_recordDrawHandlers[22])(GsQueueContext *record, XglPacket *packet) = {x2_screenBlurDraw,        x2_screenTextureDraw,
                                                                             x2_tunnelFanDraw,         x2_randomCellsDraw,
                                                                             x2_screenSpreadFanDraw,   x2_screenWarpDraw,
                                                                             x2_ringStripDraw,         x2_recordDrawStrip,
                                                                             x2_recordDrawTurnColumns, x2_orbitDrawRing,
                                                                             x2_quadDrawPreset,        x2_quadDrawPresetUv,
                                                                             x2_circleDrawSegments,    x2_gridDrawCells,
                                                                             x2_recordSetAlphaFlags,   x2_quadDrawRotating,
                                                                             x2_pointGridDraw,         x2_quadOrbitGridDraw,
                                                                             x2_ringWaveGridDraw,      x2_spriteBatchDraw,
                                                                             x2_recordDrawNone,        0};
signed char x2_recordGridCells[2500] = {0};
