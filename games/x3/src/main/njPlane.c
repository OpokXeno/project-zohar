#include "common.h"

#include "x3_frame.h"
#include "x3_nj_draw.h"
#include "x3_ui2d.h"

typedef unsigned char u8;

typedef int s32;

typedef float f32;

typedef signed char s8;

#include "main/assert_fail.h"
#include "main/njPlane.h"
#include "main/njString.h"
#include "main/xgl_render.h"
#include "main/fontQueue.h"
#include "main/systemMessageTable.h"
#include "main/xgl_2.h"

extern XglRenderStateBlock x3_gRenderStateBlock;

/* Stack buffer for one plane and the tail that njPlaneInit fills with a unit matrix (the 0xC0-byte block). */
typedef struct NjPlaneBuffer {
    NjPlane plane;
    u8 planeMatrix[0x40]; /* offset 0x80 */
} NjPlaneBuffer;

/* GS origin of plane coordinates in pixels, and the FontRect origin in 1/16 pixel (16 * (origin - 0.5)). */
#define NJ_GS_ORIGIN_X 1792.0f
#define NJ_GS_ORIGIN_Y 1824.0f
#define NJ_FONT_RECT_ORIGIN_X 0x6FF8
#define NJ_FONT_RECT_ORIGIN_Y 0x71F8

/* The words of the draw state the plane draws used, kept as the original's values: the test that always passes with
 * the depth test always passing, and the blend that mixes by the source alpha or, with mode bit 0x20, adds. */
#define NJ_PLANE_TEST_ALWAYS 0x30003
#define NJ_PLANE_BLEND_NORMAL 0x8000000044ULL
#define NJ_PLANE_BLEND_ADD 0x8000000048ULL

const char x3_gNjPlaneAssertCondition[8] = "plane";

const char x3_gNjPlaneSourceFileName[16] = "njPlane.euc.c";

void x3_njPlaneSetMode(NjPlane *plane, s32 mode);

/* Initialises a plane: offset (0, 0), depth 0xFFFF00, size (0, 0), tint 128, level 128, mode 0, then a unit matrix in
 * the tail that follows the record. */
void x3_njPlaneInit(NjPlane *plane) {
    if (plane == 0) {
        /* JP: >> Init 板ポリデータがありません
         * EN: >> Init: no plate polygon data. */
        x3_assertFailedWithFormat(
            x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x22D,
            ">> Init \310\304\245\335\245\352\245\307\241\274\245\277\244\254\244\242\244\352\244\336\244\273\244\363");
    }
    x3_njPlaneSetOffset(plane, 0.0f, 0.0f);
    x3_njPlaneSetColor(plane, 0xFFFF00);
    x3_njPlaneSetSize(plane, 0.0f, 0.0f);
    x3_njPlaneSetTint(plane, 128.0f, 128.0f, 128.0f);
    x3_njPlaneSetLevel(plane, 128.0f);
    x3_njPlaneSetMode(plane, 0);
    /* The 0x40 bytes after the record are the tail of every plane object. */
    x3_xglMatrixUnit((float (*)[4])((u8 *)plane + sizeof(NjPlane)));
}

/* Stores the plane offset (x, y); asserts the plane pointer is not null (message SetPos). */
void x3_njPlaneSetOffset(NjPlane *plane, f32 x, f32 y) {
    if (plane == 0) {
        /* JP: >> SetPos 板ポリデータがありません
         * EN: >> SetPos: no plate polygon data. */
        x3_assertFailedWithFormat(
            x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x242,
            ">> SetPos "
            "\310\304\245\335\245\352\245\307\241\274\245\277\244\254\244\242\244\352\244\336\244\273\244\363");
    }
    plane->offset_x = x;
    plane->offset_y = y;
}

/* Stores the plane depth (the GS Z value, not a colour); asserts the plane pointer is not null (message SetPos, as in
 * the original). */
void x3_njPlaneSetColor(NjPlane *plane, s32 depth) {
    if (plane == 0) {
        /* JP: >> SetPos 板ポリデータがありません
         * EN: >> SetPos: no plate polygon data. */
        x3_assertFailedWithFormat(
            x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x252,
            ">> SetPos "
            "\310\304\245\335\245\352\245\307\241\274\245\277\244\254\244\242\244\352\244\336\244\273\244\363");
    }
    plane->depth = depth;
}

/* Stores the plane size (width, height) in pixels, which NJ_PLANE_MODE_CELL_SIZE replaces by the glyph cell size;
 * asserts the plane (message SetSize). */
void x3_njPlaneSetSize(NjPlane *plane, f32 width, f32 height) {
    if (plane == 0) {
        /* JP: >> SetSize 板ポリデータがありません
         * EN: >> SetSize: no plate polygon data. */
        x3_assertFailedWithFormat(
            x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x261,
            ">> SetSize "
            "\310\304\245\335\245\352\245\307\241\274\245\277\244\254\244\242\244\352\244\336\244\273\244\363");
    }
    plane->width = width;
    plane->height = height;
}

extern const char x3_gNjPlaneSetVecAssertMessage[40];

/* JP: >> SetVec 板ポリデータがありません
 * EN: >> SetVec: no plate polygon data. */
const char x3_gNjPlaneSetVecAssertMessage[40] = ">> SetVec \xc8"
                                                "\xc4"
                                                "\xa5"
                                                "\xdd"
                                                "\xa5"
                                                "\xea"
                                                "\xa5"
                                                "\xc7"
                                                "\xa1"
                                                "\xbc"
                                                "\xa5"
                                                "\xbf"
                                                "\xa4"
                                                "\xac"
                                                "\xa4"
                                                "\xa2"
                                                "\xa4"
                                                "\xea"
                                                "\xa4"
                                                "\xde"
                                                "\xa4"
                                                "\xbb"
                                                "\xa4"
                                                "\xf3"
                                                "";

/* JP: >> SetColor 板ポリデータがありません
 * EN: >> SetColor: no plate polygon data. */
const char x3_gNjPlaneSetTintAssertMessage[40] = ">> SetColor \xc8"
                                                 "\xc4"
                                                 "\xa5"
                                                 "\xdd"
                                                 "\xa5"
                                                 "\xea"
                                                 "\xa5"
                                                 "\xc7"
                                                 "\xa1"
                                                 "\xbc"
                                                 "\xa5"
                                                 "\xbf"
                                                 "\xa4"
                                                 "\xac"
                                                 "\xa4"
                                                 "\xa2"
                                                 "\xa4"
                                                 "\xea"
                                                 "\xa4"
                                                 "\xde"
                                                 "\xa4"
                                                 "\xbb"
                                                 "\xa4"
                                                 "\xf3"
                                                 "";

/* Copies the 4x4 matrix (16 floats) into the plane matrix block at offset 0x40; asserts the plane (message SetVec). */
void x3_njPlaneSetMatrix(NjPlane *plane, const NjMatrix *matrix) {
    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 625,
                                  x3_gNjPlaneSetVecAssertMessage);
    }
    plane->matrix.rows[0] = matrix->rows[0];
    plane->matrix.rows[1] = matrix->rows[1];
    plane->matrix.rows[2] = matrix->rows[2];
    plane->matrix.rows[3] = matrix->rows[3];
}

/* Sets the plane tint (r, g, b) through njPlaneTintVectorSet; asserts the plane (message SetColor). */
void x3_njPlaneSetTint(NjPlane *plane, f32 r, f32 g, f32 b) {
    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x282,
                                  x3_gNjPlaneSetTintAssertMessage);
    }
    x3_njPlaneTintVectorSet(plane->tint, r, g, b);
}

void x3_njPlaneTintVectorSetRgba(f32 *tint, s32 r, s32 g, s32 b, s32 alpha);

/* Sets the plane tint from a packed colour word (red, green, blue, alpha from the low byte up); alpha is clamped to
 * 128. */
void x3_njPlaneSetTintWord(NjPlane *plane, unsigned long long color) {
    s32 alpha;
    unsigned long long red;
    s32 green;
    unsigned long long blue;

    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 656,
                                  x3_gNjPlaneSetTintAssertMessage);
    }
    red = color & 0xFF;
    green = (color >> 8) & 0xFF;
    blue = (color >> 16) & 0xFF;
    alpha = (color >> 24) & 0xFF;
    if ((f32)alpha > 128.0f) {
        alpha = 128;
    }
    x3_njPlaneTintVectorSetRgba(plane->tint, red, green, blue, alpha);
}

/* Stores the plane level, clamped to 0..127; asserts the plane (message SetAlpha). */
void x3_njPlaneSetLevel(NjPlane *plane, f32 level) {
    if (plane == 0) {
        /* JP: >> SetAlpha 板ポリデータがありません
         * EN: >> SetAlpha: no plate polygon data. */
        x3_assertFailedWithFormat(
            x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x2A5,
            ">> SetAlpha "
            "\310\304\245\335\245\352\245\307\241\274\245\277\244\254\244\242\244\352\244\336\244\273\244\363");
    }
    if (level < 0.0f) {
        level = 0.0f;
    }
    if (level > 127.0f) {
        level = 127.0f;
    }
    plane->level = level;
}

/* Stores the plane mode bits (NJ_PLANE_MODE_*); asserts the plane (message SetFlag). */
void x3_njPlaneSetMode(NjPlane *plane, s32 mode) {
    if (plane == 0) {
        /* JP: >> SetFlag 板ポリデータがありません
         * EN: >> SetFlag: no plate polygon data. */
        x3_assertFailedWithFormat(
            x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x2B8,
            ">> SetFlag "
            "\310\304\245\335\245\352\245\307\241\274\245\277\244\254\244\242\244\352\244\336\244\273\244\363");
    }
    plane->mode = mode;
}

/* Stores the four texture trim bounds (x, y, width, height) used by NJ_PLANE_MODE_BOUNDS; asserts the plane (message
 * SetTexTrim). */
void x3_njPlaneSetBounds(NjPlane *plane, s32 boundX, s32 boundY, s32 boundWidth, s32 boundHeight) {
    if (plane == 0) {
        /* JP: >> SetTexTrim 板ポリデータがありません
         * EN: >> SetTexTrim: no plate polygon data. */
        x3_assertFailedWithFormat(
            x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x2C7,
            ">> SetTexTrim "
            "\310\304\245\335\245\352\245\307\241\274\245\277\244\254\244\242\244\352\244\336\244\273\244\363");
    }
    plane->bounds[0] = boundX;
    plane->bounds[1] = boundY;
    plane->bounds[2] = boundWidth;
    plane->bounds[3] = boundHeight;
}

extern const char x3_gNjPlaneDisp2DTexAssertMessage[40];

/* JP: >> Disp_2D_Tex 板ポリデータがありません
 * EN: >> Disp_2D_Tex: no plate polygon data. */
const char x3_gNjPlaneDisp2DTexAssertMessage[40] = ">> Disp_2D_Tex \xc8"
                                                   "\xc4"
                                                   "\xa5"
                                                   "\xdd"
                                                   "\xa5"
                                                   "\xea"
                                                   "\xa5"
                                                   "\xc7"
                                                   "\xa1"
                                                   "\xbc"
                                                   "\xa5"
                                                   "\xbf"
                                                   "\xa4"
                                                   "\xac"
                                                   "\xa4"
                                                   "\xa2"
                                                   "\xa4"
                                                   "\xea"
                                                   "\xa4"
                                                   "\xde"
                                                   "\xa4"
                                                   "\xbb"
                                                   "\xa4"
                                                   "\xf3"
                                                   "";

/* JP: >> Disp_3D 板ポリデータがありません
 * EN: >> Disp_3D: no plate polygon data. */
const char x3_gNjPlaneDisp3DAssertMessage[40] = ">> Disp_3D \xc8"
                                                "\xc4"
                                                "\xa5"
                                                "\xdd"
                                                "\xa5"
                                                "\xea"
                                                "\xa5"
                                                "\xc7"
                                                "\xa1"
                                                "\xbc"
                                                "\xa5"
                                                "\xbf"
                                                "\xa4"
                                                "\xac"
                                                "\xa4"
                                                "\xa2"
                                                "\xa4"
                                                "\xea"
                                                "\xa4"
                                                "\xde"
                                                "\xa4"
                                                "\xbb"
                                                "\xa4"
                                                "\xf3"
                                                "";

/* JP: >> Disp_Frame 板ポリデータがありません
 * EN: >> Disp_Frame: no plate polygon data. */
const char x3_gNjPlaneDispFrameAssertMessage[40] = ">> Disp_Frame \xc8"
                                                   "\xc4"
                                                   "\xa5"
                                                   "\xdd"
                                                   "\xa5"
                                                   "\xea"
                                                   "\xa5"
                                                   "\xc7"
                                                   "\xa1"
                                                   "\xbc"
                                                   "\xa5"
                                                   "\xbf"
                                                   "\xa4"
                                                   "\xac"
                                                   "\xa4"
                                                   "\xa2"
                                                   "\xa4"
                                                   "\xea"
                                                   "\xa4"
                                                   "\xde"
                                                   "\xa4"
                                                   "\xbb"
                                                   "\xa4"
                                                   "\xf3"
                                                   "";

/* JP: >> Disp_JPG 板ポリデータがありません
 * EN: >> Disp_JPG: no plate polygon data. */
const char x3_gNjPlaneDispJpgAssertMessage[48] = ">> Disp_JPG \xc8"
                                                 "\xc4"
                                                 "\xa5"
                                                 "\xdd"
                                                 "\xa5"
                                                 "\xea"
                                                 "\xa5"
                                                 "\xc7"
                                                 "\xa1"
                                                 "\xbc"
                                                 "\xa5"
                                                 "\xbf"
                                                 "\xa4"
                                                 "\xac"
                                                 "\xa4"
                                                 "\xa2"
                                                 "\xa4"
                                                 "\xea"
                                                 "\xa4"
                                                 "\xde"
                                                 "\xa4"
                                                 "\xbb"
                                                 "\xa4"
                                                 "\xf3"
                                                 "";

/* The glyph cell tables of the menu atlas. Group 0 holds 140 cells of all sizes (digits, letters, frames, brackets,
 * markers), group 1 eighteen cells of 124 by 140 and group 2 eighteen cells of 75 by 65. */
const NjFontCell x3_gNjPlaneSpriteRecordTable[140] = {
    {0, 9, 0, 0, 0},         {259, 9, 26, 45, 840},   {291, 9, 26, 45, 840},   {323, 9, 26, 45, 844},
    {355, 9, 26, 45, 844},   {387, 9, 26, 45, 856},   {419, 9, 26, 45, 856},   {451, 9, 26, 45, 860},
    {483, 9, 26, 45, 860},   {259, 73, 26, 45, 872},  {291, 73, 26, 45, 872},  {323, 73, 26, 45, 876},
    {355, 73, 26, 45, 876},  {387, 73, 26, 45, 888},  {419, 73, 26, 45, 888},  {321, 129, 25, 44, 880},
    {347, 129, 25, 44, 880}, {373, 129, 25, 44, 880}, {513, 54, 87, 17, 952},  {600, 54, 67, 17, 952},
    {667, 54, 101, 17, 952}, {513, 71, 61, 17, 952},  {574, 71, 67, 17, 952},  {581, 162, 63, 10, 920},
    {581, 173, 63, 10, 920}, {581, 184, 63, 10, 920}, {644, 154, 34, 22, 908}, {398, 128, 92, 10, 868},
    {398, 138, 92, 10, 868}, {204, 119, 19, 6, 816},  {204, 125, 19, 6, 816},  {227, 54, 29, 32, 812},
    {513, 114, 67, 15, 924}, {513, 130, 67, 15, 924}, {513, 146, 67, 15, 924}, {513, 162, 67, 15, 924},
    {513, 178, 67, 15, 924}, {645, 114, 39, 39, 904}, {724, 114, 40, 39, 904}, {685, 114, 39, 39, 904},
    {223, 119, 9, 8, 816},   {223, 127, 9, 8, 816},   {322, 175, 59, 15, 880}, {728, 89, 24, 24, 940},
    {513, 89, 23, 24, 940},  {536, 89, 24, 24, 940},  {560, 89, 24, 24, 940},  {584, 89, 24, 24, 940},
    {608, 89, 24, 24, 940},  {632, 89, 24, 24, 940},  {656, 89, 24, 24, 940},  {680, 89, 24, 24, 940},
    {704, 89, 24, 24, 940},  {674, 0, 18, 18, 956},   {513, 0, 17, 18, 956},   {530, 0, 18, 18, 956},
    {548, 0, 18, 18, 956},   {566, 0, 18, 18, 956},   {584, 0, 18, 18, 956},   {602, 0, 18, 18, 956},
    {620, 0, 18, 18, 956},   {638, 0, 18, 18, 956},   {656, 0, 18, 18, 956},   {513, 18, 17, 18, 956},
    {530, 18, 18, 18, 956},  {548, 18, 18, 18, 956},  {566, 18, 18, 18, 956},  {584, 18, 18, 18, 956},
    {602, 18, 18, 18, 956},  {620, 18, 18, 18, 956},  {638, 18, 18, 18, 956},  {656, 18, 18, 18, 956},
    {674, 18, 18, 18, 956},  {692, 18, 18, 18, 956},  {710, 18, 18, 18, 956},  {728, 19, 18, 17, 956},
    {746, 18, 18, 18, 956},  {513, 36, 17, 18, 956},  {530, 36, 18, 18, 956},  {548, 36, 18, 18, 956},
    {567, 36, 17, 18, 956},  {584, 36, 18, 18, 956},  {602, 36, 18, 18, 956},  {620, 36, 18, 18, 956},
    {638, 36, 18, 18, 956},  {656, 36, 18, 18, 956},  {674, 36, 18, 18, 956},  {692, 36, 18, 18, 956},
    {710, 36, 18, 18, 956},  {768, 33, 18, 17, 972},  {786, 32, 18, 18, 972},  {804, 32, 18, 18, 972},
    {822, 32, 18, 18, 972},  {840, 32, 18, 18, 972},  {858, 32, 18, 18, 972},  {876, 32, 18, 18, 972},
    {894, 32, 18, 18, 972},  {912, 32, 18, 18, 972},  {930, 32, 18, 18, 972},  {948, 32, 18, 18, 972},
    {966, 32, 18, 18, 972},  {984, 32, 18, 17, 972},  {1002, 32, 18, 18, 972}, {769, 50, 17, 18, 972},
    {786, 50, 18, 18, 972},  {804, 50, 18, 18, 972},  {822, 50, 17, 18, 972},  {840, 50, 18, 18, 972},
    {858, 50, 18, 18, 972},  {876, 50, 18, 18, 972},  {894, 50, 18, 18, 972},  {912, 50, 18, 18, 972},
    {930, 50, 18, 18, 972},  {948, 50, 18, 18, 972},  {966, 50, 18, 18, 972},  {692, 0, 18, 18, 956},
    {710, 0, 18, 18, 956},   {728, 0, 18, 18, 956},   {136, 135, 16, 15, 796}, {152, 119, 16, 15, 796},
    {152, 135, 16, 15, 796}, {136, 119, 16, 15, 796}, {399, 148, 30, 41, 864}, {678, 154, 17, 22, 908},
    {696, 154, 12, 11, 908}, {696, 165, 12, 11, 908}, {709, 154, 17, 22, 908}, {644, 176, 44, 15, 908},
    {430, 149, 20, 17, 864}, {449, 149, 20, 17, 864}, {430, 168, 20, 17, 864}, {451, 169, 18, 17, 864},
    {483, 149, 1, 24, 864},  {472, 149, 13, 24, 864}, {487, 149, 16, 24, 864}, {181, 135, 15, 16, 816},
    {197, 135, 15, 16, 816}, {237, 146, 18, 4, 816},  {165, 151, 24, 25, 800}, {189, 151, 22, 22, 800},
};

const NjFontCell x3_gNjPlaneLargeRectTable[18] = {
    {0, 0, 124, 140, 1800},     {0, 140, 124, 140, 1804},   {0, 280, 124, 140, 1816},   {124, 0, 124, 140, 1820},
    {124, 140, 124, 140, 1832}, {124, 280, 124, 140, 1836}, {256, 0, 124, 140, 1864},   {256, 140, 124, 140, 1868},
    {256, 280, 124, 140, 1880}, {380, 0, 124, 140, 1884},   {380, 140, 124, 140, 1896}, {380, 280, 124, 140, 1900},
    {512, 0, 124, 140, 1928},   {512, 140, 124, 140, 1932}, {512, 280, 124, 140, 1944}, {512, 280, 124, 140, 1944},
    {512, 280, 124, 140, 1944}, {512, 280, 124, 140, 1944},
};

const NjFontCell x3_gNjPlaneSmallRectTable[18] = {
    {0, 0, 75, 65, 776},     {75, 0, 75, 65, 780},    {150, 0, 75, 65, 792},   {0, 65, 75, 65, 796},
    {75, 65, 75, 65, 808},   {150, 65, 75, 65, 812},  {0, 130, 75, 65, 824},   {75, 130, 75, 65, 828},
    {256, 0, 75, 65, 840},   {331, 0, 75, 65, 844},   {406, 0, 75, 65, 856},   {256, 65, 75, 65, 860},
    {331, 65, 75, 65, 872},  {406, 65, 75, 65, 876},  {256, 130, 75, 65, 888}, {256, 130, 75, 65, 888},
    {256, 130, 75, 65, 888}, {256, 130, 75, 65, 888},
};

/* The tables by group number, which the third argument of njPlaneDrawGlyph selects. */
static const NjFontCell *const njFontCellGroups[3] = {x3_gNjPlaneSpriteRecordTable, x3_gNjPlaneLargeRectTable,
                                                      x3_gNjPlaneSmallRectTable};
static const s32 njFontCellCounts[3] = {140, 18, 18};

/* The cell of a glyph in a group. A glyph or group outside the tables has no cell (the original read
 * whatever lay beyond the tables). */
static const NjFontCell *njFontCellGet(s32 glyph, s32 cellGroup) {
    if (cellGroup < 0 || cellGroup > 2 || glyph < 0 || glyph >= njFontCellCounts[cellGroup]) {
        /* B37: a plane glyph or cell group beyond the glyph tables is drawn from memory past them */
        return 0;
    }
    return &njFontCellGroups[cellGroup][glyph];
}

/* The colour a plane draws with: its tint cut to whole numbers (red in the low byte) and its level through the font's
 * alpha scale. */
static u32 njPlaneColour(const NjPlane *plane) {
    s32 alpha = x3_xglFontScaleAlpha(zgs_console_to_uint(plane->level) & 0xff) & 0xff;

    return (u32)(s32)plane->tint[0] | ((u32)(s32)plane->tint[1] << 8) | ((u32)(s32)plane->tint[2] << 16) |
           ((u32)alpha << 24);
}

/* A coordinate of the plane in the vertex register units of the original: (pixels + origin) * 16. */
static u32 njPlaneVertexX(f32 x) {
    return (u32)x3_njb_fixed((x + NJ_GS_ORIGIN_X) * 16.0f);
}

static u32 njPlaneVertexY(f32 y) {
    return (u32)x3_njb_fixed((y + NJ_GS_ORIGIN_Y) * 16.0f);
}

/* The state the plane draws start from: the test that always passes, no depth write limit, the blend of the plane
 * (mode bit 0x20 adds) and the whole picture as the drawing area. */
static void njPlaneBegin(X3NjBuilder *builder, const NjPlane *plane) {
    x3_njb_init(builder);
    builder->state.clamp_u = 1;
    builder->state.clamp_v = 1;
    x3_njb_test_word(builder, NJ_PLANE_TEST_ALWAYS);
    x3_njb_blend_word(builder, (plane->mode & NJ_PLANE_MODE_ALT_BLEND) ? NJ_PLANE_BLEND_ADD : NJ_PLANE_BLEND_NORMAL);
}

/* Draws one glyph sprite (assert Disp_2D_Tex): the 20-byte cell record of the glyph in cellGroup gives the rectangle
 * of the atlas; mode bits flip it (0x4, 0x8), offset it by the plane bounds (0x10) and copy the cell size to the plane
 * size (0x2). */
void x3_njPlaneDrawGlyph(NjPlane *plane, s32 glyph, s32 cellGroup) {
    X3NjBuilder builder;
    const NjFontCell *cell;
    s32 planeMode;
    s32 screenLeft;
    s32 screenRight;
    s32 screenTop;
    s32 screenBottom;
    s32 swapped;
    f32 offsetX;
    f32 offsetY;
    u32 depth;

    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 735,
                                  x3_gNjPlaneDisp2DTexAssertMessage);
    }
    cell = njFontCellGet(glyph, cellGroup);
    if (cell == 0) {
        return;
    }
    planeMode = plane->mode;
    if (planeMode & NJ_PLANE_MODE_BOUNDS) {
        screenLeft = (cell->x + plane->bounds[0]) << 4;
        screenRight = (cell->x + plane->bounds[0] + plane->bounds[2]) << 4;
        screenTop = (cell->y + plane->bounds[1]) << 4;
        screenBottom = (cell->y + plane->bounds[1] + plane->bounds[3]) << 4;
    } else {
        screenLeft = cell->x << 4;
        screenRight = (cell->x + cell->width) << 4;
        screenTop = cell->y << 4;
        screenBottom = (cell->y + cell->height) << 4;
    }
    if (planeMode & NJ_PLANE_MODE_FLIP_X) {
        swapped = screenLeft;
        screenLeft = screenRight;
        screenRight = swapped;
    }
    if (planeMode & NJ_PLANE_MODE_FLIP_Y) {
        swapped = screenTop;
        screenTop = screenBottom;
        screenBottom = swapped;
    }
    if (planeMode & NJ_PLANE_MODE_CELL_SIZE) {
        plane->width = (f32)cell->width;
        plane->height = (f32)cell->height;
    }
    njPlaneBegin(&builder, plane);
    if (!x3_njb_atlas(&builder, (unsigned int)cell->clutOffset)) {
        return;
    }
    offsetX = plane->offset_x;
    offsetY = plane->offset_y;
    depth = (u32)plane->depth;
    x3_njb_begin(&builder, X3_NJB_SPRITES, 0);
    x3_njb_color(&builder, njPlaneColour(plane));
    x3_njb_uv(&builder, screenLeft, screenTop);
    x3_njb_vertex_held(&builder, njPlaneVertexX(offsetX), njPlaneVertexY(offsetY), depth);
    x3_njb_uv(&builder, screenRight, screenBottom);
    x3_njb_vertex(&builder, njPlaneVertexX(offsetX + plane->width), njPlaneVertexY(offsetY + plane->height), depth);
    x3_njb_end(&builder);
}

/* Draws the four matrix rows of the plane as the corners of a blended strip without texture (assert Disp_3D). */
void x3_njPlaneQueueMatrixRows(NjPlane *plane) {
    X3NjBuilder builder;
    u32 depth;
    s32 corner;

    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 826,
                                  x3_gNjPlaneDisp3DAssertMessage);
    }
    njPlaneBegin(&builder, plane);
    depth = (u32)plane->depth;
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_STRIP, 1);
    x3_njb_color(&builder, njPlaneColour(plane));
    for (corner = 0; corner < 4; corner++) {
        u32 x = njPlaneVertexX(plane->matrix.rows[corner].v[0]);
        u32 y = njPlaneVertexY(plane->matrix.rows[corner].v[1]);

        /* The first two corners are written without starting a triangle. */
        if (corner < 2) {
            x3_njb_vertex_held(&builder, x, y, depth);
        } else {
            x3_njb_vertex(&builder, x, y, depth);
        }
    }
    x3_njb_end(&builder);
}

/*
 * Draws one font cell of a plane as a textured strip over the four corners of plane->matrix (converted to GS
 * coordinates): the cell's 20-byte record gives the texture rectangle (the mode bits flip it, 0x10 offsets it by the
 * plane bounds, 0x2 copies the cell size to the plane size). The cells of group 0 come from the menu atlas and the
 * cells of the other groups from the picture sheet at block 0x3800.
 */
void x3_njPlaneDrawFontCellQuad(NjPlane *plane, s32 rowIndex, s32 cellGroupIndex) {
    X3NjBuilder builder;
    const NjFontCell *cell;
    s32 uLeft;
    s32 uRight;
    s32 vTop;
    s32 vBottom;
    u32 depth;
    s32 corner;
    int textured;

    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 867,
                                  x3_gNjPlaneDisp3DAssertMessage);
    }
    cell = njFontCellGet(rowIndex, cellGroupIndex);
    if (cell == 0) {
        return;
    }
    if (plane->mode & NJ_PLANE_MODE_BOUNDS) {
        uRight = (cell->x + plane->bounds[0] + plane->bounds[2]) * 16;
        vBottom = (cell->y + plane->bounds[1] + plane->bounds[3]) * 16;
        uLeft = (cell->x + plane->bounds[0]) * 16;
        vTop = (cell->y + plane->bounds[1]) * 16;
    } else {
        uRight = (cell->x + cell->width) * 16;
        vBottom = (cell->y + cell->height) * 16;
        uLeft = cell->x * 16;
        vTop = cell->y * 16;
    }
    if (plane->mode & NJ_PLANE_MODE_FLIP_X) {
        s32 swapX = uLeft;
        uLeft = uRight;
        uRight = swapX;
    }
    if (plane->mode & NJ_PLANE_MODE_FLIP_Y) {
        s32 swapY = vTop;
        vTop = vBottom;
        vBottom = swapY;
    }
    if (plane->mode & NJ_PLANE_MODE_CELL_SIZE) {
        plane->width = (f32)cell->width;
        plane->height = (f32)cell->height;
    }
    njPlaneBegin(&builder, plane);
    if (cellGroupIndex == 0) {
        textured = x3_njb_atlas(&builder, (unsigned int)cell->clutOffset);
    } else {
        /* The picture sheet at block 0x3800: 8 bits a texel, 1024 wide, its palette at the cell's offset. */
        textured = x3_njb_texture_word(&builder, 0x20000006A9343800ULL | ((u64)cell->clutOffset << 37));
    }
    if (!textured) {
        return;
    }
    depth = (u32)plane->depth;
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_STRIP, 1);
    x3_njb_color(&builder, njPlaneColour(plane));
    for (corner = 0; corner < 4; corner++) {
        u32 x = njPlaneVertexX(plane->matrix.rows[corner].v[0]);
        u32 y = njPlaneVertexY(plane->matrix.rows[corner].v[1]);

        x3_njb_uv(&builder, (corner & 2) ? uRight : uLeft, (corner & 1) ? vBottom : vTop);
        if (corner < 2) {
            x3_njb_vertex_held(&builder, x, y, depth);
        } else {
            x3_njb_vertex(&builder, x, y, depth);
        }
    }
    x3_njb_end(&builder);
}

void x3_fontQueueAlphaBlend(s32 alphaBlendMode);

/* Draws the plane rectangle as a blended box with xglFontDrawBoxBlend in the tint colour (assert Disp_Frame);
 * mode bit 0x20 selects the alpha blend. */
void x3_njPlaneDrawBoxBlend(NjPlane *plane, s32 inset, u32 colour, u32 blendMode) {
    FontRect rect;
    s32 stateMask;
    s32 alpha;
    u64 colourWord;
    u64 packed;
    f32 right;
    f32 bottom;

    stateMask = x3_xglFontGetStateMask();
    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 964,
                                  x3_gNjPlaneDispFrameAssertMessage);
    }
    rect.left = (s32)plane->offset_x * 16 + NJ_FONT_RECT_ORIGIN_X;
    rect.top = (s32)plane->offset_y * 16 + NJ_FONT_RECT_ORIGIN_Y;
    right = plane->offset_x + plane->width;
    bottom = plane->offset_y + plane->height;
    rect.right = (s32)right * 16 + NJ_FONT_RECT_ORIGIN_X;
    rect.bottom = (s32)bottom * 16 + NJ_FONT_RECT_ORIGIN_Y;
    if (plane->mode & NJ_PLANE_MODE_ALT_BLEND) {
        x3_fontQueueAlphaBlend(1);
    } else {
        x3_fontQueueAlphaBlend(0);
    }
    x3_fontQueueDepthTest(0);
    alpha = x3_xglFontScaleAlpha(zgs_console_to_uint(plane->level) & 0xFF);
    colourWord = x3_njb_fixed(plane->tint[0]) | ((u64)(alpha & 0xFF) << 24);
    packed = x3_njb_fixed(plane->tint[2]) << 16;
    packed |= x3_njb_fixed(plane->tint[1]) << 8;
    colourWord |= packed;
    x3_fontQueueColorState(colourWord);
    x3_xglFontDrawBoxBlend(&rect, inset, colour, blendMode);
    x3_fontQueueColorState(stateMask);
}

s32 x3_xglFontGetDepthIndex(void);
s32 x3_xglFontGetAlphaScale(void);
void x3_xglFontSetDepthIndex(s32 colorIndex);

/* Draws the plane rectangle with xglFontDrawDefault at level, restoring the font colour index and alpha scale. */
void x3_njPlaneDrawDefault(NjPlane *plane, s32 level) {
    FontRect rect;
    s32 savedColorIndex;
    s32 savedAlphaScale;
    s32 alpha;
    u64 colour;
    u64 packed;
    f32 right;
    f32 bottom;

    savedColorIndex = x3_xglFontGetDepthIndex();
    savedAlphaScale = x3_xglFontGetAlphaScale();
    x3_xglFontSetDepthIndex(plane->depth);
    alpha = x3_xglFontScaleAlpha(zgs_console_to_uint(plane->level) & 0xFF);
    colour = x3_njb_fixed(plane->tint[0]) | ((u64)(alpha & 0xFF) << 24);
    packed = x3_njb_fixed(plane->tint[2]) << 16;
    packed |= x3_njb_fixed(plane->tint[1]) << 8;
    colour |= packed;
    x3_fontQueueColorState(colour);
    rect.left = (s32)plane->offset_x * 16 + NJ_FONT_RECT_ORIGIN_X;
    rect.top = (s32)plane->offset_y * 16 + NJ_FONT_RECT_ORIGIN_Y;
    right = plane->offset_x + plane->width;
    bottom = plane->offset_y + plane->height;
    rect.bottom = (s32)bottom * 16 + NJ_FONT_RECT_ORIGIN_Y;
    rect.right = (s32)right * 16 + NJ_FONT_RECT_ORIGIN_X;
    x3_xglFontDrawDefault(&rect, level);
    x3_fontQueueDepthTest(0);
    x3_xglFontSetAlphaScale(savedAlphaScale & 0xFF);
    x3_xglFontSetDepthIndex(savedColorIndex);
}

/* Draws the plane as one blended sprite without texture over its rectangle (no assertion). */
void x3_njPlaneSubmitGsRecords(NjPlane *plane) {
    X3NjBuilder builder;
    f32 offsetX = plane->offset_x;
    f32 offsetY = plane->offset_y;
    u32 depth = (u32)plane->depth;

    x3_njb_init(&builder);
    builder.state.clamp_u = 1;
    builder.state.clamp_v = 1;
    x3_njb_test_word(&builder, 0x30000);
    x3_njb_blend_word(&builder, (plane->mode & NJ_PLANE_MODE_ALT_BLEND) ? NJ_PLANE_BLEND_ADD : NJ_PLANE_BLEND_NORMAL);
    x3_njb_begin(&builder, X3_NJB_SPRITES, 0);
    x3_njb_color(&builder, njPlaneColour(plane));
    x3_njb_vertex_held(&builder, njPlaneVertexX(offsetX), njPlaneVertexY(offsetY), depth);
    x3_njb_vertex(&builder, njPlaneVertexX(offsetX + plane->width), njPlaneVertexY(offsetY + plane->height), depth);
    x3_njb_end(&builder);
}

/* Draws the plane rectangle as two halves with fontQueueRectTwoColors (assert Disp_Frame): the left half up to
 * offset_x + width / 2, the right half from there to offset_x + width. */
void x3_njPlaneDrawRectTwoColors(NjPlane *plane) {
    FontRect rect;
    s32 stateMask;
    u64 redWord;
    u64 alphaWord;
    u64 blueWord;
    u64 greenWord;
    u64 colourPlainFirst;
    u64 colourAlphaFirst;
    s32 alphaScaleFirst;
    u64 redSecond;
    u64 alphaWordSecond;
    u64 blueWordSecond;
    u64 greenWordSecond;
    u64 colourPlainSecond;
    u64 colourAlphaSecond;
    s32 alphaScaleSecond;

    stateMask = x3_xglFontGetStateMask();
    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 1045,
                                  x3_gNjPlaneDispFrameAssertMessage);
    }
    if (plane->mode & NJ_PLANE_MODE_ALT_BLEND) {
        x3_fontQueueAlphaBlend(1);
    } else {
        x3_fontQueueAlphaBlend(0);
    }
    rect.left = (s32)plane->offset_x * 16 + NJ_FONT_RECT_ORIGIN_X;
    rect.top = (s32)plane->offset_y * 16 + NJ_FONT_RECT_ORIGIN_Y;
    rect.bottom = (s32)(plane->offset_y + plane->height) * 16 + NJ_FONT_RECT_ORIGIN_Y;
    rect.right = (s32)(plane->offset_x + plane->width * 0.5f) * 16 + NJ_FONT_RECT_ORIGIN_X;
    alphaScaleFirst = x3_xglFontScaleAlpha(zgs_console_to_uint(plane->level) & 0xFF);
    redWord = x3_njb_fixed(plane->tint[0]);
    alphaScaleFirst &= 0xFF;
    blueWord = x3_njb_fixed(plane->tint[2]) << 16;
    alphaWord = (u64)alphaScaleFirst << 24;
    greenWord = x3_njb_fixed(plane->tint[1]) << 8;
    colourAlphaFirst = redWord | alphaWord;
    colourPlainFirst = redWord | greenWord;
    colourAlphaFirst |= blueWord | greenWord;
    colourPlainFirst |= blueWord;
    x3_fontQueueRectTwoColors(&rect, colourPlainFirst, colourAlphaFirst, 0x101);
    rect.left = (s32)(plane->offset_x + plane->width * 0.5f) * 16 + NJ_FONT_RECT_ORIGIN_X;
    rect.right = (s32)(plane->offset_x + plane->width) * 16 + NJ_FONT_RECT_ORIGIN_X;
    alphaScaleSecond = x3_xglFontScaleAlpha(zgs_console_to_uint(plane->level) & 0xFF);
    redSecond = x3_njb_fixed(plane->tint[0]);
    alphaScaleSecond &= 0xFF;
    blueWordSecond = x3_njb_fixed(plane->tint[2]) << 16;
    alphaWordSecond = (u64)alphaScaleSecond << 24;
    greenWordSecond = x3_njb_fixed(plane->tint[1]) << 8;
    colourAlphaSecond = redSecond | alphaWordSecond;
    colourPlainSecond = redSecond | greenWordSecond;
    colourAlphaSecond |= blueWordSecond | greenWordSecond;
    colourPlainSecond |= blueWordSecond;
    x3_fontQueueRectTwoColors(&rect, colourAlphaSecond, colourPlainSecond, 0x101);
    x3_fontQueueColorState(stateMask);
}

void x3_njPlaneInit(NjPlane *plane);

/* Draws the decimal digits of number with the units digit at the source offset and each higher digit one step to its
 * right (so a number of two or more digits reads backwards; the callers draw one digit): mode 0 steps 16 pixels with
 * glyphs 43 + digit, mode 1 steps 18 pixels with glyphs 53 + digit. Stops before leading zeros. */
void x3_njPlaneDrawDigitsReversed(NjPlane *plane, s32 number, s32 digitCount, s32 spacingMode) {
    NjPlaneBuffer digitBuffer;
    s32 digit;
    s32 digitIndex;

    for (digitIndex = 0; digitIndex < digitCount; digitIndex++) {
        digit = number % 10;
        number = number / 10;
        if (digit == 0 && number == 0 && digitIndex > 0) {
            break;
        }
        x3_njPlaneInit(&digitBuffer.plane);
        x3_njPlaneSetMode(&digitBuffer.plane, 2);
        x3_njPlaneSetTint(&digitBuffer.plane, plane->tint[0], plane->tint[1], plane->tint[2]);
        x3_njPlaneSetLevel(&digitBuffer.plane, x3_xglFontScaleAlpha((u8)zgs_console_to_uint(plane->level)));
        switch (spacingMode) {
        case 0:
            x3_njPlaneSetOffset(&digitBuffer.plane, plane->offset_x + (digitIndex << 4), plane->offset_y);
            x3_njPlaneDrawGlyph(&digitBuffer.plane, digit + 43, 0);
            break;
        case 1:
            x3_njPlaneSetOffset(&digitBuffer.plane, plane->offset_x + (digitIndex * 18), plane->offset_y);
            x3_njPlaneDrawGlyph(&digitBuffer.plane, digit + 53, 0);
            break;
        }
    }
}

/* Same as njPlaneDrawDigitsReversed but steps left, from a 24 (mode 0) or 18 (mode 1) pixel base shift. */
void x3_njPlaneDrawDigitsLeft(NjPlane *plane, s32 number, s32 digitCount, s32 spacingMode) {
    NjPlaneBuffer digitBuffer;
    s32 digit;
    s32 digitIndex;

    for (digitIndex = 0; digitIndex < digitCount; digitIndex++) {
        digit = number % 10;
        number = number / 10;
        if (digit == 0 && number == 0 && digitIndex > 0) {
            break;
        }
        x3_njPlaneInit(&digitBuffer.plane);
        x3_njPlaneSetMode(&digitBuffer.plane, 2);
        x3_njPlaneSetTint(&digitBuffer.plane, plane->tint[0], plane->tint[1], plane->tint[2]);
        x3_njPlaneSetLevel(&digitBuffer.plane, x3_xglFontScaleAlpha((u8)zgs_console_to_uint(plane->level)));
        switch (spacingMode) {
        case 0:
            x3_njPlaneSetOffset(&digitBuffer.plane, plane->offset_x - (digitIndex << 4) - 24.0f, plane->offset_y);
            x3_njPlaneDrawGlyph(&digitBuffer.plane, digit + 43, 0);
            break;
        case 1:
            x3_njPlaneSetOffset(&digitBuffer.plane, plane->offset_x - (digitIndex * 18) - 18.0f, plane->offset_y);
            x3_njPlaneDrawGlyph(&digitBuffer.plane, digit + 53, 0);
            break;
        }
    }
}

/* Draws the plane as one sprite with a picture of the picture sheet at block 0x3800 (assert Disp_JPG): its 24 bit
 * texels from (0, 0) to (width, height), over the plane's rectangle. */
void x3_njPlaneDrawJpgQuad(NjPlane *plane, s32 width, s32 height) {
    X3NjBuilder builder;
    f32 offsetX;
    f32 offsetY;
    u32 depth;

    if (plane == 0) {
        x3_assertFailedWithFormat(x3_gNjPlaneAssertCondition, x3_gNjPlaneSourceFileName, 0x485,
                                  x3_gNjPlaneDispJpgAssertMessage);
    }
    x3_njb_init(&builder);
    builder.state.clamp_u = 1;
    builder.state.clamp_v = 1;
    x3_njb_test_word(&builder, NJ_PLANE_TEST_ALWAYS);
    x3_njb_blend_word(&builder, NJ_PLANE_BLEND_NORMAL);
    /* The picture: 24 bit colour at block 0x3800, 1024 by 1024 texels, as wide in 64 texel units as the picture. */
    if (!x3_njb_texture_word(&builder, ((u64)(width / 64 + 1) << 14) | 0x6a8103800ULL)) {
        return;
    }
    offsetX = plane->offset_x;
    offsetY = plane->offset_y;
    depth = (u32)plane->depth;
    x3_njb_begin(&builder, X3_NJB_SPRITES, 0);
    x3_njb_color(&builder, njPlaneColour(plane));
    x3_njb_uv(&builder, 0, 0);
    x3_njb_vertex_held(&builder, njPlaneVertexX(offsetX), njPlaneVertexY(offsetY), depth);
    x3_njb_uv(&builder, width << 4, height << 4);
    x3_njb_vertex(&builder, njPlaneVertexX(offsetX + plane->width), njPlaneVertexY(offsetY + plane->height), depth);
    x3_njb_end(&builder);
}

/* Draws the plane as a blended strip of five corners without texture, the middle pair a plane height right of the
 * left edge (no assertion); mode bit 0x20 picks the adding blend. */
void x3_njPlaneQueueTexturedRect(NjPlane *plane) {
    X3NjBuilder builder;
    f32 offsetX = plane->offset_x;
    f32 offsetY = plane->offset_y;
    u32 depth = (u32)plane->depth;
    u32 left = njPlaneVertexX(offsetX);
    u32 middle = (u32)x3_njb_fixed((offsetX + plane->height + NJ_GS_ORIGIN_X) * 16.0f);
    u32 right = njPlaneVertexX(offsetX + plane->width);
    u32 top = njPlaneVertexY(offsetY);
    u32 bottom = (u32)x3_njb_fixed((offsetY + plane->height + NJ_GS_ORIGIN_Y) * 16.0f);

    njPlaneBegin(&builder, plane);
    x3_njb_begin(&builder, X3_NJB_TRIANGLE_STRIP, 0);
    x3_njb_color(&builder, njPlaneColour(plane));
    x3_njb_vertex_held(&builder, left, bottom, depth);
    x3_njb_vertex(&builder, middle, top, depth);
    x3_njb_vertex(&builder, middle, bottom, depth);
    x3_njb_vertex(&builder, right, top, depth);
    x3_njb_vertex(&builder, right, bottom, depth);
    x3_njb_end(&builder);
}

/* Draws the decimal digits of number centred on the source offset, spaced by scale*2/3; zero draws one glyph 43. */
void x3_njPlaneDrawNumberCentred(NjPlane *plane, s32 number, s32 scale) {
    NjPlaneBuffer digitBuffer;
    s32 digits;
    s32 remaining;
    s32 digit;
    s32 spacing;
    s32 firstX;
    s32 i;
    s32 alpha;

    spacing = (scale * 2) / 3;
    digits = 0;
    remaining = number;
    if (number != 0) {
        do {
            if (remaining != 0) {
                digits++;
            }
            remaining /= 10;
        } while (remaining != 0);
    }
    if (digits == 0) {
        firstX = plane->offset_x - (f32)(spacing / 2);
        x3_njPlaneInit(&digitBuffer.plane);
        x3_njPlaneSetSize(&digitBuffer.plane, scale, scale);
        x3_njPlaneSetTint(&digitBuffer.plane, plane->tint[0], plane->tint[1], plane->tint[2]);
        alpha = x3_xglFontScaleAlpha((u8)zgs_console_to_uint(plane->level));
        x3_njPlaneSetLevel(&digitBuffer.plane, alpha);
        x3_njPlaneSetOffset(&digitBuffer.plane, firstX, plane->offset_y);
        x3_njPlaneDrawGlyph(&digitBuffer.plane, 43, 0);
    } else {
        firstX = (s32)(plane->offset_x + (f32)((digits * spacing) / 2) - (f32)scale);
        for (i = 0; i < digits; i++) {
            digit = number % 10;
            number = number / 10;
            x3_njPlaneInit(&digitBuffer.plane);
            x3_njPlaneSetSize(&digitBuffer.plane, scale, scale);
            x3_njPlaneSetTint(&digitBuffer.plane, plane->tint[0], plane->tint[1], plane->tint[2]);
            alpha = x3_xglFontScaleAlpha((u8)zgs_console_to_uint(plane->level));
            x3_njPlaneSetLevel(&digitBuffer.plane, alpha);
            x3_njPlaneSetOffset(&digitBuffer.plane, (firstX - i * spacing), plane->offset_y);
            x3_njPlaneDrawGlyph(&digitBuffer.plane, digit + 43, 0);
        }
    }
}

/* Draws the decimal digits of number left to right, starting a third of a digit left of the plane offset (units digit
 * last), spaced by scale*2/3, one glyph 43 + digit each. Zero draws nothing. */
void x3_njPlaneDrawNumberFrom(NjPlane *plane, s32 number, s32 scale) {
    NjPlaneBuffer digitBuffer;
    s32 spacing = scale * 2 / 3;
    s32 digits = 0;
    s32 remaining;
    s32 firstX;
    s32 digit;
    s32 i;

    remaining = number;
    if (number != 0) {
        do {
            if (remaining != 0) {
                digits++;
            }
            remaining /= 10;
        } while (remaining != 0);
    }
    firstX = (s32)(plane->offset_x + (f32)(digits * spacing) - (f32)scale);

    for (i = 0; i < digits; i++) {
        digit = number % 10;
        number /= 10;
        x3_njPlaneInit(&digitBuffer.plane);
        x3_njPlaneSetSize(&digitBuffer.plane, scale, scale);
        x3_njPlaneSetTint(&digitBuffer.plane, plane->tint[0], plane->tint[1], plane->tint[2]);
        x3_njPlaneSetLevel(&digitBuffer.plane, x3_xglFontScaleAlpha((u8)zgs_console_to_uint(plane->level)));
        x3_njPlaneSetOffset(&digitBuffer.plane, (firstX - i * spacing), plane->offset_y);
        x3_njPlaneDrawGlyph(&digitBuffer.plane, digit + 43, 0);
    }
}

/* Draws one character of a text record at (x, y): letters map to glyph codes 0..25 (+63 upper, +89 lower), some
 * punctuation to s, t, u, x; glyph 75 moves y by 1, other lowercase characters by 2. */
void x3_njPlaneDrawTextChar(s32 x, s32 y, s8 character, NjTextRecord *textRecordSource) {
    NjTextRecord snapshot = *textRecordSource;
    NjTextRecord *textRecord = &snapshot;
    NjPlaneBuffer charBuffer;
    u32 glyph = (u32)-1;
    s32 isUpper = 0;
    s32 glyphKind;
    s32 drawMode = textRecord->planeMode;

    if ((u8)(character - 65) < 26) {
        glyph = character - 65;
        isUpper = 1;
    } else if ((u8)(character - 97) < 26) {
        glyph = character - 97;
    }
    if (glyph < 26) {
        glyphKind = 0;
    } else if (character == ':') {
        glyphKind = 1;
    } else if (character == '.') {
        glyphKind = 2;
    } else if (character == '!') {
        glyphKind = 3;
    } else if (character == '-') {
        glyphKind = 4;
    } else {
        glyphKind = glyph;
    }
    switch (glyphKind) {
    case 0: glyph = isUpper ? glyph + 63 : glyph + 89; break;
    case 1: glyph = 's'; break;
    case 2: glyph = 't'; break;
    case 3: glyph = 'u'; break;
    case 4: glyph = 'x'; break;
    }

    x3_njPlaneInit(&charBuffer.plane);
    if (glyph == 75) {
        y += 1;
    } else if (!isUpper) {
        y += 2;
    }
    x3_njPlaneSetOffset(&charBuffer.plane, x, y);
    x3_njPlaneSetMode(&charBuffer.plane, drawMode);
    x3_njPlaneSetTint(&charBuffer.plane, textRecord->tint[0], textRecord->tint[1], textRecord->tint[2]);
    x3_njPlaneSetLevel(&charBuffer.plane, textRecord->level);
    x3_njPlaneSetSize(&charBuffer.plane, textRecord->fontSize, textRecord->fontSize);
    x3_njPlaneDrawGlyph(&charBuffer.plane, glyph, 0);
}

void x3_xglFontBindAtlas(void);

/* Draws a string from a text record: the advance is size*14/18 per character, halved for a space and shortened or
 * lengthened for f/j/l, i, t and m. Flushes the font buffer first. */
void x3_njPlaneDrawTextRecord(NjTextRecord *textRecordSource) {
    NjTextRecord snapshot = *textRecordSource;
    NjTextRecord *textRecord = &snapshot;
    s32 x = snapshot.x;
    s32 y = snapshot.y;
    const u8 *text = snapshot.text;
    s32 charUnit = snapshot.fontSize * 14 / 18;
    s32 textChar;
    s16 textCode;

    x3_xglFontBindAtlas();
    for (textCode = textChar = *text; textCode != 0; textChar = textCode = *++text) {
        switch ((s8)textCode) {
        case ' ': x += charUnit / 2; break;
        case 'S':
            x -= 1;
            x3_njPlaneDrawTextChar(x, y, 'S', textRecord);
            x += charUnit;
            break;
        case 'i':
            x3_njPlaneDrawTextChar(x, y, 'i', textRecord);
            x += charUnit - 6;
            break;
        case 'f':
        case 'j':
        case 'l':
            x3_njPlaneDrawTextChar(x, y, textChar, textRecord);
            x += charUnit - 4;
            break;
        case 't':
            x3_njPlaneDrawTextChar(x, y, 't', textRecord);
            x += charUnit - 2;
            break;
        case 'm':
            x3_njPlaneDrawTextChar(x, y, 'm', textRecord);
            x += charUnit + 2;
            break;
        default:
            x3_njPlaneDrawTextChar(x, y, textChar, textRecord);
            x += charUnit;
            break;
        }
    }
}

/* Draws the text of a record centred on its x: measures the advance width, moves x left by half, then draws. */
void x3_njPlaneDrawTextRecordCentred(NjTextRecord *textRecordSource) {
    NjTextRecord snapshot = *textRecordSource;
    NjTextRecord *textRecord = &snapshot;
    const char *text = snapshot.text;
    s32 charUnit = snapshot.fontSize * 14 / 18;
    s32 width = 0;

    for (; *text != 0; text++) {
        switch (*text) {
        case ' ': width += charUnit / 2; break;
        case 'i': width += charUnit - 6; break;
        case 'f':
        case 'j':
        case 'l': width += charUnit - 4; break;
        case 't': width += charUnit - 2; break;
        case 'm': width += charUnit + 2; break;
        default: width += charUnit; break;
        }
    }
    textRecord->x -= width / 2;
    x3_njPlaneDrawTextRecord(textRecord);
}

/* Draws the text of a record right-aligned at its x: measures the advance width, moves x left by all of it, then draws.
 */
void x3_njPlaneDrawTextRecordRight(NjTextRecord *textRecordSource) {
    NjTextRecord snapshot = *textRecordSource;
    NjTextRecord *textRecord = &snapshot;
    const char *text = snapshot.text;
    s32 charUnit = snapshot.fontSize * 14 / 18;
    s32 width = 0;

    for (; *text != 0; text++) {
        switch (*text) {
        case ' ': width += charUnit / 2; break;
        case 'f':
        case 'i':
        case 'j':
        case 'l': width += charUnit - 4; break;
        case 't': width += charUnit - 2; break;
        case 'm': width += charUnit + 2; break;
        default: width += charUnit; break;
        }
    }
    textRecord->x -= width;
    x3_njPlaneDrawTextRecord(textRecord);
}

void x3_njPlaneDrawRangeIndicator(XglPacket *packet);

/* Installs njPlaneDrawRangeIndicator in final packet callback slot 10 of gRenderStateBlock (nonzero), or clears the
 * slot. */
void x3_njPlaneSetHook(s32 installHook) {
    if (installHook != 0) {
        if (x3_gRenderStateBlock.finalPacketCallbacks[10] != x3_njPlaneDrawRangeIndicator) {
            x3_gRenderStateBlock.finalPacketCallbacks[10] = x3_njPlaneDrawRangeIndicator;
        }
    } else {
        x3_gRenderStateBlock.finalPacketCallbacks[10] = 0;
    }
}

static s32 gNjPlaneRequestedRange;
static s32 gNjPlaneClampedRange;
static s32 gNjPlaneRangeExtent;

const char x3_gGetCompleteMethodName[16] = "getComplete";

const char x3_gGetAddrOnMethodName[16] = "getAddrOn";

const char x3_gAddrOnMethodName[8] = "addrOn";

const char x3_gSetFlagMethodName[8] = "setFlag";

/* Stores the requested range and the extent, and the clamped range (the requested one, limited to rangeLimit). */
void x3_njPlaneSetClampedRange(s32 requestedRange, s32 rangeLimit, s32 rangeExtent) {
    gNjPlaneRequestedRange = requestedRange;
    gNjPlaneRangeExtent = rangeExtent;
    gNjPlaneClampedRange = requestedRange;
    if (requestedRange >= rangeLimit) {
        gNjPlaneClampedRange = rangeLimit;
    }
}

/* Stores the requested range and the extent without clamping. */
void x3_njPlaneSetRange(s32 requestedRange, s32 rangeExtent) {
    gNjPlaneRequestedRange = requestedRange;
    gNjPlaneRangeExtent = rangeExtent;
}

void x3_njPlaneSubmitGsRecords(NjPlane *plane);

/* Draws a range gauge: two background planes, then for each unit of the requested range a marker pair (planeC/planeD),
 * whose colour depends on the clamped range. */
void x3_njPlaneDrawRangeGauge(void) {
    NjPlaneBuffer planeA;
    NjPlaneBuffer planeB;
    NjPlaneBuffer planeC;
    NjPlaneBuffer planeD;
    s32 extent;
    s32 i;
    s32 barX;
    s32 barWidth;
    int savedAnchor = x3_frame_anchor();

    x3_frame_anchor_set(ZR_ANCHOR_RIGHT);
    extent = x3_gNjPlaneSpriteRecordTable[131].width * (gNjPlaneRequestedRange + 1);
    x3_njPlaneInit(&planeA.plane);
    barX = 506 - extent;
    barWidth = extent + 6;
    x3_njPlaneSetOffset(&planeA.plane, barX, 402.0f);
    x3_njPlaneSetSize(&planeA.plane, barWidth, 5.0f);
    x3_njPlaneSetTint(&planeA.plane, 0.0f, 0.0f, 0.0f);
    x3_njPlaneSetLevel(&planeA.plane, 128.0f);

    x3_njPlaneInit(&planeB.plane);
    extent += 2;
    x3_njPlaneSetOffset(&planeB.plane, (barX + 2), 404.0f);
    x3_njPlaneSetSize(&planeB.plane, extent, 1.0f);
    x3_njPlaneSetTint(&planeB.plane, 165.0f, 165.0f, 165.0f);
    x3_njPlaneSetLevel(&planeB.plane, 128.0f);

    x3_njPlaneSubmitGsRecords(&planeA.plane);
    x3_njPlaneSubmitGsRecords(&planeB.plane);
    x3_xglFontBindAtlas();

    for (i = 0; i < gNjPlaneRequestedRange; i++) {
        x3_njPlaneInit(&planeC.plane);
        x3_njPlaneSetOffset(&planeC.plane, (508 - x3_gNjPlaneSpriteRecordTable[131].width * (i + 2)), 406.0f);
        x3_njPlaneSetMode(&planeC.plane, 2);
        x3_njPlaneSetTint(&planeC.plane, 128.0f, 128.0f, 128.0f);
        x3_njPlaneSetLevel(&planeC.plane, 32.0f);

        x3_njPlaneInit(&planeD.plane);
        x3_njPlaneSetOffset(&planeD.plane, (510 - x3_gNjPlaneSpriteRecordTable[131].width * (i + 2)), 407.0f);
        x3_njPlaneSetMode(&planeD.plane, 2);
        x3_njPlaneSetTint(&planeD.plane, 128.0f, 0.0f, 0.0f);
        if (gNjPlaneRangeExtent != 0) {
            if (i < gNjPlaneClampedRange) {
                x3_njPlaneSetTint(&planeC.plane, 96.0f, 64.0f, 256.0f);
                x3_njPlaneSetLevel(&planeC.plane, 128.0f);
            }
            x3_njPlaneSetLevel(&planeD.plane, 0.0f);
        } else {
            if (i < gNjPlaneClampedRange) {
                x3_njPlaneSetTint(&planeC.plane, 96.0f, 64.0f, 256.0f);
                x3_njPlaneSetLevel(&planeC.plane, 48.0f);
            }
            x3_njPlaneSetLevel(&planeD.plane, 0.0f);
        }
        x3_njPlaneDrawGlyph(&planeC.plane, 0x83, 0);
        x3_njPlaneDrawGlyph(&planeD.plane, 0x77, 0);
    }
    x3_frame_anchor_set(savedAnchor);
}

/* FontRect left/right of an x in plane units: 16 per unit from NJ_FONT_RECT_ORIGIN_X (1/16 pixel). */
static __inline__ s32 njFontRectX(s32 x) {
    return x * 16 + NJ_FONT_RECT_ORIGIN_X;
}

/* FontRect top/bottom of a y in plane units: 16 per unit from NJ_FONT_RECT_ORIGIN_Y (1/16 pixel). */
static __inline__ s32 njFontRectY(s32 y) {
    return y * 16 + NJ_FONT_RECT_ORIGIN_Y;
}

extern int x3_njRangeIndicatorLayout[12];

void x3_njPlaneDrawTextRecordRight(NjTextRecord *textRecordSource);

/*
 * Draws the ten-slot range indicator: a dark plate behind a lighter one, the message 27 right-aligned on
 * it, then a pair of marker glyphs per slot, lit up while the slot is below the requested range.
 */
void x3_njPlaneDrawRangeIndicator(XglPacket *packet) {
    NjPlaneBuffer plateBack;
    NjPlaneBuffer plateFront;
    FontRect rect;
    NjTextRecord label;
    NjPlaneBuffer markerLight;
    NjPlaneBuffer markerDark;
    s32 savedColorIndex;
    s32 savedStateMask;
    s32 rangeIndex;
    s32 markerShift;
    s32 plateBottom;
    s32 labelX;
    int savedAnchor = x3_frame_anchor();

    (void)packet;
    s32 *rangeLayout = x3_njRangeIndicatorLayout;

    x3_frame_anchor_set(ZR_ANCHOR_RIGHT);
    markerShift = 0;
    rangeIndex = 0;
    labelX = 0x200;
    savedColorIndex = x3_xglFontGetDepthIndex();
    savedStateMask = x3_xglFontGetStateMask();
    plateBottom = rangeLayout[1] + rangeLayout[5];
    x3_njPlaneInit(&plateBack.plane);
    x3_njPlaneSetOffset(&plateBack.plane, 300.0f, plateBottom - 2);
    x3_njPlaneSetSize(&plateBack.plane, 212.0f, 5.0f);
    x3_njPlaneSetTint(&plateBack.plane, 0.0f, 0.0f, 0.0f);
    x3_njPlaneSetLevel(&plateBack.plane, 128.0f);
    x3_njPlaneInit(&plateFront.plane);
    x3_njPlaneSetOffset(&plateFront.plane, 302.0f, plateBottom);
    x3_njPlaneSetSize(&plateFront.plane, 208.0f, 1.0f);
    x3_njPlaneSetTint(&plateFront.plane, 165.0f, 165.0f, 165.0f);
    x3_njPlaneSetLevel(&plateFront.plane, 128.0f);
    x3_njPlaneSubmitGsRecords(&plateBack.plane);
    x3_njPlaneSubmitGsRecords(&plateFront.plane);
    x3_ui2d_blend(0, 1, 0, 1, 0);
    x3_xglFontSetDepthIndex(0xFFFF01);
    rect.left = njFontRectX((u16)rangeLayout[6] + 300);
    rect.top = njFontRectY((u16)rangeLayout[1] + (u16)rangeLayout[7]);
    rect.right = njFontRectX((u16)rangeLayout[6] + 514);
    rect.bottom = njFontRectY((u16)rangeLayout[1] + (u16)rangeLayout[7] + 34);
    x3_fontQueueRectTwoColors(&rect, 0, 0x40000000, 0x101);
    x3_xglFontBindAtlas();
    label.x = labelX - x3_njRangeIndicatorLayout[2];
    label.y = x3_njRangeIndicatorLayout[1] + x3_njRangeIndicatorLayout[3];
    label.planeMode = 0;
    label.fontSize = 0x10;
    label.level = 128.0f;
    label.tint[2] = 128.0f;
    label.tint[1] = 128.0f;
    label.tint[0] = 128.0f;
    label.text = x3_messageTextGet(27);
    x3_njPlaneDrawTextRecordRight(&label);
    do {
        x3_njPlaneInit(&markerLight.plane);
        x3_njPlaneSetOffset(&markerLight.plane,
                            x3_njRangeIndicatorLayout[0] + x3_njRangeIndicatorLayout[10] - markerShift,
                            x3_njRangeIndicatorLayout[1] + x3_njRangeIndicatorLayout[11]);
        x3_njPlaneSetMode(&markerLight.plane, 2);
        x3_njPlaneInit(&markerDark.plane);
        x3_njPlaneSetOffset(&markerDark.plane,
                            x3_njRangeIndicatorLayout[0] + x3_njRangeIndicatorLayout[10] - markerShift + 2,
                            x3_njRangeIndicatorLayout[1] + x3_njRangeIndicatorLayout[11] - 1);
        markerShift += 20;
        x3_njPlaneSetMode(&markerDark.plane, 2);
        x3_njPlaneSetTint(&markerDark.plane, 128.0f, 0.0f, 0.0f);
        if (gNjPlaneRangeExtent != 0) {
            if (rangeIndex < gNjPlaneRequestedRange) {
                x3_njPlaneSetTint(&markerLight.plane, 96.0f, 64.0f, 256.0f);
                x3_njPlaneSetLevel(&markerLight.plane, 128.0f);
            } else {
                x3_njPlaneSetTint(&markerLight.plane, 128.0f, 128.0f, 128.0f);
                x3_njPlaneSetLevel(&markerLight.plane, 32.0f);
            }
            x3_njPlaneSetLevel(&markerDark.plane, 0.0f);
        } else {
            if (rangeIndex < gNjPlaneRequestedRange) {
                x3_njPlaneSetTint(&markerLight.plane, 96.0f, 64.0f, 256.0f);
                x3_njPlaneSetLevel(&markerLight.plane, 80.0f);
            } else {
                x3_njPlaneSetTint(&markerLight.plane, 128.0f, 128.0f, 128.0f);
                x3_njPlaneSetLevel(&markerLight.plane, 32.0f);
            }
            x3_njPlaneSetLevel(&markerDark.plane, 128.0f);
        }
        x3_njPlaneDrawGlyph(&markerLight.plane, 0x83, 0);
        x3_njPlaneDrawGlyph(&markerDark.plane, 0x77, 0);
        rangeIndex++;
    } while (rangeIndex < 10);
    x3_fontQueueColorState(savedStateMask);
    x3_xglFontSetDepthIndex(savedColorIndex);
    x3_frame_anchor_set(savedAnchor);
}

/* Spawns two planes at (baseX, baseY) with size 12x12 and draws glyphs 0x87 and 0x88 into them; the first
 * sits 4 pixels higher when layer is below 0x10. */
void x3_njPlaneSpawnPair(s32 baseX, s32 baseY, s32 layer) {
    NjPlaneBuffer firstPlane;
    NjPlaneBuffer secondPlane;
    f32 x;
    f32 y;

    x3_njPlaneInit(&firstPlane.plane);
    if (layer < 0x10) {
        x = baseX;
        y = baseY;
        x3_njPlaneSetOffset(&firstPlane.plane, x, baseY - 4);
    } else {
        x = baseX;
        y = baseY;
        x3_njPlaneSetOffset(&firstPlane.plane, x, y);
    }
    x3_njPlaneSetSize(&firstPlane.plane, 12.0f, 12.0f);
    x3_njPlaneInit(&secondPlane.plane);
    x3_njPlaneSetOffset(&secondPlane.plane, x, y);
    x3_njPlaneSetSize(&secondPlane.plane, 12.0f, 12.0f);
    x3_njPlaneDrawGlyph(&firstPlane.plane, 0x87, 0);
    x3_njPlaneDrawGlyph(&secondPlane.plane, 0x88, 0);
}

/* The message drawn over a darkened picture: the whole picture is darkened by the fixed amount 0x40 with a sprite, then
 * the message text of message id is drawn centred at (256, 224). testWord is the test the sprite is drawn with. */
static void njPlaneDrawDarkenedMessage(s32 messageId, uint32_t testWord) {
    NjString string;
    X3NjBuilder builder;

    x3_xglFontSetAlphaScale(0x80);
    x3_njStringReset(&string);
    x3_njStringSetFlags(&string, 0x10C);
    x3_njStringSetLineText(&string, x3_messageTextGet(messageId));
    x3_njStringSetTint(&string, 0x80808080);
    x3_njStringSetPosition(&string, 256.0f, 224.0f);
    x3_njStringSetDepth(&string, 0x00FFFFFF);
    {
        int savedAnchor = x3_frame_anchor();

        x3_frame_anchor_set(ZR_ANCHOR_FILL);
        x3_njb_init(&builder);
        builder.state.clamp_u = 1;
        builder.state.clamp_v = 1;
        if (testWord != 0) {
            x3_njb_test_word(&builder, testWord);
        }
        /* (Cd - 0) * 0x40 / 128 + 0: the picture at half brightness. */
        x3_njb_blend_word(&builder, 0x40000000A9ULL);
        x3_njb_begin(&builder, X3_NJB_SPRITES, 0);
        x3_njb_color(&builder, 0x80808080u);
        x3_njb_vertex_held(&builder, 0x7000, 0x7200, 0xFFFFFF);
        x3_njb_vertex(&builder, 0x9000, 0x8E00, 0xFFFFFF);
        x3_njb_end(&builder);
        x3_frame_anchor_set(savedAnchor);
    }
    x3_njStringDraw(&string);
}

/* Draws message 343 over the darkened picture. */
void x3_njPlaneDrawMessage343(struct XglPacket *packet) {
    (void)packet;
    njPlaneDrawDarkenedMessage(343, 0);
}

/* Draws message 344 like njPlaneDrawMessage343, with the depth test in the state. */
void x3_njPlaneDrawMessageZTest(struct XglPacket *packet) {
    (void)packet;
    njPlaneDrawDarkenedMessage(344, 0x30003);
}

int x3_njRangeIndicatorLayout[12] = {399, 397, 32, 1, 2, 17, 0, 17, 80, 20, 81, 21};
