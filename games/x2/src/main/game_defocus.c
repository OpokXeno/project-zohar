#include "common.h"
#include "shared.h"
#include "main/xgl_2.h"
#include "main/xgl_task.h"
#include "main/game_defocus.h"
#include "main/xgl_packet.h"
#include "main/xgl_render.h"
#include "main/gr_screen.h"

typedef struct XglPacket XglPacket;

/* EE scratchpad RAM. */
#define SCRATCHPAD_BASE 0x70000000

#define NULL ((void *)0)
#define DEFOCUS_SCRATCH ((DefocusSolidPacket *)SCRATCHPAD_BASE)
/* VIF DIRECTHL code word with its quadword count (the low 16 bits). */
#define VIF_DIRECTHL(qwc) (0x51000000 | (qwc))
/* Low word of the packets' GIF tag: NLOOP 1 with EOP. */
#define DEFOCUS_PACKET_GIF_TAG 0x8001
#define DEFOCUS_SOLID_GS_MODE 0x30234000
#define DEFOCUS_SOLID_GS_REGISTERS 0x551
/* GS XY offsets (12.4 fixed point) of the 512x448 screen: the left / top edge
 * biased half a pixel, and the right / bottom edge one width / height later. */
#define DEFOCUS_SCREEN_X_BIAS 28664
#define DEFOCUS_SCREEN_Y_BIAS 29175
#define DEFOCUS_SCREEN_WIDTH_FIXED 8192
#define DEFOCUS_SCREEN_HEIGHT_FIXED 7168
#define DEFOCUS_SCREEN_X_END (DEFOCUS_SCREEN_X_BIAS + DEFOCUS_SCREEN_WIDTH_FIXED)
#define DEFOCUS_SCREEN_Y_END (DEFOCUS_SCREEN_Y_BIAS + DEFOCUS_SCREEN_HEIGHT_FIXED)
#define DEFOCUS_LAYER_COUNT 16
#define DEFOCUS_COLOR_NEUTRAL 0x80808080
/* DEFOCUS_COLOR_NEUTRAL's RGB with alpha 0x40 (half). */
#define DEFOCUS_COLOR_HALF_ALPHA 0x40808080
#define DEFOCUS_LAYER_PARAMETERS 16
#define DEFOCUS_HEAD_WORDS 16
#define DEFOCUS_SOLID_WORDS 20
#define DEFOCUS_TYPE05_PACKET ((DefocusTexturedPacket *)SCRATCHPAD_BASE)
#define DEFOCUS_WAVE_HEADER ((DefocusWaveHeader *)SCRATCHPAD_BASE)
#define DEFOCUS_WAVE_TABLE ((DefocusWaveTable *)SCRATCHPAD_BASE)
#define DEFOCUS_WAVE_SPRITE ((DefocusWaveSprite *)(SCRATCHPAD_BASE + 0x80))
#define DEFOCUS_RADIAL_VERTICES ((DefocusRadialVertex *)SCRATCHPAD_BASE)
#define DEFOCUS_STAR_HEADER ((DefocusStarHeader *)(SCRATCHPAD_BASE + 0x318))
#define DEFOCUS_STAR_STRIP ((DefocusStarVertex *)(SCRATCHPAD_BASE + 0x338))
#define DEFOCUS_STAR_WORD(index) (((int *)(SCRATCHPAD_BASE + 0x318))[index])
/* The scratchpad as raw words, for the packets whose layout is not modelled. */
#define DEFOCUS_SCRATCH_WORD(index) (((int *)SCRATCHPAD_BASE)[index])
#define DEFOCUS_RING_TABLE ((DefocusRingTable *)SCRATCHPAD_BASE)

/* Partial view of one GameDefocusParam entry: 16 entries, stride 0x44.
 * The first three bytes are used by the recovered state handlers and the
 * following sixteen words hold the settings copied by GameDefocusSet. */
typedef struct {
    u8 type;
    u8 state;
    u8 index;
    u8 unmodeled_03;
    int parameters[DEFOCUS_LAYER_PARAMETERS];
} DefocusLayer;

/* The word layout shared by the scratchpad packets below: a VIF DIRECTHL word, then the GIF tag
 * (gif_tag and gs_mode are the two words of its first doubleword: NLOOP/EOP, then PRE/PRIM/NREG;
 * gs_registers is the low word of REGS) and the packed GS register quadwords. Each XYZ2 vertex is
 * x, y, z and a word holding the ADC (no drawing kick) bit. */
typedef struct {
    u32 header[3];
    u32 vif_direct;
    u32 gif_tag;
    u32 gs_mode;
    u32 gs_registers;
    u32 header_padding;
    u32 red;
    u32 green;
    u32 blue;
    u32 alpha;
    u32 left;
    u32 top;
    u32 z;
    u32 adc;
    u32 right;
    u32 bottom;
    u32 second_z;
    u32 second_adc;
} DefocusSolidPacket;

/* Partial model of the fixed packet template; unknown words stay explicit. */
typedef struct DefocusSolidPacketHeader {
    u8 unmodeled_00[0x0c];
    u32 packet_tag_0c;
    u32 vu_memory_address_10;
    u32 packet_header_14;
    u32 packet_header_18;
    u32 unmodeled_1c;
    u32 packet_header_20;
    u32 unmodeled_24;
    u32 packet_header_28;
    u32 unmodeled_2c;
    u32 packet_header_30;
    u32 unmodeled_34;
    u32 packet_header_38;
    u32 unmodeled_3c;
} DefocusSolidPacketHeader;

typedef struct {
    u8 unmodeled_00[0x50];
    u64 texture;
    u8 unmodeled_58[8];
} DefocusTexturedHeader;

typedef struct {
    u32 header[3];
    u32 vif_direct;
    u32 gif_tag;
    u32 gs_mode;
    u32 gs_registers;
    u32 header_padding;
    u32 red;
    u32 green;
    u32 blue;
    u32 alpha;
    u32 first_u;
    u32 first_v;
    u32 unmodeled_38[2];
    int left;
    int top;
    u32 z;
    u32 adc;
    u32 second_u;
    u32 second_v;
    u32 unmodeled_58[2];
    int right;
    int bottom;
    u32 second_z;
    u32 second_adc;
} DefocusTexturedPacket;

typedef struct {
    u64 unmodeled_00[12];
    u64 framebuffer;
    u64 frame_register;
    u64 texture;
    u64 unmodeled_78[15];
} DefocusCopyPacket;

typedef struct {
    u64 unmodeled_00[6];
    u64 source_frame;
    u64 frame_register;
    u64 color[2];
    u64 top_left;
    int first_z;
    u32 first_adc;
    u64 bottom_right;
    int second_z;
    u32 second_adc;
    u64 unmodeled_70[2];
    u64 destination_frame;
    u64 destination_register;
} DefocusTintPacket;

typedef struct {
    u32 unmodeled_00[20];
    u64 texture;
    u64 unmodeled_58;
    u64 texture_dimensions;
    u64 unmodeled_68;
} DefocusType05Header;

typedef struct {
    u8 unmodeled_00[0x20];
    u64 texture;
    u8 unmodeled_28[0x48];
} DefocusCopyTemplate;

typedef struct {
    u32 header[3];
    u32 vif_direct;
    u32 gif_tag;
    u32 gs_mode;
    u32 gs_registers;
    u32 header_padding;
    u32 red;
    u32 green;
    u32 blue;
    u32 alpha;
    u32 sprite_tag_low;
    u32 sprite_tag_high;
    u32 sprite_registers;
    u32 sprite_padding;
} DefocusWaveHeader;

typedef struct {
    int x[17];
    int y[17];
} DefocusWaveTable;

typedef struct {
    u32 first_u;
    u32 first_v;
    u32 unmodeled_08[2];
    int left;
    int top;
    u32 z;
    u32 adc;
    u32 second_u;
    u32 second_v;
    u32 unmodeled_28[2];
    int right;
    int bottom;
    u32 second_z;
    u32 second_adc;
} DefocusWaveSprite;

typedef struct {
    int u;
    int v;
    u32 unmodeled_08[2];
    int x;
    int y;
    u32 z;
    u32 adc;
} DefocusRadialVertex;

typedef struct {
    u32 header[3];
    u32 vif_direct;
    u32 gif_tag;
    u32 gs_mode;
    u32 gs_registers;
    u32 header_padding;
} DefocusStarHeader;

typedef struct {
    int x;
    int y;
} DefocusRingPoint;

typedef struct {
    DefocusRingPoint inner[33];
    DefocusRingPoint middle[33];
    DefocusRingPoint outer[33];
} DefocusRingTable;

typedef struct {
    int red;
    int green;
    int blue;
    int alpha;
    int x;
    int y;
    int z;
    int adc;
} DefocusStarVertex;

extern DefocusLayer x2_GameDefocusParam[DEFOCUS_LAYER_COUNT];
extern void (*DefocusMainTypeTable[11])(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMain(XglPacket *packet);
static void DefocusMainType09Final(DefocusLayer *layer);
void x2_DefocusMainType01(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType06(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType02(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType07(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType11(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType09(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType03(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType05(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType08(DefocusLayer *layer, XglPacket *packet);
void x2_DefocusMainType10(DefocusLayer *layer, XglPacket *packet);
extern DefocusSolidPacketHeader x2_Head_6_002BC5C0;
extern DefocusCopyPacket x2_TestPrim_1;
extern DefocusTintPacket x2_TestPrim_2;
extern u64 x2_TestPrim_3[6];
extern DefocusTexturedHeader x2_Head_0;
extern DefocusTexturedHeader x2_Head_4_002BC4F0;
extern DefocusType05Header x2_Head_5;
extern DefocusCopyTemplate x2_Copy_10;
extern DefocusTexturedHeader x2_Head_11;
extern u64 Head_13[10];
extern u64 Tail_15[8];
extern DefocusTexturedHeader x2_Head_12;
extern DefocusTexturedHeader x2_Head_7;
extern DefocusSolidPacketHeader x2_Head_8;
extern u8 x2_rate_9[48];

static u64 GetTex0(int type, int tex_cc) {
    switch (type) {
    case 0:
        return ((u64)0x24020000 | (u64)(x2_sRender.display_buffer_base << 5) | ((u64)0x9000 << 18) |
                ((u64)(u32)tex_cc << 34));
    case 1:
        return ((u64)0x24020000 | (u64)(x2_sRender.draw_buffer_base << 5) | ((u64)0x9000 << 18) |
                ((u64)(u32)tex_cc << 34));
    case 2:
        return ((u64)0x24020000 | (u64)(x2_sRender.vram.work_buffer_base << 5) | ((u64)0x9000 << 18) |
                ((u64)(u32)tex_cc << 34));
    default: return 0;
    }
}

void x2_DefocusMainType01(DefocusLayer *layer, XglPacket *packet) {
    DefocusTexturedPacket *draw = (DefocusTexturedPacket *)SCRATCHPAD_BASE;
    u8 *color;
    int right;
    int bottom;
    u32 depth;
    u32 repeat = 0;

    x2_Head_0.texture = GetTex0(layer->parameters[0], 0);
    draw->vif_direct = VIF_DIRECTHL(6);
    draw->gif_tag = DEFOCUS_PACKET_GIF_TAG;
    draw->gs_mode = 0x50ab4000;
    draw->gs_registers = 0x53531;
    draw->header[0] = 0;
    draw->header[1] = 0;
    draw->header[2] = 0;
    draw->header_padding = 0;
    color = (u8 *)&layer->parameters[3];
    draw->red = color[0];
    draw->green = color[1];
    draw->blue = color[2];
    draw->alpha = color[3];
    draw->second_u = DEFOCUS_SCREEN_WIDTH_FIXED;
    draw->first_u = 0;
    draw->left = (layer->parameters[4] << 4) + DEFOCUS_SCREEN_X_BIAS;
    right = layer->parameters[4] + layer->parameters[6];
    draw->second_v = DEFOCUS_SCREEN_HEIGHT_FIXED;
    draw->first_v = 0;
    draw->right = (right << 4) + DEFOCUS_SCREEN_X_END;
    draw->top = (layer->parameters[5] << 4) + DEFOCUS_SCREEN_Y_BIAS;
    bottom = layer->parameters[5] + layer->parameters[7];
    draw->bottom = (bottom << 4) + DEFOCUS_SCREEN_Y_END;
    depth = layer->parameters[2];
    draw->second_z = depth;
    draw->z = depth;
    draw->second_adc = 0;
    draw->adc = 0;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_Head_0, 24);
    if (layer->parameters[1] != 0) {
        do {
            repeat++;
            sceVif1PkAddDataN(packet, draw, 28);
        } while (repeat < (u32)layer->parameters[1]);
    }
}

void x2_DefocusMainType02(DefocusLayer *layer, XglPacket *packet) {
    int depth;

    x2_TestPrim_1.framebuffer = (u64)x2_sRender.vram.work_buffer_base | 0x80000;
    x2_TestPrim_1.texture = (u64)0x24020000 | (x2_sRender.display_buffer_base << 5) | ((u64)0xc800 << 19);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_TestPrim_1, 60);
    depth = layer->parameters[1];
    if (depth != 0) {
        x2_TestPrim_2.first_z = depth;
        x2_TestPrim_2.source_frame = (u64)x2_sRender.vram.work_buffer_base | 0x80000;
        x2_TestPrim_2.second_z = layer->parameters[1];
        x2_TestPrim_2.destination_frame = (u64)x2_sRender.display_buffer_base | 0x80000;
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, &x2_TestPrim_2, 36);
        return;
    }
    x2_TestPrim_3[4] = (u64)x2_sRender.display_buffer_base | 0x80000;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, x2_TestPrim_3, 12);
}

void x2_DefocusMainType03(DefocusLayer *layer, XglPacket *packet) {
    DefocusTexturedPacket *draw = (DefocusTexturedPacket *)SCRATCHPAD_BASE;
    u8 *color;
    int right;
    int bottom;
    int bottom_origin;
    int bottom_extent;
    u32 repeat = 0;

    x2_Head_4_002BC4F0.texture = GetTex0(2, 1);
    draw->vif_direct = VIF_DIRECTHL(6);
    draw->gif_tag = DEFOCUS_PACKET_GIF_TAG;
    draw->gs_mode = 0x50ab4000;
    draw->gs_registers = 0x53531;
    draw->header[0] = 0;
    draw->header[1] = 0;
    draw->header[2] = 0;
    draw->header_padding = 0;
    color = (u8 *)&layer->parameters[1];
    draw->red = color[0];
    draw->green = color[1];
    draw->blue = color[2];
    draw->alpha = color[3];
    draw->second_u = DEFOCUS_SCREEN_WIDTH_FIXED;
    draw->first_u = 0;
    draw->left = (layer->parameters[2] << 4) + DEFOCUS_SCREEN_X_BIAS;
    right = layer->parameters[2] + layer->parameters[4];
    draw->second_v = DEFOCUS_SCREEN_HEIGHT_FIXED;
    draw->first_v = 0;
    draw->right = (right << 4) + DEFOCUS_SCREEN_X_END;
    draw->top = (layer->parameters[3] << 4) + DEFOCUS_SCREEN_Y_BIAS;
    bottom_origin = layer->parameters[3];
    bottom_extent = layer->parameters[5];
    draw->second_z = 0xffffffff;
    draw->z = 0xffffffff;
    bottom = bottom_origin + bottom_extent;
    draw->bottom = (bottom << 4) + DEFOCUS_SCREEN_Y_END;
    draw->second_adc = 0;
    draw->adc = 0;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_Head_4_002BC4F0, 24);
    if (layer->parameters[0] != 0) {
        do {
            repeat++;
            sceVif1PkAddDataN(packet, draw, 28);
        } while (repeat < (u32)layer->parameters[0]);
    }
}

void x2_DefocusMainType05(DefocusLayer *layer, XglPacket *packet) {
    const u8 *color;
    int x;
    int y;
    int right;
    int bottom;
    u32 depth;
    u64 texture;
    u64 width_dimensions;
    u64 height_dimensions;
    u64 texture_dimensions;

    texture = GetTex0(0, 0);
    x2_Head_5.texture = texture;
    width_dimensions = (((long long)layer->parameters[6] ^ 0x3ffULL) << 4) | 15;
    height_dimensions = ((long long)layer->parameters[7] ^ 0x3ffULL) << 24;
    texture_dimensions = width_dimensions | height_dimensions;
    x2_Head_5.texture_dimensions = texture_dimensions;
    DEFOCUS_TYPE05_PACKET->vif_direct = VIF_DIRECTHL(6);
    DEFOCUS_TYPE05_PACKET->gif_tag = DEFOCUS_PACKET_GIF_TAG;
    DEFOCUS_TYPE05_PACKET->header[0] = 0;
    DEFOCUS_TYPE05_PACKET->header[1] = 0;
    DEFOCUS_TYPE05_PACKET->header[2] = 0;
    DEFOCUS_TYPE05_PACKET->gs_mode = 0x50ab4000;
    DEFOCUS_TYPE05_PACKET->gs_registers = 0x53531;
    DEFOCUS_TYPE05_PACKET->header_padding = 0;
    color = (const u8 *)&layer->parameters[1];
    DEFOCUS_TYPE05_PACKET->red = color[0];
    DEFOCUS_TYPE05_PACKET->green = color[1];
    DEFOCUS_TYPE05_PACKET->blue = color[2];
    DEFOCUS_TYPE05_PACKET->alpha = color[3];
    x = layer->parameters[2] << 4;
    DEFOCUS_TYPE05_PACKET->first_u = x;
    DEFOCUS_TYPE05_PACKET->left = x + DEFOCUS_SCREEN_X_BIAS;
    y = layer->parameters[3] << 4;
    DEFOCUS_TYPE05_PACKET->first_v = y;
    DEFOCUS_TYPE05_PACKET->top = y + DEFOCUS_SCREEN_Y_BIAS;
    right = (layer->parameters[2] + layer->parameters[4]) << 4;
    DEFOCUS_TYPE05_PACKET->second_u = right;
    DEFOCUS_TYPE05_PACKET->right = right + DEFOCUS_SCREEN_X_BIAS;
    bottom = (layer->parameters[3] + layer->parameters[5]) << 4;
    DEFOCUS_TYPE05_PACKET->second_v = bottom;
    DEFOCUS_TYPE05_PACKET->bottom = bottom + DEFOCUS_SCREEN_Y_BIAS;
    depth = layer->parameters[0];
    DEFOCUS_TYPE05_PACKET->second_adc = 0;
    DEFOCUS_TYPE05_PACKET->second_z = depth;
    DEFOCUS_TYPE05_PACKET->z = depth;
    DEFOCUS_TYPE05_PACKET->adc = 0;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_Head_5, 28);
    sceVif1PkAddDataN(packet, DEFOCUS_TYPE05_PACKET, 28);
}

void x2_DefocusMainType06(DefocusLayer *layer, XglPacket *packet) {
    DefocusSolidPacket *draw;
    unsigned char *color;
    u32 left;
    u32 top;
    u32 depth;

    draw = DEFOCUS_SCRATCH;
    color = (unsigned char *)&layer->parameters[1];
    draw->vif_direct = VIF_DIRECTHL(4);
    draw->gif_tag = DEFOCUS_PACKET_GIF_TAG;
    draw->gs_mode = DEFOCUS_SOLID_GS_MODE;
    draw->gs_registers = DEFOCUS_SOLID_GS_REGISTERS;
    draw->header[0] = 0;
    draw->header[1] = 0;
    draw->header[2] = 0;
    draw->header_padding = 0;
    draw->red = color[0];
    draw->green = color[1];
    draw->blue = color[2];
    draw->alpha = color[3];
    left = ((u32)layer->parameters[2] << 4) + DEFOCUS_SCREEN_X_BIAS;
    draw->left = left;
    draw->right = left + ((u32)layer->parameters[4] << 4);
    top = ((u32)layer->parameters[3] << 4) + DEFOCUS_SCREEN_Y_BIAS;
    draw->top = top;
    draw->bottom = top + ((u32)layer->parameters[5] << 4);
    depth = layer->parameters[0];
    draw->z = depth;
    draw->second_z = depth;
    draw->adc = 0;
    draw->second_adc = 0;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_Head_6_002BC5C0, DEFOCUS_HEAD_WORDS);
    sceVif1PkAddDataN(packet, DEFOCUS_SCRATCH, DEFOCUS_SOLID_WORDS);
}

void x2_DefocusMainType07(DefocusLayer *layer, XglPacket *packet) {
    const u8 *color;
    float angle;
    float next_angle;
    float sin_angle;
    float cos_angle;
    float sin_next;
    float cos_next;
    float uv_radius_x;
    float uv_radius_y;
    float screen_radius_x;
    float screen_radius_y;
    int ring;
    int step;
    int offset_u;
    int offset_v;
    int offset_x;
    int offset_y;
    u32 flags;
    u32 skip_flag = 0x8000;
    DefocusWaveHeader *header = DEFOCUS_WAVE_HEADER;

    x2_Head_7.texture = GetTex0(2, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_Head_7, 24);
    header->vif_direct = 0x51000443;
    header->gs_mode = 0x10aa4000;
    header->gif_tag = 1;
    header->gs_registers = 1;
    header->header[0] = 0;
    header->header[1] = 0;
    header->header[2] = 0;
    header->header_padding = 0;
    color = (const u8 *)&layer->parameters[1];
    header->red = color[0];
    header->green = color[1];
    header->blue = color[2];
    header->alpha = color[3];
    header->sprite_tag_low = 0x8220;
    header->sprite_tag_high = 0x20000000;
    header->sprite_registers = 0x53;
    header->sprite_padding = 0;
    sceVif1PkAddDataN(packet, DEFOCUS_WAVE_HEADER, 16);
    for (ring = 0; ring < 32; ring++) {
        angle = x2_I2F(ring) * 0.03125f * 2.0f * 3.1415927f;
        next_angle = x2_I2F(ring + 1) * 0.03125f * 2.0f * 3.1415927f;
        sin_angle = x2_xglSin(angle);
        cos_angle = x2_xglCos(angle);
        sin_next = x2_xglSin(next_angle);
        cos_next = x2_xglCos(next_angle);
        for (step = 0; step < 8; step++) {
            flags = 0;
            if (step == 0) {
                flags = skip_flag;
            }
            screen_radius_x = x2_I2F(layer->parameters[4] * (8 - step)) * 0.125f;
            screen_radius_y = x2_I2F(layer->parameters[5] * (8 - step)) * 0.125f;
            uv_radius_x =
                x2_I2F(layer->parameters[4]) - x2_I2F(layer->parameters[4] * step * layer->parameters[6]) * 0.00048828125f;
            uv_radius_y =
                x2_I2F(layer->parameters[5]) - x2_I2F(layer->parameters[5] * step * layer->parameters[6]) * 0.00048828125f;
            offset_u = x2_F2I(cos_angle * uv_radius_x);
            offset_v = x2_F2I(sin_angle * uv_radius_y);
            offset_x = x2_F2I(cos_angle * screen_radius_x);
            offset_y = x2_F2I(sin_angle * screen_radius_y);
            DEFOCUS_SCRATCH_WORD(0) = (layer->parameters[2] + offset_u) << 4;
            DEFOCUS_SCRATCH_WORD(1) = (layer->parameters[3] + offset_v) << 4;
            DEFOCUS_SCRATCH_WORD(4) = ((layer->parameters[2] + offset_x) << 4) + DEFOCUS_SCREEN_X_BIAS;
            DEFOCUS_SCRATCH_WORD(5) = ((layer->parameters[3] + offset_y) << 4) + DEFOCUS_SCREEN_Y_BIAS;
            DEFOCUS_SCRATCH_WORD(6) = layer->parameters[0];
            DEFOCUS_SCRATCH_WORD(7) = flags;
            offset_u = x2_F2I(cos_next * uv_radius_x);
            offset_v = x2_F2I(sin_next * uv_radius_y);
            offset_x = x2_F2I(cos_next * screen_radius_x);
            offset_y = x2_F2I(sin_next * screen_radius_y);
            DEFOCUS_SCRATCH_WORD(8) = (layer->parameters[2] + offset_u) << 4;
            DEFOCUS_SCRATCH_WORD(9) = (layer->parameters[3] + offset_v) << 4;
            DEFOCUS_SCRATCH_WORD(12) = ((layer->parameters[2] + offset_x) << 4) + DEFOCUS_SCREEN_X_BIAS;
            DEFOCUS_SCRATCH_WORD(13) = ((layer->parameters[3] + offset_y) << 4) + DEFOCUS_SCREEN_Y_BIAS;
            DEFOCUS_SCRATCH_WORD(14) = layer->parameters[0];
            DEFOCUS_SCRATCH_WORD(15) = flags;
            sceVif1PkAddDataN(packet, DEFOCUS_RADIAL_VERTICES, 16);
        }
        DEFOCUS_SCRATCH_WORD(0) = layer->parameters[2] << 4;
        DEFOCUS_SCRATCH_WORD(1) = layer->parameters[3] << 4;
        DEFOCUS_SCRATCH_WORD(4) = (layer->parameters[2] << 4) + DEFOCUS_SCREEN_X_BIAS;
        DEFOCUS_SCRATCH_WORD(5) = (layer->parameters[3] << 4) + DEFOCUS_SCREEN_Y_BIAS;
        DEFOCUS_SCRATCH_WORD(6) = layer->parameters[0];
        DEFOCUS_SCRATCH_WORD(7) = 0;
        sceVif1PkAddDataN(packet, DEFOCUS_RADIAL_VERTICES, 8);
    }
}

void x2_DefocusMainType08(DefocusLayer *layer, XglPacket *packet) {
    DefocusStarHeader *header = DEFOCUS_STAR_HEADER;
    float base_angle;
    float spread;
    float angle;
    float sine;
    float cosine;
    u32 index = 0;
    int x;
    int y;
    int spark_depth;
    int spark_x;
    int spark_y;
    int along_x;
    int along_y;
    int across_x;
    int across_y;
    int segment;
    int depth;
    int ring;
    u32 row;
    u32 spawn_x;
    u32 spawn_y;
    u32 lifetime;
    u32 *slot;
    int *parameters;
    DefocusStarVertex *strip;
    u32 phase;
    int inner_brightness;
    int inner_next_brightness;
    int middle_brightness;
    int middle_next_brightness;
    int outer_brightness;
    int outer_next_brightness;
    int middle_rate;
    int middle_next_rate;

    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_Head_8, 16);
    header->vif_direct = VIF_DIRECTHL(9);
    header->gif_tag = DEFOCUS_PACKET_GIF_TAG;
    header->gs_mode = 0x8026c000;
    header->gs_registers = 0x55555151;
    header->header[0] = 0;
    header->header[1] = 0;
    header->header[2] = 0;
    header->header_padding = 0;
    base_angle = x2_I2F(layer->parameters[3]) / 180.0f * 3.1415927f;
    spread = x2_I2F(layer->parameters[4]) / 180.0f * 3.1415927f;
    spark_depth = layer->parameters[0];
    if (layer->parameters[2] != 0) {
        do {
            index++;
            spark_x = x2_xglSRand() & 0x1fff;
            spark_y = x2_xglSRand() & 0x1fff;
            angle = base_angle + (x2_xglFRand() - 1.5f) * spread;
            spark_x += 28672;
            spark_y += 29184;
            along_x = x2_F2I(x2_xglCos(angle) * 4.0f * 16.0f);
            along_y = x2_F2I(x2_xglSin(angle) * 4.0f * 16.0f);
            across_x = x2_F2I(x2_xglSin(angle) * 128.0f * 16.0f);
            across_y = x2_F2I(-x2_xglCos(angle) * 128.0f * 16.0f);
            DEFOCUS_STAR_WORD(8) = 255;
            DEFOCUS_STAR_WORD(9) = 255;
            DEFOCUS_STAR_WORD(10) = 255;
            DEFOCUS_STAR_WORD(11) = 64;
            DEFOCUS_STAR_WORD(12) = spark_x;
            DEFOCUS_STAR_WORD(13) = spark_y;
            DEFOCUS_STAR_WORD(14) = spark_depth;
            DEFOCUS_STAR_WORD(15) = 0;
            DEFOCUS_STAR_WORD(16) = 255;
            DEFOCUS_STAR_WORD(17) = 255;
            DEFOCUS_STAR_WORD(18) = 255;
            DEFOCUS_STAR_WORD(19) = 0;
            DEFOCUS_STAR_WORD(20) = spark_x + along_x;
            DEFOCUS_STAR_WORD(21) = spark_y + along_y;
            DEFOCUS_STAR_WORD(36) = spark_x + along_x;
            DEFOCUS_STAR_WORD(37) = spark_y + along_y;
            DEFOCUS_STAR_WORD(22) = spark_depth;
            DEFOCUS_STAR_WORD(38) = spark_depth;
            DEFOCUS_STAR_WORD(23) = 0;
            DEFOCUS_STAR_WORD(39) = 0;
            DEFOCUS_STAR_WORD(24) = spark_x + across_x;
            DEFOCUS_STAR_WORD(25) = spark_y + across_y;
            DEFOCUS_STAR_WORD(26) = spark_depth;
            DEFOCUS_STAR_WORD(27) = 0;
            DEFOCUS_STAR_WORD(28) = spark_x - along_x;
            DEFOCUS_STAR_WORD(29) = spark_y - along_y;
            DEFOCUS_STAR_WORD(30) = spark_depth;
            DEFOCUS_STAR_WORD(31) = 0;
            DEFOCUS_STAR_WORD(32) = spark_x - across_x;
            DEFOCUS_STAR_WORD(33) = spark_y - across_y;
            DEFOCUS_STAR_WORD(34) = spark_depth;
            DEFOCUS_STAR_WORD(35) = 0;
            sceVif1PkAddDataN(packet, DEFOCUS_STAR_HEADER, 40);
        } while (index < (u32)layer->parameters[2]);
    }
    for (ring = 0; ring <= 32; ring++) {
        sine = x2_xglSin(x2_I2F(ring) * 2.0f * 3.1415927f * (1.0f / 32.0f));
        cosine = x2_xglCos(x2_I2F(ring) * 2.0f * 3.1415927f * (1.0f / 32.0f));
        DEFOCUS_RING_TABLE->inner[ring].x = x2_F2I(cosine * 8.0f * 16.0f);
        DEFOCUS_RING_TABLE->inner[ring].y = x2_F2I(sine * 8.0f * 16.0f);
        DEFOCUS_RING_TABLE->middle[ring].x = x2_F2I(cosine * 28.0f * 16.0f);
        DEFOCUS_RING_TABLE->middle[ring].y = x2_F2I(sine * 28.0f * 16.0f);
        DEFOCUS_RING_TABLE->outer[ring].x = x2_F2I(cosine * 48.0f * 16.0f);
        DEFOCUS_RING_TABLE->outer[ring].y = x2_F2I(sine * 48.0f * 16.0f);
    }
    DEFOCUS_STAR_WORD(3) = 0x51000181;
    DEFOCUS_STAR_WORD(4) = 0x80c0;
    DEFOCUS_STAR_WORD(5) = 0x20264000;
    DEFOCUS_STAR_WORD(6) = 0x51;
    DEFOCUS_STAR_WORD(0) = 0;
    DEFOCUS_STAR_WORD(1) = 0;
    DEFOCUS_STAR_WORD(2) = 0;
    DEFOCUS_STAR_WORD(7) = 0;
    for (row = 0; row < (u32)layer->parameters[5]; row++) {
        slot = (u32 *)&layer->parameters[8 + row];
        strip = DEFOCUS_STAR_STRIP;
        if ((*slot >> 24) == 0) {
            spawn_x = x2_xglSRand();
            spawn_y = x2_xglSRand();
            lifetime = x2_xglSRand();
            *slot = ((((spawn_x & 0x1fff) + 28672) & 0xfff0) << 8) + (((spawn_y & 0x1fff) + 29184) >> 4) +
                    ((lifetime % (u32)layer->parameters[6] + 1) << 24);
        }
        *slot -= 0x1000000;
        x = (*slot >> 8) & 0xfff0;
        y = (*slot << 4) & 0xfff0;
        parameters = layer->parameters;
        depth = *parameters;
        phase = x2_xglSRand() & 3;
        /* Each of the six strip vertices per segment takes brightness 255 when its rate_9 entry
         * has bit 0 clear, else 0. */
        for (segment = 0; segment < 32; segment++) {
            inner_brightness = 0;
            if (!(x2_rate_9[phase + segment] & 1)) {
                inner_brightness = 255;
            }
            strip[0].red = inner_brightness;
            strip[0].green = inner_brightness;
            strip[0].blue = inner_brightness;
            strip[0].alpha = 0;
            strip[0].x = x + DEFOCUS_RING_TABLE->inner[segment].x;
            strip[0].y = y + DEFOCUS_RING_TABLE->inner[segment].y;
            strip[0].z = depth;
            strip[0].adc = 0x8000;
            inner_next_brightness = 0;
            if (!(x2_rate_9[phase + segment + 1] & 1)) {
                inner_next_brightness = 255;
            }
            strip[1].alpha = 0;
            strip[1].red = inner_next_brightness;
            strip[1].green = inner_next_brightness;
            strip[1].blue = inner_next_brightness;
            strip[1].x = x + DEFOCUS_RING_TABLE->inner[segment + 1].x;
            strip[1].y = y + DEFOCUS_RING_TABLE->inner[segment + 1].y;
            strip[1].z = depth;
            strip[1].adc = 0x8000;
            middle_rate = x2_rate_9[phase + segment];
            middle_brightness = 0;
            if (!(middle_rate & 1)) {
                middle_brightness = 255;
            }
            strip[2].alpha = middle_rate;
            strip[2].red = middle_brightness;
            strip[2].green = middle_brightness;
            strip[2].blue = middle_brightness;
            strip[2].x = x + DEFOCUS_RING_TABLE->middle[segment].x;
            strip[2].y = y + DEFOCUS_RING_TABLE->middle[segment].y;
            strip[2].z = depth;
            strip[2].adc = 0;
            middle_next_rate = x2_rate_9[phase + segment + 1];
            middle_next_brightness = 0;
            if (!(middle_next_rate & 1)) {
                middle_next_brightness = 255;
            }
            strip[3].red = middle_next_brightness;
            strip[3].green = middle_next_brightness;
            strip[3].blue = middle_next_brightness;
            strip[3].alpha = middle_next_rate;
            strip[3].x = x + DEFOCUS_RING_TABLE->middle[segment + 1].x;
            strip[3].y = y + DEFOCUS_RING_TABLE->middle[segment + 1].y;
            strip[3].z = depth;
            strip[3].adc = 0;
            outer_brightness = 0;
            if (!(x2_rate_9[phase + segment] & 1)) {
                outer_brightness = 255;
            }
            strip[4].red = outer_brightness;
            strip[4].green = outer_brightness;
            strip[4].blue = outer_brightness;
            strip[4].alpha = 0;
            strip[4].x = x + DEFOCUS_RING_TABLE->outer[segment].x;
            strip[4].y = y + DEFOCUS_RING_TABLE->outer[segment].y;
            strip[4].z = depth;
            strip[4].adc = 0;
            outer_next_brightness = 0;
            if (!(x2_rate_9[phase + segment + 1] & 1)) {
                outer_next_brightness = 255;
            }
            strip[5].red = outer_next_brightness;
            strip[5].green = outer_next_brightness;
            strip[5].blue = outer_next_brightness;
            strip[5].alpha = 0;
            strip[5].x = x + DEFOCUS_RING_TABLE->outer[segment + 1].x;
            strip[5].y = y + DEFOCUS_RING_TABLE->outer[segment + 1].y;
            strip[5].z = depth;
            strip[5].adc = 0;
            strip += 6;
        }
        sceVif1PkAddDataN(packet, DEFOCUS_STAR_HEADER, 1544);
    }
}

void x2_DefocusMainType09(DefocusLayer *layer, XglPacket *packet) {
    u64 *extbuf;

    if (layer->state == 0) {
        layer->parameters[0] = x2_ScanLineInterpolate;
        layer->parameters[1] = (u32)x2_DispEnv.flags & 1;
        if (layer->parameters[2] == 0) {
            x2_ScanLineInterpolate = 2;
        }
        layer->state = 1;
    } else {
        x2_ScanLineInterpolate = 2;
        x2_DispEnv.dispfb2.field.fbp = x2_sRender.vram.work_buffer_base;
        x2_DispEnv.pmode.en1 = 1;
        x2_DispEnv.pmode.alp = 255;
        x2_DispEnv.display2.field.dy = x2_DispEnv.display1.field.dy;
    }
    extbuf = &x2_DispEnv.extbuf;
    *extbuf = 0x2120000 | (x2_sRender.vram.work_buffer_base << 5);
    x2_DispEnv.extdata.field.sx = x2_DispEnv.display1.field.dx + 7;
    x2_DispEnv.extdata.field.sy = x2_DispEnv.display1.field.dy / 2;
    x2_DispEnv.extdata.field.smph = x2_DispEnv.display1.field.magh;
    x2_DispEnv.extdata.field.smpv = x2_DispEnv.display1.field.magv;
    x2_DispEnv.extdata.field.ww = 511;
    x2_DispEnv.extdata.field.wh = 223;
    x2_DispEnv.extwrite |= 1;
}

static void DefocusMainType09Final(DefocusLayer *layer) {
    u64 enable = (u32)layer->parameters[1];

    x2_ScanLineInterpolate = layer->parameters[0];
    x2_DispEnv.pmode.en1 = enable;
    x2_DispEnv.extwrite &= ~1ULL;
}

void x2_DefocusMainType10(DefocusLayer *layer, XglPacket *packet) {
    DefocusTexturedPacket *draw = (DefocusTexturedPacket *)SCRATCHPAD_BASE;
    u8 red;
    u8 green;
    u8 blue;
    u8 alpha;
    u8 red_decrement;
    u8 green_decrement;
    u8 blue_decrement;
    u8 alpha_decrement;
    int right;
    u32 depth;

    switch (layer->state) {
    case 0:
        x2_Copy_10.texture = 0x80000 | (u64)(x2_sRender.display_buffer_base << 5) |
                          ((u64)x2_sRender.vram.work_buffer_base << 37) | (0x8000ULL << 36);
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, &x2_Copy_10, 28);
        layer->parameters[5] = DEFOCUS_COLOR_NEUTRAL;
        layer->state = 1;
        layer->parameters[6] = 0;
        layer->parameters[7] = 0;
        layer->parameters[8] = 0;
        layer->parameters[9] = 0;
        /* The initial frame copy is followed by the first fade update. */
    case 1:
        red_decrement = *(const u8 *)&layer->parameters[0];
        green_decrement = ((const u8 *)&layer->parameters[0])[1];
        blue_decrement = ((const u8 *)&layer->parameters[0])[2];
        alpha_decrement = ((const u8 *)&layer->parameters[0])[3];
        red = *(u8 *)&layer->parameters[5];
        green = ((u8 *)&layer->parameters[5])[1];
        blue = ((u8 *)&layer->parameters[5])[2];
        alpha = ((u8 *)&layer->parameters[5])[3];
        red = red >= red_decrement ? red - red_decrement : 0;
        green = green >= green_decrement ? green - green_decrement : 0;
        blue = blue >= blue_decrement ? blue - blue_decrement : 0;
        alpha = alpha >= alpha_decrement ? alpha - alpha_decrement : 0;
        if (alpha == 0) {
            x2_GameDefocusSet(layer->index, 0, NULL);
            return;
        }
        *((u8 *)&layer->parameters[5]) = red;
        draw->red = red;
        ((u8 *)&layer->parameters[5])[1] = green;
        draw->green = green;
        ((u8 *)&layer->parameters[5])[2] = blue;
        draw->blue = blue;
        ((u8 *)&layer->parameters[5])[3] = alpha;
        draw->alpha = alpha;
        x2_Head_11.texture = GetTex0(2, 0);
        draw->gif_tag = DEFOCUS_PACKET_GIF_TAG;
        draw->vif_direct = VIF_DIRECTHL(6);
        draw->gs_mode = 0x50ab4000;
        draw->gs_registers = 0x53531;
        draw->header[0] = 0;
        draw->header[1] = 0;
        draw->header[2] = 0;
        draw->header_padding = 0;
        layer->parameters[6] += layer->parameters[1];
        layer->parameters[7] += layer->parameters[2];
        layer->parameters[8] += layer->parameters[3];
        layer->parameters[9] += layer->parameters[4];
        draw->second_u = DEFOCUS_SCREEN_WIDTH_FIXED;
        draw->first_u = 0;
        draw->left = (layer->parameters[6] << 4) + DEFOCUS_SCREEN_X_BIAS;
        right = layer->parameters[6] + layer->parameters[8];
        draw->second_v = DEFOCUS_SCREEN_HEIGHT_FIXED;
        draw->first_v = 0;
        draw->right = (right << 4) + DEFOCUS_SCREEN_X_END;
        draw->top = (layer->parameters[7] << 4) + DEFOCUS_SCREEN_Y_BIAS;
        draw->bottom = ((layer->parameters[7] + layer->parameters[9]) << 4) + DEFOCUS_SCREEN_Y_END;
        depth = 0xffffffff;
        draw->second_z = depth;
        draw->z = depth;
        draw->second_adc = 0;
        draw->adc = 0;
        sceVif1PkCnt(packet, 0);
        sceVif1PkAddDataN(packet, &x2_Head_11, 24);
        sceVif1PkAddDataN(packet, draw, 28);
        break;
    }
}

void x2_DefocusMainType11(DefocusLayer *layer, XglPacket *packet) {
    const u8 *color;
    float phase_x;
    float phase_y;
    int index;
    int row;
    int column;
    int *wave_x;
    int *wave_y;
    int x;
    int y;
    int next_x;
    int next_y;
    int sprite_y;
    int sprite_next_y;
    DefocusWaveHeader *header = DEFOCUS_WAVE_HEADER;

    x2_Head_12.texture = GetTex0(2, 0);
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, &x2_Head_12, 24);
    header->vif_direct = 0x51000383;
    header->gs_mode = 0x10ab4000;
    header->header[0] = 0;
    header->header[1] = 0;
    header->header[2] = 0;
    header->gif_tag = 1;
    header->header_padding = 0;
    header->gs_registers = 1;
    color = (const u8 *)&layer->parameters[1];
    header->red = color[0];
    header->green = color[1];
    header->blue = color[2];
    header->alpha = color[3];
    header->sprite_tag_low = 0x80e0;
    header->sprite_tag_high = 0x40000000;
    header->sprite_registers = 0x5353;
    header->sprite_padding = 0;
    sceVif1PkAddDataN(packet, DEFOCUS_WAVE_HEADER, 16);
    layer->parameters[8] += layer->parameters[4];
    layer->parameters[9] += layer->parameters[7];
    phase_x = x2_I2F(layer->parameters[8] & 0xfff) * 0.0015339808f;
    phase_y = x2_I2F(layer->parameters[9] & 0xfff) * 0.0015339808f;
    for (index = 0; index <= 16; index++) {
        DEFOCUS_WAVE_TABLE->x[index] = x2_F2I(x2_xglSin(phase_x) * x2_I2F(layer->parameters[2]));
        phase_x += x2_I2F(layer->parameters[3]) * (1.0f / 4096.0f);
        DEFOCUS_WAVE_TABLE->y[index] = x2_F2I(x2_xglSin(phase_y) * x2_I2F(layer->parameters[5]));
        phase_y += x2_I2F(layer->parameters[6]) * (1.0f / 4096.0f);
    }
    DEFOCUS_SCRATCH_WORD(16) = 0;
    DEFOCUS_SCRATCH_WORD(0) = 0;
    DEFOCUS_SCRATCH_WORD(31) = 0;
    DEFOCUS_SCRATCH_WORD(17) = 0;
    for (row = 0, wave_y = DEFOCUS_WAVE_TABLE->y, y = 0; row < 14; row++, y = row * 512) {
        column = 0;
        sprite_y = y + DEFOCUS_SCREEN_Y_BIAS;
        next_y = y + 512;
        sprite_next_y = y + 29687;
        wave_x = DEFOCUS_WAVE_TABLE->x;
        for (; column < 16; column++) {
            x = column * 512;
            next_x = x + 512;
            DEFOCUS_SCRATCH_WORD(32) = x + wave_x[0];
            DEFOCUS_SCRATCH_WORD(33) = y + wave_y[0];
            DEFOCUS_SCRATCH_WORD(36) = x + DEFOCUS_SCREEN_X_BIAS;
            DEFOCUS_SCRATCH_WORD(37) = sprite_y;
            DEFOCUS_SCRATCH_WORD(38) = layer->parameters[0];
            DEFOCUS_SCRATCH_WORD(39) = 0;
            DEFOCUS_SCRATCH_WORD(40) = next_x + wave_x[1];
            DEFOCUS_SCRATCH_WORD(41) = next_y + wave_y[1];
            DEFOCUS_SCRATCH_WORD(44) = x + 29176;
            DEFOCUS_SCRATCH_WORD(45) = sprite_next_y;
            DEFOCUS_SCRATCH_WORD(46) = layer->parameters[0];
            DEFOCUS_SCRATCH_WORD(47) = 0;
            sceVif1PkAddDataN(packet, DEFOCUS_WAVE_SPRITE, 16);
            wave_x++;
        }
        wave_y++;
    }
}

extern unsigned char x2_defocusMainHeader[];
extern void (*x2_defocusTypeHandlers[])(DefocusLayer *layer, XglPacket *packet);
extern unsigned char x2_defocusMainFooter[];

void x2_DefocusMain(XglPacket *packet) {
    DefocusLayer *layer;
    int index;
    int type;

    layer = x2_GameDefocusParam;
    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, x2_defocusMainHeader, 0x14);
    for (index = 0; index < DEFOCUS_LAYER_COUNT; index++) {
        type = layer->type;
        if (type != 0) {
            if (type >= 0) {
                if (type < 0xD) {
                    x2_defocusTypeHandlers[type - 1](layer, packet);
                }
            }
        }
        layer++;
    }

    sceVif1PkCnt(packet, 0);
    sceVif1PkAddDataN(packet, x2_defocusMainFooter, 0x10);
}

void x2_GameDefocusCheck(void) {
    int layer_index;
    int active;

    active = 0;
    layer_index = 0;
    while (layer_index < DEFOCUS_LAYER_COUNT) {
        if (x2_GameDefocusParam[layer_index].type != 0) {
            active = 1;
            break;
        }
        layer_index++;
    }
    if (active == 0) {
        x2_sRender.final_packet_callback[6] = NULL;
        return;
    }
    x2_sRender.final_packet_callback[6] = x2_DefocusMain;
}

void x2_GameDefocusFinalize(int index) {
    DefocusLayer *layer;

    layer = &x2_GameDefocusParam[index];
    if (layer->type == 9) {
        DefocusMainType09Final(layer);
    }
    layer->index = index;
    layer->state = 0;
    layer->type = 0;
}

void x2_GameDefocusSet(int index, int type, const int *settings) {
    int clear_index;
    int parameter_index;
    DefocusLayer *layer;

    if (index >= DEFOCUS_LAYER_COUNT) {
        /* JP: GameDefocusSet()の引数が異常です(%d)。\n
         * EN: Invalid argument to GameDefocusSet() (%d).\n */
        printf("GameDefocusSet()\xA4\xCE\xB0\xFA\xBF\xF4\xA4\xAC\xB0\xDB\xBE\xEF\xA4\xC7\xA4\xB9(%d)\xA1\xA3\n", index);
        return;
    }
    if (index < 0) {
        for (clear_index = 0; clear_index < DEFOCUS_LAYER_COUNT; clear_index++) {
            x2_GameDefocusFinalize(clear_index);
        }
    } else {
        layer = &x2_GameDefocusParam[index];
        x2_GameDefocusFinalize(index);
        layer->type = type;
        if (type > 0) {
            for (parameter_index = 0; parameter_index < DEFOCUS_LAYER_PARAMETERS; parameter_index++) {
                if (settings == NULL) {
                    layer->parameters[parameter_index] = 0;
                } else {
                    layer->parameters[parameter_index] = settings[parameter_index];
                }
            }
        }
    }
    x2_GameDefocusCheck();
}

void x2_GameDefocusQuickSet(int group_index, int preset, int depth, int intensity) {
    DefocusLayer *layers;
    int first_index;

    /* The original forms the group pointer before the range check (moving it after changes the code);
     * it is only dereferenced once group_index passed the check. */
    layers = &x2_GameDefocusParam[group_index * 4];
    if (group_index >= 4) {
        /* JP: GameDefocusQuickSet()の引数が異常です(%d)。\n
         * EN: Invalid argument to GameDefocusQuickSet() (%d).\n */
        printf("GameDefocusQuickSet()\xA4\xCE\xB0\xFA\xBF\xF4\xA4\xAC\xB0\xDB\xBE\xEF\xA4\xC7\xA4\xB9"
               "(%d)\xA1\xA3\n",
               group_index);
        return;
    }

    first_index = group_index * 4;
    x2_GameDefocusFinalize(first_index);
    x2_GameDefocusFinalize(first_index + 1);
    x2_GameDefocusFinalize(first_index + 2);
    x2_GameDefocusFinalize(first_index + 3);

    /* Presets 1, 2, 4, 5, 6, 9 and 10 fill the group's layers; 0 and any other value (there is
     * no preset 3, 7 or 8) leave the four layers as GameDefocusFinalize left them. */
    switch (preset) {
    case 0: break;
    case 1:
        layers[0].type = 1;
        layers[0].parameters[0] = 0;
        layers[0].parameters[1] = 1;
        layers[0].parameters[2] = depth;
        layers[0].parameters[3] = DEFOCUS_COLOR_HALF_ALPHA;
        layers[0].parameters[4] = intensity;
        layers[0].parameters[5] = 0;
        layers[0].parameters[6] = 0;
        layers[0].parameters[7] = 0;
        layers[1].type = 1;
        layers[1].parameters[0] = 0;
        layers[1].parameters[1] = 1;
        layers[1].parameters[2] = depth;
        layers[1].parameters[3] = DEFOCUS_COLOR_HALF_ALPHA;
        layers[1].parameters[4] = 0;
        layers[1].parameters[5] = intensity;
        layers[1].parameters[6] = 0;
        layers[1].parameters[7] = 0;
        break;
    case 2:
        layers[0].type = 2;
        layers[0].parameters[0] = 0;
        layers[0].parameters[1] = depth;
        layers[1].type = 3;
        layers[1].parameters[0] = 1;
        layers[1].parameters[1] = DEFOCUS_COLOR_HALF_ALPHA;
        layers[1].parameters[2] = intensity;
        layers[1].parameters[3] = 0;
        layers[1].parameters[4] = 0;
        layers[1].parameters[5] = 0;
        layers[2].type = 3;
        layers[2].parameters[0] = 1;
        layers[2].parameters[1] = DEFOCUS_COLOR_HALF_ALPHA;
        layers[2].parameters[2] = 0;
        layers[2].parameters[3] = intensity;
        layers[2].parameters[4] = 0;
        layers[2].parameters[5] = 0;
        layers[3].type = 3;
        layers[3].parameters[0] = 1;
        layers[3].parameters[1] = DEFOCUS_COLOR_HALF_ALPHA;
        layers[3].parameters[2] = intensity;
        layers[3].parameters[3] = intensity;
        layers[3].parameters[4] = 0;
        layers[3].parameters[5] = 0;
        break;
    case 4:
        layers[0].type = 1;
        layers[0].parameters[0] = 1;
        layers[0].parameters[1] = 1;
        layers[0].parameters[2] = depth;
        layers[0].parameters[3] = 0x00808080u + ((u32)intensity << 24);
        layers[0].parameters[4] = 0;
        layers[0].parameters[5] = 0;
        layers[0].parameters[6] = 0;
        layers[0].parameters[7] = 0;
        break;
    case 5:
        layers[0].type = 5;
        layers[0].parameters[0] = depth;
        layers[0].parameters[1] = DEFOCUS_COLOR_NEUTRAL;
        layers[0].parameters[4] = 512;
        layers[0].parameters[5] = 448;
        layers[0].parameters[2] = 0;
        layers[0].parameters[3] = 0;
        layers[0].parameters[6] = intensity;
        layers[0].parameters[7] = intensity;
        break;
    case 6:
        layers[0].type = 6;
        layers[0].parameters[0] = depth;
        layers[0].parameters[1] = 0x80ffffff;
        layers[0].parameters[2] = 0;
        layers[0].parameters[3] = 0;
        layers[0].parameters[4] = 512;
        layers[0].parameters[5] = 448;
        break;
    case 9: layers[0].type = 9; break;
    case 10:
        layers[0].type = 10;
        layers[0].parameters[0] = (u32)intensity << 24;
        layers[0].parameters[1] = 0;
        layers[0].parameters[2] = 0;
        layers[0].parameters[3] = 0;
        layers[0].parameters[4] = 0;
        break;
    }
    x2_GameDefocusCheck();
}

DefocusTexturedHeader x2_Head_0 = {.unmodeled_00 = {0,  0, 0, 0,  0,   0,   0, 0, 0, 0, 0, 0, 5,  0, 0, 81, 1,  128, 0, 0,
                                                 0,  0, 0, 64, 238, 238, 0, 0, 0, 0, 0, 0, 96, 0, 0, 0,  0,  0,   0, 0,
                                                 20, 0, 0, 0,  0,   0,   0, 0, 0, 0, 7, 0, 0,  0, 0, 0,  71, 0,   0, 0,
                                                 0,  0, 0, 0,  68,  0,   0, 0, 0, 0, 0, 0, 66, 0, 0, 0,  0,  0,   0, 0},
                                .texture = 0ULL,
                                .unmodeled_58 = {6, 0, 0, 0, 0, 0, 0, 0}};

DefocusCopyPacket x2_TestPrim_1 = {
    .unmodeled_00 = {0ULL, 5836665177201704960ULL, 15027174950396002305ULL, 4192666307718894ULL, 5117050880ULL, 78ULL,
                     462849ULL, 71ULL, 0ULL, 20ULL, 1ULL, 74ULL},
    .framebuffer = 0ULL,
    .frame_register = 76ULL,
    .texture = 0ULL,
    .unmodeled_78 = {6ULL, 549755814016ULL, 128ULL, 0ULL, 0ULL, 125305670889464ULL, 4294967295ULL, 30786325585920ULL,
                     0ULL, 156091996475384ULL, 4294967295ULL, 0ULL, 63ULL, 0ULL, 74ULL}};

DefocusTintPacket x2_TestPrim_2 = {
    .unmodeled_00 = {0ULL, 5836665151431901184ULL, 8071365325922271233ULL, 249909742ULL, 458752ULL, 71ULL},
    .source_frame = 0ULL,
    .frame_register = 76ULL,
    .color = {0ULL, 0ULL},
    .top_left = 125305670889464ULL,
    .first_z = 49152,
    .first_adc = 0U,
    .bottom_right = 156091996475384ULL,
    .second_z = 49152,
    .second_adc = 0U,
    .unmodeled_70 = {0ULL, 63ULL},
    .destination_frame = 0ULL,
    .destination_register = 76ULL};

u64 x2_TestPrim_3[6] = {0x0000000000000000ULL, 0x5100000200000000ULL, 0x1000000000008001ULL,
                     0x000000000000000eULL, 0x0000000000000000ULL, 0x000000000000004cULL};

DefocusTexturedHeader x2_Head_4_002BC4F0 = {
    .unmodeled_00 = {0, 0, 0,  0, 0, 0,  0, 0, 0, 0, 0,   0, 5, 0,  0,  81, 1, 128, 0,  0, 0, 0,  0, 64, 238, 238, 0,
                     0, 0, 0,  0, 0, 96, 0, 0, 0, 0, 0,   0, 0, 20, 0,  0,  0, 0,   0,  0, 0, 13, 0, 7,  0,   0,   0,
                     0, 0, 71, 0, 0, 0,  0, 0, 0, 0, 100, 0, 0, 0,  64, 0,  0, 0,   66, 0, 0, 0,  0, 0,  0,   0},
    .texture = 0ULL,
    .unmodeled_58 = {6, 0, 0, 0, 0, 0, 0, 0}};

DefocusType05Header x2_Head_5 = {.unmodeled_00 = {0U,  0U, 0U,  1358954502U, 32769U, 1342177280U, 978670U,
                                               0U,  0U, 0U,  20U,         0U,     462849U,     0U,
                                               71U, 0U, 68U, 0U,          66U,    0U},
                              .texture = 0ULL,
                              .unmodeled_58 = 6ULL,
                              .texture_dimensions = 0ULL,
                              .unmodeled_68 = 8ULL};

DefocusSolidPacketHeader x2_Head_6_002BC5C0 = {.unmodeled_00 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                            .packet_tag_0c = 1358954499U,
                                            .vu_memory_address_10 = 32769U,
                                            .packet_header_14 = 536870912U,
                                            .packet_header_18 = 238U,
                                            .unmodeled_1c = 0U,
                                            .packet_header_20 = 462849U,
                                            .unmodeled_24 = 0U,
                                            .packet_header_28 = 71U,
                                            .unmodeled_2c = 0U,
                                            .packet_header_30 = 132U,
                                            .unmodeled_34 = 0U,
                                            .packet_header_38 = 66U,
                                            .unmodeled_3c = 0U};

DefocusTexturedHeader x2_Head_7 = {.unmodeled_00 = {0,  0, 0, 0,  0,   0,   0, 0, 0, 0, 0, 0, 5,  0, 0, 81, 1,  128, 0, 0,
                                                 0,  0, 0, 64, 238, 238, 0, 0, 0, 0, 0, 0, 96, 0, 0, 0,  0,  0,   0, 0,
                                                 20, 0, 0, 0,  0,   0,   0, 0, 0, 0, 7, 0, 0,  0, 0, 0,  71, 0,   0, 0,
                                                 0,  0, 0, 0,  68,  0,   0, 0, 0, 0, 0, 0, 66, 0, 0, 0,  0,  0,   0, 0},
                                .texture = 0ULL,
                                .unmodeled_58 = {6, 0, 0, 0, 0, 0, 0, 0}};

DefocusSolidPacketHeader x2_Head_8 = {.unmodeled_00 = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
                                   .packet_tag_0c = 1358954499U,
                                   .vu_memory_address_10 = 32769U,
                                   .packet_header_14 = 536870912U,
                                   .packet_header_18 = 238U,
                                   .unmodeled_1c = 0U,
                                   .packet_header_20 = 462849U,
                                   .unmodeled_24 = 0U,
                                   .packet_header_28 = 71U,
                                   .unmodeled_2c = 0U,
                                   .packet_header_30 = 68U,
                                   .unmodeled_34 = 0U,
                                   .packet_header_38 = 66U,
                                   .unmodeled_3c = 0U};

unsigned char x2_rate_9[48] = {17, 9,  1,  0,  0,  0,  0,  8,  16, 24, 32, 48, 48, 48, 32, 24, 16, 8, 0, 0, 0, 0, 1, 9,
                            17, 25, 33, 49, 49, 49, 33, 25, 17, 9,  1,  0,  0,  0,  0,  0,  0,  0, 0, 0, 0, 0, 0, 0};

DefocusCopyTemplate x2_Copy_10 = {.unmodeled_00 = {0, 0,   0, 0, 0, 0, 0, 0,  0,   0,   0,  0, 6, 0, 0, 81,
                                                1, 128, 0, 0, 0, 0, 0, 80, 238, 238, 14, 0, 0, 0, 0, 0},
                               .texture = 0ULL,
                               .unmodeled_28 = {80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,   0, 0,  0, 0,  0, 81, 0,
                                                0,  0, 0, 0, 0, 0, 0, 2, 0, 0, 192, 1, 0,  0, 82, 0, 0,  0,
                                                0,  0, 0, 0, 2, 0, 0, 0, 0, 0, 0,   0, 83, 0, 0,  0, 0,  0,
                                                0,  0, 0, 0, 0, 0, 0, 0, 0, 0, 63,  0, 0,  0, 0,  0, 0,  0}};

DefocusTexturedHeader x2_Head_11 = {
    .unmodeled_00 = {0, 0, 0,  0, 0, 0,  0, 0, 0, 0, 0,  0, 5, 0,  0, 81, 1, 128, 0,  0, 0, 0,  0, 64, 238, 238, 0,
                     0, 0, 0,  0, 0, 96, 0, 0, 0, 0, 0,  0, 0, 20, 0, 0,  0, 0,   0,  0, 0, 13, 0, 7,  0,   0,   0,
                     0, 0, 71, 0, 0, 0,  0, 0, 0, 0, 68, 0, 0, 0,  0, 0,  0, 0,   66, 0, 0, 0,  0, 0,  0,   0},
    .texture = 0ULL,
    .unmodeled_58 = {6, 0, 0, 0, 0, 0, 0, 0}};

DefocusTexturedHeader x2_Head_12 = {
    .unmodeled_00 = {0, 0, 0,  0, 0, 0,  0, 0, 0, 0, 0,  0, 5, 0,  0, 81, 1, 128, 0,  0, 0, 0, 0, 64, 238, 238, 0,
                     0, 0, 0,  0, 0, 96, 0, 0, 0, 0, 0,  0, 0, 20, 0, 0,  0, 0,   0,  0, 0, 0, 0, 7,  0,   0,   0,
                     0, 0, 71, 0, 0, 0,  0, 0, 0, 0, 68, 0, 0, 0,  0, 0,  0, 0,   66, 0, 0, 0, 0, 0,  0,   0},
    .texture = 0ULL,
    .unmodeled_58 = {6, 0, 0, 0, 0, 0, 0, 0}};

unsigned char x2_defocusMainHeader[80] = {0,  0, 0, 0,  0,   0,   0,   0, 0,   0, 0, 0,  4, 0, 0, 81, 1,  128, 0, 0,
                                       0,  0, 0, 48, 238, 14,  0,   0, 0,   0, 0, 0,  0, 0, 0, 0,  0,  0,   0, 0,
                                       63, 0, 0, 0,  0,   0,   0,   0, 0,   0, 0, 49, 1, 0, 0, 0,  78, 0,   0, 0,
                                       0,  0, 0, 0,  5,   192, 127, 0, 252, 6, 0, 0,  8, 0, 0, 0,  0,  0,   0, 0};

unsigned char x2_defocusMainFooter[64] = {0, 0,  0,   0, 0, 0, 0, 0,  0, 0, 0, 0, 3,  0, 0, 81, 1, 128, 0,  0, 0, 0,
                                       0, 32, 238, 0, 0, 0, 0, 0,  0, 0, 0, 0, 0,  0, 0, 0,  0, 0,   63, 0, 0, 0,
                                       0, 0,  0,   0, 0, 0, 0, 49, 0, 0, 0, 0, 78, 0, 0, 0,  0, 0,   0,  0};

void (*x2_defocusTypeHandlers[12])(DefocusLayer *layer, XglPacket *packet) = {
    x2_DefocusMainType01, x2_DefocusMainType02, x2_DefocusMainType03, x2_DefocusMainType01, x2_DefocusMainType05, x2_DefocusMainType06,
    x2_DefocusMainType07, x2_DefocusMainType08, x2_DefocusMainType09, x2_DefocusMainType10, x2_DefocusMainType11, 0};

DefocusLayer x2_GameDefocusParam[DEFOCUS_LAYER_COUNT] = {0};
