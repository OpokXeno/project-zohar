#include "common.h"
#include "shared.h"
#include "gs.h"
#include "main/xgl_pad.h"
#include "main/screenMonitor.h"
#include "x3_options.h"
#include "main/mcSaveImage.h"
#include "main/sound_driver.h"
#include "main/xgl_render.h"
#include "main/control_entry.h"
#include "main/gameLoop.h"
#include "main/xgl_cd.h"
#include "main/systemMessageTable.h"
#include "main/padStatus.h"
#include "x3_draw.h"
#include "x3_frame.h"
#include "x3_picture.h"
#include "x3_symbols.h"

#include <stdlib.h>
#include <string.h>

void x3_testWindowSetColumnTable(int, void *);

extern unsigned char x3_heapOverviewMenuColumnTable[];

void x3_testOverlayMenuOpen(int, int, int, int, int);

extern unsigned char x3_heapOverviewMenuColumnTable[160];

/* Attaches the heap overview column table (heapOverviewMenuColumnTable of heap_test, the Memory row) to windowIndex.
 * Nothing calls it. */
void x3_heapOverviewMenuAttach(int windowIndex) {
    x3_testWindowSetColumnTable(windowIndex, x3_heapOverviewMenuColumnTable);
}

/* Opens overlay menu menuIndex through testOverlayMenuOpen with no extra arguments. */
void x3_testOverlayEntryCall(int menuIndex) {
    x3_testOverlayMenuOpen(menuIndex, 0, 0, 0, 0);
}

typedef int s32;
void x3_xglPacketTextureTrans(void *);
void x3_xglFontPrint(int x, int y, unsigned int color, const char *text);
extern unsigned int x3_draw_texture_base_blocks(void);

/* The second piece of mnu\monitor.bin: a transfer code whose low half word counts the quadwords of the list of
 * drawing registers that follows it (the picture of the page, drawn with the texture of the first piece). */
typedef struct MonitorPacketData {
    unsigned char unk_00[0x0C];
    u16 quadwordCount;
    u16 unk_0E;
} MonitorPacketData;

#define MONITOR_TEX_SLOTS 4
#define MONITOR_TEX_WIDTH 256
#define MONITOR_TEX_HEIGHT 32
#define MONITOR_VRAM_WORDS (256u * 64u)
#define MONITOR_DEFAULT_TEX_BASE 0x3800u
#define MONITOR_VERTS_MAX 60

typedef struct MonitorTexCacheEntry {
    int used;
    u32 tbp;
    u32 tbw;
    u32 psm;
    u32 cbp;
    int width;
    int height;
    ZrImage *image;
    char ownerKey;
} MonitorTexCacheEntry;

static const void *monitorTexSource;
static MonitorTexCacheEntry monitorTexCache[MONITOR_TEX_SLOTS];

static u16 monitorReadU16(const u8 *p) {
    return (u16)((u32)p[0] | ((u32)p[1] << 8));
}

static u32 monitorReadU32(const u8 *p) {
    return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24);
}

static u64 monitorReadU64(const u8 *p) {
    return (u64)monitorReadU32(p) | ((u64)monitorReadU32(p + 4) << 32);
}

static u32 monitorBlockWide(u32 bx, u32 by) {
    return (bx & 1u) | ((by & 1u) << 1) | ((bx & 2u) << 1) | ((by & 2u) << 2) | ((bx & 4u) << 2);
}

static u32 monitorColumnWord(u32 x, u32 y) {
    return (x & 1u) | (y << 1) | ((x >> 1) << 2);
}

static u32 monitorPlaceCt32(u32 bw, u32 x, u32 y) {
    u32 page = (y >> 5) * bw + (x >> 6);
    u32 block = monitorBlockWide((x >> 3) & 7u, (y >> 3) & 3u);
    u32 word = ((y >> 1) & 3u) * 16u + monitorColumnWord(x & 7u, y & 1u);

    return (page * 32u + block) * 64u + word;
}

static void monitorPlaceT8(u32 bw, u32 x, u32 y, u32 *wordOut, u32 *shiftOut) {
    u32 ppr = (bw >> 1) > 0u ? (bw >> 1) : 1u;
    u32 page = (y >> 6) * ppr + (x >> 7);
    u32 block = monitorBlockWide((x >> 4) & 7u, (y >> 4) & 3u);
    u32 lx = x & 15u;
    u32 ly = y & 15u;
    u32 col = ly >> 2;
    u32 lower = (ly >> 1) & 1u;
    u32 odd = col & 1u;
    u32 trade = lower ^ odd;
    u32 word = col * 16u + monitorColumnWord((lx & 7u) ^ (trade << 2), ly & 1u);
    u32 lane = ((lx >> 3) << 1) | lower;

    *wordOut = (page * 32u + block) * 64u + word;
    *shiftOut = lane * 8u;
}

static u32 monitorCsm1Pos(u32 i) {
    return (i & 0xE7u) | ((i & 0x08u) << 1) | ((i & 0x10u) >> 1);
}

static void monitorTexCacheRelease(void) {
    int i;

    for (i = 0; i < MONITOR_TEX_SLOTS; i++) {
        if (monitorTexCache[i].used) {
            x3_picture_release(&monitorTexCache[i].ownerKey);
            monitorTexCache[i].used = 0;
            monitorTexCache[i].image = 0;
        }
    }
    monitorTexSource = 0;
}

/* Decodes the inline XTX upload block of mnu\monitor.bin (packetBase) into simulated GS texture memory. */
static int monitorDecodeXtxToVram(const u8 *xtx, u32 xtxSize, u32 *vram, u32 vramWords) {
    u32 totalSize;
    u32 count;
    u32 tableOffset;
    u32 i;

    if (xtx == 0 || xtxSize < 16u) {
        return 0;
    }
    if (xtx[0] != 'X' || xtx[1] != 'T' || xtx[2] != 'X' || xtx[3] != 0) {
        return 0;
    }
    totalSize = monitorReadU32(xtx + 4);
    count = monitorReadU32(xtx + 8);
    tableOffset = monitorReadU32(xtx + 12);
    if (totalSize < 16u || totalSize > xtxSize || count == 0u || count > 64u || tableOffset < 16u ||
        tableOffset > totalSize || (totalSize - tableOffset) / 20u < count) {
        return 0;
    }
    memset(vram, 0, (size_t)vramWords * sizeof(u32));
    for (i = 0; i < count; i++) {
        const u8 *entry = xtx + tableOffset + i * 20u;
        u32 width = monitorReadU16(entry + 0);
        u32 storedBw = monitorReadU16(entry + 2);
        u32 bw = storedBw != 0u ? storedBw : (width + 63u) / 64u;
        u32 height = monitorReadU16(entry + 4);
        u32 vramOff = monitorReadU32(entry + 8);
        u32 dataQwc = monitorReadU32(entry + 12);
        u32 dataOff = monitorReadU32(entry + 16);
        u64 packetBytes = (u64)dataQwc * 16u;
        u64 pixelBytes = (u64)width * (u64)height * 4u;
        const u8 *pixels;
        u32 x;
        u32 y;

        if (width == 0u || height == 0u || bw == 0u || (vramOff % 64u) != 0u) {
            return 0;
        }
        if (dataOff > totalSize || packetBytes > (u64)(totalSize - dataOff) || packetBytes < 32u + pixelBytes) {
            return 0;
        }
        if (xtx[dataOff + 15u] != 0x50u) {
            return 0;
        }
        pixels = xtx + dataOff + 32u;
        for (y = 0; y < height; y++) {
            for (x = 0; x < width; x++) {
                u32 at = vramOff + monitorPlaceCt32(bw, x, y);
                if (at < vramWords) {
                    vram[at] = monitorReadU32(pixels + ((size_t)y * width + x) * 4u);
                }
            }
        }
    }
    return 1;
}

static ZrImage *monitorTexResolve(const u8 *xtx, u32 xtxSize, u32 relTbp, u32 tbw, u32 psm, u32 relCbp, int *widthOut,
                                  int *heightOut) {
    int i;
    int slotIndex = -1;
    u32 *vram;
    u8 *rgba;
    ZrImage *image;
    u32 pal[256];
    u32 rawPal[256];
    u32 x;
    u32 y;

    if (xtx == 0 || xtxSize < 16u || tbw == 0u ||
        (psm != ZGS_TEXTURE_FORMAT_INDEX_8 && psm != ZGS_TEXTURE_FORMAT_32)) {
        return 0;
    }
    if (monitorTexSource != xtx) {
        monitorTexCacheRelease();
        monitorTexSource = xtx;
    }
    for (i = 0; i < MONITOR_TEX_SLOTS; i++) {
        if (monitorTexCache[i].used && monitorTexCache[i].tbp == relTbp && monitorTexCache[i].tbw == tbw &&
            monitorTexCache[i].psm == psm && monitorTexCache[i].cbp == relCbp) {
            image = x3_picture_image(&monitorTexCache[i].ownerKey, monitorTexCache[i].width, monitorTexCache[i].height);
            if (image != 0 && image == monitorTexCache[i].image) {
                *widthOut = monitorTexCache[i].width;
                *heightOut = monitorTexCache[i].height;
                return image;
            }
            slotIndex = i;
            break;
        }
        if (!monitorTexCache[i].used && slotIndex < 0) {
            slotIndex = i;
        }
    }
    if (slotIndex < 0) {
        return 0;
    }

    vram = (u32 *)malloc((size_t)MONITOR_VRAM_WORDS * sizeof(u32));
    rgba = (u8 *)malloc((size_t)MONITOR_TEX_WIDTH * MONITOR_TEX_HEIGHT * 4u);
    if (vram == 0 || rgba == 0) {
        free(vram);
        free(rgba);
        return 0;
    }
    if (!monitorDecodeXtxToVram(xtx, xtxSize, vram, MONITOR_VRAM_WORDS)) {
        free(vram);
        free(rgba);
        return 0;
    }

    if (psm == ZGS_TEXTURE_FORMAT_INDEX_8) {
        u32 cbpBase = relCbp * 64u;
        u32 tbpBase = relTbp * 64u;

        for (y = 0; y < 16u; y++) {
            for (x = 0; x < 16u; x++) {
                u32 at = cbpBase + monitorPlaceCt32(1u, x, y);
                rawPal[y * 16u + x] = at < MONITOR_VRAM_WORDS ? vram[at] : 0u;
            }
        }
        for (i = 0; i < 256; i++) {
            pal[i] = rawPal[monitorCsm1Pos((u32)i)];
        }
        for (y = 0; y < MONITOR_TEX_HEIGHT; y++) {
            for (x = 0; x < MONITOR_TEX_WIDTH; x++) {
                u32 word;
                u32 shift;
                u32 at;
                u32 idx;
                u32 color;
                u8 *dst;

                monitorPlaceT8(tbw, x, y, &word, &shift);
                at = tbpBase + word;
                idx = at < MONITOR_VRAM_WORDS ? ((vram[at] >> shift) & 0xFFu) : 0u;
                color = pal[idx];
                dst = rgba + ((size_t)y * MONITOR_TEX_WIDTH + x) * 4u;
                dst[0] = (u8)(color & 0xFFu);
                dst[1] = (u8)((color >> 8) & 0xFFu);
                dst[2] = (u8)((color >> 16) & 0xFFu);
                dst[3] = (u8)((color >> 24) & 0xFFu);
            }
        }
    } else {
        u32 tbpBase = relTbp * 64u;

        for (y = 0; y < MONITOR_TEX_HEIGHT; y++) {
            for (x = 0; x < MONITOR_TEX_WIDTH; x++) {
                u32 at = tbpBase + monitorPlaceCt32(tbw, x, y);
                u32 color = at < MONITOR_VRAM_WORDS ? vram[at] : 0u;
                u8 *dst = rgba + ((size_t)y * MONITOR_TEX_WIDTH + x) * 4u;

                dst[0] = (u8)(color & 0xFFu);
                dst[1] = (u8)((color >> 8) & 0xFFu);
                dst[2] = (u8)((color >> 16) & 0xFFu);
                dst[3] = (u8)((color >> 24) & 0xFFu);
            }
        }
    }

    free(vram);
    image = x3_picture_image(&monitorTexCache[slotIndex].ownerKey, MONITOR_TEX_WIDTH, MONITOR_TEX_HEIGHT);
    if (image != 0) {
        ZrTwinImage twin;

        twin.path = "mnu\\monitor.bin";
        twin.index = slotIndex;
        twin.window = "monitor icons";
        zr_image_update_twin(image, rgba, &twin);
        monitorTexCache[slotIndex].used = 1;
        monitorTexCache[slotIndex].tbp = relTbp;
        monitorTexCache[slotIndex].tbw = tbw;
        monitorTexCache[slotIndex].psm = psm;
        monitorTexCache[slotIndex].cbp = relCbp;
        monitorTexCache[slotIndex].width = MONITOR_TEX_WIDTH;
        monitorTexCache[slotIndex].height = MONITOR_TEX_HEIGHT;
        monitorTexCache[slotIndex].image = image;
        *widthOut = MONITOR_TEX_WIDTH;
        *heightOut = MONITOR_TEX_HEIGHT;
    }
    free(rgba);
    return image;
}

typedef struct MonitorGifState {
    const u8 *xtx;
    u32 xtxSize;
    u32 testWord;
    int alphaA;
    int alphaB;
    int alphaC;
    int alphaD;
    int alphaFix;
    u64 curTex0;
    int hasTex0;
    int primKind;
    int primTme;
    int primAbe;
    u32 curRgba;
    s32 curU;
    s32 curV;
    X3DrawVertex verts[MONITOR_VERTS_MAX];
    int vcount;
} MonitorGifState;

static void monitorGifFlush(MonitorGifState *gs) {
    ZrState state;
    int texW = 0;
    int texH = 0;

    if (gs->vcount <= 0) {
        return;
    }
    x3_draw_state(&state);
    x3_draw_test_word(&state, gs->testWord);
    x3_draw_depth_write(&state, 0);
    if (gs->primAbe) {
        x3_draw_blend(&state, gs->alphaA, gs->alphaB, gs->alphaC, gs->alphaD, gs->alphaFix);
    } else {
        state.blend = ZR_BLEND_NONE;
    }
    state.anchor = ZR_ANCHOR_CENTRE;

    if (gs->primTme && gs->hasTex0) {
        u32 area = x3_draw_texture_base_blocks();
        u32 tbp = (u32)(gs->curTex0 & 0x3FFFu);
        u32 tbw = (u32)((gs->curTex0 >> 14) & 0x3Fu);
        u32 psm = (u32)((gs->curTex0 >> 20) & 0x3Fu);
        int tcc = (int)((gs->curTex0 >> 34) & 1u);
        int tfx = (int)((gs->curTex0 >> 35) & 3u);
        u32 cbp = (u32)((gs->curTex0 >> 37) & 0x3FFFu);
        u32 relTbp;
        u32 relCbp;
        ZrImage *image;

        if (area == 0u) {
            area = MONITOR_DEFAULT_TEX_BASE;
        }
        relTbp = tbp >= area ? tbp - area : tbp;
        relCbp = cbp >= area ? cbp - area : cbp;
        state.texture_alpha = (uint8_t)(tcc != 0);
        state.texture_function = (uint8_t)(tfx & 3);
        state.filter_linear = 0;
        state.clamp_u = 1;
        state.clamp_v = 1;

        image = monitorTexResolve(gs->xtx, gs->xtxSize, relTbp, tbw, psm, relCbp, &texW, &texH);
        if (gs->primKind == X3_DRAW_SPRITES) {
            int i;

            for (i = 0; i + 1 < gs->vcount; i += 2) {
                /* When Xbox button symbols are active, map the 17 x 17 face-button icons from palette 0x34 onto the
                 * menu atlas cells so x3_draw_primitives substitutes the painted Xbox button icons. */
                if (x3_symbols_xbox() && relTbp == 0u && relCbp == 0x34u && psm == ZGS_TEXTURE_FORMAT_INDEX_8) {
                    int u0 = gs->verts[i].u >> 4;
                    int v0 = gs->verts[i].v >> 4;
                    int u1 = gs->verts[i + 1].u >> 4;
                    int v1 = gs->verts[i + 1].v >> 4;
                    int atlasU0 = -1;

                    if (v0 == 0 && v1 == 17) {
                        if (u0 == 0 && u1 == 17) {
                            atlasU0 = 1;
                        } else if (u0 == 17 && u1 == 34) {
                            atlasU0 = 19;
                        } else if (u0 == 34 && u1 == 51) {
                            atlasU0 = 37;
                        } else if (u0 == 51 && u1 == 68) {
                            atlasU0 = 55;
                        }
                    }
                    if (atlasU0 >= 0) {
                        int atlasW = 0;
                        int atlasH = 0;
                        ZrImage *atlas =
                            x3_picture_uploaded_image(0, 16, ZGS_TEXTURE_FORMAT_INDEX_8, 1, 0x334, &atlasW, &atlasH);

                        if (atlas != 0 && atlasW > 0 && atlasH > 0) {
                            X3DrawVertex xboxCorners[2];
                            ZrState xboxState = state;

                            xboxState.texture.kind = ZR_TEXTURE_IMAGE;
                            xboxState.texture.image = atlas;
                            xboxCorners[0] = gs->verts[i];
                            xboxCorners[1] = gs->verts[i + 1];
                            xboxCorners[0].u = atlasU0 << 4;
                            xboxCorners[0].v = 151 << 4;
                            xboxCorners[1].u = (atlasU0 + 17) << 4;
                            xboxCorners[1].v = 168 << 4;
                            x3_draw_primitives(&xboxState, X3_DRAW_SPRITES, xboxCorners, 2, atlasW, atlasH);
                            continue;
                        }
                    }
                }
                if (image != 0) {
                    state.texture.kind = ZR_TEXTURE_IMAGE;
                    state.texture.image = image;
                    x3_draw_primitives(&state, X3_DRAW_SPRITES, &gs->verts[i], 2, texW, texH);
                }
            }
        } else if (image != 0) {
            state.texture.kind = ZR_TEXTURE_IMAGE;
            state.texture.image = image;
            x3_draw_primitives(&state, gs->primKind, gs->verts, gs->vcount, texW, texH);
        }
    } else {
        x3_draw_primitives(&state, gs->primKind, gs->verts, gs->vcount, 0, 0);
    }
    gs->vcount = 0;
}

static void monitorGifSetPrim(MonitorGifState *gs, u32 prim) {
    monitorGifFlush(gs);
    gs->primKind = (int)(prim & 7u);
    gs->primTme = (int)((prim >> 4) & 1u);
    gs->primAbe = (int)((prim >> 6) & 1u);
}

static void monitorGifPushVertex(MonitorGifState *gs, u32 rawX, u32 rawY, u32 z) {
    X3DrawVertex *v;

    if (gs->vcount >= MONITOR_VERTS_MAX) {
        if (gs->primKind == X3_DRAW_LINE_STRIP && gs->vcount > 0) {
            X3DrawVertex last = gs->verts[gs->vcount - 1];
            monitorGifFlush(gs);
            gs->verts[gs->vcount++] = last;
        } else {
            monitorGifFlush(gs);
        }
    }
    v = &gs->verts[gs->vcount++];
    v->x = X3_DRAW_X(rawX);
    v->y = X3_DRAW_Y(rawY);
    v->z = z;
    v->rgba = gs->curRgba;
    v->u = gs->curU;
    v->v = gs->curV;
}

static void monitorGifWriteReg(MonitorGifState *gs, u32 addr, u64 val) {
    switch (addr) {
    case 0x00u: /* PRIM */
        monitorGifSetPrim(gs, (u32)(val & 0x7FFu));
        break;
    case 0x01u: /* RGBAQ */
        gs->curRgba = (u32)(val & 0xFFFFFFFFu);
        break;
    case 0x03u: /* UV */
        gs->curU = (s32)(val & 0x3FFFu);
        gs->curV = (s32)((val >> 16) & 0x3FFFu);
        break;
    case 0x04u: /* XYZF2 */
        monitorGifPushVertex(gs, (u32)(val & 0xFFFFu), (u32)((val >> 16) & 0xFFFFu), (u32)((val >> 32) & 0xFFFFFFu));
        break;
    case 0x05u: /* XYZ2 */
        monitorGifPushVertex(gs, (u32)(val & 0xFFFFu), (u32)((val >> 16) & 0xFFFFu), (u32)(val >> 32));
        break;
    case 0x06u: /* TEX0_1 */
        monitorGifFlush(gs);
        gs->curTex0 = val;
        gs->hasTex0 = 1;
        break;
    case 0x42u: /* ALPHA_1 */
        monitorGifFlush(gs);
        gs->alphaA = (int)(val & 3u);
        gs->alphaB = (int)((val >> 2) & 3u);
        gs->alphaC = (int)((val >> 4) & 3u);
        gs->alphaD = (int)((val >> 6) & 3u);
        gs->alphaFix = (int)((val >> 32) & 0xFFu);
        break;
    case 0x47u: /* TEST_1 */
        monitorGifFlush(gs);
        gs->testWord = (u32)(val & 0xFFFFFFFFu);
        break;
    default: break;
    }
}

/* Walks the GIF packet of mnu\monitor.bin and submits its primitives through x3_draw. */
static void monitorDrawPacket(const u8 *packetBase, u32 xtxSize, const MonitorPacketData *packetData) {
    MonitorGifState gs;
    const u8 *quads;
    u32 qwc;
    u32 q;

    if (packetData == 0 || packetData->quadwordCount == 0u) {
        return;
    }
    memset(&gs, 0, sizeof(gs));
    gs.xtx = packetBase;
    gs.xtxSize = xtxSize;
    gs.testWord = 0x00030000u;
    gs.alphaA = 0;
    gs.alphaB = 1;
    gs.alphaC = 0;
    gs.alphaD = 1;
    gs.alphaFix = 0;
    gs.curRgba = 0x80808080u;

    quads = (const u8 *)packetData + 16;
    qwc = packetData->quadwordCount;
    q = 0;
    while (q < qwc) {
        u64 tagLo = monitorReadU64(quads + (size_t)q * 16u);
        u64 tagHi = monitorReadU64(quads + (size_t)q * 16u + 8u);
        u32 nloop = (u32)(tagLo & 0x7FFFu);
        int pre = (int)((tagLo >> 46) & 1u);
        u32 prim = (u32)((tagLo >> 47) & 0x7FFu);
        int flg = (int)((tagLo >> 58) & 3u);
        u32 nreg = (u32)((tagLo >> 60) & 0xFu);
        u32 loop;
        u32 r;

        q++;
        if (nreg == 0u) {
            nreg = 16u;
        }
        if (flg == 0) {
            /* PACKED */
            if (pre) {
                monitorGifSetPrim(&gs, prim);
            }
            for (loop = 0; loop < nloop && q < qwc; loop++) {
                for (r = 0; r < nreg && q < qwc; r++) {
                    u64 dlo = monitorReadU64(quads + (size_t)q * 16u);
                    u64 dhi = monitorReadU64(quads + (size_t)q * 16u + 8u);
                    u32 reg = (u32)((tagHi >> (4u * r)) & 0xFu);

                    q++;
                    switch (reg) {
                    case 0x00u: /* PRIM */
                        monitorGifSetPrim(&gs, (u32)(dlo & 0x7FFu));
                        break;
                    case 0x01u: /* RGBAQ */
                        gs.curRgba = (u32)(dlo & 0xFFu) | ((u32)((dlo >> 32) & 0xFFu) << 8) |
                                     ((u32)(dhi & 0xFFu) << 16) | ((u32)((dhi >> 32) & 0xFFu) << 24);
                        break;
                    case 0x03u: /* UV */
                        gs.curU = (s32)(dlo & 0x3FFFu);
                        gs.curV = (s32)((dlo >> 32) & 0x3FFFu);
                        break;
                    case 0x04u: /* XYZF2 */
                        monitorGifPushVertex(&gs, (u32)(dlo & 0xFFFFu), (u32)((dlo >> 32) & 0xFFFFu),
                                             (u32)((dhi >> 4) & 0xFFFFFFu));
                        break;
                    case 0x05u: /* XYZ2 */
                        monitorGifPushVertex(&gs, (u32)(dlo & 0xFFFFu), (u32)((dlo >> 32) & 0xFFFFu),
                                             (u32)(dhi & 0xFFFFFFFFu));
                        break;
                    case 0x06u: /* TEX0_1 */
                        monitorGifWriteReg(&gs, 0x06u, dlo);
                        break;
                    case 0x0Eu: /* A+D */
                        monitorGifWriteReg(&gs, (u32)(dhi & 0xFFu), dlo);
                        break;
                    default: break;
                    }
                }
            }
            monitorGifFlush(&gs);
        } else if (flg == 1) {
            /* REGLIST */
            u64 totalEntries = (u64)nloop * (u64)nreg;
            u64 entryIdx = 0;

            if (pre) {
                monitorGifSetPrim(&gs, prim);
            }
            while (entryIdx < totalEntries && q < qwc) {
                u64 pair[2];
                u32 half;

                pair[0] = monitorReadU64(quads + (size_t)q * 16u);
                pair[1] = monitorReadU64(quads + (size_t)q * 16u + 8u);
                q++;
                for (half = 0; half < 2u && entryIdx < totalEntries; half++, entryIdx++) {
                    u32 reg = (u32)((tagHi >> (4u * (u32)(entryIdx % nreg))) & 0xFu);
                    monitorGifWriteReg(&gs, reg, pair[half]);
                }
            }
            monitorGifFlush(&gs);
        } else {
            /* IMAGE */
            if (nloop > qwc - q) {
                q = qwc;
            } else {
                q += nloop;
            }
        }
    }
    monitorGifFlush(&gs);
}

/* Draws the monitor setup screen: the picture of the loaded mnu\monitor.bin buffer, then prints the five labels of
 * messageTextGet ids 0x140, 0x1E, 0x142, 0x143 and 0x144. */
void x3_monitorSetupDraw(MonitorMenuBuffer *menuBuffer) {
    MonitorPacketData *packetData;
    unsigned char *packetBase;
    const char *message140;
    const char *message30;
    const char *message142;
    const char *message143;
    const char *message144;
    int prevAnchor;

    if (menuBuffer == 0) {
        return;
    }
    prevAnchor = x3_frame_anchor();
    x3_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x3_picture_black_sides();

    packetBase = menuBuffer->packetBase;
    if (packetBase != 0) {
        x3_xglPacketTextureTrans(packetBase);
    }
    if (menuBuffer->packetDataOffset >= 0) {
        packetData = (MonitorPacketData *)(menuBuffer->packetBase + menuBuffer->packetDataOffset);
        monitorDrawPacket(packetBase, (u32)menuBuffer->packetDataOffset, packetData);
    }

    x3_xglFontPrint(0, 0, -1, "$bg2;$zoom12;$col808080;");
    message140 = x3_messageTextGet(0x140);
    x3_xglFontPrint(0x56, 0x13D, -1, message140);
    message30 = x3_messageTextGet(0x1E);
    x3_xglFontPrint(0x56, 0x159, -1, message30);
    message142 = x3_messageTextGet(0x142);
    x3_xglFontPrint(0x56, 0x172, -1, message142);
    message143 = x3_messageTextGet(0x143);
    x3_xglFontPrint(0x56, 0x18B, -1, message143);
    message144 = x3_messageTextGet(0x144);
    x3_xglFontPrint(0x28, 0x60, -1, message144);

    x3_frame_anchor_set(prevAnchor);
}

extern XglRenderStateBlock x3_gRenderStateBlock;

/* Writes the fade level of the render state block (+0x87): level * 2 - 0x80 for level >= 0, level - 0x80 below zero.
 * PORT: the original wrote it through a byte view of the block's tail, the member is named here. */
void x3_monitorBrightnessStore(s32 level) {
    if (level < 0) {
        x3_gRenderStateBlock.fade_level = (unsigned char)(level - 0x80);
        return;
    }
    x3_gRenderStateBlock.fade_level = (unsigned char)((level * 2) - 0x80);
}

#define PAD_ANY_DIRECTION (PAD_UP | PAD_RIGHT | PAD_DOWN | PAD_LEFT | PAD_L1 | PAD_R1)

#define MONITOR_STEP_MAX 20
#define MONITOR_LEVEL_MIN (-64)
#define MONITOR_LEVEL_MAX 63

_Static_assert(MONITOR_STEP_MAX == X3_SYSTEM_SCREEN_LIMIT, "the settings hold the display adjustment in its range");

/* seVoiceStartDefault voices of the monitor menu. */
#define MONITOR_SE_MOVE 1
#define MONITOR_SE_DECIDE 2
#define MONITOR_SE_CANCEL 8

/* PORT: the original moved the picture on the television by writing the offsets into the display register of the
 * display environment (DX 5 units a step from the default of a 640 x 448 display, DY 1 line a step, 16 lines lower
 * in the progressive mode). A computer's window has no such register: the offsets the player chose are kept here in
 * steps for whatever shows the picture (x3_monitorScreenOffsetGet), and the saved values stay those of the original.
 * The brightness level goes to the render state as in the original. */
static struct {
    s32 x;
    s32 y;
} monitorScreenOffset;

/* The screen offset of the screen adjustment, in the original's steps (x: 5 units of the display, y: 1 line). */
void x3_monitorScreenOffsetGet(s32 *x, s32 *y) {
    *x = monitorScreenOffset.x;
    *y = monitorScreenOffset.y;
}

static void monitorScreenOffsetSet(s32 x, s32 y) {
    monitorScreenOffset.x = x;
    monitorScreenOffset.y = y;
}

extern PadRecord x3_PadData[2];

static MonitorMenuBuffer *monitorDrawBuffer;

static void monitorSetupDrawCallback(void) {
    if (monitorDrawBuffer != 0) {
        x3_monitorSetupDraw(monitorDrawBuffer);
    }
}

/* Monitor (screen position) setup. menuBuffer == NULL re-applies the saved X/Y offset steps and level,
 * menuBuffer == 1 resets them. Any other value is a buffer that receives mnu\monitor.bin and the adjust loop runs:
 * the directions move the screen, SQUARE resets to 0, CIRCLE leaves with the new values, CROSS restores the
 * saved values and leaves, and SELECT+L1+R1+START restores them, sets the abort request flag (gameAbortRequest)
 * and leaves. L1 and R1 only count in the test that plays the move sound. No code changes a value with them. */
void x3_monitorSetupRun(MonitorMenuBuffer *menuBuffer) {
    s32 savedX;
    s32 savedY;
    s32 savedLevel;
    s32 x;
    s32 y;
    s32 level;

    savedX = x3_gSaveImage.screenOffsetX;
    savedY = x3_gSaveImage.screenOffsetY;
    savedLevel = x3_gSaveImage.screenLevel;
    if (menuBuffer == MONITOR_APPLY_SAVED) {
        monitorScreenOffsetSet(savedX, savedY);
        x3_monitorBrightnessStore(savedLevel);
        return;
    }
    if (menuBuffer == MONITOR_RESET) {
        monitorScreenOffsetSet(0, 0);
        x3_monitorBrightnessStore(0);
        x3_gSaveImage.screenOffsetX = 0;
        x3_gSaveImage.screenOffsetY = 0;
        x3_gSaveImage.screenLevel = 0;
        return;
    }

    x3_xglCdReadFile("mnu\\monitor.bin", menuBuffer, 0, CD_NOTIFY_DUMMY);
    monitorTexCacheRelease();
    monitorDrawBuffer = menuBuffer;
    while (1) {
        /* PORT: a frame without the start of a logic frame draws the monitor screen again (main/step_loop.h). */
        if (!x3_menuStepLoopFrameBegin()) {
            x3_menuStepLoopDrawRun(monitorSetupDrawCallback);
            continue;
        }
        if ((x3_PadData[0].heldAndPressed & PAD_SOFT_RESET) == PAD_SOFT_RESET) {
            x3_gSaveImage.screenOffsetX = savedX;
            x3_gSaveImage.screenOffsetY = savedY;
            x3_gSaveImage.screenLevel = savedLevel;
            monitorScreenOffsetSet(savedX, savedY);
            x3_monitorBrightnessStore(savedLevel);
            x3_gameAbortRequest();
            x3_menuStepLoopLeave();
            break;
        }

        x = x3_gSaveImage.screenOffsetX;
        y = x3_gSaveImage.screenOffsetY;
        level = x3_gSaveImage.screenLevel;
        if (x == 0) {
            /* From 0 a press moves to +1 (RIGHT) or -1 (LEFT). */
            u32 right = x3_PadData[0].directionPressed & PAD_RIGHT;
            x = right != 0;
            if (x3_PadData[0].directionPressed & PAD_LEFT) {
                s32 flip = (x == 0);
                x = -flip;
            }
        } else {
            /* The steps wrap as 16-bit values, as the original's did. */
            if (x3_PadData[0].directionRepeated & PAD_RIGHT) {
                x = (s16)(x + 1);
            }
            if (x3_PadData[0].directionRepeated & PAD_LEFT) {
                x = (s16)(x - 1);
            }
        }
        if (y == 0) {
            u32 down = x3_PadData[0].directionPressed & PAD_DOWN;
            y = down != 0;
            if (x3_PadData[0].directionPressed & PAD_UP) {
                s32 flip = (y == 0);
                y = -flip;
            }
        } else {
            if (x3_PadData[0].directionRepeated & PAD_DOWN) {
                y = (s16)(y + 1);
            }
            if (x3_PadData[0].directionRepeated & PAD_UP) {
                y = (s16)(y - 1);
            }
        }

        if (x3_PadData[0].pressed & PAD_SQUARE) {
            x = 0;
            y = 0;
            level = 0;
            x3_seVoiceStartDefault(MONITOR_SE_DECIDE);
        }
        if (x3_PadData[0].pressed & PAD_CROSS) {
            x = savedX;
            y = savedY;
            level = savedLevel;
        }

        if (x < -MONITOR_STEP_MAX) {
            x = -MONITOR_STEP_MAX;
        }
        if (x > MONITOR_STEP_MAX) {
            x = MONITOR_STEP_MAX;
        }
        if (y < -MONITOR_STEP_MAX) {
            y = -MONITOR_STEP_MAX;
        }
        if (y > MONITOR_STEP_MAX) {
            y = MONITOR_STEP_MAX;
        }
        if (level < MONITOR_LEVEL_MIN) {
            level = MONITOR_LEVEL_MIN;
        }
        if (level > MONITOR_LEVEL_MAX) {
            level = MONITOR_LEVEL_MAX;
        }

        if ((x3_gSaveImage.screenOffsetX != x || x3_gSaveImage.screenOffsetY != y || x3_gSaveImage.screenLevel != level) &&
            (x3_PadData[0].directionHeld & PAD_ANY_DIRECTION)) {
            x3_seVoiceStartDefault(MONITOR_SE_MOVE);
        }

        x3_gSaveImage.screenOffsetX = x;
        x3_gSaveImage.screenOffsetY = y;
        monitorScreenOffsetSet(x, y);
        x3_gSaveImage.screenLevel = level;
        x3_monitorBrightnessStore(level);

        if (x3_PadData[0].pressed & PAD_CIRCLE) {
            x3_seVoiceStartDefault(MONITOR_SE_DECIDE);
            x3_menuDrawListAdd(monitorSetupDrawCallback);
            x3_menuStepLoopLeave();
            break;
        }
        if (x3_PadData[0].pressed & PAD_CROSS) {
            x3_seVoiceStartDefault(MONITOR_SE_CANCEL);
            x3_menuDrawListAdd(monitorSetupDrawCallback);
            x3_menuStepLoopLeave();
            break;
        }
        x3_menuDrawListAdd(monitorSetupDrawCallback);
        x3_menuStepLoopFrameEnd();
    }
    x3_xglSleep();
    monitorDrawBuffer = 0;
    monitorTexCacheRelease();
}

/* Moves the picture by dxStep and dyStep steps of the screen adjustment (see monitorScreenOffset). */
void x3_monitorApplyOffset(s32 dxStep, s32 dyStep) {
    monitorScreenOffsetSet(dxStep, dyStep);
}
