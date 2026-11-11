/* The battle interface of ov01/menu.c against the converted data: the status panels of the
 * party, the ATB window with its event ring and map, the key guide, the stock faces, the
 * command menu with its cursor moved by the pad, the target line and the action cursor.
 *
 * Two party members (Shion, unit 3, and KOS-MOS, unit 2) and one enemy (unit 33) get unit
 * records filled from data\yamamoto\batdat.bin: the 0x34-byte unit record of each id is
 * copied to the head of the unit's parameter record, as dataUnitInitSet does, and the
 * technique, weapon and ether getters return the records of the file at the places the
 * documentation gives (documentation/formats/game-tables.md, "Battle data"). Files of OV01
 * that do not build yet (calc.c, battle_init.c, data_unit_org_get.c, gr_gp_init.c, snd.c)
 * are stand-ins below. The objects are real objects of obj.c, made by menu.c's own entry
 * points, run by objExec and drawn by objExec2.
 *
 * Each frame draws a uniform background, runs the objects and hands the frame to the render
 * services. The finished frame is read back and checked where each part is placed.
 *
 * The status sheet data\yamamoto\stat\stat.xtx has no window in today's render pack that the
 * interface reads (it samples 8-bit indices through seven palettes). The first pass draws
 * with the render pack as it is and checks that the parts of the menu sheet are there. The
 * second pass stands in for the missing windows with pictures that the converter's own tool
 * reads from the same set (zconv texture), so that the placement of every part can be
 * checked and looked at. Pictures are written to PICTURE_FOLDER. Exit code 77 means that
 * the packs or a graphics device are not there. */
#include "shared.h"
#include "main/xgl_pad.h"
extern XglPadRecord x1_PadData[2];
/* obj.c (its declarations are private to it). */
void x1_objInit(void);
void x1_objExec(void);
void x1_objExec2(void);
ObjectTask *x1_objEntry2(void *schedulerCallback, void (*callback)(ObjectTask *task));
void x1_objStdInit(ObjectTask *task);
#include "ov01/actor.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/data_eth_name_get.h"
#include "ov01/menu.h"
#include "x1_battle_ui.h"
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
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_STATIC
#include "stb_image.h"

#include <stdlib.h>
#include <sys/stat.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define ZCONV "/home/pc/project-zohar/build/dev/tools/zconv"
#define PICTURE_FOLDER "/tmp/claude-1000/battle-menu-check"
#define WINDOW_FOLDER PICTURE_FOLDER "/windows"
#define W ZR_GAME_WIDTH
#define H ZR_GAME_HEIGHT

#define BATDAT_PATH "data\\yamamoto\\batdat.bin"
#define BATDAT_SIZE 0xE0D0
#define BATDAT_UNIT_INIT 0x50
#define BATDAT_UNIT_RECORD 0x34
#define BATDAT_TECHNIQUE 0x2618
#define BATDAT_WEAPON 0x92A8
#define BATDAT_ETHER 0xA108

#define UNIT_SHION 3
#define UNIT_KOSMOS 2
#define UNIT_ENEMY 33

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
static unsigned char pixels[W * H * 4];
static unsigned char background[W * H * 4];
static ZrImage *background_image;
static int frame_count;
/* The background: a dark blue grey, the same everywhere. */
static const unsigned char bg_color[3] = {24, 32, 56};

/* ---- Battle data: the file and the units ---- */
static unsigned char batdat[BATDAT_SIZE];

static CalcUnitParam params[3];
static BattleWork works[3];
static BattleUnit units[3];
static BattleUnit *partyTable[3];
static BattleUnit *enemyTable[1];
#define SHION (&units[0])
#define KOSMOS (&units[1])
#define ENEMY (&units[2])

/* The action stock as battle_init.c keeps it (ActStock). */
static struct {
    BattleUnit *stock[4];
    BattleUnit *boost[2];
    int max;
    int pickCursor;
    BattleUnit *lastPicked;
    int pickSource;
} actStock;

static ManWork manWork;

/* ---- Stand-ins for the other files of OV01: the test's own definitions, which replace the
 * real ones (the test is linked first with multiple definitions allowed) ---- */
#define STAND_IN

/* data_unit_org_get.c: the getters of batdat.bin return record id - 1 of their section, with
 * the definitions' types. */
STAND_IN struct TecRecord *x1_dataTecGet(int id) {
    return id > 0 ? (struct TecRecord *)&batdat[BATDAT_TECHNIQUE + 0x18 * (id - 1)] : 0;
}
STAND_IN struct WpnRecord *x1_dataWpnGet(int id) {
    return id > 0 ? (struct WpnRecord *)&batdat[BATDAT_WEAPON + 0x20 * (id - 1)] : 0;
}
STAND_IN struct EthRecord *x1_dataEthGet(int id) {
    return id > 0 ? (struct EthRecord *)&batdat[BATDAT_ETHER + 0x0C * (id - 1)] : 0;
}
/* The bases of the status sheets' windows and palettes in texture memory: the original's
 * xtxAdr table, which data_unit_org_get.c does not hold yet. */
STAND_IN unsigned short x1_dataXtxAdrGet(int index) {
    static const unsigned short xtxAdr[0x13] = {0x3800, 0x3AE0, 0x3908, 0x3AE4, 0x38C0, 0x3AF4, 0x38D0,
                                                0x3AE4, 0x3840, 0x3AF0, 0x3AD4, 0x3880, 0x3AD0, 0x3800,
                                                0x3840, 0x3800, 0x3820, 0x3840, 0x3828};
    return index >= 0 && index < 0x13 ? xtxAdr[index] : 0;
}
static unsigned char sheetBuffers[3][64];
STAND_IN void *x1_dataXtxFileAdrGet(int index) {
    return index >= 0 && index < 3 ? sheetBuffers[index] : 0;
}
STAND_IN char x1_unitOrgDataYamamotoStatStatXtxText[32] = "data\\yamamoto\\stat\\stat.xtx";
STAND_IN char x1_unitOrgDataYamamotoStatManuXtxText[32] = "data\\yamamoto\\stat\\manu.xtx";
/* The pad of the battle: dataPadRead with the original's body (pad mode 0). */
STAND_IN int x1_dataPadRead(int padNo) {
    switch (padNo) {
    case 0: return x1_PadData[0].directions;
    case 1: return x1_PadData[0].direction_pressed;
    case 2: return x1_PadData[0].direction_repeated;
    }
    return 0;
}
/* Map positions of the formation: x and z of each position id, as a fixture. */
STAND_IN void *x1_dataPosTblGet(int id) {
    static float positions[4][8] = {
        {0.0f, 0.0f, 0.0f, 1.0f}, {2.0f, 0.0f, -2.0f, 1.0f}, {2.0f, 0.0f, 2.0f, 1.0f}, {-3.0f, 0.0f, 0.0f, 1.0f}};
    if (id < 0)
        id = -id;
    return positions[id & 3];
}
/* The inventory: one item of id 1. This one replaces the game's (main/data.c), so it is not weak. */
int x1_dataItmBoxChk(int id) {
    return id == 1;
}
STAND_IN int x1_MenuScenarioNoGet(void) {
    return 0;
}

/* calc.c */
STAND_IN CalcUnitParam *x1_calcUPGet(BattleUnit *unit) {
    return unit->work->up;
}
STAND_IN int x1_calcStatGet(BattleUnit *unit, int category, int mask) {
    (void)unit, (void)category, (void)mask;
    return 0;
}
STAND_IN int x1_calcStatGetNorm(BattleUnit *unit, int category, int mask) {
    (void)unit, (void)category, (void)mask;
    return 0;
}
STAND_IN int x1_calcDblActChk(BattleUnit *unit) {
    (void)unit;
    return 0;
}
STAND_IN int x1_calcTakeEpGet(BattleUnit *unit, int tecId) {
    (void)unit, (void)tecId;
    return 4;
}
STAND_IN int x1_calcEthEnableChk(BattleUnit *unit, int id) {
    (void)unit, (void)id;
    return 1;
}
STAND_IN int x1_calcItmEnableChk(BattleUnit *unit, int id) {
    (void)unit, (void)id;
    return 1;
}
STAND_IN int x1_calcBoostChk(BattleUnit *unit, int mode) {
    (void)unit, (void)mode;
    return 0;
}
STAND_IN int x1_calcLineChk(BattleUnit *unit) {
    (void)unit;
    return 1;
}
STAND_IN int x1_calcSkillEquChkAll(int skillId) {
    (void)skillId;
    return 1;
}
STAND_IN int x1_calcIdol2Chk(BattleUnit *unit) {
    (void)unit;
    return 0;
}
STAND_IN int x1_calcTuigekiChk(BattleUnit *unit) {
    (void)unit;
    return 1;
}
/* The spline of the command menu's lines: the stand-in gives the last control point at once,
 * the place the original's animation ends at. */
static Vector4 splineEnd;
STAND_IN void x1_calcSplineInit(CalcSpline *spline, Vector4 *points, int count, int duration) {
    (void)spline, (void)duration;
    splineEnd = points[count - 1];
}
STAND_IN int x1_calcSpline(CalcSpline *spline, Vector4 *out, int mode) {
    (void)spline, (void)mode;
    *out = splineEnd;
    return 0;
}
STAND_IN int x1_rnd(int max) {
    return max > 1 ? 1 : 0;
}

/* battle_init.c */
STAND_IN ManWork *x1_manWorkGet(void) {
    return &manWork;
}
STAND_IN BattleUnit **x1_actStockGet(void) {
    return actStock.stock;
}
STAND_IN int x1_unitTblGet(int side, BattleUnit ***table) {
    if (side == 0) {
        *table = partyTable;
        return 3;
    }
    *table = enemyTable;
    return 1;
}
STAND_IN BattleUnit *x1_actUnitGet(void) {
    return SHION;
}
STAND_IN BattleUnit *x1_tgtUnitGet(void) {
    return ENEMY;
}
STAND_IN int x1_curSelGrpGet(void) {
    return 1;
}
STAND_IN int x1_curPosProcInit(BattleUnit *unit, int mode) {
    (void)unit, (void)mode;
    return 1;
}
STAND_IN int x1_cfEventGet(void) {
    return 0;
}
STAND_IN int x1_menuChk(void) {
    return 0;
}
STAND_IN int x1_battleCtrlHelpGet(void) {
    return 0;
}
STAND_IN int x1_keyCmdChk(BattleUnit *unit, BattleUnit *target, int key) {
    (void)unit, (void)target;
    return key == 2 ? 1 : 0;
}
STAND_IN int x1_keyCmd2wno(BattleUnit *unit, int key) {
    (void)unit, (void)key;
    return -1;
}
STAND_IN int x1_keyCmd2tid(BattleUnit *unit, int key) {
    (void)unit;
    return key == 28 ? 0 : key;
}
STAND_IN int x1_frameCntGet(void) {
    return frame_count;
}

/* gr_gp_init.c: the rotation of the rings and the projection of the action cursor. */
STAND_IN void x1_grRotMatrix(float dst[4][4], float src[4][4], float *rot) {
    float r[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    float cx = cosf(rot[0]), sx = sinf(rot[0]), cz = cosf(rot[2]), sz = sinf(rot[2]);
    float out[4][4];
    int i, j, k;

    /* Rows are the images of the axes (xglVectorMulMat sums x * row 0 + y * row 1 + ...). */
    r[0][0] = cz;
    r[0][1] = sz * 1.0f;
    r[1][0] = -sz * cx;
    r[1][1] = cz * cx;
    r[1][2] = sx;
    r[2][0] = sz * sx;
    r[2][1] = -cz * sx;
    r[2][2] = cx;
    for (i = 0; i < 4; i++)
        for (j = 0; j < 4; j++) {
            out[i][j] = 0;
            for (k = 0; k < 4; k++)
                out[i][j] += r[i][k] * src[k][j];
        }
    memcpy(dst, out, sizeof(out));
}
/* The stock faces' places beside the ATB window (gr_gp_init.c's table). */
STAND_IN struct {
    int x, z;
} x1_stockPosTbl[5] = {{16, 60}, {41, 60}, {66, 60}, {91, 60}, {-76, 70}};
#define CURSOR_SCREEN_X 200
#define CURSOR_SCREEN_Y 240
STAND_IN int x1_grBBCalc(ObjectTask *task, int *x, int *y) {
    (void)task;
    *x = CURSOR_SCREEN_X;
    *y = CURSOR_SCREEN_Y;
    return 1;
}
STAND_IN void x1_sefGetNullPosition(Vector4 *position, void *actor, int part, int flag) {
    (void)actor, (void)part, (void)flag;
    position->x = position->y = position->z = 0.0f;
    position->w = 1.0f;
}

/* snd.c: the system sounds the menu plays. */
static int sounds[16];
static int sound_count;
STAND_IN int x1_sndSysSePlay(int id) {
    if (sound_count < 16)
        sounds[sound_count++] = id;
    return 0;
}

/* e_battle_win_open.c: the ether, item and status name windows are not opened here. */
STAND_IN void x1_eBattleWinOpen(void *window) {
    (void)window;
}
STAND_IN void x1_eBattleWinClose(void *window) {
    (void)window;
}
STAND_IN void x1_eBattleWinMain(void *window) {
    (void)window;
}
STAND_IN void x1_eBattleWinOpen2(void *params) {
    (void)params;
}
STAND_IN void x1_eBattleWinMain2(void) {}

/* Names the main library refers to from files that are being ported. */
STAND_IN void x1_Logo(void) {}
STAND_IN unsigned char UmnDataBaseStateData[4096];
STAND_IN unsigned char x1_ItemBoxTbl[4096];
STAND_IN unsigned char x1_EvtItemTbl[4096];
STAND_IN unsigned char x1_PauseMenuFieldObjectLabel[64];
STAND_IN int x1_lineflg, x1_dispflg, x1_printflg, x1_collflg;
STAND_IN void x1_HexToStr(void) {}
STAND_IN void x1_updateWind(void) {}
STAND_IN void x1_updateLight(void) {}
STAND_IN void x1_initLight2(void) {}
STAND_IN void x1_initLight3(void) {}
STAND_IN void x1_initCursor(void) {}
STAND_IN void x1_drawRect2(void) {}
STAND_IN void x1_drawBox2(void) {}

/* ---- The windows the render pack does not have ---- */

/* The glue's own lookup, built under this name for the test (see the build line). */
ZrImage *x1_battle_ui_texture_at_real(const void *buffer, unsigned int base_block, unsigned int buffer_width,
                                      unsigned int pixel_format, unsigned int palette_block, int *left, int *top,
                                      int *width, int *height);

static int substitute;
static int substitutes_made;
typedef struct Substitute {
    char path[64];
    unsigned int base, palette;
    ZrImage *image;
    int width, height;
} Substitute;
static Substitute substitutes[16];
static int substitute_count;

/* A window of a set as the converter's tool reads it: 1024 by 256 texels of 8-bit indices,
 * with the alpha brought back to the original's scale. */
static ZrImage *substitute_window(const char *path, unsigned int base, unsigned int palette, int *width, int *height) {
    char command[512], file[256];
    unsigned char *rgba;
    int w, h, n, i;
    Substitute *entry;

    for (i = 0; i < substitute_count; i++)
        if (substitutes[i].base == base && substitutes[i].palette == palette && !strcmp(substitutes[i].path, path)) {
            *width = substitutes[i].width;
            *height = substitutes[i].height;
            return substitutes[i].image;
        }
    if (substitute_count == 16)
        return 0;
    mkdir(PICTURE_FOLDER, 0755);
    mkdir(WINDOW_FOLDER, 0755);
    snprintf(file, sizeof(file), WINDOW_FOLDER "/%s-%03x-%03x.png", strstr(path, "stat.xtx") ? "stat" : "manu", base,
             palette);
    snprintf(command, sizeof(command),
             "'" ZCONV "' texture '" MAIN_PACK "' '%s' '%s' --psm 8 --tbp %u --tbw 16 --w 1024 --h 256 --cbp %u", path,
             file, base, palette);
    if (system(command) != 0)
        return 0;
    rgba = stbi_load(file, &w, &h, &n, 4);
    if (!rgba)
        return 0;
    for (i = 0; i < w * h; i++) {
        int a = (rgba[i * 4 + 3] * 128 + 127) / 255;
        rgba[i * 4 + 3] = (unsigned char)a;
    }
    entry = &substitutes[substitute_count++];
    snprintf(entry->path, sizeof(entry->path), "%s", path);
    entry->base = base;
    entry->palette = palette;
    entry->width = w;
    entry->height = h;
    entry->image = zr_image_create(context, w, h);
    zr_image_update(entry->image, rgba);
    stbi_image_free(rgba);
    substitutes_made++;
    *width = w;
    *height = h;
    return entry->image;
}

ZrImage *x1_battle_ui_texture_at(const void *buffer, unsigned int base_block, unsigned int buffer_width,
                                 unsigned int pixel_format, unsigned int palette_block, int *left, int *top, int *width,
                                 int *height) {
    ZrImage *image = x1_battle_ui_texture_at_real(buffer, base_block, buffer_width, pixel_format, palette_block, left,
                                                  top, width, height);
    const char *path = x1_picture_set_path(buffer);

    if (image || !substitute || !path)
        return image;
    *left = *top = 0;
    return substitute_window(path, base_block, palette_block, width, height);
}

/* ---- Frames and pixels ---- */
static const unsigned char *px_at(int x, int y) {
    return &pixels[(y * W + x) * 4];
}

static int is_background(int x, int y) {
    const unsigned char *p = px_at(x, y);
    return abs(p[0] - bg_color[0]) <= 2 && abs(p[1] - bg_color[1]) <= 2 && abs(p[2] - bg_color[2]) <= 2;
}

/* Pixels of a rectangle that differ from the background. */
static int changed(int x0, int y0, int x1, int y1) {
    int x, y, count = 0;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            if (x >= 0 && y >= 0 && x < W && y < H)
                count += !is_background(x, y);
    return count;
}

/* The smallest rectangle that holds every changed pixel inside a search rectangle. */
static int changed_box(int x0, int y0, int x1, int y1, int box[4]) {
    int x, y, found = 0;
    box[0] = x1, box[1] = y1, box[2] = x0, box[3] = y0;
    for (y = y0; y < y1; y++)
        for (x = x0; x < x1; x++)
            if (!is_background(x, y)) {
                found = 1;
                if (x < box[0])
                    box[0] = x;
                if (y < box[1])
                    box[1] = y;
                if (x + 1 > box[2])
                    box[2] = x + 1;
                if (y + 1 > box[3])
                    box[3] = y + 1;
            }
    return found;
}

static int same_rect(int ax, int ay, int bx, int by, int w, int h) {
    int x, y;
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++)
            if (memcmp(px_at(ax + x, ay + y), px_at(bx + x, by + y), 3) != 0)
                return 0;
    return 1;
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

static ObjectTask *cursorTask;

/* One frame: the background, the objects' updates and draws, the extra draws, the hand-over. */
static void step(void (*extra)(void)) {
    if (!background_image) {
        int i;
        for (i = 0; i < W * H; i++) {
            memcpy(&background[i * 4], bg_color, 3);
            background[i * 4 + 3] = 0x80;
        }
        background_image = x1_picture_image(background, W, H);
        zr_image_update(background_image, background);
    }
    x1_picture_draw(background_image, 0, 0, W, H, 0, 0);
    x1_objExec();
    x1_objExec2();
    if (extra)
        extra();
    x1_frame_flip();
    frame_count++;
    x1_PadData[0].direction_pressed = 0;
}

static void read_frame(void) {
    CHECK(zr_target_read(context, 0, 0, W, H, pixels) == 0);
}

/* The target's name and the action cursor over Shion, as battle_init.c draws them. */
static void draw_target(void) {
    x1_monsNameDisp(0, ENEMY, 300, 120, 1);
    x1_menuActCurPut(0, cursorTask, SHION, 0);
}

/* ---- Set-up ---- */
static int load_batdat(void) {
    ZfsFile *file = zfs_open(x1_files_system(), BATDAT_PATH);
    int ok;

    if (!file)
        return 0;
    ok = zfs_size(file) == BATDAT_SIZE && zfs_read(file, 0, batdat, BATDAT_SIZE) == 0;
    zfs_close(file);
    return ok;
}

static void make_unit(int slot, int id, unsigned int flags) {
    CalcUnitParam *up = &params[slot];

    memset(up, 0, sizeof(*up));
    memcpy(up, &batdat[BATDAT_UNIT_INIT + BATDAT_UNIT_RECORD * (id - 1)], BATDAT_UNIT_RECORD);
    up->charaId = (short)id;
    up->currentHp = up->maxHp;
    up->currentEp = up->maxEp;
    works[slot].up = up;
    works[slot].flags = flags;
    units[slot].work = &works[slot];
}

/* The part of the status panel of party member `slot`: the panel's x is 172 per slot, its
 * place in the code is x - 8 and the panel's top is z = 16 once it has moved in. */
#define PANEL_X(slot) ((slot) * 172 - 8)
#define PANEL_Z 16

static void check_panels(int with_stat_sheet) {
    int slot, box[4];

    for (slot = 0; slot < 2; slot++) {
        int x = PANEL_X(slot), z = PANEL_Z;
        int bar_length = params[slot].bpGauge;
        int count;

        if (with_stat_sheet) {
            /* The face: 40 by 80 at (x + 16, z - 8), opaque. */
            CHECK(changed(x + 0x10, z - 8, x + 0x10 + 0x28, z - 8 + 0x50) > 40 * 80 * 9 / 10);
            /* The four labels (HP, EP, AP, ...) at x + 48, 18 by 12 each. */
            count = changed(x + 0x30, z, x + 0x30 + 0x12, z + 0x3E);
            printf("panel %d: labels %d pixels\n", slot, count);
            CHECK(count > 100);
            /* HP: four digits of 12 by 16 at x + 66, the slash at x + 118, the maximum after it. */
            count = changed(x + 0x42, z, x + 0x42 + 48, z + 16);
            printf("panel %d: hp digits %d pixels\n", slot, count);
            CHECK(count > 60);
            CHECK(changed(x + 0x7E, z + 2, x + 0x7E + 40, z + 15) > 40);
            /* EP: two digits at x + 90, z + 17. */
            CHECK(changed(x + 0x5A, z + 0x11, x + 0x5A + 24, z + 0x11 + 16) > 20);
            /* AP: six cells of 24 by 16 at 16-pixel steps from x + 66, z + 34. */
            count = changed(x + 0x42, z + 0x22, x + 0x42 + 5 * 16 + 24, z + 0x22 + 16);
            printf("panel %d: ap bar %d pixels\n", slot, count);
            CHECK(count > 300);
            CHECK(changed_box(x + 0x30, z + 0x20, x + 0x42 + 5 * 16 + 40, z + 0x22 + 20, box));
        }
        /* The boost bar: pink (255, 32, 128), 4 pixels high at (x + 73, z + 54), as long as the
         * unit's boost gauge. */
        if (bar_length > 0) {
            const unsigned char *p = px_at(x + 0x49 + bar_length / 2, z + 0x37);
            CHECK(p[0] == 255 && p[1] == 32 && p[2] == 128);
            CHECK(changed_box(x + 0x49 - 1, z + 0x34, x + 0x49 + bar_length + 2, z + 0x3C, box));
            printf("panel %d: boost bar %d..%d x %d..%d (expected %d..%d x %d..%d)\n", slot, box[0], box[2], box[1],
                   box[3], x + 0x49, x + 0x49 + bar_length, z + 0x36, z + 0x3A);
        }
    }
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;
    FILE *probe;
    int box[4], i, count;

    zrt_float_mode_enter();
    zlog_add_console_sink();
    probe = fopen(MAIN_PACK, "rb");
    if (probe)
        fclose(probe);
    if (!probe || !(probe = fopen(RENDER_PACK, "rb"))) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    fclose(probe);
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
    x1_frame_set_clear(1, 1, 0x80000000u);
    CHECK(load_batdat());

    /* The party and the enemy. Both party members are present (bit 0x1) and show the key
     * guide (bit 0x8); the enemy has the enemy bit. */
    make_unit(0, UNIT_SHION, 0x1 | 0x8);
    make_unit(1, UNIT_KOSMOS, 0x1 | 0x8);
    make_unit(2, UNIT_ENEMY, 0x1 | ACTOR_FLAG_ENEMY);
    printf("units: Shion HP %d EP %d, KOS-MOS HP %d EP %d, enemy %d HP %d\n", params[0].maxHp, params[0].maxEp,
           params[1].maxHp, params[1].maxEp, UNIT_ENEMY, params[2].maxHp);
    CHECK(params[0].maxHp > 0 && params[1].maxHp > 0 && params[2].maxHp > 0);
    params[0].currentHp = params[0].maxHp - 37;
    params[0].dblActKind = 4; /* AP */
    params[0].bpGauge = 20;
    params[0].bcValue = 1;
    params[0].etherId[0] = 1;
    params[1].dblActKind = 2;
    params[1].bpGauge = 40;
    params[0].posId = 1;
    params[1].posId = 2;
    params[2].posId = 3;
    partyTable[0] = SHION;
    partyTable[1] = KOSMOS;
    partyTable[2] = 0;
    enemyTable[0] = ENEMY;
    actStock.stock[0] = SHION;
    actStock.stock[1] = KOSMOS;
    actStock.max = 2;
    manWork.unitTask = SHION;
    manWork.controlPhase = 0;

    /* The interface, made by its own entry points. */
    x1_objInit();
    x1_menuInitBat();
    x1_menuStatDispCreate();
    x1_menuStockStart();
    cursorTask = x1_objEntry2(0, 0);
    CHECK(cursorTask != 0);
    if (cursorTask)
        x1_objStdInit(cursorTask);

    /* ---- Pass 1: the render pack as it is ---- */
    for (i = 0; i < 120; i++)
        step(0);
    read_frame();
    write_picture("01-hud-render-pack.png");
    /* The render pack has the status sheet's windows: the face is drawn. */
    CHECK(changed(PANEL_X(0) + 0x10, PANEL_Z - 8, PANEL_X(0) + 0x38, PANEL_Z + 0x48) > 0);
    check_panels(0);

    x1_menuOpenBat(SHION);
    CHECK(x1_menuOpenChkBat());
    for (i = 0; i < 6; i++)
        step(0);
    read_frame();
    write_picture("02-menu-render-pack.png");
    /* The command menu from the menu sheet, which the pack has: five lines of 142 by 32 from
     * (8, 292), each line further right and down by its table offset. */
    for (i = 0; i < 5; i++) {
        int lx = 8 + i * 4, ly = 292 + i * 28;
        count = changed(lx, ly, lx + 0x8E, ly + 0x20);
        printf("menu line %d: %d pixels\n", i, count);
        CHECK(count > 0x8E * 0x20 / 5);
    }
    CHECK(changed_box(0, 280, 200, H, box));
    printf("menu box %d..%d x %d..%d\n", box[0], box[2], box[1], box[3]);
    /* The labels of the status sheet are drawn beside the lines, so only the left, top and
     * bottom edges are the menu's own. */
    CHECK(box[0] >= 8 && box[0] <= 10 && box[1] >= 292 && box[1] <= 294 && box[3] <= 292 + 112 + 0x20 + 1);
    x1_menuCloseBat();

    /* ---- Pass 2: the missing windows stood in for ---- */
    substitute = 1;
    for (i = 0; i < 4; i++)
        step(0);
    read_frame();
    write_picture("03-hud.png");
    printf("windows stood in for: %d\n", substitutes_made);
    /* The render pack has every window the interface asks for: nothing is stood in for. */
    CHECK(substitutes_made == 0);
    check_panels(1);
    /* The ATB window: the map panel of 128 by 152 at (376, 300) and the ring left of it. */
    count = changed(376, 300, 376 + 0x7F, 300 + 0x4C + 0x40);
    printf("atb map: %d pixels\n", count);
    CHECK(count > 2000);
    count = changed(376 - 0x18, 300 + 0x38, 376, 300 + 0x38 + 0x4E);
    printf("event timer column: %d pixels\n", count);
    CHECK(count > 300);
    /* The target line from the ATB window to the enemy's marker: green (0, 255, 128) on the
     * stub left of (376 + 128, 296). */
    {
        const unsigned char *p = px_at(376 + 0x80 - 20, 300 - 4);
        printf("target line pixel: %d %d %d\n", p[0], p[1], p[2]);
        CHECK(p[0] == 0 && p[1] == 255 && p[2] == 128);
    }
    /* The key guide of Shion at (8, 292): button icons and the frames of the help texts. */
    count = changed(8, 292, 8 + 24 + 0x56 + 4, 292 + 4 * 0x1C);
    printf("key guide: %d pixels\n", count);
    CHECK(count > 1000);
    /* The footer of the key guide: 178 by 11 at (8, 424). */
    CHECK(changed(8, 0x1A8, 8 + 0xB2, 0x1A8 + 0xB) > 300);

    /* The command menu over it, then the pad moves the cursor down. */
    x1_menuOpenBat(SHION);
    manWork.unitTask = 0; /* the key guide makes room for the menu */
    for (i = 0; i < 6; i++)
        step(0);
    read_frame();
    write_picture("04-menu.png");
    /* The highlighted line 0 shows its icon; the other lines are alike. Lines are 32 high
     * and 28 apart, and each covers the top 4 rows of the one below, so rows 4 to 27 are
     * compared. */
    CHECK(!same_rect(8, 292 + 4, 20, 376 + 4, 0x8E, 24));
    CHECK(same_rect(12, 320 + 4, 20, 376 + 4, 0x8E, 24));
    sound_count = 0;
    x1_PadData[0].direction_pressed = PAD_DOWN;
    step(0);
    for (i = 0; i < 5; i++)
        step(0);
    read_frame();
    write_picture("05-menu-down.png");
    CHECK(sound_count >= 1 && sounds[0] == SE_CURSOR);
    /* Now line 1 is the highlighted one and line 0 looks like line 3. */
    CHECK(same_rect(8, 292 + 4, 20, 376 + 4, 0x8E, 24));
    CHECK(!same_rect(12, 320 + 4, 20, 376 + 4, 0x8E, 24));
    sound_count = 0;
    x1_PadData[0].direction_pressed = PAD_CIRCLE;
    step(0);
    printf("menu result after circle: %d (sound %d, unit flags 0x%x)\n", x1_menuResultBat(),
           sound_count ? sounds[0] : -1, params[0].flags);
    CHECK(x1_menuResultBat() == 2);
    x1_menuCloseBat();

    /* The target: the enemy's name in its frame and the action cursor over Shion. */
    step(draw_target);
    read_frame();
    write_picture("06-target.png");
    CHECK(changed_box(CURSOR_SCREEN_X - 12, CURSOR_SCREEN_Y - 12, CURSOR_SCREEN_X + 12, CURSOR_SCREEN_Y + 12, box));
    printf("action cursor %d..%d x %d..%d\n", box[0], box[2], box[1], box[3]);
    CHECK(box[0] >= CURSOR_SCREEN_X - 8 && box[2] <= CURSOR_SCREEN_X + 8 && box[1] >= CURSOR_SCREEN_Y - 8 &&
          box[3] <= CURSOR_SCREEN_Y + 8);
    count = changed(300, 120, 300 + 0xA1, 120 + 0x18);
    printf("enemy name frame: %d pixels, name %s\n", count, *x1_dataEnemyNameGet(UNIT_ENEMY));
    CHECK(count > 0xA0 * 0x18 / 2);

    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);
    printf("%d frames, %d checks, %d failures\n", frame_count, checks, failures);
    return failures ? 1 : 0;
}
