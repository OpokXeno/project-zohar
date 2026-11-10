/* The field-to-battle transition (ov01/entry_first_init.c on ov01/gr_gp_init.c) on a graphics
 * device.
 *
 * A known picture stands for the field: blocks of 8 x 7 pixels, the size of a cell of the
 * encounter grid, each in its own color. The battle is entered through the game's own entry,
 * battleProc, whose sequencer runs every phase: the systems of the battle that are not ported
 * are stand-ins here, the loading of the map takes LOAD_FRAMES frames and the battle itself
 * lasts until BATTLE_END_FRAME. A second known picture (diagonal stripes) stands for the
 * battle drawn by the model library.
 *
 * Every frame of battleProc is read back from the game target and checked:
 *   - the first frame is the field picture
 *   - while the grid turns, chosen cells are found where the independent evaluation of the
 *     grid below puts them (the lattice, the rings and the turn of each ring), in their own
 *     color brightened as the code computes, and not where they would be unturned
 *   - when the effect has ended, the frame is the battle picture
 *   - at the end of the battle the fade out leaves the picture black
 * Pictures are written to PICTURE_FOLDER. Exit code 77: the packs or a graphics device are
 * missing. */
#include "shared.h"
#include "main/xgl_cd.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_picture.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <math.h>
#include <stdlib.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define PICTURE_FOLDER "/tmp/claude-1000/transition-check"
#define W ZR_GAME_WIDTH
#define H ZR_GAME_HEIGHT
#define LOAD_FRAMES 90
#define BATTLE_END_FRAME 400
#define MAX_FRAMES 600

void x1_xglRenderDispOn(void);
void x1_xglRenderClearDepth(void);
void x1_battleProc(void);

static int failures;
static int checks;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char field[W * H * 4];
static unsigned char battle[W * H * 4];
static unsigned char pixels[W * H * 4];
static unsigned char frames_seen[MAX_FRAMES];
static ZrImage *field_image, *battle_image;

/* The frame of battleProc being built: 1 for its first frame. */
static int frame_number;
/* The frame the map load was asked in, and whether the battle is drawn. */
static int map_load_frame = -1;
static int battle_drawn;
/* The frame the turn starts running back (entryPhase20) and the frame the effect ends. */
static int unwind_frame = -1;

/* ---- Stand-ins for the systems of the battle that are not ported or not wanted here ---- */

/* The render step: no 3D effects, no models but the battle picture, no packet list. */
void x1_sefDrawEffect3D(void) {}
void x1_nmlModelFlushClear(void) {}
void x1_nmlModelConstruct(void) {}
int x1_nmlModelIsBackBufferRequest(void) {
    return 0;
}
int x1_nmlModelSendPacketChangeSignal(void) {
    return 0;
}
void x1_xglPacketInterpolate(void) {}
XglPacket *x1_xglPacketGetCurrent(void) {
    return 0;
}
void x1_xglSendSePacket(void) {}
void x1_xglPadRead(void) {}
void x1_xglPadInitial(void) {}
__attribute__((weak)) void x1_Logo(void) {}
__attribute__((weak)) int x1_WindowTexLoad(unsigned char *buffer, unsigned int request) {
    (void)buffer;
    (void)request;
    return 0;
}

/* The battle's models stand-in: the battle picture, drawn where the model library's flush
 * draws, after the clear of the frame. */
void x1_nmlModelFlush(void) {
    if (battle_drawn) {
        if (battle_image == 0) {
            battle_image = x1_picture_image(battle, W, H);
            zr_image_update(battle_image, battle);
        }
        x1_picture_draw(battle_image, 0, 0, W, H, 0, 0);
    }
}

/* Debug screens of the main program that the linked libraries reach and nothing here runs. */
__attribute__((weak)) unsigned char UmnDataBaseStateData[256], x1_ItemBoxTbl[256], x1_EvtItemTbl[256];
__attribute__((weak)) int x1_printflg, x1_lineflg, x1_dispflg, x1_collflg;
__attribute__((weak)) const char *x1_PauseMenuFieldObjectLabel[16];

#define NOTHING(name)                                                                                                  \
    void name(void) {}
#define ZERO(name)                                                                                                     \
    int name(void) {                                                                                                   \
        return 0;                                                                                                      \
    }
NOTHING(x1_HexToStr)
NOTHING(x1_updateWind)
NOTHING(x1_updateLight)
NOTHING(x1_initLight3)
NOTHING(x1_initLight2)
NOTHING(x1_initCursor)
NOTHING(x1_drawRect2)
NOTHING(x1_drawBox2)
/* The battle's systems around the entry sequence. */
NOTHING(x1_sefInitEffect)
NOTHING(x1_MBattleInit)
NOTHING(x1_dataBatDatLoad)
NOTHING(x1_dataPlUnitInit)
NOTHING(x1_thinkNoSet)
NOTHING(x1_mapNoSet)
ZERO(x1_sndMuStop)
NOTHING(x1_thinkProcessExec)
NOTHING(x1_ACT_update)
NOTHING(x1_sefExecEffect)
NOTHING(x1_xglFontDebugPrintf)
NOTHING(x1_ACT_pauseUpdate)
NOTHING(x1_nmlModelSendPauseSignal)
NOTHING(x1_battleRetCodeSet)
ZERO(x1_rnd)
NOTHING(x1_thinkSysInit)
NOTHING(x1_sefDestroyEffect)
NOTHING(x1_MBattleDestroy)
NOTHING(x1_JNT_offSmoothHair)
NOTHING(x1_JNT_onSmoothHair)
NOTHING(x1_xglCullingIgnoreOff)
NOTHING(x1_xglCullingIgnore)
NOTHING(x1_ACT_init)
NOTHING(x1_ACT_initSequence)
NOTHING(x1_ACT_DrawShadowInit)
void x1_xglSoundSendEffect(void *swd, void *sed, int bank) {
    (void)swd;
    (void)sed;
    (void)bank;
}
NOTHING(x1_xglSoundEffectStopBank)
NOTHING(x1_dataCdSyncClear)
NOTHING(x1_battleInit)
NOTHING(x1_sefInitEffectBattle)
NOTHING(x1_eBattleWinInit)
NOTHING(x1_thinkInit)
ZERO(x1_monsSetNoGet)
ZERO(x1_thinkMonsTblNumGet)
ZERO(x1_thinkNoGet)
ZERO(x1_cfEncountGet)
ZERO(x1_cfEventGet)
ZERO(x1_sndSysSePlay)
NOTHING(x1_dataLeaderChk)
NOTHING(x1_dataEnemyMdlChk)
ZERO(x1_dataSndMuLoad)
NOTHING(x1_sndMuTransPlay)
NOTHING(x1_dataXtxLoad)
NOTHING(x1_mapInit)
NOTHING(x1_camInit)
ZERO(x1_camInitExec)
ZERO(x1_camEventExec)
NOTHING(x1_menuStatDispCreate)
ZERO(x1_sefCheckLoad)
NOTHING(x1_dataUnitFileLoad2)
NOTHING(x1_dataSndSeLoad)
NOTHING(x1_dataSndSeLoad2)
NOTHING(x1_sndSeTransPlay)
NOTHING(x1_calcCfEncount)
NOTHING(x1_thinkInitExec)
NOTHING(x1_sdvSaveAmbient)
NOTHING(x1_sefSetupEffect)
NOTHING(x1_sefCreateEffect)
ZERO(x1_battleRetCodeGet)
ZERO(x1_lastUnitGet)
NOTHING(x1_GameDefocusSet)
ZERO(x1_battleAfter)
NOTHING(x1_calcDeadReset)
NOTHING(x1_dataLeaderReload)
NOTHING(x1_calcPara2Org)
NOTHING(x1_resultProcInit)
ZERO(x1_resultProc)
ZERO(x1_monsGainPtrGet)
NOTHING(x1_MBattleExec)
NOTHING(x1_ACT_draw)
NOTHING(x1_GameDrawShadow)
NOTHING(x1_SeisanDisp)
ZERO(x1_calcBattleChk)
ZERO(x1_unitLiveNumGet2)
ZERO(x1_unitPlCreate)
ZERO(x1_unitEnCreate)
ZERO(x1_calcUPGet)
int x1_mapNoGet(void) {
    return 1;
}
/* No unit on either side. */
int x1_unitTblGet(int side, void ***table) {
    static void *none[4];
    (void)side;
    *table = none;
    return 0;
}
/* An empty party and an empty monster set. */
void *x1_plUnitTblGet(void) {
    static short party[3 * 4];
    return party;
}
void *x1_thinkMonsTblGet(int set) {
    static short monsters[4 * 8];
    (void)set;
    return monsters;
}
/* The loads: everything is there at once except the map, which takes LOAD_FRAMES frames. The
 * value is the count of loads under way. */
void x1_dataMapLoad(int map) {
    (void)map;
    map_load_frame = frame_number;
}
int x1_dataCdSync(void) {
    return map_load_frame >= 0 && frame_number < map_load_frame + LOAD_FRAMES;
}
/* The map: drawn from the frame the sequencer asks for it. */
void x1_mapDisp(int map) {
    (void)map;
    if (!battle_drawn)
        unwind_frame = frame_number;
    battle_drawn = 1;
}
/* The battle ends at BATTLE_END_FRAME. */
int x1_battleMain(void) {
    return frame_number < BATTLE_END_FRAME;
}

/* ---- The pictures ---- */

/* The color of the field's block of 8 x 7 pixels (column j, row i): each channel 24 to 120,
 * so that the brightening of the grid stays under 255. */
static void block_color(int j, int i, unsigned char rgb[3]) {
    unsigned int h = (unsigned int)(j * 73856093u) ^ (unsigned int)(i * 19349663u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    rgb[0] = 24 + (h & 0xFF) * 96 / 255;
    rgb[1] = 24 + ((h >> 8) & 0xFF) * 96 / 255;
    rgb[2] = 24 + ((h >> 16) & 0xFF) * 96 / 255;
}

static void make_pictures(void) {
    int x, y;
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            unsigned char *p = &field[(y * W + x) * 4], *b = &battle[(y * W + x) * 4];
            block_color(x / 8, y / 7, p);
            p[3] = 0x80;
            /* The battle: diagonal stripes of blue and orange. */
            if (((x + y) / 24) & 1) {
                b[0] = 30, b[1] = 60, b[2] = 200;
            } else {
                b[0] = 220, b[1] = 140, b[2] = 40;
            }
            b[3] = 0x80;
        }
    }
}

static void draw_field(void) {
    if (field_image == 0) {
        field_image = x1_picture_image(field, W, H);
        zr_image_update(field_image, field);
    }
    x1_picture_draw(field_image, 0, 0, W, H, 0, 0);
}

static void write_picture(const char *name) {
    static unsigned char rgb[W * H * 3];
    char path[256];
    int i;
    for (i = 0; i < W * H; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s", name);
    if (stbi_write_png(path, W, H, 3, rgb, W * 3))
        printf("picture: %s\n", path);
}

static const unsigned char *px_at(int x, int y) {
    return &pixels[(y * W + x) * 4];
}

/* Pixels that differ from a picture by more than the tolerance in a channel. */
static int differ_from(const unsigned char *picture, int tolerance) {
    int i, c, count = 0;
    for (i = 0; i < W * H; i++)
        for (c = 0; c < 3; c++)
            if (abs(pixels[i * 4 + c] - picture[i * 4 + c]) > tolerance) {
                count++;
                break;
            }
    return count;
}

/* ---- The independent evaluation of the grid ---- */

/* A lattice point (column j, row i) at rest, relative to the centre of the screen, and its
 * ring: the lattice is 8 pixels apart from -256 to 256, every inner point pulled by half the
 * distance of its column (rows) or row (columns) from the middle line, toward it in the upper
 * and left halves and away below and right; the ring is the distance to the nearest edge. */
static void lattice(int j, int i, double *x, double *y, int *ring) {
    double dx = 0.0, dy = 0.0;
    if (i != 0 && i != 64)
        dy = (i >= 32 ? -1 : 1) * (abs(j - 32) / 2);
    if (j != 0 && j != 64)
        dx = (j >= 32 ? -1 : 1) * (abs(i - 32) / 2);
    *x = j * 8 - 256 + dx;
    *y = i * 8 - 256 + dy;
    {
        int a = j < 64 - j ? j : 64 - j, b = i < 64 - i ? i : 64 - i;
        *ring = a < b ? a : b;
    }
}

/* The screen position of a lattice point at turn theta: ring n turns by theta * n / 8 about
 * the centre (256, 224), the corner truncated to a whole pixel. */
static void place(int j, int i, double theta, double *sx, double *sy) {
    double x, y, a;
    int n;
    lattice(j, i, &x, &y, &n);
    a = theta * n / 8.0;
    *sx = (int)(256 + (x * cos(a) - y * sin(a)));
    *sy = (int)(224 + (x * sin(a) + y * cos(a)));
}

/* The turn after k frames of the effect: one step a frame, a whole turn taken off past 2 pi. */
static double turn_at(int k) {
    double theta = 0.0;
    int f;
    for (f = 0; f < k; f++) {
        theta = (float)(theta + 0.032724924f);
        if (theta > 6.2831855f)
            theta = (float)(theta - 6.2831855f);
    }
    return theta;
}

/*
 * The frame k steps into the effect, drawn here: black (the clear under the fade, whose life
 * is 0 while the map loads), then every cell in the order of the grid, rows first, as two
 * triangles of a strip with its 8 x 7 block of the field brightened by (128 + 4k) / 128, at
 * most 0xF8 / 128. The texture is sampled at the nearest texel.
 */
static unsigned char reference[W * H * 3];

static void edge_setup(double ax, double ay, double bx, double by, double px, double py, double *out) {
    *out = (bx - ax) * (py - ay) - (by - ay) * (px - ax);
}

static void raster_triangle(const double v[3][4], double scale) {
    double area, minx, maxx, miny, maxy;
    int x, y, c;
    edge_setup(v[0][0], v[0][1], v[1][0], v[1][1], v[2][0], v[2][1], &area);
    if (fabs(area) < 1e-9)
        return;
    minx = fmin(v[0][0], fmin(v[1][0], v[2][0]));
    maxx = fmax(v[0][0], fmax(v[1][0], v[2][0]));
    miny = fmin(v[0][1], fmin(v[1][1], v[2][1]));
    maxy = fmax(v[0][1], fmax(v[1][1], v[2][1]));
    for (y = (int)fmax(0, floor(miny)); y <= (int)fmin(H - 1, ceil(maxy)); y++) {
        for (x = (int)fmax(0, floor(minx)); x <= (int)fmin(W - 1, ceil(maxx)); x++) {
            double px = x + 0.5, py = y + 0.5, w0, w1, w2, u, t;
            int tu, tv;
            edge_setup(v[1][0], v[1][1], v[2][0], v[2][1], px, py, &w0);
            edge_setup(v[2][0], v[2][1], v[0][0], v[0][1], px, py, &w1);
            edge_setup(v[0][0], v[0][1], v[1][0], v[1][1], px, py, &w2);
            w0 /= area;
            w1 /= area;
            w2 /= area;
            if (w0 < 0 || w1 < 0 || w2 < 0)
                continue;
            u = w0 * v[0][2] + w1 * v[1][2] + w2 * v[2][2];
            t = w0 * v[0][3] + w1 * v[1][3] + w2 * v[2][3];
            tu = (int)fmin(W - 1, fmax(0, floor(u)));
            tv = (int)fmin(H - 1, fmax(0, floor(t)));
            for (c = 0; c < 3; c++)
                reference[(y * W + x) * 3 + c] = (unsigned char)fmin(255.0, field[(tv * W + tu) * 4 + c] * scale);
        }
    }
}

static void render_reference(double theta, double scale) {
    int i, j, l;
    memset(reference, 0, sizeof(reference));
    for (i = 0; i < 64; i++) {
        for (j = 0; j < 64; j++) {
            double q[4][4], tri[3][4];
            for (l = 0; l < 4; l++) {
                int a = l & 1, b = l >> 1;
                place(j + a, i + b, theta, &q[l][0], &q[l][1]);
                q[l][2] = j * 8 + a * 8;
                q[l][3] = i * 7 + b * 7;
            }
            memcpy(tri[0], q[0], sizeof(tri[0]));
            memcpy(tri[1], q[1], sizeof(tri[1]));
            memcpy(tri[2], q[2], sizeof(tri[2]));
            raster_triangle(tri, scale);
            memcpy(tri[0], q[1], sizeof(tri[0]));
            memcpy(tri[1], q[2], sizeof(tri[1]));
            memcpy(tri[2], q[3], sizeof(tri[2]));
            raster_triangle(tri, scale);
        }
    }
}

/* The share of the inner pixels of the frame read back whose color lies within the colors of
 * the reference within two pixels around it, widened by a tolerance: the frame differs from
 * the plain grid by the filtering between blocks and by encEffAppend, which mixes the
 * picture with itself one pixel off on each side, by the picture's alpha. */
static int reach = 2;
static double agreement(void) {
    int x, y, c, good = 0, total = 0;
    for (y = 3; y < H - 3; y++) {
        for (x = 3; x < W - 3; x++) {
            int ok = 1;
            for (c = 0; c < 3; c++) {
                int lo = 255, hi = 0, dx, dy, value = px_at(x, y)[c];
                for (dy = -reach; dy <= reach; dy++)
                    for (dx = -reach; dx <= reach; dx++) {
                        int r = reference[((y + dy) * W + x + dx) * 3 + c];
                        lo = r < lo ? r : lo;
                        hi = r > hi ? r : hi;
                    }
                if (value < lo - 8 || value > hi + 8)
                    ok = 0;
            }
            good += ok;
            total++;
        }
    }
    return (double)good / total;
}

/*
 * The frame read back, k steps into the effect, against the grid drawn here, and against the
 * same grid at rest, which must agree much less once the grid has turned.
 */
static void check_grid(int k, const char *label) {
    double theta = turn_at(k), scale = fmin(128 + 4 * k, 0xF8) / 128.0, turned, still;
    char name[80];
    static unsigned char saved[W * H * 4];

    render_reference(theta, scale);
    turned = agreement();
    memcpy(saved, pixels, sizeof(saved));
    memcpy(pixels, saved, sizeof(saved));
    {
        /* Write the reference for a look. */
        int i;
        for (i = 0; i < W * H; i++) {
            pixels[i * 4] = reference[i * 3];
            pixels[i * 4 + 1] = reference[i * 3 + 1];
            pixels[i * 4 + 2] = reference[i * 3 + 2];
        }
        snprintf(name, sizeof(name), "ref-%s", label);
        write_picture(name);
        memcpy(pixels, saved, sizeof(saved));
    }
    render_reference(0.0, scale);
    still = agreement();
    printf("%s: turn %.3f, brightness %.3f: %.1f%% of the pixels agree with the grid computed here, %.1f%% with "
           "the grid at rest\n",
           label, theta, scale, turned * 100.0, still * 100.0);
    CHECK(turned >= 0.94);
    if (k >= 6)
        CHECK(still < turned - 0.2);
}

/* ---- The frames ---- */

/* Called by battleProc once a frame after its draws, before the frame is handed over: the
 * target holds the frame before, the last finished one. */
static int effect_start_frame = -1;
static int first_battle_frame = -1;
void x1_GameSnapShotCheck(void) {
    int done = frame_number - 1;
    char name[64];

    frame_number++;
    if (done < 1 || done >= MAX_FRAMES)
        return;
    CHECK(zr_target_read(context, 0, 0, W, H, pixels) == 0);
    frames_seen[done] = 1;
    if (done == 1) {
        int count = differ_from(field, 2);
        write_picture("01-first-frame.png");
        /* The defocus that entryPhase00 starts (preset 1 at strength 0) draws the picture over
         * itself in this frame: it may only touch the edges of the blocks, where a filtered
         * copy mixes two blocks. */
        {
            int x, y, inside = 0;
            for (y = 0; y < H; y++)
                for (x = 0; x < W; x++) {
                    const unsigned char *p = px_at(x, y), *f = &field[(y * W + x) * 4];
                    int edge = x % 8 == 0 || x % 8 == 7 || y % 7 == 0 || y % 7 == 6;
                    if (!edge && (abs(p[0] - f[0]) > 2 || abs(p[1] - f[1]) > 2 || abs(p[2] - f[2]) > 2))
                        inside++;
                }
            printf("frame 1: %d pixels differ from the field, %d of them inside a block\n", count, inside);
            CHECK(inside == 0);
        }
        effect_start_frame = 2;
    }
    if (done == 2 || done == 6 || done == 12 || done == 30 || done == 60 || done == 90) {
        int k = done - effect_start_frame + 1; /* steps of the turn taken */
        snprintf(name, sizeof(name), "02-turn-%03d.png", done);
        write_picture(name);
        check_grid(k, name);
    }
    if (unwind_frame > 0 && (done == unwind_frame + 10 || done == unwind_frame + 40 || done == unwind_frame + 70)) {
        snprintf(name, sizeof(name), "03-back-%03d.png", done);
        write_picture(name);
    }
    /* The first frame that is the battle picture alone. */
    if (unwind_frame > 0 && done > unwind_frame && first_battle_frame < 0 && differ_from(battle, 2) == 0) {
        first_battle_frame = done;
        write_picture("04-battle.png");
    }
    if (done == BATTLE_END_FRAME - 5) {
        int count = differ_from(battle, 2);
        printf("frame %d: %d pixels differ from the battle picture\n", done, count);
        CHECK(count == 0);
    }
    if (done == BATTLE_END_FRAME + 12 || done == BATTLE_END_FRAME + 24) {
        snprintf(name, sizeof(name), "05-fade-out-%03d.png", done);
        write_picture(name);
    }
}

static int last_frame;

/* The control thread. Each x1_xglSleep is one turn of the render thread, so one frame. */
void x1_ControlEntry(void *argument) {
    int i, count;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglRenderDispOn();
    /* The field keeps its picture from frame to frame and clears the depth only. */
    x1_xglRenderClearDepth();
    x1_xglSleep();
    make_pictures();
    for (i = 0; i < 3; i++) {
        draw_field();
        x1_xglSleep();
    }
    CHECK(zr_target_read(context, 0, 0, W, H, pixels) == 0);
    write_picture("00-field.png");
    CHECK(differ_from(field, 2) == 0);

    frame_number = 1;
    x1_battleProc();
    last_frame = frame_number - 1;
    printf("battleProc ran %d frames; the map came at frame %d, the battle was drawn from frame %d\n", last_frame,
           map_load_frame + LOAD_FRAMES, unwind_frame);

    /* The end of the effect: the turn runs back one step a frame from where it was when the
     * map came, starting in that frame. The frame whose step reaches zero still draws the
     * grid at rest and starts a count of four: the grid is drawn in three more frames and
     * the task ends in the update of the fourth, which shows the battle alone. */
    CHECK(unwind_frame > 0);
    {
        /* The frame that asks for the map runs the turn back already. */
        double theta = turn_at(unwind_frame - effect_start_frame);
        int steps = 0, expected;
        while (theta > 0.0) {
            theta = (float)(theta - 0.032724924f);
            steps++;
        }
        expected = unwind_frame + steps - 1 + 4;
        printf("the effect turned back in %d frames; the battle is alone from frame %d (computed %d)\n", steps,
               first_battle_frame, expected);
        CHECK(first_battle_frame == expected);
    }
    x1_xglSleep();
    CHECK(zr_target_read(context, 0, 0, W, H, pixels) == 0);
    write_picture("06-after-battle.png");
    count = 0;
    for (i = 0; i < W * H; i++)
        count += pixels[i * 4] > 8 || pixels[i * 4 + 1] > 8 || pixels[i * 4 + 2] > 8;
    printf("after the battle: %d pixels not black, %d differ from the battle picture\n", count,
           differ_from(battle, 2));
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);
    zrt_coop_request_exit(0);
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);

    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
