#include "common.h"
#include "shared.h"
#include "main/act_1.h"
#include "main/act_2.h"
#include "main/act_3.h"
#include "main/exm_2.h"
#include "main/game_loop_state.h"
#include "main/map_2.h"
#include "main/tya.h"
#include "main/xgl_font.h"
#include "near_dir.h"
#include "x1_picture.h"
#include "zohar/zlog.h"
#include "zohar/zp.h"
#include "x1_text.h"

/*
 * The capture tool of the developers (Runtime.CaptureStart and Runtime.CaptureEnd). It writes
 * every finished frame to a numbered file: the whole picture as a 24-bit BMP, or, for a
 * layer, only one actor or one map unit as a run-length coded SiPic picture with an alpha
 * channel, for the movie and menu artwork tools.
 *
 * The original read the frame back from the picture buffer one row at a time into a small
 * work area and wrote the files to the development host (host0:/home/xeno/capture/). The
 * port reads the finished frame of the render services (x1_picture_read) and writes the
 * files to the user's data folder, with the path below the capture folder flattened into
 * the file name. The render services do not give the depth of a frame: the SiPic alpha is
 * computed as for pixels where nothing was drawn, and no Z file is written.
 */

#define RGB_MASK 0xFFFFFF
#define ALPHA_MASK 0xFF000000

#define CAPTURE_WIDTH 512
#define CAPTURE_HEIGHT 448
/* The picture buffer the original read: any base other than a registered area. */
#define CAPTURE_PICTURE_BASE 0

/* Run-length coding of the SiPic rows: a literal block holds up to MAX_RUN values behind a
 * count byte. A run of up to MAX_RUN values is one byte (length + MAX_RUN - 1), longer runs
 * are LONG_RUN_TAG plus a 16-bit length. */
#define TYA_RLE_MAX_RUN 128
#define TYA_RLE_LONG_RUN_TAG 0x80
/* The largest coded row: the colour and the alpha of every pixel as literals with their
 * count bytes. */
#define TYA_RLE_ROW_BYTES (CAPTURE_WIDTH * 4 + 2 * (CAPTURE_WIDTH / TYA_RLE_MAX_RUN + 1))

/* tyaCaptureMain commands: GAME_HOOK_* of the frame hook, and START and END. */
#define TYA_CAPTURE_START 0
#define TYA_CAPTURE_END 1
#define TYA_CAPTURE_FRAME 5 /* GAME_HOOK_FRAME_END: the frame is finished */

/* tyaCaptureStart mode: low bits select the layer, bit 15 asks for no depth picture. Layers
 * 0x200+n draw actor n, 0x300+n map unit n. */
#define TYA_CAPTURE_LAYER_MASK 0x7FFF
#define TYA_CAPTURE_ZPIC_FLAG 0x8000
#define TYA_LAYER_ACTOR_BASE 0x200
#define TYA_LAYER_MAP_UNIT_BASE 0x300

/* GameLoopState.flags bits of the capture: the layer clear, the colour key of the alpha
 * and the effects switch. */
#define TYA_GAME_FLAG_LAYER 0x1000000
#define TYA_GAME_FLAG_ALPHA_KEY 0x2000000
#define TYA_GAME_FLAG_NO_EFFECTS 0x4000000

#define TYA_ACTOR_HIDDEN 0x8   /* Actor.flags: inactive */
#define TYA_ACTOR_SHADOW 0x20  /* Actor.flags: casts a shadow */

typedef void (*TyaCaptureCallback)(int command);

extern Actor x1_actor[ACTOR_COUNT];
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];

static u8 BmpHeader[0x36] = {
    'B',  'M',  0x36, 0x80, 0x0A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x36, 0x00, 0x00, 0x00, 0x28, 0x00, 0x00, 0x00,
    0x00, 0x02, 0x00, 0x00, 0xC0, 0x01, 0x00, 0x00, 0x01, 0x00, 0x18, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x80,
    0x0A, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
};

#define SIPIC_NOTICE_OFFSET 8

static u8 SiPicHeader[0x70] = {
    0x53, 0x80, 0xF6, 0x34, 0x40, 0x27, 0xAE, 0x14, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 'P',  'I',  'C',  'T',  0x02, 0x00, 0x01,
    0xC0, 0x3F, 0x80, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x01, 0x08, 0x02, 0xE0, 0x00, 0x08, 0x02, 0x10,
};

static char head[] = "host0:/home/xeno/capture/";

static char outpath[256];

static char *pnum;

static char *pext;

static TyaCaptureCallback cascade;

/* The scene's active capture layer: compared against a per-array base (0x200 for the actor
 * array, 0x300 for MapUnit) plus the slot index, so only the one actor or map unit the
 * current capture pass wants is drawn. */
static u16 layer;

static u16 zpicf;

static int alpha;

static int transparency;

/*
 * Opens the file of a capture path for writing. The part of the path below the capture
 * folder becomes the name of a file in the user's data folder, with '/' turned into '-'.
 * Returns null when the file cannot be opened.
 */
static FILE *openCaptureFile(const char *path) {
    char host[1024];
    size_t length;
    size_t prefix = sizeof(head) - 1;
    const char *name = path;
    FILE *file;

    if (strncmp(path, head, prefix) == 0) {
        name = path + prefix;
    }
    if (zp_path(ZP_PATH_USER_DATA, host, sizeof(host)) != 0 ||
        strlen(host) + sizeof("x1-capture-") + strlen(name) > sizeof(host)) {
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "capture: the user data folder is not available");
        return 0;
    }
    strcat(host, "x1-capture-");
    length = strlen(host);
    for (; *name != '\0'; name++) {
        host[length++] = *name == '/' ? '-' : *name;
    }
    host[length] = '\0';
    file = fopen(host, "wb");
    if (file == 0) {
        zlog_write(zlog_channel("x1"), ZLOG_ERROR, "capture: cannot write %s", host);
    }
    return file;
}

/* Reads row y of the finished frame as RGBA pixels. Returns 0, or -1 when there is no frame. */
static int readRow(int y, u32 row[CAPTURE_WIDTH]) {
    u8 rgba[CAPTURE_WIDTH * 4];
    int x;

    if (x1_picture_read(CAPTURE_PICTURE_BASE, 0, y, CAPTURE_WIDTH, 1, rgba) != 0) {
        return -1;
    }
    /* The 32-bit pixel of the picture buffer: red in the low byte, alpha in the high byte. */
    for (x = 0; x < CAPTURE_WIDTH; x++) {
        row[x] = (u32)rgba[x * 4] | (u32)rgba[x * 4 + 1] << 8 | (u32)rgba[x * 4 + 2] << 16 | (u32)rgba[x * 4 + 3] << 24;
    }
    return 0;
}

/*
 * Writes the finished frame to a 24-bit BMP file at path, from the bottom row up, converting
 * each row through pixels. Returns 0 on success and 1 if the file cannot be opened.
 */
int x1_tyaBmpOutput(char *path, u8 *pixels) {
    FILE *file;
    u32 row[CAPTURE_WIDTH];
    int y;
    int x;
    u8 *dst;

    file = openCaptureFile(path);
    if (file == 0) {
        return 1;
    }
    fwrite(BmpHeader, 1, sizeof(BmpHeader), file);
    dst = pixels;
    for (y = 0; y < CAPTURE_HEIGHT; y++) {
        if (readRow(CAPTURE_HEIGHT - 1 - y, row) != 0) {
            memset(row, 0, sizeof(row));
        }
        for (x = 0; x < CAPTURE_WIDTH; x++) {
            dst[0] = (u8)(row[x] >> 16);
            dst[1] = (u8)(row[x] >> 8);
            dst[2] = (u8)row[x];
            dst += 3;
        }
    }
    dst[1] = 1;
    dst[0] = 0;
    dst += 2;
    fwrite(pixels, 1, (size_t)(dst - pixels), file);
    fclose(file);
    return 0;
}

/* Run-length codes count values of row, each read through value(), into out. Returns the end. */
static u8 *codeRun(u8 *out, const u32 *p, const u32 *end, u32 mask, int bytes) {
    u8 *header = 0;
    int count = 0;
    int length;
    u32 run;

    while (p < end) {
        if (end - p >= 3 && (p[0] & mask) == (p[1] & mask)) {
            if (count != 0) {
                *header = count - 1;
                count = 0;
            }
            run = p[0] & mask;
            length = 0;
            while (p < end && (*p & mask) == run) {
                p++;
                length++;
            }
            if (length > TYA_RLE_MAX_RUN) {
                out[0] = TYA_RLE_LONG_RUN_TAG;
                out[1] = length >> 8;
                out[2] = length;
                out += 3;
            } else {
                *out = length + (TYA_RLE_MAX_RUN - 1);
                out++;
            }
            if (bytes == 3) {
                out[0] = (u8)run;
                out[1] = (u8)(run >> 8);
                out[2] = (u8)(run >> 16);
                out += 3;
            } else {
                *out = (u8)(run >> 24);
                out++;
            }
        } else {
            if (count == TYA_RLE_MAX_RUN) {
                *header = TYA_RLE_MAX_RUN - 1;
                count = 0;
            }
            if (count == 0) {
                *out = 0;
                header = out;
                out++;
            }
            count++;
            if (bytes == 3) {
                out[0] = (u8)*p;
                out[1] = (u8)(*p >> 8);
                out[2] = (u8)(*p >> 16);
                out += 3;
            } else {
                *out = (u8)(*p >> 24);
                out++;
            }
            p++;
        }
    }
    if (count != 0) {
        *header = count - 1;
    }
    return out;
}

/*
 * Writes the finished frame to a SiPic file at path: for each row the run-length coded
 * colours, then the run-length coded alpha bytes. The original wrote the depth of each pixel
 * to the Z file at zpath when zpath was not empty. Returns 0 on success and 1 if path cannot
 * be opened.
 */
int x1_tyaSiPicOutput(char *path, char *zpath, u8 *pixels) {
    u32 row[CAPTURE_WIDTH];
    u8 coded[TYA_RLE_ROW_BYTES];
    FILE *file;
    int y;
    int n;
    u8 *out;
    u8 *dst;

    file = openCaptureFile(path);
    if (file == 0) {
        return 1;
    }
    if (zpath != 0 && *zpath != '\0') {
        zlog_write(zlog_channel("x1"), ZLOG_WARN, "capture: %s is not written, the depth of a frame cannot be read",
                   zpath);
    }
    memcpy(SiPicHeader + SIPIC_NOTICE_OFFSET, x1_text(X1_TEXT_MAIN_TYA_SI_PIC_NOTICE), 15);
    fwrite(SiPicHeader, 1, sizeof(SiPicHeader), file);
    dst = pixels;
    for (y = 0; y < CAPTURE_HEIGHT; y++) {
        if (readRow(y, row) != 0) {
            memset(row, 0, sizeof(row));
        }

        /* Run-length encode the colour row. */
        out = codeRun(coded, row, row + CAPTURE_WIDTH, RGB_MASK, 3);

        /* Compute the output alpha byte of each pixel from its alpha and the capture alpha. The
         * depth of every pixel counts as 0, nothing drawn (see the top of the file). */
        for (n = 0; n < CAPTURE_WIDTH; n++) {
            u32 pixel = row[n];
            u32 pixel_alpha = pixel >> 24;
            int open = pixel_alpha < 0x80 && (!(x1_GameLoopState.flags & TYA_GAME_FLAG_ALPHA_KEY) || (pixel & RGB_MASK) == 0);
            u32 value;

            if (alpha != 0) {
                value = open ? (u32)(-1 - (int)pixel_alpha * 2) & 0xFF : (u32)(255 - transparency * 2) & 0xFF;
            } else {
                value = open ? (u32)(-1 - (int)pixel_alpha * 2) & 0xFF : 0;
            }
            row[n] = (pixel & RGB_MASK) | (u32)(~value & 0xFF) << 24;
        }

        /* Run-length encode the alpha bytes of the same row. */
        out = codeRun(out, row, row + CAPTURE_WIDTH, ALPHA_MASK, 1);

        memcpy(dst, coded, (size_t)(out - coded));
        dst += out - coded;
    }
    fwrite(pixels, 1, (size_t)(dst - pixels), file);
    fclose(file);
    return 0;
}

/*
 * Capture task hook. START installs it, FRAME writes one picture (BMP for layer 0, SiPic
 * otherwise) and advances the frame number in the file name, END removes it. Every command
 * is passed on to the previous capture task.
 */
static void tyaCaptureMain(int command) {
    static unsigned char flag;
    TyaCaptureCallback *savedCapture = &cascade;
    char buffer[256];
    char *src;
    char *dst;
    u8 *output;

    switch (command) {
    case TYA_CAPTURE_START:
        if (x1_GameLoopState.frame_hook != tyaCaptureMain) {
            *savedCapture = x1_GameLoopState.frame_hook;
            x1_GameLoopState.frame_hook = tyaCaptureMain;
        }
        flag = 1;
        break;
    case TYA_CAPTURE_FRAME:
        if (flag == 0) {
            flag = 1;
            break;
        }
        /* The original waited for the drawing to finish here. The finished frame is read.
         * The output buffer was the free resource memory: the largest picture of a frame. */
        output = malloc((size_t)CAPTURE_HEIGHT * (TYA_RLE_ROW_BYTES > CAPTURE_WIDTH * 3 ? TYA_RLE_ROW_BYTES : CAPTURE_WIDTH * 3) + 2);
        if (output != 0) {
            if (layer == 0) {
                printf(" bmp:%s\n", outpath);
                x1_tyaBmpOutput(outpath, output);
            } else {
                printf(" pic:%s\n", outpath);
                if (zpicf == 0) {
                    dst = buffer;
                    for (src = outpath; src < pext; src++) {
                        *dst++ = *src;
                    }
                    dst[0] = 'z';
                    dst[1] = 'p';
                    dst[2] = 'i';
                    dst[3] = 'c';
                    dst[4] = '\0';
                    printf("zpic:%s\n", buffer);
                } else {
                    buffer[0] = '\0';
                }
                x1_tyaSiPicOutput(outpath, buffer, output);
            }
            free(output);
        }
        /* Advance the four-digit frame number in the file name. */
        if (pnum[3] == '9') {
            pnum[3] = '0';
            if (pnum[2] == '9') {
                pnum[2] = '0';
                if (pnum[1] == '9') {
                    pnum[1] = '0';
                    pnum[0]++;
                } else {
                    pnum[1]++;
                }
            } else {
                pnum[2]++;
            }
        } else {
            pnum[3]++;
        }
        /* Flag 2 ends the capture after this frame, so control falls through to TYA_CAPTURE_END. */
        if (flag != 2) {
            break;
        }
        /* fall through */
    case TYA_CAPTURE_END:
        x1_GameLoopState.actor_draw_callback = 0;
        x1_GameLoopState.map_draw_callback = 0;
        x1_GameLoopState.shadow_draw_callback = 0;
        x1_GameLoopState.frame_hook = *savedCapture;
        break;
    default: break;
    }
    if (*savedCapture != 0) {
        (*savedCapture)(command);
    }
}

static void tyaCaptureNull(void) {}

/* Draws the actors selected by the current layer, taking the capture alpha from each actor's draw environment. */
static void tyaCaptureActor(void) {
    int i;
    Actor *unit;

    for (i = 0, unit = x1_actor; i < ACTOR_COUNT; i++, unit++) {
        if (unit->inUseId == 0 || (unit->flags & TYA_ACTOR_HIDDEN)) {
            continue;
        }
        if (layer != i + TYA_LAYER_ACTOR_BASE) {
            if (unit->parent == 0 || layer != unit->parent->number + TYA_LAYER_ACTOR_BASE) {
                continue;
            }
        }
        if (unit->draw == x1_ACT_filterGuno) {
            alpha = 1;
            transparency = x1_F2I(unit->drawEnv.fogDistance[0] * 128.0f);
        } else {
            ActorDrawEnv *env = &unit->drawEnv;

            if (env->flags & 1) {
                alpha = (int)env->alpha;
                transparency = x1_F2I(env->transparency);
            } else {
                alpha = 0;
            }
        }
        x1_ACT_modelDraw(unit);
    }
}

/* Draws the shadows of the actor selected by the current layer. */
static void tyaCaptureShadow(void) {
    int i;
    Actor *unit;

    unit = x1_actor;
    i = 0;
    x1_ACT_DrawShadowBegin();
    for (; i < ACTOR_COUNT; i++, unit++) {
        if (unit->inUseId != 0 && !(unit->flags & TYA_ACTOR_HIDDEN) && layer == i + TYA_LAYER_ACTOR_BASE &&
            (unit->flags & TYA_ACTOR_SHADOW)) {
            x1_ACT_DrawShadow(unit);
        }
    }
    x1_ACT_DrawShadowEnd();
}

static void tyaCaptureUnit(void) {
    int i;
    MapUnitRecord *unit;

    for (i = 0, unit = x1_MapUnit; i < MAP_UNIT_COUNT; i++, unit++) {
        if (unit->serial >= 0 && layer == i + TYA_LAYER_MAP_UNIT_BASE) {
            x1_MAP_drawUnitAt(unit);
        }
    }
}

/*
 * Draws the map units whose parent_peer is the first active actor that matches the current
 * layer. The original compared against the address -1 when no actor matched, which no unit
 * has: then no unit is drawn.
 */
static void tyaCaptureUnit2(void) {
    int i;
    Actor *unit;
    Actor *selected;
    MapUnitRecord *mapUnit;

    selected = 0;
    for (i = 0, unit = x1_actor; i < ACTOR_COUNT; i++, unit++) {
        if (unit->inUseId != 0 && !(unit->flags & TYA_ACTOR_HIDDEN) && layer == i + TYA_LAYER_ACTOR_BASE) {
            selected = unit;
            break;
        }
    }
    if (selected == 0) {
        return;
    }
    for (i = MAP_UNIT_COUNT - 1, mapUnit = x1_MapUnit; i >= 0; i--, mapUnit++) {
        if (mapUnit->serial >= 0 && mapUnit->parent_peer == selected) {
            x1_MAP_drawUnitAt(mapUnit);
        }
    }
}

/*
 * Starts a capture of the layer in the low bits of mode. The output name is built under
 * host0:/home/xeno/capture/ from name. Layer 0 writes BMP frames, other layers write SiPic
 * frames.
 */
void x1_tyaCaptureStart(const char *name, int mode) {
    char *dst;
    char *limit = outpath + sizeof(outpath) - 12;
    const char *src;

    layer = mode & TYA_CAPTURE_LAYER_MASK;
    zpicf = mode & TYA_CAPTURE_ZPIC_FLAG;
    alpha = 0;
    /* Build outpath as capture directory, name directory, layer prefix, frame number and
     * extension. The original had no limit on the name. */
    dst = outpath;
    for (src = head; *src != '\0'; src++) {
        *dst++ = *src;
    }
    src = name != 0 ? name : "";
    if (*src == '/') {
        src++;
    }
    for (; *src != '\0' && dst < limit; src++) {
        *dst++ = *src;
    }
    if (dst[-1] != '/') {
        *dst++ = '/';
    }
    if (layer == 0) {
        dst[0] = 'p';
        dst[1] = 'x';
    } else {
        dst[0] = (layer >> 8) + 'b';
        dst[1] = (layer & 0xF) + 'a';
    }
    dst += 2;
    pnum = dst;
    dst[0] = '0';
    dst[1] = '0';
    dst[2] = '0';
    dst[3] = '0';
    dst[4] = '.';
    dst += 5;
    pext = dst;
    if (layer == 0) {
        dst[0] = 'b';
        dst[1] = 'm';
        dst[2] = 'p';
    } else {
        dst[0] = 'p';
        dst[1] = 'i';
        dst[2] = 'c';
    }
    dst[3] = '\0';
    tyaCaptureMain(TYA_CAPTURE_START);
    x1_GameLoopState.map_draw_callback = tyaCaptureNull;
    x1_GameLoopState.actor_draw_callback = tyaCaptureNull;
    x1_GameLoopState.shadow_draw_callback = tyaCaptureNull;
    x1_GameLoopState.unit_draw_callback = tyaCaptureNull;
    x1_GameLoopState.flags |= TYA_GAME_FLAG_NO_EFFECTS;
    x1_xglFontSetFlags(x1_xglFontGetFlags() & 0xFFFC);
    if ((layer >> 8) != 0) {
        x1_GameLoopState.flags |= TYA_GAME_FLAG_LAYER;
    }
    switch (layer >> 8) {
    case 0:
        x1_GameLoopState.map_draw_callback = 0;
        x1_GameLoopState.actor_draw_callback = 0;
        x1_GameLoopState.shadow_draw_callback = 0;
        x1_GameLoopState.unit_draw_callback = 0;
        x1_GameLoopState.flags &= ~TYA_GAME_FLAG_NO_EFFECTS;
        x1_xglFontSetFlags(x1_xglFontGetFlags() | 1);
        return;
    case 1: x1_GameLoopState.map_draw_callback = 0; break;
    case 2:
        x1_GameLoopState.actor_draw_callback = tyaCaptureActor;
        x1_GameLoopState.shadow_draw_callback = tyaCaptureShadow;
        x1_GameLoopState.unit_draw_callback = tyaCaptureUnit2;
        break;
    case 3: x1_GameLoopState.unit_draw_callback = tyaCaptureUnit; break;
    case 8: x1_GameLoopState.flags &= ~TYA_GAME_FLAG_NO_EFFECTS; break;
    case 0x10: x1_xglFontSetFlags(x1_xglFontGetFlags() | 1); break;
    default: break;
    }
}

/* Ends the capture task and restores the font and game-loop flags that tyaCaptureStart changed. */
void x1_tyaCaptureEnd(void) {
    tyaCaptureMain(TYA_CAPTURE_END);
    x1_xglFontSetFlags(x1_xglFontGetFlags() | 3);
    x1_GameLoopState.flags &= ~(TYA_GAME_FLAG_LAYER | TYA_GAME_FLAG_NO_EFFECTS);
}
