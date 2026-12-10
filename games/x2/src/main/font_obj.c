#include "common.h"
#include "main/debug_test.h"
#include "main/xgl_cd_arena.h"
#include "main/xgl_tick.h"
#include "main/font_obj.h"
#include "x2_symbols.h"
#include "main/gr_screen.h"
#include "main/cursor_buffer.h"
#include "main/xgl_camera.h"
#include "main/step_loop.h"
#include "main/xgl_thread.h"
#include "engine/zgs_texture_set.h"
#include "x2_draw.h"
#include "main/nml_model_set.h"
#include "x2_frame.h"
#include "zohar/zlog.h"

#define FONT_SLOT_COUNT 6
#define FONT_TEXTURE_COUNT 11
#define FONT_DEFAULT_COLOR 0x3F80000080808080LL
#define FONT_DEFAULT_OPACITY 0x80

/* Sets the current pair of a track to (x, y), its scaled copy to (x << 4, y << 4) and the step counter to 1. */
void x2_fontTrackSetPoint(struct FontTrack *track, int x, int y) {
    track->current_pair.x = x;
    track->current_pair.y = y;
    track->scaled_pair.x = x << 4;
    track->scaled_pair.y = y << 4;
    track->step_count = 1;
}

void x2_fontTrackSetBoth(struct FontTrack *track, int x, int y) {
    track->target_pair.x = x;
    track->current_pair.x = x;
    track->target_pair.y = y;
    track->current_pair.y = y;
    track->scaled_pair.x = x << 4;
    track->scaled_pair.y = y << 4;
    track->step_count = 1;
}

void x2_fontTrackAdvance(struct FontTrack *track) {
    int target_x;
    int target_y;

    /* PORT: a draw run of a screen that advances by pieces (main/step_loop.h) moves the track to its
     * target for its own draw, as the logic frame's draw did, and leaves the speed as the logic frame
     * left it. */
    if (x2_StepDrawRun && x2_StepShownNoting()) {
        track->current_pair = track->target_pair;
        track->scaled_pair.x = track->target_pair.x << 4;
        track->scaled_pair.y = track->target_pair.y << 4;
        return;
    }
    track->step_count--;
    target_x = track->target_pair.x;
    track->current_pair.x = target_x;
    track->scaled_pair.x = target_x << 4;
    target_y = track->target_pair.y;
    track->current_pair.y = target_y;
    track->scaled_pair.y = target_y << 4;
    if (track->step_count <= 0) {
        track->step_count = 1;
    }
}

#include "shared.h"
#include "main/xgl_font.h"

/* 1 when the current pair of a track equals its target pair. */
int x2_fontTrackAtTarget(struct FontTrack *track) {
    int at_target = 0;

    if (track->current_pair.x == track->target_pair.x) {
        at_target = track->current_pair.y == track->target_pair.y;
    }
    return at_target;
}

/* .sbss block of the font object, in address order. fontObjSlotTexture also covers the five bytes that the
 * scaffold labelled at 0x69E203 (slot 3 and 4 hold the reset values), so the object is eight bytes. */
static int fontObjBoundSlot[2];
static signed char fontObjSlotTexture[8];
static signed char fontObjSlotState[8];
static u64 fontObjColor;
static int fontObjDepth;
static int fontObjOpacity;
/* The run-list buffers of the six font slots (struct FontRunList once the texture is read), carved from the CD arena.
 */
static void *fontObjRunLists[6];

void x2_fontObjInitGlobals(void) {
    void **run_list;
    int slot;

    fontObjBoundSlot[0] = -1;
    run_list = fontObjRunLists;
    for (slot = 0; slot < FONT_SLOT_COUNT; slot++) {
        fontObjSlotTexture[slot] = -1;
        fontObjSlotState[slot] = 0;
        *run_list = 0;
        run_list++;
    }
    fontObjColor = FONT_DEFAULT_COLOR;
    fontObjOpacity = FONT_DEFAULT_OPACITY;
    fontObjDepth = 0;
}

extern signed char x2_fontObjTextureSlot[];
extern char x2_fontObjTexturePathTable[];

int x2_fontObjLoadTexture(int texture_index) {
    int slot;
    void **run_list_word;

    if (texture_index < 0) {
        return 0;
    }
    if (!(texture_index < FONT_TEXTURE_COUNT)) {
        return 0;
    }
    slot = x2_fontObjTextureSlot[texture_index];
    if (slot < 0) {
        return 0;
    }
    if (fontObjSlotTexture[slot] == (signed char)texture_index) {
        return 1;
    }
    if (fontObjSlotState[slot] == 1) {
        return 0;
    }
    run_list_word = &fontObjRunLists[slot];
    if (*run_list_word == 0) {
        if (slot == 5) {
            fontObjRunLists[5] = x2_xglCdSectorAlloc(0xB800);
        } else if (slot >= 3) {
            *run_list_word = x2_xglCdBufferReserve(0x40800);
        } else {
            *run_list_word = x2_xglCdSectorAlloc(0x40800);
        }
    }
    if (x2_xglCdReadFileAsync(x2_fontObjTexturePathTable + texture_index * 24, fontObjRunLists[slot], 1,
                           (unsigned char)slot) >= 0) {
        fontObjSlotTexture[slot] = (signed char)texture_index;
        fontObjSlotState[slot] = 1;
        return 1;
    }
    return 0;
}

/* Marks a texture slot as loaded (state 2). */
void x2_fontObjMarkSlotLoaded(unsigned char slot) {
    fontObjSlotState[slot] = 2;
}

/*
 * The drawing of the font objects. The original uploaded each font texture file (a texture set, read whole into the
 * slot's run-list buffer) into one of two regions of texture memory, the base font at the base of the texture area
 * (block 0x3800 at the usual resolution) and the texture of the bound slot 0x400 blocks above it, and then drew glyphs
 * that named a place in those regions. The port ties the pictures of a set to the buffer the file was read to (the CD
 * read does it, x2_picture.h); an upload here only notes which buffer each region holds, and a glyph takes its picture
 * from that buffer's set.
 */

/* The two regions of texture memory, in blocks, as the original named them. */
#define FONT_REGION_BASE_BLOCK 0x3800
#define FONT_REGION_BOUND_BLOCK 0x3C00
#define FONT_FORMAT_INDEX_8 0x13
#define FONT_FORMAT_INDEX_4 0x14
/* The most pieces a repeated glyph is cut into along one axis. */
#define FONT_REPEAT_PIECES 32
/* Places of missing pictures reported once each. */
#define FONT_MISSING_REPORTS 16

/* The buffer whose set each region holds: [0] the base font, [1] the bound slot. */
static const void *fontObjRegionSet[2];

/* The original's texture flush: the uploads before it were finished before the next textured draw. The pictures of a
 * set are ready once it is read, so there is nothing to wait for. */
static void fontObjEmitTexFlush(void) {}

/*
 * One image run of the font texture file in runList: the original sent it to texture memory at block destBase with
 * the buffer width destWidth (in 64 pixels), a width x height rectangle of 32-bit pixels, qwordCount quadwords from
 * data. The region the run lies in now holds the set of runList.
 */
static void fontObjEmitTextureRun(const void *runList, unsigned int destBase, unsigned int destWidth,
                                  unsigned int width, unsigned int height, const void *data, int qwordCount) {
    (void)destWidth;
    (void)width;
    (void)height;
    (void)data;
    (void)qwordCount;
    fontObjRegionSet[destBase >= FONT_REGION_BOUND_BLOCK ? 1 : 0] = runList;
}

/* Sends the texture flush. */
void x2_fontObjTexFlush(void) {
    fontObjEmitTexFlush();
}

struct FontRunList {
    int header_words[2];
    int entry_count;
    int entries_offset;
};

struct FontRunEntry {
    u32 packet_info;
    u32 word4;
    u32 word8;
    int count;
    int data_offset;
};

int x2_fontObjBuildVifPacket(int texture_index) {
    struct FontRunList *run_list;
    struct FontRunEntry *entry;
    int entry_index;
    signed char run_slot;
    void *data;
    int count;
    int low;
    int high;

    if (x2_fontObjLoadTexture(texture_index) == 0) {
        return 0;
    }
    if (fontObjSlotState[x2_fontObjTextureSlot[texture_index]] != 2) {
        return 0;
    }
    run_slot = x2_fontObjTextureSlot[texture_index];
    entry_index = 0;
    run_list = fontObjRunLists[run_slot];
    entry = (struct FontRunEntry *)((u8 *)run_list + run_list->entries_offset);
    if (run_list->entry_count > 0) {
        do {
            low = entry->packet_info & 0xFFFF;
            high = entry->packet_info >> 16;
            if (entry->packet_info == low) {
                high = (low + 0x3F) >> 6;
            }
            entry_index++;
            data = (u8 *)run_list + entry->data_offset;
            count = entry->count;
            fontObjEmitTextureRun(run_list, ((u32)0xF0000 + entry->word8) >> 6, (unsigned int)high, (unsigned int)low,
                                  entry->word4, data, count);
            entry++;
        } while (entry_index < run_list->entry_count);
    }
    fontObjBoundSlot[0] = texture_index;
    x2_fontObjTexFlush();
    return 1;
}

int x2_fontObjBuildBaseVifPacket(void) {
    struct FontRunList *run_list;
    struct FontRunEntry *entry;
    int entry_index;
    int run_slot;
    void *data;
    int count;
    int low;
    int high;

    if (x2_fontObjLoadTexture(0) == 0) {
        return 0;
    }
    if (fontObjSlotState[0] != 2) {
        return 0;
    }
    entry_index = 0;
    run_slot = x2_fontObjTextureSlot[0];
    run_list = fontObjRunLists[run_slot];
    entry = (struct FontRunEntry *)((u8 *)run_list + run_list->entries_offset);
    if (run_list->entry_count > 0) {
        do {
            low = entry->packet_info & 0xFFFF;
            high = entry->packet_info >> 16;
            if (entry->packet_info == low) {
                high = (low + 0x3F) >> 6;
            }
            entry_index++;
            data = (u8 *)run_list + entry->data_offset;
            count = entry->count;
            fontObjEmitTextureRun(run_list, ((u32)0xE0000 + entry->word8) >> 6, (unsigned int)high, (unsigned int)low,
                                  entry->word4, data, count);
            entry++;
        } while (entry_index < run_list->entry_count);
    }
    x2_fontObjTexFlush();
    return 1;
}

void x2_fontObjResetState(void) {
    fontObjDepth = 0;
    fontObjBoundSlot[0] = -1;
    x2_fontObjTexFlush();
}

void x2_fontObjResetAndBuild(void) {
    x2_fontObjResetState();
    x2_fontObjBuildBaseVifPacket();
}

void x2_fontObjClearSlots(void) {
    int slot;

    x2_xglCdWaitIdle();
    for (slot = 0; slot < FONT_SLOT_COUNT; slot++) {
        fontObjSlotTexture[slot] = -1;
        fontObjSlotState[slot] = 0;
    }
}

void x2_fontObjResetBufferSlots(void) {
    fontObjRunLists[3] = fontObjRunLists[4] = 0;
    fontObjSlotTexture[3] = fontObjSlotTexture[4] = -1;
}

/* Zeroes the six run-list words of fontObjRunLists, from the last slot down. */
void **x2_fontObjClearRunLists(void) {
    void **run_lists;
    void **cursor;
    int slot;

    x2_fontObjClearSlots();
    run_lists = fontObjRunLists;
    cursor = run_lists + 5;
    for (slot = 0; slot < FONT_SLOT_COUNT; slot++) {
        *cursor = 0;
        cursor--;
    }

    return cursor;
}

/* One 16-byte cell of fontObjCellTable: a glyph rectangle in the 16ths-of-a-pixel units
 * the drawing takes. kind is nonzero for a glyph bound to a run list. */
struct FontCell {
    unsigned char kind;
    unsigned char unmodeled_01;
    unsigned short x;
    unsigned short y;
    unsigned short w;
    unsigned short h;
    unsigned char unmodeled_0a[2];
    unsigned int clut_block; /* colour table block address; shifted into the TEX0 CBP field */
};

extern struct FontCell x2_fontObjCellTable[];
int x2_fontObjBuildVifPacket(int texture_index);

/* Blend modes of a glyph; the fixed blend factor of the original is 0x80 (1.0) in each. */
enum FontBlend {
    FONT_BLEND_ALPHA,    /* (source - destination) * source alpha + destination */
    FONT_BLEND_ADD,      /* source * source alpha + destination */
    FONT_BLEND_SUBTRACT, /* destination - source * source alpha */
};

/* One glyph of fontObjDraw: the state and the two vertices the original sent. */
struct FontGlyphDraw {
    int depthGreaterEqual; /* depth test: 1 passes when greater or equal (flag 0x20000), 0 always passes */
    int depthWrite;        /* 0 with flag 0x20000: the depth buffer (24-bit) is not written */
    unsigned int textureBase;        /* video memory block of the texture: 0x3800 for cell kind 0, else 0x3C00 */
    int texture4Bit;                 /* 1: 4-bit indexed texels (flag 0x40), 0: 8-bit indexed texels */
    unsigned int textureBufferWidth; /* in 64 pixels */
    int textureSizeLog2;             /* the texture is 2^n x 2^n texels */
    unsigned int clutBase; /* video memory block of the 32-bit colour table, loaded with the texture; the texel colour
                              (with its alpha) is multiplied by the vertex colour */
    int clampRepeat; /* 1: region repeat, the texel coordinates are masked with clampU0/clampV0 and offset by
                        clampU1/clampV1; 0: region clamp to [clampU0, clampU1] x [clampV0, clampV1] */
    int clampU0;
    int clampU1;
    int clampV0;
    int clampV1;
    int bilinear; /* 1: bilinear filtering for magnification and minification, 0: nearest (flag 0x10) */
    enum FontBlend blend;
    u32 rgba; /* vertex colour, 0x80 = 1.0 in each channel */
    int line; /* 1: a textured line from vertex 0 to vertex 1 (flag 0x80), 0: a textured sprite with the vertices as
                 opposite corners */
    int u0; /* texel coordinates in 1/16 texel, the texel centre included */
    int v0;
    int u1;
    int v1;
    int x0; /* screen coordinates in pixels; the original added its screen offset of (0x700, 0x720) pixels */
    int y0;
    int x1;
    int y1;
    int depth; /* fontObjDepth */
};

/* The picture a glyph samples: the window of the set its region holds at the glyph's texture and palette places.
 * Null, reported once, when the set has no such window. */
static ZrImage *fontObjGlyphImage(const struct FontGlyphDraw *glyph, int *width, int *height) {
    static unsigned int reported[FONT_MISSING_REPORTS][2];
    static int reportedCount;
    const ZGameRunArgs *session = x2_frame_session();
    int bound = glyph->textureBase >= FONT_REGION_BOUND_BLOCK;
    unsigned int region = bound ? FONT_REGION_BOUND_BLOCK : FONT_REGION_BASE_BLOCK;
    unsigned int format = glyph->texture4Bit ? FONT_FORMAT_INDEX_4 : FONT_FORMAT_INDEX_8;
    ZgsTextureSet *set = zgs_texture_buffer_set(fontObjRegionSet[bound]);
    ZrImage *image;
    int i;

    if (session == 0 || set == 0) {
        return 0;
    }
    image = zgs_texture_set_image(set, session->render, glyph->textureBase - region, glyph->textureBufferWidth,
                                  format, 1, glyph->clutBase - region, width, height);
    if (image != 0) {
        x2_symbols_note(image, set, glyph->textureBase - region, glyph->textureBufferWidth, format, 1,
                        glyph->clutBase - region);
        return image;
    }
    for (i = 0; i < reportedCount; i++) {
        if (reported[i][0] == glyph->clutBase && reported[i][1] == format) {
            return 0;
        }
    }
    if (reportedCount < FONT_MISSING_REPORTS) {
        reported[reportedCount][0] = glyph->clutBase;
        reported[reportedCount][1] = format;
        reportedCount++;
        zlog_write(zlog_channel("x2.draw"), ZLOG_WARN,
                   "the font texture %s has no picture at block %u, width %u, format 0x%x, palette block %u",
                   zgs_texture_buffer_path(fontObjRegionSet[bound]) ? zgs_texture_buffer_path(fontObjRegionSet[bound])
                                                                    : "?",
                   glyph->textureBase - region, glyph->textureBufferWidth, format, glyph->clutBase - region);
    }
    return 0;
}

/* One piece of a repeated glyph along one axis: screen from p0 to p1 and texels from t0 to t1, in sixteenths. */
struct FontRepeatPiece {
    int p0, p1, t0, t1;
};

/*
 * Cuts one axis of a repeated glyph where its texel coordinate crosses a tile of mask + 1 texels, and places each piece
 * in the tile as the original's region repeat did: texel (t & mask) | fix. Screen p0..p1 maps linearly to texels
 * t0..t1 (sixteenths). Returns the number of pieces.
 */
static int fontObjRepeatPieces(struct FontRepeatPiece *pieces, int p0, int p1, int t0, int t1, int mask, int fix) {
    int tile = (mask + 1) * 16;
    int step = t1 >= t0 ? 1 : -1;
    int count = 0;
    int t = t0;

    if (tile <= 0 || t1 == t0) {
        return 0;
    }
    while (t != t1 && count < FONT_REPEAT_PIECES) {
        int inTile = ((t % tile) + tile) % tile;
        int end;

        if (step > 0) {
            end = t - inTile + tile;
            if (end > t1) {
                end = t1;
            }
        } else {
            end = inTile == 0 ? t - tile : t - inTile;
            if (end < t1) {
                end = t1;
            }
        }
        pieces[count].p0 = p0 + (int)((long long)(t - t0) * (p1 - p0) / (t1 - t0));
        pieces[count].p1 = p0 + (int)((long long)(end - t0) * (p1 - p0) / (t1 - t0));
        /* The texel of the piece's start in the tile, its fraction kept. */
        {
            int first = step > 0 ? t : end;
            int texel = (((first >> 4) & mask) | fix) * 16 + (first & 15);

            if (step > 0) {
                pieces[count].t0 = texel;
                pieces[count].t1 = texel + (end - t);
            } else {
                pieces[count].t1 = texel;
                pieces[count].t0 = texel + (t - end);
            }
        }
        count++;
        t = end;
    }
    return count;
}

/* How far the end pieces of a clamped glyph sit inside their texels, in sixteenths of a texel. */
#define FONT_CLAMP_INSET 4

/* One piece of a clamped glyph along one axis: screen from p0 to p1 and texels from t0 to t1, in sixteenths. */
struct FontClampPiece {
    int p0, p1, t0, t1;
};

/*
 * Cuts one axis of a sprite so that no pixel samples beyond the texels the original sampled. The original took the texel
 * at the middle of each pixel from t0 on, one step of (t1 - t0) / (p1 - p0) per pixel, so with its region clamp a
 * bilinear sample never reached outside the cell. The renderer samples at the middle of each pixel and, in a picture
 * with more pixels than the original's, between them: the texels start half a step earlier, and the first and the last
 * half pixel hold the first and the last texel (a piece of no slope each). Returns the number of pieces.
 */
static int fontObjClampPieces(struct FontClampPiece *pieces, int p0, int p1, int t0, int t1) {
    const int length = p1 - p0;
    const int span = length < 0 ? -length : length;
    const int half = length < 0 ? -8 : 8;
    int first;
    int last;

    /* A sprite of one texel a pixel is placed on the pixels by the renderer itself: it is drawn whole. */
    if (span < 32 || span == (t1 >= t0 ? t1 - t0 : t0 - t1)) {
        pieces[0].p0 = p0;
        pieces[0].p1 = p1;
        pieces[0].t0 = t0;
        pieces[0].t1 = t1;
        return 1;
    }
    first = t0;
    last = t1 - (int)((long long)(t1 - t0) * 16 / length);
    /* The two ends sit a little inside their texels: at the middle of the last texel the bilinear sample of the
     * renderer still reaches into the texel past the cell's edge. */
    if (t1 >= t0) {
        first += FONT_CLAMP_INSET;
        last -= FONT_CLAMP_INSET;
    } else {
        first -= FONT_CLAMP_INSET;
        last += FONT_CLAMP_INSET;
    }
    pieces[0].p0 = p0;
    pieces[0].p1 = p0 + half;
    pieces[0].t0 = pieces[0].t1 = first;
    pieces[1].p0 = p0 + half;
    pieces[1].p1 = p1 - half;
    pieces[1].t0 = first;
    pieces[1].t1 = last;
    pieces[2].p0 = p1 - half;
    pieces[2].p1 = p1;
    pieces[2].t0 = pieces[2].t1 = last;
    return 3;
}

/* A sprite of a glyph under region clamp, drawn in the pieces fontObjClampPieces cuts. */
static void fontObjEmitClamped(const ZrState *state, const struct FontGlyphDraw *glyph, int width, int height) {
    struct FontClampPiece across[3], down[3];
    X2DrawVertex corners[2];
    int columns = fontObjClampPieces(across, glyph->x0 << 4, glyph->x1 << 4, glyph->u0, glyph->u1);
    int rows = fontObjClampPieces(down, glyph->y0 << 4, glyph->y1 << 4, glyph->v0, glyph->v1);
    int row, column;

    memset(corners, 0, sizeof(corners));
    corners[0].z = corners[1].z = (u32)glyph->depth & 0xFFFFFF;
    corners[0].rgba = corners[1].rgba = glyph->rgba;
    for (row = 0; row < rows; row++) {
        for (column = 0; column < columns; column++) {
            corners[0].x = across[column].p0;
            corners[1].x = across[column].p1;
            corners[0].u = across[column].t0;
            corners[1].u = across[column].t1;
            corners[0].y = down[row].p0;
            corners[1].y = down[row].p1;
            corners[0].v = down[row].t0;
            corners[1].v = down[row].t1;
            x2_draw_primitives(state, X2_DRAW_SPRITES, corners, 2, width, height);
        }
    }
}

/*
 * One glyph of a font object: the picture of its cell, 4-bit or 8-bit through the cell's palette, modulated by the
 * vertex colour with its own alpha; depth test greater or equal or always passing, depth written or not; bilinear or
 * nearest sampling; blended normally ((Cs - Cd) * As + Cd), added (Cs * As + Cd) or subtracted (Cd - Cs * As); under
 * the scissor of the moment (x2_grScissorApply). A line from vertex 0 to vertex 1, or a sprite between them as opposite
 * corners. With region repeat the texels wrap inside the cell's tile and the sprite is cut where they wrap; with region
 * clamp the texels lie inside the cell already.
 */
static void fontObjEmitGlyph(const struct FontGlyphDraw *glyph) {
    ZrState state;
    ZrImage *image;
    int width = 0, height = 0;
    X2DrawVertex corners[2];

    image = fontObjGlyphImage(glyph, &width, &height);
    if (image == 0) {
        return;
    }
    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, glyph->depthGreaterEqual ? 2 : 1);
    x2_draw_depth_write(&state, glyph->depthWrite);
    switch (glyph->blend) {
    case FONT_BLEND_ADD: x2_draw_blend(&state, 0, 2, 0, 1, 0x80); break;
    case FONT_BLEND_SUBTRACT: x2_draw_blend(&state, 2, 0, 0, 1, 0x80); break;
    default: x2_draw_blend(&state, 0, 1, 0, 1, 0x80); break;
    }
    x2_draw_filter(&state, glyph->bilinear);
    x2_grScissorApply(&state);
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_alpha = 1;
    state.texture_function = ZR_TFX_MODULATE;

    memset(corners, 0, sizeof(corners));
    corners[0].z = corners[1].z = (u32)glyph->depth & 0xFFFFFF;
    corners[0].rgba = corners[1].rgba = glyph->rgba;
    x2_frame_layer_begin(ZR_LAYER_INTERFACE);
    if (glyph->line || !glyph->clampRepeat) {
        corners[0].x = glyph->x0 << 4;
        corners[0].y = glyph->y0 << 4;
        corners[0].u = glyph->u0;
        corners[0].v = glyph->v0;
        corners[1].x = glyph->x1 << 4;
        corners[1].y = glyph->y1 << 4;
        corners[1].u = glyph->u1;
        corners[1].v = glyph->v1;
        if (glyph->line) {
            x2_draw_primitives(&state, X2_DRAW_LINES, corners, 2, width, height);
        } else {
            fontObjEmitClamped(&state, glyph, width, height);
        }
    } else {
        struct FontRepeatPiece across[FONT_REPEAT_PIECES], down[FONT_REPEAT_PIECES];
        int columns = fontObjRepeatPieces(across, glyph->x0 << 4, glyph->x1 << 4, glyph->u0, glyph->u1,
                                          glyph->clampU0, glyph->clampU1);
        int rows = fontObjRepeatPieces(down, glyph->y0 << 4, glyph->y1 << 4, glyph->v0, glyph->v1, glyph->clampV0,
                                       glyph->clampV1);
        int row, column;

        for (row = 0; row < rows; row++) {
            for (column = 0; column < columns; column++) {
                corners[0].x = across[column].p0;
                corners[1].x = across[column].p1;
                corners[0].u = across[column].t0;
                corners[1].u = across[column].t1;
                corners[0].y = down[row].p0;
                corners[1].y = down[row].p1;
                corners[0].v = down[row].t0;
                corners[1].v = down[row].t1;
                x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 2, width, height);
            }
        }
    }
    x2_frame_layer_end();
}

void x2_fontObjDraw(struct FontDrawItem *item) {
    struct FontCell *cell;
    unsigned int depth_stripe;
    int x0;
    int y0;
    int x1;
    int y1;
    int draw_w;
    int draw_h;
    int ix0;
    int ix1;
    int iy0;
    int iy1;
    int swap;
    u32 alpha;
    struct FontGlyphDraw glyph;

    if (item == 0) {
        return;
    }
    cell = &x2_fontObjCellTable[item->cell_index];
    if (cell->kind == 0) {
        if (fontObjSlotState[0] != 2) {
            return;
        }
    } else if (fontObjBoundSlot[0] != cell->kind) {
        if (x2_fontObjBuildVifPacket(cell->kind) == 0) {
            return;
        }
    }

    if (item->flags & FONT_DRAW_OFFSET) {
        x0 = ((item->offset_x + cell->x) << 4) + 8;
        y0 = ((item->offset_y + cell->y) << 4) + 8;
    } else {
        x0 = (cell->x << 4) + 8;
        y0 = (cell->y << 4) + 8;
    }
    if (item->flags & 0x2000) {
        y0 += 8;
    }
    x1 = x0 + (cell->w << 4);
    y1 = y0 + (cell->h << 4);
    if (item->flags & FONT_DRAW_USE_SIZE) {
        draw_w = item->size_w;
        draw_h = item->size_h;
    } else {
        draw_h = cell->h;
        draw_w = cell->w;
    }
    if (item->flags & FONT_DRAW_TRIM_BOTH) {
        x1 -= 16;
        y1 -= 16;
    } else {
        if (item->flags & FONT_DRAW_TRIM_X) {
            x1 -= 16;
        }
        if (item->flags & FONT_DRAW_TRIM_Y) {
            y1 -= 16;
        }
    }
    ix0 = item->x;
    ix1 = ix0 + draw_w;
    iy0 = item->y;
    iy1 = iy0 + draw_h;
    if (item->flags & FONT_DRAW_FLIP_X) {
        swap = ix0;
        ix0 = ix1;
        ix1 = swap;
    }
    if (item->flags & FONT_DRAW_FLIP_Y) {
        swap = iy0;
        iy0 = iy1;
        iy1 = swap;
    }

    glyph.depthGreaterEqual = (item->flags & 0x20000) != 0;
    glyph.depthWrite = (item->flags & 0x20000) == 0;

    if (cell->kind == 0) {
        glyph.textureBase = 0x3800;
        glyph.texture4Bit = (item->flags & 0x40) != 0;
        glyph.textureBufferWidth = 8;
        glyph.textureSizeLog2 = 9;
    } else if (item->flags & 0x40) {
        glyph.textureBase = 0x3C00;
        glyph.texture4Bit = 1;
        glyph.textureBufferWidth = 8;
        glyph.textureSizeLog2 = 9;
    } else if (item->flags & 0x10000) {
        glyph.textureBase = 0x3C00;
        glyph.texture4Bit = 0;
        glyph.textureBufferWidth = 16;
        glyph.textureSizeLog2 = 8;
    } else {
        glyph.textureBase = 0x3C00;
        glyph.texture4Bit = 0;
        glyph.textureBufferWidth = 8;
        glyph.textureSizeLog2 = 9;
    }
    glyph.clutBase = cell->clut_block;

    if (item->flags & 0x8000) {
        /* Repeat the cell over the drawn rectangle: texel coordinates masked by the size - 1 and offset by the
         * cell origin. */
        glyph.clampRepeat = 1;
        glyph.clampU0 = cell->w - 1;
        glyph.clampV0 = cell->h - 1;
        if (item->flags & FONT_DRAW_OFFSET) {
            /* The original offsets v by the cell's x too. */
            glyph.clampU1 = cell->x + item->offset_x;
            glyph.clampV1 = cell->x + item->offset_x;
        } else {
            glyph.clampU1 = cell->x;
            glyph.clampV1 = cell->y;
        }
    } else if (item->flags & FONT_DRAW_OFFSET) {
        /* Clamp the texel coordinates to the cell. */
        glyph.clampRepeat = 0;
        glyph.clampU0 = cell->x + item->offset_x;
        glyph.clampU1 = cell->x + cell->w + item->offset_x;
        glyph.clampV0 = cell->y + item->offset_y;
        glyph.clampV1 = cell->y + cell->h + item->offset_y;
    } else {
        glyph.clampRepeat = 0;
        glyph.clampU0 = cell->x;
        glyph.clampU1 = cell->x + cell->w;
        glyph.clampV0 = cell->y;
        glyph.clampV1 = cell->y + cell->h;
    }

    glyph.bilinear = (item->flags & 0x10) == 0;
    if (item->flags & 1) {
        glyph.blend = FONT_BLEND_ADD;
    } else if (item->flags & 2) {
        glyph.blend = FONT_BLEND_SUBTRACT;
    } else {
        glyph.blend = FONT_BLEND_ALPHA;
    }

    if (item->flags & FONT_DRAW_COLOR_ALPHA) {
        alpha = ((((fontObjColor >> 24) & 0xFF) * (unsigned int)(unsigned char)fontObjOpacity) >> 7) & 0xFF;
        glyph.rgba = (u32)(fontObjColor & 0xFFFFFF) | (alpha << 24);
    } else {
        glyph.rgba = ((u32)(unsigned char)fontObjOpacity << 24) | 0x808080;
    }

    glyph.u0 = x0;
    glyph.v0 = y0;
    glyph.u1 = x1;
    glyph.v1 = y1;
    glyph.depth = fontObjDepth;
    if (item->flags & 0x80) {
        glyph.line = 1;
        glyph.x0 = item->x;
        glyph.y0 = item->y + draw_h;
        glyph.x1 = item->x;
        glyph.y1 = item->y;
    } else {
        glyph.line = 0;
        glyph.x0 = ix0;
        glyph.y0 = iy0;
        glyph.x1 = ix1;
        glyph.y1 = iy1;
    }
    fontObjEmitGlyph(&glyph);
}

/* Cell-table fields of 16-byte entry index: the width (+6) and the height (+8). */
u16 x2_fontObjCellOffsetX(int index) {
    return x2_fontObjCellTable[index].w;
}

u16 x2_fontObjCellOffsetY(int index) {
    return x2_fontObjCellTable[index].h;
}

void x2_fontObjSetColor(u64 colour) {
    fontObjColor = colour;
}

void x2_fontObjSetColorRgba(int r, int g, int b, int a) {
    fontObjColor =
        (long long)r | ((long long)g << 8) | ((long long)b << 16) | ((long long)a << 24) | 0x3F80000000000000LL;
}

void x2_fontObjSetAlpha(u64 alpha) {
    fontObjColor = (fontObjColor & 0xFFFFFF) | ((alpha & 0xFF) << 0x18);
}

u64 x2_fontObjGetColor(void) {
    return fontObjColor;
}

void x2_fontObjResetColor(void) {
    fontObjColor = FONT_DEFAULT_COLOR;
}

/* Sets the depth word that fontObjDraw writes into the high half (Z) of each XYZ2 vertex. */
void x2_fontObjSetDepth(int depth) {
    fontObjDepth = depth;
}

void x2_fontObjSetOpacity(int opacity) {
    fontObjOpacity = opacity;
}

u8 x2_fontObjGetOpacity(void) {
    return fontObjOpacity;
}

void x2_fontObjResetOpacity(void) {
    fontObjOpacity = FONT_DEFAULT_OPACITY;
}

/* Resets all four tracks to (0,0), clears extra state and sets flags to 0x12. */
void x2_fontObjInitObject(struct FontObject *object) {
    x2_fontTrackSetBoth(&object->tracks[0], 0, 0);
    x2_fontTrackSetBoth(&object->tracks[1], 0, 0);
    x2_fontTrackSetBoth(&object->tracks[2], 0, 0);
    x2_fontTrackSetBoth(&object->tracks[3], 0, 0);
    object->draw_bits = 0;
    object->aux_state = 0;
    object->move_phase = FONT_PHASE_IDLE;
    object->flags = 0x12;
}

/* Starts the opening (phase 1) unless it is already opening. Track 2 heads to the target of track 0
 * and track 3 to the target of track 1. With flags bit 0x2 the tracks start from their current pairs
 * when a closing is in progress, and track 3 starts from the origin otherwise. The active flag 0x10000
 * is set. */
void x2_fontObjStartOpen(struct FontObject *object) {
    if (object->move_phase == FONT_PHASE_OPENING) {
        return;
    }
    if (object->flags & FONT_OBJ_EASE) {
        if (object->move_phase == FONT_PHASE_CLOSING) {
            x2_fontTrackSetTarget(&object->tracks[2], object->tracks[0].target_pair.x, object->tracks[0].target_pair.y);
            {
                struct FontTrack *track3 = &object->tracks[3];

                x2_fontTrackSetTarget(track3, object->tracks[1].target_pair.x, object->tracks[1].target_pair.y);
            }
        } else {
            x2_fontTrackSetBoth(&object->tracks[2], object->tracks[0].target_pair.x, object->tracks[0].target_pair.y);
            {
                struct FontTrack *track3 = &object->tracks[3];

                x2_fontTrackSetPoint(track3, 0, 0);
                x2_fontTrackSetTarget(track3, object->tracks[1].target_pair.x, object->tracks[1].target_pair.y);
            }
        }
    } else {
        x2_fontTrackSetBoth(&object->tracks[2], object->tracks[0].target_pair.x, object->tracks[0].target_pair.y);
        x2_fontTrackSetBoth(&object->tracks[3], object->tracks[1].target_pair.x, object->tracks[1].target_pair.y);
    }
    object->flags |= FONT_OBJ_ACTIVE;
    object->move_phase = FONT_PHASE_OPENING;
}

/* Starts the closing of the object (phase 2) unless it is already closing: track 2 heads to the
 * target of track 0 and track 3, the size, heads to zero. fontObjSettleClose ends the closing. */
void x2_fontObjStartClose(struct FontObject *object) {
    unsigned char phase;
    struct FontTrack *size_track;

    phase = object->move_phase;
    if (phase != FONT_PHASE_CLOSING) {
        if (object->flags & FONT_OBJ_EASE) {
            if (phase == FONT_PHASE_OPENING) {
                x2_fontTrackSetTarget(&object->tracks[2], object->tracks[0].target_pair.x,
                                   object->tracks[0].target_pair.y);
                size_track = &object->tracks[3];
            } else {
                x2_fontTrackSetPoint(&object->tracks[2], object->tracks[0].current_pair.x,
                                  object->tracks[0].current_pair.y);
                x2_fontTrackSetTarget(&object->tracks[2], object->tracks[0].target_pair.x,
                                   object->tracks[0].target_pair.y);
                x2_fontTrackSetPoint(&object->tracks[3], object->tracks[1].current_pair.x,
                                  object->tracks[1].current_pair.y);
                size_track = &object->tracks[3];
            }
            x2_fontTrackSetTarget(size_track, 0, 0);
        } else {
            x2_fontTrackSetBoth(&object->tracks[2], object->tracks[0].target_pair.x, object->tracks[0].target_pair.y);
            x2_fontTrackSetBoth(&object->tracks[3], 0, 0);
        }
        object->move_phase = FONT_PHASE_CLOSING;
    }
}

void x2_fontObjAdvanceTracks(struct FontObject *object) {
    x2_fontTrackAdvance(&object->tracks[0]);
    x2_fontTrackAdvance(&object->tracks[1]);
    object->move_phase = FONT_PHASE_IDLE;
    object->flags &= ~FONT_OBJ_ACTIVE;
}

/* Opening step (phase 1), called by fontObjUpdate: advances tracks 2 and 3; once both are at their
 * targets, their current pairs become the new targets of tracks 0 and 1 and the phase returns to idle. */
void x2_fontObjSettleTracks(struct FontObject *object) {
    if (object->flags & FONT_OBJ_EASE) {
        x2_fontTrackEase(&object->tracks[2]);
        x2_fontTrackEase(&object->tracks[3]);
    } else {
        x2_fontTrackAdvance(&object->tracks[2]);
        x2_fontTrackAdvance(&object->tracks[3]);
    }
    if (x2_fontTrackAtTarget(&object->tracks[2]) != 0 && x2_fontTrackAtTarget(&object->tracks[3]) != 0) {
        x2_fontTrackSetTarget(&object->tracks[0], object->tracks[2].current_pair.x, object->tracks[2].current_pair.y);
        x2_fontTrackSetTarget(&object->tracks[1], object->tracks[3].current_pair.x, object->tracks[3].current_pair.y);
        object->move_phase = FONT_PHASE_IDLE;
    }
}

/* Closing step (phase 2), the counterpart of fontObjSettleTracks: advances tracks 2 and 3 (or
 * steps them with fontTrackEase when flags bit 0x2 is set); once both are at their targets the
 * phase returns to idle and the active flag 0x10000 is cleared. */
void x2_fontObjSettleClose(struct FontObject *object) {
    if (object->flags & FONT_OBJ_EASE) {
        x2_fontTrackEase(&object->tracks[2]);
        x2_fontTrackEase(&object->tracks[3]);
    } else {
        x2_fontTrackAdvance(&object->tracks[2]);
        x2_fontTrackAdvance(&object->tracks[3]);
    }
    if (x2_fontTrackAtTarget(&object->tracks[2]) != 0 && x2_fontTrackAtTarget(&object->tracks[3]) != 0) {
        object->move_phase = FONT_PHASE_IDLE;
        object->flags &= ~FONT_OBJ_ACTIVE;
    }
}

/* The original placed the boxes this many pixels above the glyphs (its screen offset 0x71C against 0x720). */
#define FONT_BOX_RAISE 4

/*
 * One box without texture from (x0, y0) to (x1, y1) (4 pixels higher on screen, FONT_BOX_RAISE) at depth `depth`,
 * depth test greater or equal, in the colour `rgb` (0xBBGGRR), under the scissor of the moment. With `blended` set,
 * mixed with the picture by the fixed amount `alpha` ((Cs - Cd) * FIX + Cd, 0x80 = 1.0), the vertex alpha 0x80 and the
 * depth not written; without it, the vertex alpha `alpha`, no blending and the depth written.
 */
static void fontObjEmitBox(int x0, int y0, int x1, int y1, unsigned int depth, u32 rgb, unsigned int alpha,
                           int blended) {
    X2DrawVertex corners[2];
    ZrState state;

    x2_draw_state(&state);
    x2_draw_test(&state, 0, 0, 0, 0, 0, 0, 1, 2);
    if (blended) {
        x2_draw_blend(&state, 0, 1, 2, 1, (int)(alpha & 0xFF));
        x2_draw_depth_write(&state, 0);
    } else {
        x2_draw_blend(&state, 0, 0, 0, 0, 0);
        x2_draw_depth_write(&state, 1);
    }
    x2_grScissorApply(&state);
    memset(corners, 0, sizeof(corners));
    corners[0].x = x0 << 4;
    corners[0].y = (y0 - FONT_BOX_RAISE) << 4;
    corners[1].x = x1 << 4;
    corners[1].y = (y1 - FONT_BOX_RAISE) << 4;
    corners[0].z = corners[1].z = depth & 0xFFFFFF;
    corners[0].rgba = corners[1].rgba = (rgb & 0xFFFFFF) | ((blended ? 0x80u : (alpha & 0xFF)) << 24);
    /* Queued for the group the model library plays after its cameras (key 4). */
    x2_nmlModelDirectPrimitives(4, &state, X2_DRAW_SPRITES, corners, 2, 0, 0);
}

/* Draws one box: rgba_bits is 0xAABBGGRR, z_bits the depth. An alpha below 0x80 draws it translucent. */
void x2_fontObjDrawQuad(int x0, int y0, int x1, int y1, int rgba_bits, int z_bits) {
    unsigned int rgba = (unsigned int)rgba_bits;
    unsigned int alpha = rgba >> 24;
    u32 rgb = (u32)(u8)rgba | ((u32)(u8)(rgba >> 8) << 8) | ((u32)(u8)(rgba >> 16) << 16);

    fontObjEmitBox(x0, y0, x1, y1, (unsigned int)z_bits, rgb, alpha, alpha < 0x80);
}

/* Writes the four corners of the box quad to corners[0..3]: the first and second tracks of the
 * object are the pair 2 and 3 when the active bit 0x20000 is set, else the pair 0 and 1. With
 * flags bit 0x10 the origin is the first track's current pair moved by half the distance from the
 * second track to tracks[1]'s target; the far corner is the origin plus the second track's pair. */
void x2_fontObjGetQuadCorners(struct FontObject *object, int *corners) {
    int flags = object->flags;
    struct FontTrack *track0 = &object->tracks[0];
    struct FontTrack *first = (flags & FONT_OBJ_PHASE_RUNNING) ? &object->tracks[2] : track0;
    struct FontTrack *second = (flags & FONT_OBJ_PHASE_RUNNING) ? &object->tracks[3] : &object->tracks[1];

    if (flags & 0x10) {
        corners[0] = first->current_pair.x + ((object->tracks[1].target_pair.x - second->current_pair.x) >> 1);
        corners[1] = first->current_pair.y + ((object->tracks[1].target_pair.y - second->current_pair.y) >> 1);
    } else {
        corners[0] = first->current_pair.x;
        corners[1] = first->current_pair.y;
    }
    corners[2] = corners[0] + second->current_pair.x;
    corners[3] = corners[1] + second->current_pair.y;
}

/* The box is black at alpha 0x40 (rgba 0x40000000), drawn at the depth draw_bits. */
void x2_fontObjDrawQuadFromTracks(struct FontObject *object) {
    int corners[4];

    x2_fontObjGetQuadCorners(object, corners);
    x2_fontObjDrawQuad(corners[0], corners[1], corners[2], corners[3], 0x40000000, object->draw_bits);
}

/* Advances the object's tracks 0 and 1 (or steps them with fontTrackEase when flags bit 0x2 is set),
 * then runs the opening step (phase 1) or the closing step (phase 2). The active bit 0x20000 is set
 * while a phase runs and cleared otherwise. */
void x2_fontObjUpdate(struct FontObject *object) {
    if (object->flags & FONT_OBJ_EASE) {
        x2_fontTrackEase(&object->tracks[0]);
        x2_fontTrackEase(&object->tracks[1]);
    } else {
        x2_fontTrackAdvance(&object->tracks[0]);
        x2_fontTrackAdvance(&object->tracks[1]);
    }
    switch (object->move_phase) {
    case FONT_PHASE_OPENING:
        x2_fontObjSettleTracks(object);
        object->flags |= FONT_OBJ_PHASE_RUNNING;
        break;
    case FONT_PHASE_CLOSING:
        x2_fontObjSettleClose(object);
        object->flags |= FONT_OBJ_PHASE_RUNNING;
        break;
    case FONT_PHASE_IDLE:
    default: object->flags &= ~FONT_OBJ_PHASE_RUNNING; break;
    }
}

/* Draws the object's box quad only while its active flag (0x10000) is set. */
void x2_fontObjDrawIfActive(struct FontObject *object) {
    if (object->flags & FONT_OBJ_ACTIVE) {
        x2_fontObjDrawQuadFromTracks(object);
    }
}

/* Ticks the sub-object of a text block (block+0x58) through fontObjUpdate. */
void x2_fontObjSubUpdate(struct FontObject *obj) {
    x2_fontObjUpdate(obj);
}

/* Sets track 0 of the object (current and target pair): the position of the box corner. */
void x2_fontObjSetPosition(struct FontObject *obj, int x, int y) {
    x2_fontTrackSetBoth(&obj->tracks[0], x, y);
}

/* Sets track 1 of the object (current and target pair): the size that GetQuadCorners adds to the position. */
void x2_fontObjSetSize(struct FontObject *obj, int x, int y) {
    x2_fontTrackSetBoth(&obj->tracks[1], x, y);
}

/* Sets the target pair of track 0 (the position, see fontObjSetPosition) of the object. */
void x2_fontObjSetPositionTarget(struct FontObject *obj, int x, int y) {
    x2_fontTrackSetTarget(&obj->tracks[0], x, y);
}

void x2_fontObjSetDrawBits(struct FontObject *obj, int draw_bits) {
    obj->draw_bits = draw_bits;
}

/* Sets the target pair of track 1 (the size, at +0x1C, see fontObjSetSize) of the object. */
void x2_fontObjSetSizeTarget(struct FontObject *obj, int x, int y) {
    x2_fontTrackSetTarget(&obj->tracks[1], x, y);
}

/* Returns the third track when bit 0x20000 of flags is set, else the object itself. */
struct FontTrack *x2_fontObjGetOriginTrack(struct FontObject *object) {
    if (object->flags & FONT_OBJ_PHASE_RUNNING) {
        return &object->tracks[2];
    }
    return &object->tracks[0];
}

/* Selects the track of the object that a text block draws from: track 3 while the 0x20000 flag
 * is set, track 1 otherwise. */
struct FontTrack *x2_fontObjGetSizeTrack(struct FontObject *object) {
    if (object->flags & FONT_OBJ_PHASE_RUNNING) {
        return &object->tracks[3];
    }
    return &object->tracks[1];
}

/* Resets a cursor-buffer record to its idle values; step starts at 1 and mode at 0. */
void x2_fontObjResetCursor(struct FontBlockCursor *cursor) {
    if (cursor != 0) {
        do {
            cursor->text = 0;
            cursor->step = 1;
            cursor->previous_cursor = 0;
            cursor->cursor = 0;
            cursor->capacity = 0;
            cursor->mode = 0;
            cursor->count = 0;
            cursor->state = 0;
            cursor->aux_value = 0;
        } while (0);
        cursor->unit_size = 0;
    }
}

/* Stores the print origin (origin_x, origin_y) of a text block and the text word at +0x10 that the layout reads. */
void x2_fontObjSetTextPosition(FontTextBlock *block, int origin_x, int origin_y, int text) {
    if (block != 0) {
        block->origin.current_pair.x = origin_x;
        block->origin.current_pair.y = origin_y;
        block->origin.scaled_pair.x = text;
    }
}

/* A byte the layout replaced with a terminator: its place and the byte. */
struct FontLayoutRecord {
    u8 *pos;
    u8 saved;
};

/* The bytes the layout of one line cut out, restored after the print (65 records in the original). */
static struct FontLayoutRecord fontLayoutRestoreTable[65];

/*
 * Lays out one line of the text of a cursor record: prints it through xglFontPrint with each control code
 * temporarily cut out, then restores the bytes. The layout reads the record as: cursor and previous_cursor the print
 * origin, capacity the print colour, unit_size a prefix text printed first, text the text, status_flags the flags
 * (0x10000 at the end of the text, 0x20000 after a wait code), count the glyph limit of the line, state the lines
 * still to scroll, aux_value the line count, mode the value state restarts from and step the glyphs per line.
 */
void x2_fontObjLayoutString(struct FontBlockCursor *layout) {
    u8 *pos;
    unsigned int glyphCount;
    int recordIndex;
    int waitCode;
    int ch;
    int escapeCode;
    int nextChar;
    unsigned int wrapLimit;
    struct FontLayoutRecord *newlineRecord;

    if (layout == 0) {
        return;
    }
    if (layout->unit_size != 0) {
        x2_xglFontPrint(layout->cursor, layout->previous_cursor, (unsigned int)layout->capacity, (const char *)layout->unit_size);
    }
    if (layout->text == 0) {
        return;
    }
    pos = layout->text;
    glyphCount = 0;
    recordIndex = 0;
    ch = *pos;
    waitCode = 0;
    if (ch == 0) {
        layout->status_flags |= 0x10000;
    } else {
        /* The loop is entered past its waitCode reset; a backslash before the terminator jumps to reload, past the pos++ at the loop
           bottom. */
        goto scan;
        do {
            waitCode = 0;
        scan:
            if ((unsigned char)ch < 32 && (unsigned char)ch != 10) {
                pos += x2_xglFontGetSPcodeSize(*pos, pos);
            } else if ((unsigned char)ch == 36) {
                do {
                    pos++;
                } while (*pos != 59 && *pos != 0);
                if (*pos == 0) {
                    break;
                }
            } else {
                if ((unsigned char)ch == 92) {
                    fontLayoutRestoreTable[recordIndex].pos = pos;
                    fontLayoutRestoreTable[recordIndex].saved = *pos;
                    *pos = 7;
                    pos++;
                    recordIndex++;
                    escapeCode = *pos;
                    switch (escapeCode) {
                    default: ch = escapeCode; break;
                    case 0:
                        pos++;
                        pos--;
                        goto reload;
                    case 'n':
                        newlineRecord = &fontLayoutRestoreTable[recordIndex++];
                        newlineRecord->pos = pos;
                        newlineRecord->saved = *pos;
                        ch = *pos = 10;
                        break;
                    case 'k':
                    case 's':
                        waitCode = 1;
                        fontLayoutRestoreTable[recordIndex].pos = pos;
                        fontLayoutRestoreTable[recordIndex].saved = *pos;
                        recordIndex++;
                        ch = *pos = 7;
                        break;
                    }
                }
                if ((signed char)ch < 0) {
                    pos++;
                }
                glyphCount++;
                wrapLimit = (unsigned int)layout->count + layout->step;
                if (glyphCount >= wrapLimit) {
                    if (layout->state != 0) {
                        pos++;
                        break;
                    }
                    if (layout->status_flags & 0x20000) {
                        pos++;
                        break;
                    }
                    if (waitCode == 1) {
                        pos++;
                        layout->status_flags |= 0x20000;
                        break;
                    }
                    layout->count = (int)wrapLimit;
                    layout->state = layout->mode;
                    if (*pos == 10) {
                        layout->aux_value++;
                    }
                    pos++;
                    break;
                }
            }
            pos++;
        reload:
            waitCode = 0;
            nextChar = *pos;
            ch = nextChar;
            if (nextChar == 0) {
                layout->status_flags |= 0x10000;
                break;
            }
        } while (1);
    }
    fontLayoutRestoreTable[recordIndex].pos = pos;
    fontLayoutRestoreTable[recordIndex].saved = *pos;
    *pos = 0;
    x2_xglFontPrint(layout->cursor, layout->previous_cursor, (unsigned int)layout->capacity, (const char *)layout->text);
    while (recordIndex >= 0) {
        *fontLayoutRestoreTable[recordIndex].pos = fontLayoutRestoreTable[recordIndex].saved;
        recordIndex--;
    }
    if (layout->state != 0) {
        layout->state--;
    }
}

/* Shifts the print origin of the record by (dx, dy), sets its colour word to z, lays the text out, then restores the
 * origin and the colour word. */
void x2_fontObjLayoutAtOffset(int dx, int dy, int z, struct FontBlockCursor *point) {
    int saved_z;
    int x;
    int y;

    if (point != 0) {
        x = point->cursor + dx;
        saved_z = point->capacity;
        y = point->previous_cursor + dy;
        point->cursor = x;
        point->previous_cursor = y;
        point->capacity = z;
        x2_fontObjLayoutString(point);
        x = point->cursor - dx;
        point->capacity = saved_z;
        y = point->previous_cursor - dy;
        point->previous_cursor = y;
        point->cursor = x;
    }
}

/* Initialises a text block: origin at (0, 0), a cleared cursor record in mode 1, and the sub-object
 * placed at (16, 352) with the size (480, 80). */
void x2_fontObjInitBlock(FontTextBlock *block) {
    struct FontObject *subObject = &block->sub_object;

    if (block) {
        x2_fontTrackSetBoth(&block->origin, 0, 0);
        x2_fontObjResetCursor(&block->cursor);
        block->cursor.unit_size = x2_fontInitTagText;
        block->cursor.mode = 1;
        block->corners[0] = 0;
        block->corners[1] = 0;
        block->corners[2] = 0;
        block->corners[3] = 0;
        block->flags = 0;
        x2_fontObjInitObject(subObject);
        x2_fontObjSetPosition(subObject, 16, 352);
        x2_fontObjSetSize(subObject, 480, 80);
    }
}

/* Sets the text of a text block: the cursor record restarts with the block's mode as its state. */
void x2_fontObjSetText(FontTextBlock *block, unsigned char *text) {
    struct FontBlockCursor *cursor = &block->cursor;

    if (block == 0) {
        return;
    }
    block->cursor.text = text;
    cursor->status_flags &= ~0x10000;
    cursor->aux_value = 0;
    cursor->state = cursor->mode;
    cursor->count = 0;
}

void x2_fontObjClearText(FontTextBlock *block) {
    x2_fontObjSetText(block, 0);
}

void x2_fontObjTextBlockNop(void) {}

/* Draws one text block: advances the sub-object and its track, draws its box when active, then prints
 * its line through the ext handle (sub-object draw_bits) with the scissor packets around it. */
void x2_fontObjDrawText(FontTextBlock *block) {
    int offsetX;
    int offsetY;

    if (block != 0) {
        x2_fontObjSubUpdate(&block->sub_object);
        x2_fontTrackEase(&block->origin);
        x2_fontObjDrawIfActive(&block->sub_object);
        if (block->sub_object.move_phase != FONT_PHASE_OPENING) {
            offsetX = block->sub_object.tracks[0].current_pair.x + block->origin.current_pair.x;
            offsetY = block->sub_object.tracks[0].current_pair.y + block->origin.current_pair.y;
            x2_fontObjGetQuadCorners(&block->sub_object, block->corners);
            block->corners[1] -= 4;
            block->corners[3] -= 4;
            x2_xglFontPrintExtFunc(block->sub_object.draw_bits, x2_ScissorSet, block->corners);
            x2_fontObjLayoutAtOffset(offsetX, offsetY, block->sub_object.draw_bits + 1,
                                  &block->cursor);
            x2_xglFontPrintExtFunc(block->sub_object.draw_bits, x2_ScissorReset, 0);
        }
    }
}

/* Opens the sub-object of a text block through fontObjStartOpen (the phase 1 start). */
void x2_fontObjSubStartOpen(FontTextBlock *block) {
    if (block != 0) {
        x2_fontObjStartOpen(&block->sub_object);
    }
}

/* Starts the closing of the sub-object of a text block through fontObjStartClose. */
void x2_fontObjSubStartClose(FontTextBlock *block) {
    if (block != 0) {
        x2_fontObjStartClose(&block->sub_object);
    }
}

/* Advances the tracks of the sub-object of a text block; the advance ends any move and clears the active flag. */
void x2_fontObjSubAdvanceTracks(FontTextBlock *block) {
    if (block != 0) {
        x2_fontObjAdvanceTracks(&block->sub_object);
    }
}

/* Initialises a cursor buffer entry: origin at (0, 0), a cleared record in mode 1, three header bytes,
 * the corner words and the flags zeroed, and the sub-object placed at (16, 352) with the size (480, 80). */
void x2_cursorBufferInitEntry(struct FontCursorEntry *entry) {
    struct FontObject *subObject = &entry->sub_object;

    if (entry != 0) {
        x2_fontTrackSetBoth(&entry->origin, 0, 0);
        x2_fontObjResetCursor(&entry->record);
        entry->record.unit_size = x2_fontInitTagText;
        entry->record.mode = 1;
        entry->counter.bytes[0] = 0xff;
        entry->counter.bytes[1] = 0x03;
        entry->counter.bytes[2] = 0x18;
        entry->corners[0] = 0;
        entry->corners[1] = 0;
        entry->corners[2] = 0;
        entry->corners[3] = 0;
        entry->flags = 0;
        x2_fontObjInitObject(subObject);
        x2_fontObjSetDrawBits(subObject, 0x00fffff0);
        x2_fontObjSetPosition(subObject, 0x10, 0x160);
        x2_fontObjSetSize(subObject, 0x1E0, 0x50);
    }
}

void x2_cursorBufferSetText(struct FontCursorEntry *entry, unsigned char *text) {
    struct FontBlockCursor *cursor = &entry->record;

    if (entry == 0) {
        return;
    }
    entry->record.text = text;
    cursor->status_flags &= ~0x10000;
    cursor->aux_value = 0;
    cursor->state = cursor->mode;
    cursor->count = 0;
}

/* Clears the text of a cursor buffer entry: cursorBufferSetText with a null text (its only caller, cursorBufferPush,
 * passes pool entries). */
void x2_cursorBufferClearText(struct FontCursorEntry *entry) {
    x2_cursorBufferSetText(entry, 0);
}

void x2_cursorBufferEntryNop(void) {}

/* Advances one cursor buffer entry: while its flags word has bit 0x10000 set, the pending count in
 * counter.bytes[0] is consumed (one step of counter.bytes[2] off unmodeled_0c, after the first
 * record-aux check), then the sub-object is updated and drawn and, when it is not in phase 1, its line
 * is printed between the two scissor packets. */
void x2_cursorBufferUpdateEntry(struct FontCursorEntry *entry) {
    int limit;
    int remaining;
    int offset;
    int stepSize;
    int pendingCount;
    int nextCount;
    int offsetX;
    int offsetY;
    int auxValue;

    if (entry == 0) {
        return;
    }
    if ((entry->flags & CURSOR_FLAG_ACTIVE) == 0) {
        return;
    }
    limit = (signed char)entry->counter.bytes[1];
    auxValue = entry->record.aux_value;
    pendingCount = entry->counter.packed & 0xff;
    if ((unsigned int)auxValue >= (unsigned int)limit - 1) {
        if ((signed char)entry->counter.bytes[0] == -1) {
            entry->origin.target_pair.y = (unsigned int)~(auxValue - limit) * entry->counter.bytes[2];
        }
    }
    remaining = pendingCount;
    if ((signed char)remaining > 0) {
        stepSize = entry->counter.bytes[2];
        offset = entry->origin.target_pair.y;
        do {
            nextCount = remaining - 1;
            offset -= stepSize;
            remaining = nextCount;
        } while ((signed char)nextCount > 0);
        entry->counter.bytes[0] = remaining;
        entry->origin.target_pair.y = offset;
    }
    x2_fontObjSubUpdate(&entry->sub_object);
    x2_fontTrackEase(&entry->origin);
    x2_fontObjDrawIfActive(&entry->sub_object);
    if (entry->sub_object.move_phase != FONT_PHASE_OPENING) {
        offsetX = entry->sub_object.tracks[0].current_pair.x + entry->origin.current_pair.x;
        offsetY = entry->sub_object.tracks[0].current_pair.y + entry->origin.current_pair.y;
        x2_fontObjGetQuadCorners(&entry->sub_object, entry->corners);
        entry->corners[1] -= 4;
        entry->corners[3] -= 4;
        x2_xglFontPrintExtFunc(entry->sub_object.draw_bits, x2_ScissorSet, entry->corners);
        x2_fontObjLayoutAtOffset(offsetX, offsetY, entry->sub_object.draw_bits + 1, &entry->record);
        x2_xglFontPrintExtFunc(entry->sub_object.draw_bits, x2_ScissorReset, 0);
    }
    if ((entry->sub_object.flags & FONT_OBJ_ACTIVE) == 0) {
        entry->flags &= ~CURSOR_FLAG_ACTIVE;
    }
}

/* The bg00.xtx entry names a file that is not on the disc. */
char x2_fontObjTexturePathTable[264] =
    "yosikawa\\font.xtx\000\000\000\000\000\000\000yosikawa\\bg00.xtx\000\000\000\000\000\000\000yosikawa\\bg01."
    "xtx\000\000\000\000\000\000\000yosikawa\\obj01.xtx\000\000\000\000\000\000yosikawa\\g2_00."
    "xtx\000\000\000\000\000\000yosikawa\\g2_01.xtx\000\000\000\000\000\000yosikawa\\seg01."
    "xtx\000\000\000\000\000\000yosikawa\\battle01.xtx\000\000\000yosikawa\\ctrl_pic.xtx\000\000\000yosikawa\\ctrl01."
    "xtx\000\000\000\000\000yosikawa\\g2_02.xtx";

signed char x2_fontObjTextureSlot[24] = {0, -1, 2, 1, 3, 4, 3, 5, 3, 4, 5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};

struct FontCell x2_fontObjCellTable[758] = {
    {0, 0, 0, 443, 24, 24, {0, 0}, 0x00003b3cu},    {0, 0, 24, 443, 8, 24, {0, 0}, 0x00003b3cu},
    {0, 0, 32, 443, 24, 24, {0, 0}, 0x00003b3cu},   {0, 0, 0, 435, 24, 8, {0, 0}, 0x00003b3cu},
    {0, 0, 24, 435, 8, 8, {0, 0}, 0x00003b3cu},     {0, 0, 32, 435, 24, 8, {0, 0}, 0x00003b3cu},
    {0, 0, 0, 411, 24, 24, {0, 0}, 0x00003b3cu},    {0, 0, 24, 411, 8, 24, {0, 0}, 0x00003b3cu},
    {0, 0, 32, 411, 24, 24, {0, 0}, 0x00003b3cu},   {0, 0, 56, 451, 16, 16, {0, 0}, 0x00003bc0u},
    {0, 0, 72, 451, 1, 16, {0, 0}, 0x00003bc0u},    {0, 0, 73, 451, 16, 16, {0, 0}, 0x00003bc0u},
    {0, 0, 56, 450, 16, 1, {0, 0}, 0x00003bc0u},    {0, 0, 72, 450, 1, 1, {0, 0}, 0x00003bc0u},
    {0, 0, 73, 450, 16, 1, {0, 0}, 0x00003bc0u},    {0, 0, 56, 434, 16, 16, {0, 0}, 0x00003bc0u},
    {0, 0, 72, 434, 1, 16, {0, 0}, 0x00003bc0u},    {0, 0, 73, 434, 16, 16, {0, 0}, 0x00003bc0u},
    {0, 0, 0, 256, 18, 22, {0, 0}, 0x00003bb4u},    {0, 0, 0, 278, 17, 22, {0, 0}, 0x00003bb4u},
    {0, 0, 0, 300, 15, 22, {0, 0}, 0x00003bb4u},    {0, 0, 180, 300, 17, 22, {0, 0}, 0x00003bb4u},
    {0, 0, 0, 14, 9, 14, {0, 0}, 0x00003900u},      {0, 0, 0, 28, 7, 14, {0, 0}, 0x00003900u},
    {0, 0, 0, 42, 8, 11, {0, 0}, 0x00003901u},      {0, 0, 0, 52, 8, 11, {0, 0}, 0x00003901u},
    {0, 0, 0, 62, 7, 11, {0, 0}, 0x00003901u},      {0, 0, 70, 62, 6, 11, {0, 0}, 0x00003901u},
    {0, 0, 108, 72, 39, 11, {0, 0}, 0x00003904u},   {0, 0, 0, 72, 9, 11, {0, 0}, 0x00003904u},
    {0, 0, 0, 82, 7, 9, {0, 0}, 0x00003905u},       {0, 0, 0, 90, 59, 11, {0, 0}, 0x00003904u},
    {0, 0, 243, 14, 8, 14, {0, 0}, 0x00003900u},    {0, 0, 0, 110, 43, 11, {0, 0}, 0x00003904u},
    {0, 0, 0, 120, 34, 11, {0, 0}, 0x00003904u},    {0, 0, 0, 339, 16, 16, {0, 0}, 0x00003bc4u},
    {0, 0, 16, 339, 1, 16, {0, 0}, 0x00003bc4u},    {0, 0, 17, 339, 16, 16, {0, 0}, 0x00003bc4u},
    {0, 0, 0, 338, 16, 1, {0, 0}, 0x00003bc4u},     {0, 0, 17, 338, 16, 1, {0, 0}, 0x00003bc4u},
    {0, 0, 0, 322, 16, 16, {0, 0}, 0x00003bc4u},    {0, 0, 16, 322, 1, 16, {0, 0}, 0x00003bc4u},
    {0, 0, 17, 322, 16, 16, {0, 0}, 0x00003bc4u},   {0, 0, 33, 322, 40, 33, {0, 0}, 0x00003bc4u},
    {0, 0, 0, 355, 12, 14, {0, 0}, 0x00003bc4u},    {0, 0, 12, 355, 12, 14, {0, 0}, 0x00003bc4u},
    {0, 0, 24, 355, 16, 16, {0, 0}, 0x00003bc4u},   {0, 0, 73, 339, 16, 16, {0, 0}, 0x00003bc4u},
    {0, 0, 89, 339, 1, 16, {0, 0}, 0x00003bc4u},    {0, 0, 90, 339, 16, 16, {0, 0}, 0x00003bc4u},
    {0, 0, 73, 338, 16, 1, {0, 0}, 0x00003bc4u},    {0, 0, 89, 338, 1, 1, {0, 0}, 0x00003bc4u},
    {0, 0, 73, 322, 16, 16, {0, 0}, 0x00003bc4u},   {0, 0, 90, 322, 16, 16, {0, 0}, 0x00003bc4u},
    {0, 0, 106, 322, 40, 33, {0, 0}, 0x00003bc4u},  {0, 0, 146, 322, 40, 33, {0, 0}, 0x00003bc4u},
    {0, 0, 197, 332, 30, 30, {0, 0}, 0x00003bc4u},  {0, 0, 229, 332, 128, 30, {0, 0}, 0x00003bc4u},
    {0, 0, 357, 332, 30, 30, {0, 0}, 0x00003bc4u},  {0, 0, 387, 300, 30, 128, {0, 0}, 0x00003bc4u},
    {0, 0, 227, 330, 2, 2, {0, 0}, 0x00003bc4u},    {0, 0, 417, 300, 30, 128, {0, 0}, 0x00003bc4u},
    {0, 0, 197, 300, 30, 30, {0, 0}, 0x00003bc4u},  {0, 0, 229, 300, 128, 30, {0, 0}, 0x00003bc4u},
    {0, 0, 357, 300, 30, 30, {0, 0}, 0x00003bc4u},  {0, 0, 447, 347, 48, 47, {0, 0}, 0x00003bc4u},
    {0, 0, 447, 300, 48, 47, {0, 0}, 0x00003bc4u},  {0, 0, 0, 130, 54, 11, {0, 0}, 0x00003904u},
    {0, 0, 40, 355, 18, 21, {0, 0}, 0x00003bc4u},   {0, 0, 84, 28, 7, 14, {0, 0}, 0x00003900u},
    {0, 0, 468, 256, 15, 22, {0, 0}, 0x00003bb4u},  {0, 0, 58, 355, 18, 21, {0, 0}, 0x00003b48u},
    {0, 0, 76, 355, 18, 21, {0, 0}, 0x00003b40u},   {0, 0, 94, 355, 18, 21, {0, 0}, 0x00003b4cu},
    {0, 0, 112, 355, 18, 21, {0, 0}, 0x00003b44u},  {0, 0, 98, 28, 7, 14, {0, 0}, 0x00003900u},
    {0, 0, 459, 278, 15, 22, {0, 0}, 0x00003bb4u},  {0, 0, 400, 496, 16, 16, {0, 0}, 0x00003b78u},
    {0, 0, 400, 488, 16, 8, {0, 0}, 0x00003b78u},   {0, 0, 400, 472, 16, 16, {0, 0}, 0x00003b78u},
    {0, 0, 416, 472, 8, 16, {0, 0}, 0x00003b78u},   {0, 0, 424, 472, 16, 16, {0, 0}, 0x00003b78u},
    {0, 0, 336, 496, 8, 16, {0, 0}, 0x00003b78u},   {0, 0, 344, 496, 8, 16, {0, 0}, 0x00003b78u},
    {0, 0, 352, 496, 8, 16, {0, 0}, 0x00003b78u},   {0, 0, 472, 496, 16, 16, {0, 0}, 0x00003b7cu},
    {0, 0, 488, 496, 8, 16, {0, 0}, 0x00003b7cu},   {0, 0, 496, 496, 16, 16, {0, 0}, 0x00003b7cu},
    {0, 0, 496, 488, 16, 8, {0, 0}, 0x00003b7cu},   {0, 0, 496, 472, 16, 16, {0, 0}, 0x00003b7cu},
    {0, 0, 360, 496, 8, 16, {0, 0}, 0x00003b7cu},   {0, 0, 368, 474, 32, 19, {0, 0}, 0x00003b78u},
    {0, 0, 368, 454, 32, 20, {0, 0}, 0x00003b7cu},  {0, 0, 416, 496, 16, 16, {0, 0}, 0x00003b78u},
    {0, 0, 432, 496, 8, 16, {0, 0}, 0x00003b78u},   {0, 0, 440, 496, 16, 16, {0, 0}, 0x00003b78u},
    {0, 0, 440, 488, 16, 8, {0, 0}, 0x00003b78u},   {0, 0, 440, 472, 16, 16, {0, 0}, 0x00003b78u},
    {0, 0, 368, 493, 32, 19, {0, 0}, 0x00003b78u},  {0, 0, 456, 496, 16, 16, {0, 0}, 0x00003b7cu},
    {0, 0, 456, 488, 16, 8, {0, 0}, 0x00003b7cu},   {0, 0, 456, 472, 16, 16, {0, 0}, 0x00003b7cu},
    {0, 0, 472, 472, 8, 16, {0, 0}, 0x00003b7cu},   {0, 0, 480, 472, 16, 16, {0, 0}, 0x00003b7cu},
    {0, 0, 440, 452, 32, 20, {0, 0}, 0x00003b7cu},  {0, 0, 400, 462, 16, 10, {0, 0}, 0x00003b78u},
    {0, 0, 400, 452, 16, 10, {0, 0}, 0x00003b78u},  {0, 0, 416, 452, 8, 10, {0, 0}, 0x00003b78u},
    {0, 0, 424, 452, 16, 10, {0, 0}, 0x00003b78u},  {0, 0, 472, 462, 16, 10, {0, 0}, 0x00003b7cu},
    {0, 0, 488, 462, 8, 10, {0, 0}, 0x00003b7cu},   {0, 0, 496, 462, 16, 10, {0, 0}, 0x00003b7cu},
    {0, 0, 496, 452, 16, 10, {0, 0}, 0x00003b7cu},  {0, 0, 347, 402, 16, 8, {0, 0}, 0x00003bc0u},
    {0, 0, 363, 402, 8, 8, {0, 0}, 0x00003bc0u},    {0, 0, 371, 402, 16, 8, {0, 0}, 0x00003bc0u},
    {0, 0, 347, 410, 16, 40, {0, 0}, 0x00003bc0u},  {0, 0, 363, 410, 8, 40, {0, 0}, 0x00003bc0u},
    {0, 0, 371, 410, 16, 40, {0, 0}, 0x00003bc0u},  {0, 0, 363, 362, 8, 40, {0, 0}, 0x00003bc0u},
    {0, 0, 371, 362, 16, 40, {0, 0}, 0x00003bc0u},  {0, 0, 347, 362, 16, 40, {0, 0}, 0x00003bc0u},
    {0, 0, 0, 140, 7, 11, {0, 0}, 0x00003900u},     {0, 0, 0, 482, 11, 15, {0, 0}, 0x00003bb4u},
    {0, 0, 0, 151, 7, 10, {0, 0}, 0x00003900u},     {0, 0, 0, 498, 11, 14, {0, 0}, 0x00003bb4u},
    {0, 0, 0, 161, 6, 10, {0, 0}, 0x00003900u},     {0, 0, 0, 468, 10, 14, {0, 0}, 0x00003bb4u},
    {0, 0, 0, 171, 12, 14, {0, 0}, 0x00003900u},    {0, 0, 0, 101, 43, 9, {0, 0}, 0x00003904u},
    {0, 0, 187, 362, 160, 18, {0, 0}, 0x00003bc4u}, {0, 0, 130, 355, 16, 18, {0, 0}, 0x00003bc4u},
    {0, 0, 146, 355, 16, 18, {0, 0}, 0x00003b48u},  {0, 0, 162, 355, 16, 18, {0, 0}, 0x00003b40u},
    {0, 0, 146, 373, 16, 18, {0, 0}, 0x00003b4cu},  {0, 0, 162, 373, 16, 18, {0, 0}, 0x00003b44u},
    {0, 0, 256, 22, 16, 22, {0, 0}, 0x000038dcu},   {0, 0, 272, 22, 32, 22, {0, 0}, 0x000038dcu},
    {0, 0, 304, 22, 16, 22, {0, 0}, 0x000038dcu},   {0, 0, 320, 22, 166, 22, {0, 0}, 0x000038dcu},
    {0, 0, 487, 22, 16, 22, {0, 0}, 0x000038dcu},   {0, 0, 256, 88, 16, 54, {0, 0}, 0x000038dcu},
    {0, 0, 272, 88, 16, 54, {0, 0}, 0x000038dcu},   {0, 0, 256, 0, 16, 22, {0, 0}, 0x000038dcu},
    {0, 0, 272, 0, 120, 22, {0, 0}, 0x000038dcu},   {0, 0, 320, 88, 16, 22, {0, 0}, 0x000038dcu},
    {0, 0, 392, 0, 95, 22, {0, 0}, 0x000038dcu},    {0, 0, 487, 0, 16, 22, {0, 0}, 0x000038dcu},
    {0, 0, 256, 66, 16, 22, {0, 0}, 0x000038dcu},   {0, 0, 272, 66, 32, 22, {0, 0}, 0x000038dcu},
    {0, 0, 304, 66, 16, 22, {0, 0}, 0x000038dcu},   {0, 0, 320, 66, 166, 22, {0, 0}, 0x000038dcu},
    {0, 0, 487, 66, 16, 22, {0, 0}, 0x000038dcu},   {0, 0, 288, 88, 16, 54, {0, 0}, 0x000038dcu},
    {0, 0, 304, 88, 16, 54, {0, 0}, 0x000038dcu},   {0, 0, 256, 44, 16, 22, {0, 0}, 0x000038dcu},
    {0, 0, 272, 44, 120, 22, {0, 0}, 0x000038dcu},  {0, 0, 320, 110, 16, 22, {0, 0}, 0x000038dcu},
    {0, 0, 392, 44, 95, 22, {0, 0}, 0x000038dcu},   {0, 0, 487, 44, 16, 22, {0, 0}, 0x000038dcu},
    {0, 0, 0, 0, 10, 14, {0, 0}, 0x00003900u},      {0, 0, 112, 28, 10, 14, {0, 0}, 0x00003900u},
    {0, 0, 109, 411, 22, 20, {0, 0}, 0x00003bb4u},  {0, 0, 131, 411, 22, 20, {0, 0}, 0x00003bb4u},
    {0, 0, 159, 391, 31, 20, {0, 0}, 0x00003bb4u},  {0, 0, 159, 411, 31, 20, {0, 0}, 0x00003bb4u},
    {0, 0, 111, 391, 20, 20, {0, 0}, 0x00003bb4u},  {0, 0, 56, 411, 53, 20, {0, 0}, 0x00003bb4u},
    {0, 0, 131, 391, 28, 20, {0, 0}, 0x00003bb4u},  {0, 0, 130, 373, 16, 16, {0, 0}, 0x00003bb4u},
    {0, 0, 200, 432, 22, 20, {0, 0}, 0x00003b34u},  {0, 0, 200, 452, 22, 20, {0, 0}, 0x00003b34u},
    {0, 0, 447, 394, 31, 20, {0, 0}, 0x00003b34u},  {0, 0, 478, 394, 31, 20, {0, 0}, 0x00003b34u},
    {0, 0, 327, 412, 20, 20, {0, 0}, 0x00003b34u},  {0, 0, 387, 428, 53, 20, {0, 0}, 0x00003b34u},
    {0, 0, 340, 461, 28, 20, {0, 0}, 0x00003b34u},  {0, 0, 206, 416, 16, 16, {0, 0}, 0x00003b34u},
    {0, 0, 384, 120, 32, 32, {0, 0}, 0x00003b3cu},  {0, 0, 416, 120, 32, 32, {0, 0}, 0x00003b3cu},
    {0, 0, 384, 88, 32, 32, {0, 0}, 0x00003b3cu},   {0, 0, 416, 88, 32, 32, {0, 0}, 0x00003b3cu},
    {0, 0, 448, 120, 32, 32, {0, 0}, 0x00003bc0u},  {0, 0, 480, 120, 32, 32, {0, 0}, 0x00003bc0u},
    {0, 0, 448, 88, 32, 32, {0, 0}, 0x00003bc0u},   {0, 0, 480, 88, 32, 32, {0, 0}, 0x00003bc0u},
    {0, 0, 336, 481, 32, 5, {0, 0}, 0x00003b30u},   {0, 0, 336, 486, 32, 5, {0, 0}, 0x00003b30u},
    {0, 0, 336, 491, 31, 5, {0, 0}, 0x00003b30u},   {0, 0, 327, 380, 20, 16, {0, 0}, 0x00003954u},
    {0, 0, 327, 396, 20, 16, {0, 0}, 0x00003954u},  {0, 0, 89, 432, 111, 35, {0, 0}, 0x00003bb4u},
    {0, 0, 0, 376, 111, 35, {0, 0}, 0x00003b34u},   {0, 0, 188, 472, 34, 8, {0, 0}, 0x00003b34u},
    {0, 0, 256, 142, 38, 78, {0, 0}, 0x00003968u},  {0, 0, 256, 220, 22, 26, {0, 0}, 0x00003968u},
    {0, 0, 294, 142, 38, 78, {0, 0}, 0x0000396cu},  {0, 0, 278, 220, 22, 26, {0, 0}, 0x0000396cu},
    {0, 0, 332, 168, 38, 78, {0, 0}, 0x00003978u},  {0, 0, 300, 220, 22, 26, {0, 0}, 0x00003978u},
    {0, 0, 186, 322, 10, 16, {0, 0}, 0x00003b34u},  {1, 0, 0, 0, 512, 448, {0, 0}, 0x00003ff4u},
    {2, 0, 0, 0, 80, 32, {0, 0}, 0x00003fd0u},      {2, 0, 80, 0, 80, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 0, 32, 80, 32, {0, 0}, 0x00003fd0u},     {2, 0, 80, 32, 80, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 0, 64, 80, 32, {0, 0}, 0x00003fd0u},     {2, 0, 80, 64, 80, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 0, 96, 80, 32, {0, 0}, 0x00003fd0u},     {2, 0, 80, 96, 80, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 0, 128, 80, 32, {0, 0}, 0x00003fd0u},    {2, 0, 80, 128, 80, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 0, 160, 80, 32, {0, 0}, 0x00003fd0u},    {2, 0, 80, 160, 80, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 160, 0, 96, 32, {0, 0}, 0x00003fd0u},    {2, 0, 256, 0, 96, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 160, 32, 96, 32, {0, 0}, 0x00003fd0u},   {2, 0, 256, 32, 96, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 160, 64, 96, 32, {0, 0}, 0x00003fd0u},   {2, 0, 256, 64, 96, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 160, 96, 96, 32, {0, 0}, 0x00003fd0u},   {2, 0, 256, 96, 96, 32, {0, 0}, 0x00003fd4u},
    {2, 0, 160, 128, 40, 32, {0, 0}, 0x00003fd0u},  {2, 0, 0, 434, 96, 48, {0, 0}, 0x00003fe4u},
    {2, 0, 160, 160, 18, 18, {0, 0}, 0x00003fc4u},  {2, 0, 178, 160, 16, 20, {0, 0}, 0x00003fc4u},
    {2, 0, 194, 160, 16, 20, {0, 0}, 0x00003fc4u},  {2, 0, 96, 434, 138, 40, {0, 0}, 0x00003fe4u},
    {2, 0, 0, 192, 512, 27, {0, 0}, 0x00003fc0u},   {2, 0, 0, 219, 512, 50, {0, 0}, 0x00003fc0u},
    {2, 0, 0, 269, 512, 106, {0, 0}, 0x00003fe0u},  {2, 0, 0, 375, 512, 40, {0, 0}, 0x00003fe0u},
    {2, 0, 0, 415, 512, 16, {0, 0}, 0x00003fe0u},   {2, 0, 0, 431, 512, 3, {0, 0}, 0x00003fe0u},
    {2, 0, 234, 434, 16, 16, {0, 0}, 0x00003fe0u},  {2, 0, 160, 150, 10, 10, {0, 0}, 0x00003fd0u},
    {2, 0, 170, 150, 20, 10, {0, 0}, 0x00003fd0u},  {2, 0, 190, 150, 10, 10, {0, 0}, 0x00003fd0u},
    {2, 0, 160, 138, 10, 12, {0, 0}, 0x00003fd0u},  {2, 0, 170, 138, 20, 12, {0, 0}, 0x00003fd0u},
    {2, 0, 190, 138, 10, 12, {0, 0}, 0x00003fd0u},  {2, 0, 160, 128, 10, 10, {0, 0}, 0x00003fd0u},
    {2, 0, 170, 128, 20, 10, {0, 0}, 0x00003fd0u},  {2, 0, 190, 128, 10, 10, {0, 0}, 0x00003fd0u},
    {2, 0, 0, 462, 20, 20, {0, 0}, 0x00003fe4u},    {2, 0, 20, 462, 56, 20, {0, 0}, 0x00003fe4u},
    {2, 0, 76, 462, 20, 20, {0, 0}, 0x00003fe4u},   {2, 0, 0, 454, 20, 8, {0, 0}, 0x00003fe4u},
    {2, 0, 20, 454, 56, 8, {0, 0}, 0x00003fe4u},    {2, 0, 76, 454, 20, 8, {0, 0}, 0x00003fe4u},
    {2, 0, 0, 434, 20, 20, {0, 0}, 0x00003fe4u},    {2, 0, 20, 434, 56, 20, {0, 0}, 0x00003fe4u},
    {2, 0, 76, 434, 20, 20, {0, 0}, 0x00003fe4u},   {3, 0, 56, 48, 8, 40, {0, 0}, 0x00003c74u},
    {3, 0, 64, 48, 16, 40, {0, 0}, 0x00003c74u},    {3, 0, 0, 40, 16, 8, {0, 0}, 0x00003c74u},
    {3, 0, 16, 40, 8, 8, {0, 0}, 0x00003c74u},      {3, 0, 64, 40, 16, 8, {0, 0}, 0x00003c74u},
    {3, 0, 0, 0, 16, 40, {0, 0}, 0x00003c74u},      {3, 0, 16, 0, 8, 40, {0, 0}, 0x00003c74u},
    {3, 0, 80, 0, 16, 40, {0, 0}, 0x00003c74u},     {3, 0, 0, 48, 16, 40, {0, 0}, 0x00003c74u},
    {3, 0, 16, 48, 8, 40, {0, 0}, 0x00003c74u},     {3, 0, 80, 48, 16, 40, {0, 0}, 0x00003c74u},
    {3, 0, 56, 0, 8, 40, {0, 0}, 0x00003c74u},      {3, 0, 64, 0, 16, 40, {0, 0}, 0x00003c74u},
    {3, 0, 24, 48, 32, 40, {0, 0}, 0x00003c74u},    {3, 0, 24, 0, 32, 40, {0, 0}, 0x00003c74u},
    {3, 0, 96, 24, 16, 16, {0, 0}, 0x00003d7cu},    {3, 0, 96, 16, 16, 8, {0, 0}, 0x00003d7cu},
    {3, 0, 96, 0, 16, 16, {0, 0}, 0x00003d7cu},     {3, 0, 112, 0, 8, 16, {0, 0}, 0x00003d7cu},
    {3, 0, 120, 0, 16, 16, {0, 0}, 0x00003d7cu},    {3, 0, 152, 0, 8, 16, {0, 0}, 0x00003d7cu},
    {3, 0, 160, 0, 8, 16, {0, 0}, 0x00003d7cu},     {3, 0, 168, 0, 8, 16, {0, 0}, 0x00003d7cu},
    {3, 0, 374, 113, 100, 18, {0, 0}, 0x00003cfcu}, {3, 0, 374, 131, 100, 18, {0, 0}, 0x00003d74u},
    {3, 0, 96, 57, 16, 16, {0, 0}, 0x00003c7cu},    {3, 0, 112, 57, 1, 16, {0, 0}, 0x00003c7cu},
    {3, 0, 113, 57, 16, 16, {0, 0}, 0x00003c7cu},   {3, 0, 96, 56, 16, 1, {0, 0}, 0x00003c7cu},
    {3, 0, 112, 56, 1, 1, {0, 0}, 0x00003c7cu},     {3, 0, 113, 56, 16, 1, {0, 0}, 0x00003c7cu},
    {3, 0, 96, 40, 16, 16, {0, 0}, 0x00003c7cu},    {3, 0, 112, 40, 1, 16, {0, 0}, 0x00003c7cu},
    {3, 0, 113, 40, 16, 16, {0, 0}, 0x00003c7cu},   {3, 0, 129, 40, 40, 33, {0, 0}, 0x00003c7cu},
    {3, 0, 188, 213, 117, 19, {0, 0}, 0x00003df4u}, {3, 0, 188, 232, 117, 19, {0, 0}, 0x00003dfcu},
    {3, 0, 112, 24, 16, 16, {0, 0}, 0x00003cf0u},   {3, 0, 128, 24, 8, 16, {0, 0}, 0x00003cf0u},
    {3, 0, 136, 24, 16, 16, {0, 0}, 0x00003cf0u},   {3, 0, 136, 16, 16, 8, {0, 0}, 0x00003cf0u},
    {3, 0, 136, 0, 16, 16, {0, 0}, 0x00003cf0u},    {3, 0, 176, 0, 8, 16, {0, 0}, 0x00003cf0u},
    {3, 0, 157, 259, 146, 20, {0, 0}, 0x00003c74u}, {3, 0, 369, 229, 93, 20, {0, 0}, 0x00003c74u},
    {3, 0, 369, 169, 94, 20, {0, 0}, 0x00003c74u},  {3, 0, 369, 149, 90, 20, {0, 0}, 0x00003c74u},
    {3, 0, 303, 259, 117, 20, {0, 0}, 0x00003c74u}, {3, 0, 369, 209, 94, 20, {0, 0}, 0x00003c74u},
    {3, 0, 369, 189, 93, 20, {0, 0}, 0x00003c74u},  {3, 0, 374, 73, 24, 29, {0, 0}, 0x00003c70u},
    {3, 0, 412, 73, 26, 29, {0, 0}, 0x00003c70u},   {3, 0, 317, 424, 16, 18, {0, 0}, 0x00003ff0u},
    {3, 0, 333, 424, 16, 18, {0, 0}, 0x00003f78u},  {3, 0, 349, 424, 16, 18, {0, 0}, 0x00003f70u},
    {3, 0, 246, 133, 16, 16, {0, 0}, 0x00003fe4u},  {3, 0, 420, 263, 40, 16, {0, 0}, 0x00003c7cu},
    {3, 0, 460, 279, 16, 25, {0, 0}, 0x00003c7cu},  {3, 0, 476, 279, 1, 25, {0, 0}, 0x00003c7cu},
    {3, 0, 462, 233, 14, 16, {0, 0}, 0x00003f6cu},  {3, 0, 152, 489, 64, 18, {0, 0}, 0x00003c74u},
    {3, 0, 188, 128, 10, 21, {0, 0}, 0x00003c7cu},  {3, 0, 198, 128, 10, 21, {0, 0}, 0x00003c7cu},
    {3, 0, 208, 128, 10, 21, {0, 0}, 0x00003c7cu},  {3, 0, 352, 464, 60, 20, {0, 0}, 0x00003cfcu},
    {3, 0, 352, 484, 60, 20, {0, 0}, 0x00003d74u},  {3, 0, 352, 444, 60, 20, {0, 0}, 0x00003c74u},
    {3, 0, 376, 424, 36, 20, {0, 0}, 0x00003c74u},  {3, 0, 0, 489, 152, 20, {0, 0}, 0x00003c74u},
    {3, 0, 169, 33, 16, 40, {0, 0}, 0x00003c74u},   {3, 0, 0, 88, 38, 78, {0, 0}, 0x00003ffcu},
    {3, 0, 166, 77, 22, 26, {0, 0}, 0x00003ffcu},   {3, 0, 38, 88, 38, 78, {0, 0}, 0x00003ff4u},
    {3, 0, 166, 103, 22, 26, {0, 0}, 0x00003ff4u},  {3, 0, 76, 88, 38, 78, {0, 0}, 0x00003f7cu},
    {3, 0, 166, 129, 22, 26, {0, 0}, 0x00003f7cu},  {3, 0, 0, 166, 38, 78, {0, 0}, 0x00003f74u},
    {3, 0, 166, 155, 22, 26, {0, 0}, 0x00003f74u},  {3, 0, 38, 166, 38, 78, {0, 0}, 0x00003efcu},
    {3, 0, 166, 181, 22, 26, {0, 0}, 0x00003efcu},  {3, 0, 76, 166, 38, 78, {0, 0}, 0x00003ef4u},
    {3, 0, 166, 207, 22, 26, {0, 0}, 0x00003ef4u},  {3, 0, 114, 166, 38, 78, {0, 0}, 0x00003e7cu},
    {3, 0, 166, 233, 22, 26, {0, 0}, 0x00003e7cu},  {3, 0, 260, 0, 38, 78, {0, 0}, 0x00003c30u},
    {3, 0, 238, 0, 22, 26, {0, 0}, 0x00003c30u},    {3, 0, 298, 0, 38, 78, {0, 0}, 0x00003c38u},
    {3, 0, 238, 26, 22, 26, {0, 0}, 0x00003c38u},   {3, 0, 336, 0, 38, 78, {0, 0}, 0x00003cb0u},
    {3, 0, 238, 52, 22, 26, {0, 0}, 0x00003cb0u},   {3, 0, 114, 88, 38, 78, {0, 0}, 0x00003ff8u},
    {3, 0, 295, 424, 22, 26, {0, 0}, 0x00003ff8u},  {3, 0, 392, 391, 22, 26, {0, 0}, 0x00003f64u},
    {3, 0, 401, 73, 11, 16, {0, 0}, 0x00003fecu},   {3, 0, 398, 90, 9, 12, {0, 0}, 0x00003fecu},
    {3, 0, 398, 102, 6, 6, {0, 0}, 0x00003fecu},    {3, 0, 216, 489, 14, 19, {0, 0}, 0x00003fecu},
    {3, 0, 230, 489, 14, 19, {0, 0}, 0x00003fecu},  {3, 0, 244, 489, 14, 19, {0, 0}, 0x00003fecu},
    {3, 0, 258, 489, 14, 19, {0, 0}, 0x00003fecu},  {3, 0, 272, 489, 16, 17, {0, 0}, 0x00003c7cu},
    {3, 0, 288, 489, 16, 17, {0, 0}, 0x00003c7cu},  {3, 0, 304, 489, 16, 17, {0, 0}, 0x00003c7cu},
    {3, 0, 336, 444, 16, 20, {0, 0}, 0x00003c78u},  {3, 0, 336, 464, 16, 20, {0, 0}, 0x00003c78u},
    {3, 0, 328, 98, 18, 31, {0, 0}, 0x00003c70u},   {3, 0, 233, 80, 8, 18, {0, 0}, 0x00003fecu},
    {3, 0, 236, 98, 18, 31, {0, 0}, 0x00003fecu},   {3, 0, 254, 98, 18, 31, {0, 0}, 0x00003c70u},
    {3, 0, 272, 98, 28, 31, {0, 0}, 0x00003fecu},   {3, 0, 300, 98, 28, 31, {0, 0}, 0x00003c70u},
    {3, 0, 0, 244, 66, 35, {0, 0}, 0x00003cf4u},    {3, 0, 0, 279, 66, 35, {0, 0}, 0x00003c64u},
    {3, 0, 66, 244, 91, 35, {0, 0}, 0x00003cf4u},   {3, 0, 66, 279, 91, 35, {0, 0}, 0x00003c64u},
    {3, 0, 157, 279, 68, 35, {0, 0}, 0x00003cf4u},  {3, 0, 0, 349, 68, 35, {0, 0}, 0x00003c64u},
    {3, 0, 210, 454, 56, 35, {0, 0}, 0x00003cf4u},  {3, 0, 68, 349, 56, 35, {0, 0}, 0x00003c64u},
    {3, 0, 113, 454, 97, 35, {0, 0}, 0x00003cf4u},  {3, 0, 295, 384, 97, 35, {0, 0}, 0x00003c64u},
    {3, 0, 124, 314, 58, 35, {0, 0}, 0x00003cf4u},  {3, 0, 124, 349, 58, 35, {0, 0}, 0x00003c64u},
    {3, 0, 182, 314, 58, 35, {0, 0}, 0x00003cf4u},  {3, 0, 182, 349, 58, 35, {0, 0}, 0x00003c64u},
    {3, 0, 0, 384, 82, 35, {0, 0}, 0x00003cf4u},    {3, 0, 0, 419, 82, 35, {0, 0}, 0x00003c64u},
    {3, 0, 82, 384, 104, 35, {0, 0}, 0x00003cf4u},  {3, 0, 82, 419, 104, 35, {0, 0}, 0x00003c64u},
    {3, 0, 383, 314, 82, 35, {0, 0}, 0x00003cf4u},  {3, 0, 383, 349, 82, 35, {0, 0}, 0x00003c64u},
    {3, 0, 240, 314, 64, 35, {0, 0}, 0x00003cf4u},  {3, 0, 240, 349, 64, 35, {0, 0}, 0x00003c64u},
    {3, 0, 304, 314, 79, 35, {0, 0}, 0x00003cf4u},  {3, 0, 304, 349, 79, 35, {0, 0}, 0x00003c64u},
    {3, 0, 186, 384, 109, 35, {0, 0}, 0x00003cf4u}, {3, 0, 186, 419, 109, 35, {0, 0}, 0x00003c64u},
    {3, 0, 259, 279, 71, 35, {0, 0}, 0x00003cf4u},  {3, 0, 330, 279, 71, 35, {0, 0}, 0x00003c64u},
    {3, 0, 266, 454, 59, 35, {0, 0}, 0x00003cf4u},  {3, 0, 401, 279, 59, 35, {0, 0}, 0x00003c64u},
    {3, 0, 0, 454, 113, 35, {0, 0}, 0x00003cf4u},   {3, 0, 0, 314, 113, 35, {0, 0}, 0x00003c64u},
    {3, 0, 282, 149, 87, 18, {0, 0}, 0x00003c6cu},  {4, 0, 0, 0, 512, 48, {0, 0}, 0x00003ffcu},
    {4, 0, 0, 48, 512, 320, {0, 0}, 0x00003ffcu},   {4, 0, 0, 368, 512, 80, {0, 0}, 0x00003ffcu},
    {4, 0, 0, 448, 512, 27, {0, 0}, 0x00003ff8u},   {5, 0, 56, 48, 8, 40, {0, 0}, 0x00003e78u},
    {5, 0, 64, 48, 16, 40, {0, 0}, 0x00003e78u},    {5, 0, 0, 40, 16, 8, {0, 0}, 0x00003e78u},
    {5, 0, 16, 40, 8, 8, {0, 0}, 0x00003e78u},      {5, 0, 64, 40, 16, 8, {0, 0}, 0x00003e78u},
    {5, 0, 0, 0, 16, 40, {0, 0}, 0x00003e78u},      {5, 0, 16, 0, 8, 40, {0, 0}, 0x00003e78u},
    {5, 0, 80, 0, 16, 40, {0, 0}, 0x00003e78u},     {5, 0, 0, 48, 16, 40, {0, 0}, 0x00003e78u},
    {5, 0, 16, 48, 8, 40, {0, 0}, 0x00003e78u},     {5, 0, 80, 48, 16, 40, {0, 0}, 0x00003e78u},
    {5, 0, 56, 0, 8, 40, {0, 0}, 0x00003e78u},      {5, 0, 64, 0, 16, 40, {0, 0}, 0x00003e78u},
    {5, 0, 24, 48, 32, 40, {0, 0}, 0x00003e78u},    {5, 0, 24, 0, 32, 40, {0, 0}, 0x00003e78u},
    {5, 0, 96, 24, 16, 16, {0, 0}, 0x00003fe8u},    {5, 0, 96, 16, 16, 8, {0, 0}, 0x00003fe8u},
    {5, 0, 96, 0, 16, 16, {0, 0}, 0x00003fe8u},     {5, 0, 112, 0, 8, 16, {0, 0}, 0x00003fe8u},
    {5, 0, 120, 0, 16, 16, {0, 0}, 0x00003fe8u},    {5, 0, 152, 0, 8, 16, {0, 0}, 0x00003fe8u},
    {5, 0, 160, 0, 8, 16, {0, 0}, 0x00003fe8u},     {5, 0, 168, 0, 8, 16, {0, 0}, 0x00003fe8u},
    {5, 0, 112, 24, 16, 16, {0, 0}, 0x00003f9cu},   {5, 0, 128, 24, 8, 16, {0, 0}, 0x00003f9cu},
    {5, 0, 136, 24, 16, 16, {0, 0}, 0x00003f9cu},   {5, 0, 136, 16, 16, 8, {0, 0}, 0x00003f9cu},
    {5, 0, 136, 0, 16, 16, {0, 0}, 0x00003f9cu},    {5, 0, 176, 0, 8, 16, {0, 0}, 0x00003f9cu},
    {5, 0, 40, 112, 16, 16, {0, 0}, 0x00003f98u},   {5, 0, 64, 112, 16, 16, {0, 0}, 0x00003f98u},
    {5, 0, 56, 104, 8, 8, {0, 0}, 0x00003f98u},     {5, 0, 40, 88, 16, 16, {0, 0}, 0x00003f98u},
    {5, 0, 64, 88, 16, 16, {0, 0}, 0x00003f98u},    {5, 0, 341, 32, 139, 23, {0, 0}, 0x00003f9cu},
    {5, 0, 184, 0, 32, 20, {0, 0}, 0x00003f9cu},    {5, 0, 341, 55, 139, 23, {0, 0}, 0x00003fe8u},
    {5, 0, 184, 20, 32, 19, {0, 0}, 0x00003fe8u},   {5, 0, 96, 78, 16, 19, {0, 0}, 0x00003e78u},
    {5, 0, 112, 78, 8, 19, {0, 0}, 0x00003e78u},    {5, 0, 120, 78, 16, 19, {0, 0}, 0x00003e78u},
    {5, 0, 96, 40, 16, 30, {0, 0}, 0x00003e78u},    {5, 0, 112, 40, 8, 30, {0, 0}, 0x00003e78u},
    {5, 0, 120, 40, 16, 30, {0, 0}, 0x00003e78u},   {5, 0, 136, 78, 16, 19, {0, 0}, 0x00003e78u},
    {5, 0, 152, 78, 8, 19, {0, 0}, 0x00003e78u},    {5, 0, 160, 78, 16, 19, {0, 0}, 0x00003e78u},
    {5, 0, 136, 70, 16, 8, {0, 0}, 0x00003e78u},    {5, 0, 160, 70, 16, 8, {0, 0}, 0x00003e78u},
    {5, 0, 136, 40, 16, 30, {0, 0}, 0x00003e78u},   {5, 0, 152, 40, 8, 30, {0, 0}, 0x00003e78u},
    {5, 0, 160, 40, 16, 30, {0, 0}, 0x00003e78u},   {5, 0, 0, 219, 187, 18, {0, 0}, 0x00003e78u},
    {5, 0, 226, 297, 83, 20, {0, 0}, 0x00003e78u},  {5, 0, 176, 40, 23, 26, {0, 0}, 0x00003e78u},
    {5, 0, 199, 40, 23, 26, {0, 0}, 0x00003e78u},   {5, 0, 176, 66, 23, 26, {0, 0}, 0x00003e78u},
    {5, 0, 96, 121, 16, 16, {0, 0}, 0x00003e78u},   {5, 0, 112, 121, 8, 16, {0, 0}, 0x00003e78u},
    {5, 0, 120, 121, 16, 16, {0, 0}, 0x00003e78u},  {5, 0, 96, 113, 16, 8, {0, 0}, 0x00003e78u},
    {5, 0, 120, 113, 16, 8, {0, 0}, 0x00003e78u},   {5, 0, 96, 97, 16, 16, {0, 0}, 0x00003e78u},
    {5, 0, 112, 97, 8, 16, {0, 0}, 0x00003e78u},    {5, 0, 120, 97, 16, 16, {0, 0}, 0x00003e78u},
    {5, 0, 256, 24, 16, 16, {0, 0}, 0x00003fa8u},   {5, 0, 272, 24, 8, 16, {0, 0}, 0x00003fa8u},
    {5, 0, 280, 24, 16, 16, {0, 0}, 0x00003fa8u},   {5, 0, 256, 16, 16, 8, {0, 0}, 0x00003fa8u},
    {5, 0, 280, 16, 16, 8, {0, 0}, 0x00003fa8u},    {5, 0, 256, 0, 16, 16, {0, 0}, 0x00003fa8u},
    {5, 0, 272, 0, 8, 16, {0, 0}, 0x00003fa8u},     {5, 0, 280, 0, 16, 16, {0, 0}, 0x00003fa8u},
    {5, 0, 480, 238, 16, 16, {0, 0}, 0x00003f8cu},  {5, 0, 296, 16, 184, 16, {0, 0}, 0x00003f8cu},
    {5, 0, 496, 238, 16, 16, {0, 0}, 0x00003f8cu},  {5, 0, 480, 16, 16, 222, {0, 0}, 0x00003f8cu},
    {5, 0, 496, 16, 16, 222, {0, 0}, 0x00003f8cu},  {5, 0, 480, 0, 16, 16, {0, 0}, 0x00003f8cu},
    {5, 0, 296, 0, 184, 16, {0, 0}, 0x00003f8cu},   {5, 0, 496, 0, 16, 16, {0, 0}, 0x00003f8cu},
    {5, 0, 0, 112, 16, 16, {0, 0}, 0x00003fe8u},    {5, 0, 16, 112, 8, 16, {0, 0}, 0x00003fe8u},
    {5, 0, 24, 112, 16, 16, {0, 0}, 0x00003fe8u},   {5, 0, 0, 104, 16, 8, {0, 0}, 0x00003fe8u},
    {5, 0, 24, 104, 16, 8, {0, 0}, 0x00003fe8u},    {5, 0, 0, 88, 16, 16, {0, 0}, 0x00003fe8u},
    {5, 0, 16, 88, 8, 16, {0, 0}, 0x00003fe8u},     {5, 0, 24, 88, 16, 16, {0, 0}, 0x00003fe8u},
    {5, 0, 0, 277, 177, 20, {0, 0}, 0x00003e78u},   {5, 0, 368, 78, 112, 127, {0, 0}, 0x00003fc8u},
    {5, 0, 222, 40, 55, 59, {0, 0}, 0x00003fccu},   {5, 0, 277, 40, 55, 59, {0, 0}, 0x00003fd8u},
    {5, 0, 198, 99, 79, 91, {0, 0}, 0x00003fccu},   {5, 0, 277, 99, 79, 91, {0, 0}, 0x00003fd8u},
    {5, 0, 0, 317, 100, 15, {0, 0}, 0x00003facu},   {5, 0, 100, 317, 100, 15, {0, 0}, 0x00003facu},
    {5, 0, 200, 317, 117, 15, {0, 0}, 0x00003facu}, {5, 0, 317, 317, 117, 15, {0, 0}, 0x00003facu},
    {5, 0, 406, 287, 26, 27, {0, 0}, 0x00003fbcu},  {5, 0, 337, 232, 143, 27, {0, 0}, 0x00003fbcu},
    {5, 0, 337, 205, 143, 27, {0, 0}, 0x00003fe8u}, {5, 0, 380, 287, 26, 27, {0, 0}, 0x00003fe8u},
    {5, 0, 0, 161, 173, 58, {0, 0}, 0x00003e7cu},   {5, 0, 142, 99, 56, 58, {0, 0}, 0x00003e7cu},
    {5, 0, 0, 237, 129, 20, {0, 0}, 0x00003e78u},   {5, 0, 28, 155, 14, 6, {0, 0}, 0x00003fecu},
    {5, 0, 0, 139, 28, 22, {0, 0}, 0x00003fecu},    {5, 0, 236, 190, 38, 51, {0, 0}, 0x00003fb8u},
    {5, 0, 274, 190, 38, 51, {0, 0}, 0x00003fdcu},  {5, 0, 198, 190, 38, 51, {0, 0}, 0x00003f88u},
    {5, 0, 28, 149, 14, 6, {0, 0}, 0x00003fecu},    {5, 0, 42, 139, 28, 22, {0, 0}, 0x00003fecu},
    {5, 0, 0, 297, 226, 20, {0, 0}, 0x00003e78u},   {5, 0, 0, 257, 130, 20, {0, 0}, 0x00003e78u},
    {5, 0, 129, 237, 59, 20, {0, 0}, 0x00003e78u},  {5, 0, 0, 332, 374, 5, {0, 0}, 0x00003fe8u},
    {5, 0, 0, 337, 512, 71, {0, 0}, 0x00003fe8u},   {5, 0, 0, 408, 512, 69, {0, 0}, 0x00003fe8u},
    {5, 0, 177, 266, 117, 31, {0, 0}, 0x00003ff8u}, {5, 0, 130, 257, 39, 20, {0, 0}, 0x00003e78u},
    {5, 0, 294, 259, 138, 28, {0, 0}, 0x00003fdcu}, {5, 0, 70, 143, 45, 18, {0, 0}, 0x00003ffcu},
    {5, 0, 0, 219, 17, 18, {0, 0}, 0x00003e78u},    {5, 0, 152, 16, 8, 22, {0, 0}, 0x00003fe8u},
    {5, 0, 160, 16, 8, 22, {0, 0}, 0x00003fe8u},    {5, 0, 168, 16, 8, 22, {0, 0}, 0x00003fe8u},
    {5, 0, 216, 0, 8, 22, {0, 0}, 0x00003f9cu},     {5, 0, 224, 0, 8, 22, {0, 0}, 0x00003f9cu},
    {5, 0, 232, 0, 8, 22, {0, 0}, 0x00003f9cu},     {5, 0, 199, 66, 22, 14, {0, 0}, 0x00003fe8u},
    {5, 0, 199, 80, 22, 14, {0, 0}, 0x00003f9cu},   {5, 0, 198, 241, 68, 20, {0, 0}, 0x00003e78u},
    {5, 0, 316, 287, 64, 20, {0, 0}, 0x00003e78u},  {6, 0, 56, 48, 8, 40, {0, 0}, 0x00003c74u},
    {6, 0, 64, 48, 16, 40, {0, 0}, 0x00003c74u},    {6, 0, 0, 40, 16, 8, {0, 0}, 0x00003c74u},
    {6, 0, 16, 40, 8, 8, {0, 0}, 0x00003c74u},      {6, 0, 64, 40, 16, 8, {0, 0}, 0x00003c74u},
    {6, 0, 0, 0, 16, 40, {0, 0}, 0x00003c74u},      {6, 0, 16, 0, 8, 40, {0, 0}, 0x00003c74u},
    {6, 0, 80, 0, 16, 40, {0, 0}, 0x00003c74u},     {6, 0, 0, 48, 16, 40, {0, 0}, 0x00003c74u},
    {6, 0, 16, 48, 8, 40, {0, 0}, 0x00003c74u},     {6, 0, 80, 48, 16, 40, {0, 0}, 0x00003c74u},
    {6, 0, 56, 0, 8, 40, {0, 0}, 0x00003c74u},      {6, 0, 64, 0, 16, 40, {0, 0}, 0x00003c74u},
    {6, 0, 24, 48, 32, 40, {0, 0}, 0x00003c74u},    {6, 0, 24, 0, 32, 40, {0, 0}, 0x00003c74u},
    {6, 0, 96, 24, 16, 16, {0, 0}, 0x00003d7cu},    {6, 0, 96, 16, 16, 8, {0, 0}, 0x00003d7cu},
    {6, 0, 96, 0, 16, 16, {0, 0}, 0x00003d7cu},     {6, 0, 112, 0, 8, 16, {0, 0}, 0x00003d7cu},
    {6, 0, 120, 0, 16, 16, {0, 0}, 0x00003d7cu},    {6, 0, 152, 0, 8, 16, {0, 0}, 0x00003d7cu},
    {6, 0, 160, 0, 8, 16, {0, 0}, 0x00003d7cu},     {6, 0, 168, 0, 8, 16, {0, 0}, 0x00003d7cu},
    {6, 0, 112, 24, 16, 16, {0, 0}, 0x00003d70u},   {6, 0, 128, 24, 8, 16, {0, 0}, 0x00003d70u},
    {6, 0, 136, 24, 16, 16, {0, 0}, 0x00003d70u},   {6, 0, 136, 16, 16, 8, {0, 0}, 0x00003d70u},
    {6, 0, 136, 0, 16, 16, {0, 0}, 0x00003d70u},    {6, 0, 176, 0, 8, 16, {0, 0}, 0x00003d70u},
    {6, 0, 40, 112, 16, 16, {0, 0}, 0x00003d78u},   {6, 0, 64, 112, 16, 16, {0, 0}, 0x00003d78u},
    {6, 0, 56, 104, 8, 8, {0, 0}, 0x00003d78u},     {6, 0, 40, 88, 16, 16, {0, 0}, 0x00003d78u},
    {6, 0, 64, 88, 16, 16, {0, 0}, 0x00003d78u},    {6, 0, 0, 112, 16, 17, {0, 0}, 0x00003d7cu},
    {6, 0, 16, 112, 8, 17, {0, 0}, 0x00003d7cu},    {6, 0, 24, 112, 16, 17, {0, 0}, 0x00003d7cu},
    {6, 0, 0, 104, 16, 8, {0, 0}, 0x00003d7cu},     {6, 0, 24, 104, 16, 8, {0, 0}, 0x00003d7cu},
    {6, 0, 0, 88, 16, 16, {0, 0}, 0x00003d7cu},     {6, 0, 16, 88, 8, 16, {0, 0}, 0x00003d7cu},
    {6, 0, 24, 88, 16, 16, {0, 0}, 0x00003d7cu},    {6, 0, 0, 183, 17, 18, {0, 0}, 0x00003c74u},
    {6, 0, 17, 183, 17, 18, {0, 0}, 0x00003c74u},   {6, 0, 34, 183, 17, 18, {0, 0}, 0x00003c74u},
    {6, 0, 51, 183, 17, 18, {0, 0}, 0x00003c74u},   {6, 0, 68, 183, 17, 18, {0, 0}, 0x00003c74u},
    {6, 0, 85, 183, 17, 18, {0, 0}, 0x00003c74u},   {6, 0, 102, 183, 17, 18, {0, 0}, 0x00003c74u},
    {6, 0, 0, 201, 17, 18, {0, 0}, 0x00003c74u},    {6, 0, 17, 201, 17, 18, {0, 0}, 0x00003c74u},
    {6, 0, 34, 201, 17, 18, {0, 0}, 0x00003c74u},   {6, 0, 51, 201, 17, 18, {0, 0}, 0x00003c74u},
    {6, 0, 0, 277, 448, 2, {0, 0}, 0x00003cf4u},    {6, 0, 0, 129, 112, 18, {0, 0}, 0x00003c7cu},
    {6, 0, 0, 147, 152, 18, {0, 0}, 0x00003c7cu},   {6, 0, 0, 165, 152, 18, {0, 0}, 0x00003c7cu},
    {6, 0, 236, 143, 76, 65, {0, 0}, 0x00003cfcu},  {6, 0, 184, 0, 128, 143, {0, 0}, 0x00003cfcu},
    {6, 0, 312, 0, 139, 23, {0, 0}, 0x00003d70u},   {6, 0, 312, 46, 60, 43, {0, 0}, 0x00003d70u},
    {6, 0, 312, 89, 32, 20, {0, 0}, 0x00003d70u},   {6, 0, 312, 23, 139, 23, {0, 0}, 0x00003d7cu},
    {6, 0, 372, 46, 60, 43, {0, 0}, 0x00003d7cu},   {6, 0, 344, 90, 32, 19, {0, 0}, 0x00003d7cu},
    {6, 0, 96, 78, 16, 19, {0, 0}, 0x00003c74u},    {6, 0, 112, 78, 8, 19, {0, 0}, 0x00003c74u},
    {6, 0, 120, 78, 16, 19, {0, 0}, 0x00003c74u},   {6, 0, 96, 40, 16, 30, {0, 0}, 0x00003c74u},
    {6, 0, 112, 40, 8, 30, {0, 0}, 0x00003c74u},    {6, 0, 120, 40, 16, 30, {0, 0}, 0x00003c74u},
    {6, 0, 136, 78, 16, 19, {0, 0}, 0x00003c74u},   {6, 0, 152, 78, 8, 19, {0, 0}, 0x00003c74u},
    {6, 0, 160, 78, 16, 19, {0, 0}, 0x00003c74u},   {6, 0, 136, 70, 16, 8, {0, 0}, 0x00003c74u},
    {6, 0, 160, 70, 16, 8, {0, 0}, 0x00003c74u},    {6, 0, 136, 40, 16, 30, {0, 0}, 0x00003c74u},
    {6, 0, 152, 40, 8, 30, {0, 0}, 0x00003c74u},    {6, 0, 160, 40, 16, 30, {0, 0}, 0x00003c74u},
    {6, 0, 390, 89, 14, 6, {0, 0}, 0x00003cf8u},    {6, 0, 404, 89, 28, 22, {0, 0}, 0x00003cf8u},
    {6, 0, 0, 219, 151, 20, {0, 0}, 0x00003c74u},   {6, 0, 0, 239, 187, 18, {0, 0}, 0x00003c74u},
    {6, 0, 0, 258, 83, 19, {0, 0}, 0x00003c74u},    {6, 0, 83, 259, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 101, 259, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 152, 147, 23, 26, {0, 0}, 0x00003c74u},
    {6, 0, 175, 147, 23, 26, {0, 0}, 0x00003c74u},  {6, 0, 198, 147, 23, 26, {0, 0}, 0x00003c74u},
    {6, 0, 0, 279, 512, 80, {0, 0}, 0x00003d74u},   {6, 0, 0, 359, 512, 69, {0, 0}, 0x00003d7cu},
    {6, 0, 136, 121, 16, 16, {0, 0}, 0x00003d7cu},  {6, 0, 152, 121, 8, 16, {0, 0}, 0x00003d7cu},
    {6, 0, 160, 121, 16, 16, {0, 0}, 0x00003d7cu},  {6, 0, 136, 113, 16, 8, {0, 0}, 0x00003d7cu},
    {6, 0, 160, 113, 16, 8, {0, 0}, 0x00003d7cu},   {6, 0, 136, 97, 16, 16, {0, 0}, 0x00003d7cu},
    {6, 0, 152, 97, 8, 16, {0, 0}, 0x00003d7cu},    {6, 0, 160, 97, 16, 16, {0, 0}, 0x00003d7cu},
    {6, 0, 119, 259, 374, 5, {0, 0}, 0x00003d7cu},  {6, 0, 0, 239, 17, 18, {0, 0}, 0x00003c74u},
    {6, 0, 96, 97, 16, 32, {0, 0}, 0x00003c74u},    {6, 0, 112, 97, 8, 32, {0, 0}, 0x00003c74u},
    {6, 0, 120, 97, 16, 32, {0, 0}, 0x00003c74u},   {6, 0, 339, 200, 151, 20, {0, 0}, 0x00003c74u},
    {6, 0, 256, 220, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 274, 220, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 292, 220, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 310, 220, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 328, 220, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 346, 220, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 364, 220, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 382, 220, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 400, 220, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 418, 220, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 436, 220, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 454, 220, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 472, 220, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 256, 238, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 274, 238, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 292, 238, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 310, 238, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 328, 238, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 346, 238, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 364, 238, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 382, 238, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 400, 238, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 418, 238, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 436, 238, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 454, 238, 18, 18, {0, 0}, 0x00003c74u},  {6, 0, 472, 238, 18, 18, {0, 0}, 0x00003c74u},
    {6, 0, 152, 16, 8, 22, {0, 0}, 0x00003d7cu},    {6, 0, 160, 16, 8, 22, {0, 0}, 0x00003d7cu},
    {6, 0, 168, 16, 8, 22, {0, 0}, 0x00003d7cu},    {6, 0, 312, 109, 8, 22, {0, 0}, 0x00003d70u},
    {6, 0, 320, 109, 8, 22, {0, 0}, 0x00003d70u},   {6, 0, 328, 109, 8, 22, {0, 0}, 0x00003d70u},
    {6, 0, 176, 16, 8, 22, {0, 0}, 0x00003d70u},    {7, 0, 0, 32, 32, 32, {0, 0}, 0x00003c28u},
    {7, 0, 32, 32, 32, 32, {0, 0}, 0x00003c28u},    {7, 0, 0, 0, 32, 32, {0, 0}, 0x00003c28u},
    {7, 0, 32, 0, 32, 32, {0, 0}, 0x00003c28u},     {7, 0, 32, 128, 32, 32, {0, 0}, 0x00003c2cu},
    {7, 0, 64, 128, 32, 32, {0, 0}, 0x00003c2cu},   {7, 0, 96, 128, 32, 32, {0, 0}, 0x00003c2cu},
    {7, 0, 96, 96, 32, 32, {0, 0}, 0x00003c2cu},    {7, 0, 96, 64, 32, 32, {0, 0}, 0x00003c2cu},
    {7, 0, 0, 128, 32, 32, {0, 0}, 0x00003c24u},    {7, 0, 0, 96, 32, 32, {0, 0}, 0x00003c24u},
    {7, 0, 0, 64, 32, 32, {0, 0}, 0x00003c24u},     {7, 0, 32, 64, 32, 32, {0, 0}, 0x00003c24u},
    {7, 0, 64, 64, 32, 32, {0, 0}, 0x00003c24u},    {7, 0, 64, 32, 32, 32, {0, 0}, 0x00003c20u},
    {7, 0, 96, 32, 32, 32, {0, 0}, 0x00003c20u},    {7, 0, 64, 0, 32, 32, {0, 0}, 0x00003c20u},
    {7, 0, 96, 0, 32, 32, {0, 0}, 0x00003c20u},     {7, 0, 0, 160, 32, 5, {0, 0}, 0x00003d24u},
    {7, 0, 32, 160, 32, 5, {0, 0}, 0x00003d24u},    {7, 0, 64, 160, 32, 5, {0, 0}, 0x00003d24u},
    {7, 0, 128, 64, 32, 32, {0, 0}, 0x00003c24u},   {7, 0, 32, 96, 32, 32, {0, 0}, 0x00003c24u},
    {7, 0, 128, 96, 32, 32, {0, 0}, 0x00003c24u},   {7, 0, 64, 96, 32, 32, {0, 0}, 0x00003c2cu},
    {7, 0, 0, 165, 8, 11, {0, 0}, 0x00003d2cu},     {7, 0, 0, 176, 8, 11, {0, 0}, 0x00003d2cu},
    {7, 0, 138, 154, 7, 11, {0, 0}, 0x00003d2cu},   {7, 0, 138, 143, 6, 11, {0, 0}, 0x00003d2cu},
    {7, 0, 0, 187, 117, 19, {0, 0}, 0x00003c30u},   {8, 0, 0, 0, 512, 164, {0, 0}, 0x00003e88u},
    {8, 0, 0, 164, 512, 164, {0, 0}, 0x00003e8cu},  {8, 0, 0, 328, 12, 5, {0, 0}, 0x00003e98u},
    {9, 0, 0, 0, 512, 288, {0, 0}, 0x00003fffu},    {9, 0, 0, 288, 512, 288, {0, 0}, 0x00003fffu},
    {9, 0, 230, 992, 20, 18, {0, 0}, 0x00003fffu},  {9, 0, 190, 992, 20, 18, {0, 0}, 0x00003fffu},
    {9, 0, 250, 992, 20, 18, {0, 0}, 0x00003fffu},  {9, 0, 210, 992, 20, 18, {0, 0}, 0x00003fffu},
    {9, 0, 270, 992, 20, 18, {0, 0}, 0x00003fffu},  {9, 0, 0, 992, 38, 22, {0, 0}, 0x00003fffu},
    {9, 0, 38, 992, 38, 22, {0, 0}, 0x00003fffu},   {9, 0, 76, 992, 38, 22, {0, 0}, 0x00003fffu},
    {9, 0, 114, 992, 38, 22, {0, 0}, 0x00003fffu},  {9, 0, 152, 992, 38, 22, {0, 0}, 0x00003fffu},
    {9, 0, 0, 576, 512, 288, {0, 0}, 0x00003fffu},  {9, 0, 0, 864, 64, 128, {0, 0}, 0x00003fffu},
    {9, 0, 64, 864, 64, 128, {0, 0}, 0x00003fffu},  {10, 0, 0, 80, 184, 22, {0, 0}, 0x00003e0cu},
    {10, 0, 118, 0, 118, 22, {0, 0}, 0x00003e18u},  {10, 0, 0, 22, 118, 22, {0, 0}, 0x00003e18u},
    {10, 0, 118, 22, 118, 22, {0, 0}, 0x00003e18u}, {10, 0, 0, 0, 118, 22, {0, 0}, 0x00003e18u},
    {10, 0, 0, 102, 76, 22, {0, 0}, 0x00003e1cu},   {10, 0, 76, 102, 76, 22, {0, 0}, 0x00003e0cu},
    {10, 0, 0, 124, 116, 18, {0, 0}, 0x00003e0cu},  {10, 0, 184, 80, 47, 20, {0, 0}, 0x00003e18u},
    {10, 0, 160, 102, 30, 34, {0, 0}, 0x00003e1cu}, {10, 0, 0, 44, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 18, 44, 18, 18, {0, 0}, 0x00003e08u},   {10, 0, 36, 44, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 54, 44, 18, 18, {0, 0}, 0x00003e08u},   {10, 0, 72, 44, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 90, 44, 18, 18, {0, 0}, 0x00003e08u},   {10, 0, 108, 44, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 126, 44, 18, 18, {0, 0}, 0x00003e08u},  {10, 0, 144, 44, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 162, 44, 18, 18, {0, 0}, 0x00003e08u},  {10, 0, 180, 44, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 198, 44, 18, 18, {0, 0}, 0x00003e08u},  {10, 0, 216, 44, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 0, 62, 18, 18, {0, 0}, 0x00003e08u},    {10, 0, 18, 62, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 36, 62, 18, 18, {0, 0}, 0x00003e08u},   {10, 0, 54, 62, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 72, 62, 18, 18, {0, 0}, 0x00003e08u},   {10, 0, 90, 62, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 108, 62, 18, 18, {0, 0}, 0x00003e08u},  {10, 0, 126, 62, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 144, 62, 18, 18, {0, 0}, 0x00003e08u},  {10, 0, 162, 62, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 180, 62, 18, 18, {0, 0}, 0x00003e08u},  {10, 0, 198, 62, 18, 18, {0, 0}, 0x00003e08u},
    {10, 0, 216, 62, 18, 18, {0, 0}, 0x00003e08u},  {10, 0, 152, 102, 8, 22, {0, 0}, 0x00003e18u},
};

/* String data of text_box.c (rodata) read by the script table below. */
