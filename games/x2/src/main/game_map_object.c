#include "common.h"
#include "main/pause_menu_page_uwamono.h"
#include "main/elevator.h"
#include "main/enemy_1.h"
#include "main/face_point.h"
#include "main/game_camera.h"
#include "main/init_uwamono_sys.h"
#include "main/get_ladder.h"
#include "main/nml_model_set.h"
#include "main/xgl_jpeg.h"
#include "main/game_map_object.h"
#include "main/get.h"
#include "shared.h"
#include "main/xgl_camera.h"
#include "main/undulate.h"
#include "main/game_data.h"
#include "main/ytachi_test.h"
#include "main/uwamono_record.h"
#include "main/sef.h"
#include "ov01/calc.h"
#include "main/cur_matrix_asm.h"
#include "main/xgl_2.h"
#include "main/fade_ctrl.h"
#include "main/nml_packet_add.h"
#include "main/pxy_packet_state.h"
#include "main/xgl_studio.h"
#include "main/se_bank_load.h"
#include "main/res_get_path.h"
#include "main/game_defocus.h"
#include "main/uwamono_event_check.h"
#include "x2_draw.h"
#include "x2_frame.h"
#include "x2_picture.h"
#include "main/xgl_thread.h"
#include "main/xenoActor.h"
#include "x2_step_audit.h"
#include <math.h>

/* A new backdrop picture was decoded into the buffer of the map (see mapBackdropEmitStrip). */
static void mapBackdropPictureDecoded(void);
#include "main/uwamono_light_blend.h"
#include "main/talk_natives.h"

/* Bits of gameWork.control (CONTROL_PAUSED is GAME_PAUSE_MAP_OBJECTS here: game_camera.h cannot be included,
 * its record types clash). */
#define GAME_PAUSE_MAP_OBJECTS 0x01
/* Set by mapResourceLoadCallback: the selection markers of the map objects stay hidden while the bits run out (two
 * frames). */
#define GAME_HIDE_MARKERS_DELAY 0x10 /* when set, one frame passes before GAME_HIDE_MARKERS is cleared */
#define GAME_HIDE_MARKERS 0x20
/* UwamonoRecord.flags bits. */
#define MAP_OBJ_SHOWN 0x02
/* Bit `key` of a map flag set (an array of 32-bit words). */
#define MAP_BIT_CLEAR(set, key) ((set)[(key) >> 5] &= ~(1 << ((key) & 0x1F)))
#define MAP_BIT_SET(set, key) ((set)[(key) >> 5] |= 1 << ((key) & 0x1F))
#define MAP_OBJ_EFFECT_FOLLOW 0x2000 /* mirrored into SefEffectRecord.flags bit SEF_FOLLOW */
#define SEF_FOLLOW 0x10
/* First word of a JPEG stream (FF D8 FF E0) read as a little-endian int, and the size of its decode buffer. */
#define JPEG_MAGIC_WORD ((int)0xE0FFD8FF)
#define JPEG_DECODE_BUFFER_SIZE 0x400000

/* The entry matrices of a map model (PxyHeader.entryMatrixOffset): two matrices, the second is the model's base
 * transform. */
typedef struct MapModelHeader {
    union Matrix matrices[2];
} MapModelHeader;

/* MainActive is the block header of a map file set (CdFileSetHeader of res_get_path.h) with the map's own state after
 * the file addresses, all within the GAME_RES_NAME_HEADER_SIZE (0x40) bytes before the data of the block. */
_Static_assert(offsetof(MainActive, object) == offsetof(CdFileSetHeader, pxy), "MainActive.object is the .pxy");
_Static_assert(offsetof(MainActive, jpegData) == offsetof(CdFileSetHeader, txy), "MainActive.jpegData is the .txy");
_Static_assert(offsetof(MainActive, block) == offsetof(CdFileSetHeader, epf), "MainActive.block is the .id");
_Static_assert(offsetof(MainActive, imageHead) == offsetof(CdFileSetHeader, xap), "MainActive.imageHead is the .bin");
_Static_assert(offsetof(MainActive, imageOffset) == offsetof(CdFileSetHeader, xapBytes), "MainActive.imageOffset");
_Static_assert(sizeof(MainActive) <= 0x40, "MainActive fits the block header");

/* Entry of mapObjectResources holding the model (data, then texture) of an extra-object type: two entries per model,
 * the models start at entry 4. */
#define MAP_MODEL_SLOT(type) (((type) + 2) * 2)

extern float x2_negativeZeroFloat[];

/* A 0x12000-byte block copy of the map image. */
typedef struct MapImageBlock {
    unsigned char bytes[0x12000];
} MapImageBlock;

/* Map resource scale constants read by mapResourceLoadCallback. */
float x2_mapDefaultGravity = 0.02f;
float x2_mapLightType4DefaultValue = 0.15f;

void x2_mapResourceLoadCallback(int index, void *buffer, unsigned int size, void *value) {
    JpegDecodeControl jpegInfo;
    MainActive *record = buffer;
    /* The JPEG stream of the map image; the original kept it in the record (+0x20), only this function reads it. */
    int *jpegStream;
    PxyHeader *object;
    PxyHeader *secondHeader;
    u8 *pair;
    u8 *pixels;
    int i;
    int entryIndex;
    int i2;
    int secondOffset;

    void *jpegData;

    object = record->object;
    jpegData = record->jpegData;
    x2_mainObject = object;
    x2_mapTextureData = jpegData;

    if (object != 0) {
        x2_xglCullingMapSet(object);
        if (x2_mainObject != 0) {
            PxyHeader *m = x2_mainObject;
            for (entryIndex = 0; entryIndex < m->entryCount; entryIndex++) {
                MAP_BIT_CLEAR(x2_mapMaskBlock.words, entryIndex);
            }
            secondOffset = m->subPackOffset;
            secondHeader = (PxyHeader *)((u8 *)m + secondOffset);
            x2_mapObjectTable = secondHeader;
            if (secondOffset != 0) {
                i2 = 0;
                if (secondHeader->entryCount > 0) {
                    PxyHeader *headerBase = secondHeader;
                    secondHeader = 0;
                    do {
                        MAP_BIT_CLEAR(x2_mapMaskBlock.second.bits, i2);
                        i2++;
                    } while (i2 < headerBase->entryCount);
                }
            }
        }
    }

    if (x2_mapTextureData != 0 && *(int *)x2_mapTextureData == JPEG_MAGIC_WORD) {
        jpegStream = x2_mapTextureData;
        record->pending = x2_GameResBufferAlloc(JPEG_DECODE_BUFFER_SIZE);
        record->offsetX = 0;
        record->offsetY = 0;
        memset(&jpegInfo, 0, sizeof(jpegInfo));
        jpegInfo.source = (u8 *)jpegStream;
        jpegInfo.destination = record->pending;
        x2_xglJpegDecode(&jpegInfo);
        pair = jpegInfo.destination;
        /* The decoder stores the image width at +0x14 and the height at +0x16; the record keeps them in the
         * opposite fields. */
        record->height = jpegInfo.imageLimits.width;
        record->width = jpegInfo.imageLimits.height;
        pixels = jpegInfo.source + ((jpegInfo.consumedSize + 0x3F) & ~0x3F);
        for (i = 0; i < jpegInfo.imageLimits.width * jpegInfo.imageLimits.height; i++) {
            pair[3] = (u8)(*pixels >> 1);
            pixels++;
            pair += 4;
        }
        x2_mapTextureData = 0;
        mapBackdropPictureDecoded();
    }

    x2_mapLoadBlock(record->block);
    x2_uwamonoEntryCountPtr = 0;
    x2_uwamonoEntryCountPtr = x2_UnduDataGetHeader(0x300, -1);
    if (x2_uwamonoEntryCountPtr != 0) {
        unsigned short entryCount = x2_uwamonoEntryCountPtr->recordCount;
        /* The rows follow the 16-byte entry header in the file; the built entry (UnduInit) points at them. */
        x2_uwamonoEntries = (UwamonoEntry *)x2_uwamonoEntryCountPtr->records;
        i2 = 0;
        if (entryCount != 0) {
            do {
            } while (++i2 < (int)x2_uwamonoEntryCountPtr->recordCount);
        }
    }

    x2_gameWork.control |= GAME_HIDE_MARKERS_DELAY | GAME_HIDE_MARKERS;
    if (x2_gameWork.encounterReaction == -1) {
        float zeroF = 0.0f;
        x2_gameWork.fogDist.w = zeroF;
        x2_gameWork.fogDist.z = zeroF;
        x2_gameWork.fogDist.y = zeroF;
        x2_gameWork.fogDist.x = zeroF;
    }
    x2_gameWork.gravity = x2_mapDefaultGravity;
    x2_gameWork.bounceDivisor = 1.5f;
    if (x2_gameWork.encounterReaction == -1) {
        x2_ladderInitTable();
    }
    x2_sefKillEffect(-1);

    {
        u8 *imageHead = record->imageHead;
        if (imageHead != 0) {
            u8 *copyDst = x2_gameLinks.resBuffer;
            /* The original added ((address & 0xFF) >> 8) to the address, which is always 0. */
            u8 *copySrc = imageHead;
            *(MapImageBlock *)copyDst = *(MapImageBlock *)copySrc;
            x2_gameLinks.imageEnd = (struct SbImageHeader *)(x2_gameLinks.resBuffer + record->imageOffset);
        }
    }

    {
        float zero = x2_negativeZeroFloat[0];
        float one = 1.0f;
        float half = 0.5f;
        float negOne = -1.0f;
        for (i2 = 0; i2 < 16; i2++) {
            x2_gameWork.lights.direction[i2][0][0] = zero;
            x2_gameWork.lights.direction[i2][0][1] = negOne;
            x2_gameWork.lights.direction[i2][0][2] = zero;
            x2_gameWork.lights.direction[i2][0][3] = one;
            x2_gameWork.lights.direction[i2][1][0] = one;
            x2_gameWork.lights.direction[i2][1][1] = one;
            x2_gameWork.lights.direction[i2][1][2] = one;
            x2_gameWork.lights.direction[i2][1][3] = one;
            x2_gameWork.lights.direction[i2][2][0] = one;
            x2_gameWork.lights.direction[i2][2][1] = one;
            x2_gameWork.lights.direction[i2][2][2] = one;
            x2_gameWork.lights.direction[i2][2][3] = one;
            x2_gameWork.lights.color[i2][0][0] = half;
            x2_gameWork.lights.color[i2][0][1] = half;
            x2_gameWork.lights.color[i2][0][2] = half;
            x2_gameWork.lights.color[i2][0][3] = one;
            x2_gameWork.lights.color[i2][1][0] = half;
            x2_gameWork.lights.color[i2][1][1] = half;
            x2_gameWork.lights.color[i2][1][2] = half;
            x2_gameWork.lights.color[i2][1][3] = one;
            x2_gameWork.lights.color[i2][2][0] = half;
            x2_gameWork.lights.color[i2][2][1] = half;
            x2_gameWork.lights.color[i2][2][2] = half;
            x2_gameWork.lights.color[i2][2][3] = one;
            x2_gameWork.lights.ambient[i2][0] = half;
            x2_gameWork.lights.ambient[i2][1] = half;
            x2_gameWork.lights.ambient[i2][2] = half;
            x2_gameWork.lights.ambient[i2][3] = one;
            x2_gameWork.lights.type4Direction[i2][0] = 0;
            x2_gameWork.lights.type4Direction[i2][1] = one;
            x2_gameWork.lights.type4Direction[i2][2] = 0;
            x2_gameWork.lights.type4Direction[i2][3] = 0;
            x2_gameWork.lights.type4Value[i2] = x2_mapLightType4DefaultValue;
        }
    }

    for (i2 = 0; i2 < MAP_RECORD_COUNT; i2++) {
        x2_uwamonoRecords[i2].lightArea = -1;
    }
}

/* Makes id the current resource. With mode 1, a reload of the current id releases it first and then
 * uwamonoResetRecords(-1, 1) and sefResetHandleSlots() run. id is loaded (retried until GameResLoadID stops
 * returning -1) and a different previous id is released. */
void x2_mapResourceSwitch(int id, signed char mode) {
    int prev_id;

    prev_id = x2_gameWork.resourceId;
    if (mode == 1) {
        if (prev_id == id) {
            x2_GameResBlockFreeByOwner(id);
        }
        x2_uwamonoResetRecords(-1, 1);
        x2_sefResetHandleSlots();
    }
    x2_gameWork.resourceId = id;
    while (x2_GameResLoadID(id, (void **)&x2_gameLinks.active, 0, x2_mapResourceLoadCallback) == -1) {
    }
    if (id != prev_id) {
        x2_GameResBlockFreeByOwner(prev_id);
    }
}

void x2_GameDefocusReset(void) {
    x2_GameDefocusSet(0, 0, 0);
}

/* Advances the move, turn, scale and fade steps of one map object by a frame.
 * Returns 1 when any of the four steps ran. */
int x2_mapObjectAdvanceTweens(UwamonoRecord *record) {
    int advanced = 0;

    if (x2_gameWork.control & GAME_PAUSE_MAP_OBJECTS) {
        return 0;
    }
    if (record->moveStep != -1) {
        if (record->moveStepCount == 0) {
            x2_Get_MiddlePoint(&record->moveFrom, &record->moveTo, record->moveStep, record->moveCount, &record->position);
        } else {
            x2_Get_MiddlePoint_Curve(&record->moveFrom, &record->moveTo, record->moveStep, record->moveCount,
                                  record->moveX, record->moveY, record->moveStepCount, &record->position);
        }
        record->moveStep = record->moveStep + 1;
        if (record->moveCount < record->moveStep) {
            short endMode = record->moveEndMode;

            record->moveStep = -1;
            record->moveCount = 0;
            if (endMode != -1) {
                XenoActor *actor = record->body.actor;

                if (actor != 0) {
                    x2_XenoActorCheckMode(actor, endMode);
                }
            }
        }
        advanced = 1;
    }
    if (record->turnStep != -1) {
        if (record->turnStepCount == 0) {
            x2_Get_MiddlePoint(&record->turnFrom, &record->turnTo, record->turnStep, record->turnCount, &record->rotation);
        } else {
            x2_Get_MiddlePoint_Curve(&record->turnFrom, &record->turnTo, record->turnStep, record->turnCount,
                                  record->turnX, record->turnY, record->turnStepCount, &record->rotation);
        }
        record->turnStep = record->turnStep + 1;
        if (record->turnCount < record->turnStep) {
            XenoActor *actor = record->body.actor;

            record->turnStep = -1;
            record->turnCount = 0;
            if (actor != 0) {
                actor->direction.y = record->rotation.y;
            }
        }
        advanced = 1;
    }
    if (record->scaleStep != -1) {
        record->scale.x =
            record->scaleFrom.x + zgs_console_div((record->scaleTo.x - record->scaleFrom.x) * (float)record->scaleStep,
                                                  (float)record->scaleCount);
        record->scale.y =
            record->scaleFrom.y + zgs_console_div((record->scaleTo.y - record->scaleFrom.y) * (float)record->scaleStep,
                                                  (float)record->scaleCount);
        record->scale.z =
            record->scaleFrom.z + zgs_console_div((record->scaleTo.z - record->scaleFrom.z) * (float)record->scaleStep,
                                                  (float)record->scaleCount);
        record->scaleStep = record->scaleStep + 1;
        if (record->scaleCount < record->scaleStep) {
            record->scaleStep = -1;
            record->scaleCount = 0;
        }
        advanced = 1;
    }
    if (record->transparencyStep != -1) {
        record->transparency =
            record->transparencyFrom +
            zgs_console_div((record->transparencyTo - record->transparencyFrom) * (float)record->transparencyStep,
                            (float)record->transparencyCount);
        record->transparencyStep = record->transparencyStep + 1;
        if (record->transparencyCount < record->transparencyStep) {
            record->transparencyStep = -1;
            record->transparencyCount = 0;
        }
        advanced = 1;
    }
    return advanced;
}

void x2_mapObjectUpdateEffectTransform(UwamonoRecord *record) {
    SefEffectRecord *effect;

    effect = record->handles[0];
    if (effect == 0) {
        return;
    }
    if (record->key != -1) {
        effect->gate = (record->flags >> 1) & 1;
        if (record->flags & MAP_OBJ_EFFECT_FOLLOW) {
            effect->flags |= SEF_FOLLOW;
        } else {
            effect->flags &= ~SEF_FOLLOW;
        }
    }
    if ((x2_gameWork.control & 1) == 0) {
        if (record->parent == -1 || record->attached != 1) {
            x2_mapObjectAdvanceTweens(record);
        } else {
            record->position.x = x2_uwamonoRecords[record->parent].positionCoords[0] + record->savedPosition.x;
            record->position.y = x2_uwamonoRecords[record->parent].positionCoords[1] + record->savedPosition.y;
            record->position.z = x2_uwamonoRecords[record->parent].positionCoords[2] + record->savedPosition.z;
            record->rotation.x = x2_uwamonoRecords[record->parent].rotationCoords[0] + record->savedRotation.x;
            record->rotation.y = x2_uwamonoRecords[record->parent].rotationCoords[1] + record->savedRotation.y;
            record->rotation.z = x2_uwamonoRecords[record->parent].rotationCoords[2] + record->savedRotation.z;
        }
    }
    effect->position.x = record->position.x;
    effect->position.y = record->position.y;
    effect->position.z = record->position.z;
    effect->position.w = 1.0f;
    effect->rotation.x = record->rotation.x;
    effect->rotation.y = record->rotation.y;
    effect->rotation.z = record->rotation.z;
    effect->rotation.w = 1.0f;
    effect->scale.x = record->scale.x;
    effect->scale.y = record->scale.y;
    effect->scale.z = record->scale.z;
    effect->scale.w = 1.0f;
}

extern Vector4 x2_mapBackdropOriginVector;

/* TEST_1 values of the two passes of a backdrop strip (see mapBackdropEmitStrip). */
#define BACKDROP_TEST_FIRST 0x53001
#define BACKDROP_TEST_SECOND 0x5000D

/*
 * The backdrop of a map is a picture decoded once when the map is read (active->pending): lines of 32-bit pixels
 * (1024 of them in the maps, which the original's band addresses assume), the alpha on the original's scale. The original sent four bands of 112
 * lines of it to texture memory every frame and drew each band as a sprite. The port keeps the whole picture in one
 * image of the render services, filled when a new picture is decoded, and draws each band from it.
 */
#define BACKDROP_BAND_LINES 112
#define BACKDROP_GREY 0x80808080u

static struct {
    const u8 *pixels; /* the picture the image holds */
    int width;        /* its width in pixels (active->height) */
    int lines;        /* its height in lines (active->width) */
    int stale;        /* a new picture was decoded into the buffer */
    ZrImage *image;
    int band_line; /* the first line of the band mapBackdropEmitStripImage named */
} mapBackdrop;

/* The image of the backdrop picture of active, filled from the decoded pixels when they are new. */
static ZrImage *mapBackdropImage(const MainActive *active) {
    int width = active->height;
    int lines = active->width;

    if (active->pending == 0 || width <= 0 || lines <= 0) {
        return 0;
    }
    if (mapBackdrop.image == 0 || mapBackdrop.stale || mapBackdrop.pixels != active->pending ||
        mapBackdrop.width != width || mapBackdrop.lines != lines) {
        if (mapBackdrop.pixels != 0 && mapBackdrop.pixels != active->pending) {
            x2_picture_release(mapBackdrop.pixels);
        }
        mapBackdrop.pixels = 0;
        mapBackdrop.image = x2_picture_image(active->pending, width, lines);
        if (mapBackdrop.image == 0) {
            return 0;
        }
        zr_image_update(mapBackdrop.image, active->pending);
        mapBackdrop.pixels = active->pending;
        mapBackdrop.width = width;
        mapBackdrop.lines = lines;
        mapBackdrop.stale = 0;
    }
    return mapBackdrop.image;
}

static void mapBackdropPictureDecoded(void) {
    mapBackdrop.stale = 1;
}

/* The band of 112 lines that starts at pixels: the original sent it to the base of the texture area here.
 * The band is drawn from the whole picture, so only its first line is noted. */
static void mapBackdropEmitStripImage(const u8 *pixels) {
    const MainActive *active = x2_gameLinks.active;

    mapBackdrop.band_line = active != 0 && active->pending != 0 && active->height != 0
                                ? (int)((pixels - active->pending) / (active->height * 4))
                                : 0;
}

/*
 * One band of the backdrop: a sprite of the picture without blending, in its own colours with its own alpha, texels u0
 * to u1 (sixteenths) across and the band's 112 lines down, over the whole width of the screen (0x6FF8 to 0x8FF8 in the
 * original's coordinates) and the rows y0 to y1, at depth z, with the tests of the test word: BACKDROP_TEST_FIRST
 * (alpha test never passing, only the colour written of the failing pixels, depth test greater or equal at z 0: the
 * picture fills what nothing was drawn over) and BACKDROP_TEST_SECOND (every pixel passes the alpha test, depth test
 * greater or equal at z 0x20000: colour and depth written). On a wider picture the band runs on to its sides with as
 * many more texels of the picture, the edge texels repeated past the picture's edges.
 */
static void mapBackdropEmitStrip(int test, int u0, int y0, int u1, int y1, int z) {
    const MainActive *active = x2_gameLinks.active;
    ZrImage *image;
    ZrState state;
    X2DrawVertex corners[2];
    int extend = x2_frame_picture_extend() << 4;

    if (active == 0 || (image = mapBackdropImage(active)) == 0) {
        return;
    }
    x2_draw_state(&state);
    x2_draw_test_word(&state, (u32)test);
    x2_draw_depth_write(&state, 1);
    x2_draw_filter(&state, 0);
    state.clamp_u = 1;
    state.clamp_v = 1;
    state.texture.kind = ZR_TEXTURE_IMAGE;
    state.texture.image = image;
    state.texture_alpha = 1;
    state.texture_function = ZR_TFX_MODULATE;
    memset(corners, 0, sizeof(corners));
    corners[0].x = X2_DRAW_X(0x6FF8) - extend;
    corners[0].y = X2_DRAW_Y(y0);
    corners[0].u = u0 - extend;
    corners[0].v = mapBackdrop.band_line << 4;
    corners[1].x = X2_DRAW_X(0x8FF8) + extend;
    corners[1].y = X2_DRAW_Y(y1);
    corners[1].u = u1 + extend;
    corners[1].v = (mapBackdrop.band_line + BACKDROP_BAND_LINES) << 4;
    corners[0].z = corners[1].z = (u32)z & 0xFFFFFF;
    corners[0].rgba = corners[1].rgba = BACKDROP_GREY;
    x2_draw_primitives(&state, X2_DRAW_SPRITES, corners, 2, mapBackdrop.width, mapBackdrop.lines);
}

typedef struct ScanDelta {
    float x;
    float y;
    float z;
    float w;
} ScanDelta;

void x2_mapBackdropDraw(MainActive *active) {
    UwamonoRecord *cursor;
    ScanDelta delta;
    /* The projected backdrop origin (x is the row, y the column); the original kept it in the record (+0x30), only
     * this function reads it. */
    ScreenVector4 view;
    XenoActor *target;
    float bestDistance;
    float nearestDz;
    float dx;
    float dz;
    float distanceSq;
    int i;
    int recordIndex;
    int rowFixedBottom;
    int newViewX;
    int col;
    int row;
    int maxCol;
    int maxRow;
    int rowFixedTop;
    u8 *imageAddress;
    int texAddress;
    int texAddressNext;
    int state;
    XglCamera *camera;

    target = x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor;
    cursor = &x2_uwamonoRecords[0];
    nearestDz = 1.0f;
    bestDistance = 1000000.0f;
    for (recordIndex = 0; recordIndex < MAP_RECORD_COUNT; recordIndex++, cursor++) {
        if (cursor->kind == MAP_KIND_MOVER) {
            state = cursor->searchShape;
            if (state != 0 && state != 10) {
                dx = cursor->position.x - target->position.x;
                delta.x = dx;
                dz = cursor->position.z - target->position.z;
                delta.z = dz;
                distanceSq = dx * dx + dz * dz;
                delta.w = distanceSq;
                if (distanceSq < bestDistance) {
                    bestDistance = distanceSq;
                    nearestDz = dz;
                }
            }
        }
    }

    camera = x2_xglStudioGetCamera2(0);
    x2__CurMatrixSet(&camera->volume[0].viewMatrix);
    x2__CurSetViewScaleTrans(&camera->screen.screenScale, &camera->screen.screenOffset);
    x2__CurRotTransPersClipScreen(&view, &x2_mapBackdropOriginVector);

    view.x = 0x800 - (view.x >> 4);
    newViewX = 0x800 - (view.y >> 4);
    view.y = newViewX;
    row = (short)active->height / 2 + active->offsetY + view.x - 0x100;
    if (row < 0) {
        row = 0;
    }
    maxRow = (short)active->height - 0x201;
    if (maxRow < row) {
        row = maxRow;
    }
    col = (short)active->width / 2 + active->offsetX + newViewX - 0xE0;
    if (col < 0) {
        col = 0;
    }
    maxCol = (short)active->width - 0x1C0;
    if (maxCol < col) {
        col = maxCol;
    }
    imageAddress = active->pending + (col << 12);
    rowFixedTop = row << 4;
    i = 0;
    x2_pxySetSourceDrawPass();

    /* Four bands of 112 screen rows each (0x700 in 16ths of a pixel), from the top of the screen (0x71F7). */
    texAddress = 0x71F7;
    rowFixedBottom = rowFixedTop + 0x2000;
    for (; i < 4; i++) {
        mapBackdropEmitStripImage(imageAddress);
        texAddressNext = texAddress + 0x700;
        imageAddress += 0x70000;
        mapBackdropEmitStrip(BACKDROP_TEST_FIRST, rowFixedTop, texAddress, rowFixedBottom, texAddressNext, 0);
        if (0.0f < nearestDz) {
            mapBackdropEmitStrip(BACKDROP_TEST_SECOND, rowFixedTop, texAddress, rowFixedBottom, texAddressNext,
                                 0x20000);
        }
        texAddress = texAddressNext;
    }
}

/* PORT: the records whose models the logic frame's DispMapObject drew, in their order, for the
 * draw runs between two logic frames (x2_DispMapObjectDraw). */
typedef struct MapObjectDrawn {
    unsigned char index;
    float tilt;
    Matrix4 matrix;
} MapObjectDrawn;
static MapObjectDrawn mapObjectDrawn[MAP_RECORD_COUNT];
static int mapObjectDrawnCount;

/*
 * PORT: the forms of the map models between two logic frames. Each logic frame keeps, by record,
 * the model, the transform and the tilt that its DispMapObject drew it with. A picture at the part
 * r below 1 of the logic frame (x2_StepShown) shows the model on its way from the form of the logic
 * frame before to the logic frame's: the place and the size along a line, the turn along the
 * shorter arc (x2_XenoActorStepMatrixAt) and the tilt the shorter way round. At r 1 the form is the
 * logic frame's own. A model is shown at once in its form when the logic frame before did not draw
 * it with the same model (after frames of whole logic frames too), or when its move is far larger
 * than its move in the logic frame before (twice it and a small step more), as a model that is set
 * down elsewhere. The logic only reads the record's own transform.
 */
#define MAP_STEP_PLACE 8.0f
#define MAP_STEP_PI 3.14159265f

typedef struct MapObjectForm {
    unsigned long long logic; /* the logic frame that drew it */
    short type;
    unsigned char paired; /* the form before is the one it is shown from */
    float tilt;
    float move; /* how far its place went from the form before */
    Matrix4 matrix;
} MapObjectForm;
static MapObjectForm mapObjectForms[MAP_RECORD_COUNT], mapObjectFormsBefore[MAP_RECORD_COUNT];
static int mapObjectFormsSet;
static unsigned int mapObjectStepChecks;

static float mapObjectFormDistance(const Matrix4 a, const Matrix4 b) {
    float dx = a[3][0] - b[3][0], dy = a[3][1] - b[3][1], dz = a[3][2] - b[3][2];

    return sqrtf(dx * dx + dy * dy + dz * dz);
}

void x2_mapObjectStepKeep(int index, int type, float tilt, const float matrix[4][4], unsigned long long logic) {
    MapObjectForm *form = &mapObjectForms[index];
    MapObjectForm *before = &mapObjectFormsBefore[index];

    if (!mapObjectFormsSet) {
        int i;

        for (i = 0; i < MAP_RECORD_COUNT; i++) {
            mapObjectForms[i].logic = ~0ull;
            mapObjectFormsBefore[i].logic = ~0ull;
        }
        mapObjectFormsSet = 1;
    }
    *before = *form;
    form->logic = logic;
    form->type = (short)type;
    form->tilt = tilt;
    memcpy(form->matrix, matrix, sizeof(Matrix4));
    form->paired = before->logic != ~0ull && before->logic + 1 == logic && before->type == form->type;
    form->move = 0.0f;
    if (form->paired) {
        form->move = mapObjectFormDistance(before->matrix, form->matrix);
        if (!(form->move <= 2.0f * (before->paired ? before->move : 0.0f) + MAP_STEP_PLACE)) {
            form->paired = 0;
        }
    }
}

/* The tilt at r from the tilt before, the shorter way round. */
static float mapObjectTiltAt(float from, float to, float r) {
    float turn = to - from;

    while (turn > MAP_STEP_PI) {
        turn -= (2.0f * MAP_STEP_PI);
    }
    while (turn < -MAP_STEP_PI) {
        turn += (2.0f * MAP_STEP_PI);
    }
    return from + turn * r;
}

void x2_mapObjectStepFormAt(int index, float r, float matrix[4][4], float *tilt) {
    const MapObjectForm *form = &mapObjectForms[index];
    const MapObjectForm *before = &mapObjectFormsBefore[index];

    if (r >= 1.0f || !form->paired) {
        memcpy(matrix, form->matrix, sizeof(Matrix4));
        *tilt = form->tilt;
        return;
    }
    x2_XenoActorStepMatrixAt(matrix, before->matrix, form->matrix, r);
    *tilt = mapObjectTiltAt(before->tilt, form->tilt, r);
}

void x2_mapObjectStepAudit(unsigned long long logic, float reached) {
    int i;

    if (!mapObjectFormsSet) {
        return;
    }
    for (i = 0; i < MAP_RECORD_COUNT; i++) {
        const MapObjectForm *form = &mapObjectForms[i];
        Matrix4 shown;
        float tilt, turn = 0.0f;
        int row, column;

        if (form->logic + 1 != logic || !form->paired) {
            continue;
        }
        x2_mapObjectStepFormAt(i, reached, shown, &tilt);
        for (row = 0; row < 3; row++) {
            for (column = 0; column < 3; column++) {
                const float d = fabsf(shown[row][column] - form->matrix[row][column]);

                if (d > turn) {
                    turn = d;
                }
            }
        }
        if (fabsf(tilt - form->tilt) > turn) {
            turn = fabsf(tilt - form->tilt);
        }
        if (memcmp(shown, form->matrix, sizeof(Matrix4)) != 0 || tilt != form->tilt) {
            x2_step_pose_mismatch(X2_STEP_POSE_MAP_OBJECT, i, logic, reached, mapObjectFormDistance(shown, form->matrix),
                                  turn);
        }
        x2_step_pose_count(X2_STEP_POSE_MAP_OBJECT, ++mapObjectStepChecks);
    }
}

/* The record, its tilt and its transform as the logic frame drew them. */
static void mapObjectDrawnNote(int index) {
    UwamonoRecord *record = &x2_uwamonoRecords[index];

    if (mapObjectDrawnCount < MAP_RECORD_COUNT) {
        mapObjectDrawn[mapObjectDrawnCount].index = (unsigned char)index;
        mapObjectDrawn[mapObjectDrawnCount].tilt = record->tilt.x;
        memcpy(mapObjectDrawn[mapObjectDrawnCount].matrix, record->transform->matrix, sizeof(Matrix4));
        mapObjectDrawnCount++;
    }
    x2_mapObjectStepKeep(index, record->type, record->tilt.x, record->transform->matrix, x2_xglStepLogicFrame());
}

int x2_DispMapObject(void) {
    Vector4 point;
    SefEffectRecord *markers[2]; /* the two selection markers of a record (handles[1] and handles[2]) */
    float matrix[4][4];
    UwamonoRecord *record;
    XenoActor *actor;
    MapModelHeader *header;
    MapModelHeader *source;
    PxyHeader *data;
    MainActive *active;
    float size;
    int i;
    int j;
    int k;

    if (x2_gameWork.control & GAME_HIDE_MARKERS) {
        if (x2_gameWork.control & GAME_HIDE_MARKERS_DELAY) {
            x2_gameWork.control &= ~GAME_HIDE_MARKERS_DELAY;
        } else {
            x2_gameWork.control &= ~GAME_HIDE_MARKERS;
        }
    }
    mapObjectDrawnCount = 0;
    /* PORT: the cameras these draws see, for the draw runs (x2_DispMapObjectDraw). */
    x2_xglStudioDrawnCamerasKeep();
    x2_xglMatrixUnit(matrix);
    for (i = 0; i < MAP_RECORD_COUNT; i++) {
        record = &x2_uwamonoRecords[i];
        if (record->kind != MAP_KIND_FREE) {
            if (record->eventTimer != -1) {
                if (record->eventTimer-- <= 0) {
                    switch (record->event) {
                    case 0:
                        x2_gameWork.nextMap = record->eventState;
                        x2_gameWork.entryKey = record->eventStateArg;
                        break;
                    case 1:
                        x2_uwamonoChangePlayerModel(-1000);
                        x2_fadeStartIn(30);
                        break;
                    }
                }
            }
            switch (record->kind) {
            case MAP_KIND_ACTOR:
            case MAP_KIND_ACTOR_STATIC:
                actor = record->body.actor;
                x2_Sound_FootStep(i);
                if (record->flags & MAP_OBJ_SHOWN) {
                    actor->drawFlags &= ~4;
                    actor->shadowType = record->motion;
                    x2_uwamonoStartAreaBlend(i);
                } else {
                    actor->drawFlags |= 4;
                }
                if (record->kind != MAP_KIND_ACTOR_STATIC) {
                    actor->previous.vector.x = actor->position.x;
                    actor->previous.vector.y = actor->position.y;
                    actor->previous.vector.z = actor->position.z;
                    actor->previous.vector.w = actor->position.w;
                }
                if (x2_mapObjectAdvanceTweens(record) == 1) {
                    if (record->flags & 0x08000000) {
                        record->position.y =
                            x2_unduGetSlotHeight(i, &record->body.actor->position, record->body.motions->id,
                                              record->body.motions->groundId, 0);
                    }
                    actor->velocity.x = record->position.x - actor->position.x;
                    /* The original stores all three differences into velocity.x; y and z are left alone. */
                    actor->velocity.x = record->position.y - actor->position.y;
                    actor->velocity.x = record->position.z - actor->position.z;
                    actor->velocity.w = 1.0f;
                    actor->position.x = record->position.x;
                    actor->position.y = record->position.y;
                    actor->position.z = record->position.z;
                    actor->position.w = 1.0f;
                    actor->rotation.x = record->rotation.x;
                    actor->rotation.y = record->rotation.y;
                    actor->rotation.z = record->rotation.z;
                    actor->rotation.w = 1.0f;
                }
                actor->scale.x = record->scale.x;
                actor->scale.y = record->scale.y;
                actor->scale.z = record->scale.z;
                actor->scale.w = 1.0f;
                if (record->transparency == 0.0f) {
                    actor->drawFlags &= ~0x10000;
                } else {
                    actor->drawFlags |= 0x10000;
                    actor->alpha = (100.0f - record->transparency) / 100.0f;
                }
                if (record->kind != MAP_KIND_ACTOR_STATIC) {
                    x2_ACT_updateEnemy(i);
                }
                if ((record->flags & 0x400) && (record->flags & 0x400000)) {
                    record->rotation.y =
                        x2_Get_Cursol_by_Reduce_Speed_Angle_Loop(record->rotation.y, actor->direction.y, 4.0f);
                    if (!(x2_gameWork.control & 0x8000)) {
                        x2_mapObjectClearTalkFlags(record);
                    }
                }
                x2_uwamonoLightBlendStep(i);
                x2_DispPillar(&record->position, record->extent.x, 0.1f, 7);
            }
        }
    }
    if (x2_mapTextureData == 0 || x2_mainObject == 0) {
        active = x2_gameLinks.active;
        if (active != 0 && active->pending != 0) {
            for (k = 0; k < MAP_RECORD_COUNT; k++) {
                record = &x2_uwamonoRecords[k];
                if (record->kind == MAP_KIND_FREE) {
                    continue;
                }
                if (record->kind == MAP_KIND_EFFECT) {
                    x2_mapObjectUpdateEffectTransform(record);
                }
                if (record->body.actor != 0) {
                    x2_XenoActorPushMatrix(record->body.actor);
                }
            }
            x2_mapBackdropDraw(active);
        }
        return 0;
    }
    for (j = 0; j < MAP_RECORD_COUNT; j++) {
        record = &x2_uwamonoRecords[j];
        if (record->kind == MAP_KIND_FREE) {
            continue;
        }
        switch (record->kind) {
        case MAP_KIND_MODEL:
            if (record->key != -1) {
                if (record->flags & MAP_OBJ_SHOWN) {
                    MAP_BIT_CLEAR(x2_mapMaskBlock.second.bits, record->key);
                } else {
                    MAP_BIT_SET(x2_mapMaskBlock.second.bits, record->key);
                }
                if (record->flags & 0x1000) {
                    MAP_BIT_CLEAR(x2_mapMaskBlock.part, record->key);
                } else {
                    MAP_BIT_SET(x2_mapMaskBlock.part, record->key);
                }
            }
            if (!(x2_gameWork.control & GAME_PAUSE_MAP_OBJECTS)) {
                if (record->parent == -1 || record->attached != 1) {
                    x2_mapObjectAdvanceTweens(record);
                    if (record->moveTicks != -1) {
                        record->moveTicks++;
                        if (record->moveTicks > record->moveDuration) {
                            record->moveTicks = -1;
                        }
                    }
                } else {
                    record->position.x = record->savedPosition.x;
                    record->position.y = record->savedPosition.y;
                    record->position.z = record->savedPosition.z;
                    record->rotation.x = record->savedRotation.x;
                    record->rotation.y = record->savedRotation.y;
                    record->rotation.z = record->savedRotation.z;
                    record->position.w = 1.0f;
                    record->rotation.w = 1.0f;
                }
            }
            if (record->motionKind == 2) {
                if (record->openState == 0 && record->moveTicks == -1) {
                    record->searchMode = 0;
                } else {
                    record->searchMode = 1;
                }
            }
            x2_uwamonoUpdateTransform(record);
            if (record->elevatorMotion != -1) {
                x2_elvUpdateMotion(record);
            }
            if (record->parent == -1 || record->attached != 1) {
                x2_xglMatrixStackUnit();
            } else {
                x2_xglMatrixStackLoad(x2_uwamonoRecords[record->parent].matrix);
            }
            x2_xglMatrixStackTrans(&record->position);
            x2_xglMatrixStackTrans(&record->pivot);
            switch (record->rotationOrder) {
            case 0:
                x2_xglMatrixStackRotX(record->rotation.x);
                x2_xglMatrixStackRotY(record->rotation.y);
                x2_xglMatrixStackRotZ(record->rotation.z);
                break;
            case 1:
                x2_xglMatrixStackRotX(record->rotation.x);
                x2_xglMatrixStackRotZ(record->rotation.z);
                x2_xglMatrixStackRotY(record->rotation.y);
                break;
            case 2:
                x2_xglMatrixStackRotY(record->rotation.y);
                x2_xglMatrixStackRotX(record->rotation.x);
                x2_xglMatrixStackRotZ(record->rotation.z);
                break;
            case 3:
                x2_xglMatrixStackRotY(record->rotation.y);
                x2_xglMatrixStackRotZ(record->rotation.z);
                x2_xglMatrixStackRotX(record->rotation.x);
                break;
            case 4:
                x2_xglMatrixStackRotZ(record->rotation.z);
                x2_xglMatrixStackRotX(record->rotation.x);
                x2_xglMatrixStackRotY(record->rotation.y);
                break;
            case 5:
                x2_xglMatrixStackRotZ(record->rotation.z);
                x2_xglMatrixStackRotY(record->rotation.y);
                x2_xglMatrixStackRotX(record->rotation.x);
                break;
            }
            point.x = -record->pivot.x;
            point.y = -record->pivot.y;
            point.z = -record->pivot.z;
            point.w = 1.0f;
            x2_xglMatrixStackTrans(&point);
            x2_xglMatrixStackScale(&record->scale);
            x2_xglMatrixStackSave(record->transform->matrix);
            x2_xglMatrixStackSave(record->matrix);
            if (record->type != -1) {
                header = x2_nmlPacketSetAttributeAlloc16N(8);
                data = x2_mapObjectResources[MAP_MODEL_SLOT(record->type)];
                source = (MapModelHeader *)((u8 *)data + data->entryMatrixOffset);
                if (record->moveTicks != -1) {
                    x2_Get_MiddlePoint(&record->turnFrom, &record->turnTo, record->moveTicks, record->moveDuration,
                                    &record->tilt);
                    if (record->moveDuration < record->moveTicks) {
                        record->moveTicks = -1;
                    }
                }
                if (record->flags & MAP_OBJ_SHOWN) {
                    Matrix4 shown;
                    float tilt;

                    mapObjectDrawnNote(j);
                    /* PORT: the model at the part of the logic frame that the picture shows. */
                    x2_mapObjectStepFormAt(j, x2_StepShown, shown, &tilt);
                    *header = *source;
                    x2_xglMatrixStackLoad(header->matrices[1].rows);
                    x2_xglMatrixStackRotX(tilt);
                    x2_xglMatrixStackSave(header->matrices[1].rows);
                    x2_nmlModelSetDrawMatrix(shown);
                    x2_pxySetPartMatrices(header->matrices);
                    x2_nmlModelSetTexProreal();
                    x2_nmlModelSetTexture(x2_mapObjectResources[MAP_MODEL_SLOT(record->type) + 1]);
                    x2_pxySubmitModel(x2_mapObjectResources[MAP_MODEL_SLOT(record->type)]);
                }
                if (record->type >= 7 && !(x2_gameWork.control & GAME_PAUSE_MAP_OBJECTS)) {
                    record->rotation.y = x2_Get_Decimal_Surplus_for_Radius(record->rotation.y + 0.1f);
                }
                if (record->type >= 7 && record->type <= 9) {
                    if (x2_Get_Distance3D(&x2_uwamonoRecords[x2_uwamonoCurrentIndex].position, &record->position) <=
                        (size = x2_uwamonoRecords[x2_uwamonoCurrentIndex].form) * 0.5f) {
                        if (record->handles[0] == 0) {
                            record->handles[0] =
                                x2_sefCreateEffectCf(size == 1.0f ? 0x100C8032 : 0x100C8064, &record->position, 0);
                            x2_seVoiceStartDefault(0x02000010);
                            x2_battleSlotsRestoreAll();
                        }
                    } else {
                        if (record->handles[0] != 0) {
                            x2_sefDeleteEffectCf(record->handles[0]);
                        }
                        record->handles[0] = 0;
                    }
                }
            }
            point.x = record->position.x + record->pivot.x;
            point.y = record->position.y + record->pivot.y;
            point.z = record->position.z + record->pivot.z;
            point.w = 1.0f;
            x2_uwamonoDrawPointAxes(&point);
            x2_uwamonoDrawPointAxes(&record->transform->row[3]);
            break;
        case MAP_KIND_FLAG:
            if (record->flags & MAP_OBJ_SHOWN) {
                MAP_BIT_CLEAR(x2_mapMaskBlock.main.bits, record->key);
            } else {
                MAP_BIT_SET(x2_mapMaskBlock.main.bits, record->key);
            }
            break;
        case MAP_KIND_EFFECT: x2_mapObjectUpdateEffectTransform(record); break;
        case MAP_KIND_MOVER:
            record->previous.x = record->position.x;
            record->previous.y = record->position.y;
            record->previous.z = record->position.z;
            record->previous.w = record->position.w;
            if (x2_gameWork.control & GAME_PAUSE_MAP_OBJECTS) {
                break;
            }
            if (record->moveStep != -1) {
                if (record->moveStepCount == 0) {
                    x2_Get_MiddlePoint(&record->moveFrom, &record->moveTo, record->moveStep, record->moveCount,
                                    &record->position);
                } else {
                    x2_Get_MiddlePoint_Curve(&record->moveFrom, &record->moveTo, record->moveStep, record->moveCount,
                                          record->moveX, record->moveY, record->moveStepCount, &record->position);
                }
                record->moveStep++;
                if (record->moveStep > record->moveCount) {
                    record->moveStep = -1;
                }
            }
            if (record->turnStep != -1) {
                if (record->turnStepCount == 0) {
                    x2_Get_MiddlePoint(&record->turnFrom, &record->turnTo, record->turnStep, record->turnCount,
                                    &record->rotation);
                } else {
                    x2_Get_MiddlePoint_Curve(&record->turnFrom, &record->turnTo, record->turnStep, record->turnCount,
                                          record->turnX, record->turnY, record->turnStepCount, &record->rotation);
                }
                record->turnStep++;
                if (record->turnStep > record->turnCount) {
                    record->turnStep = -1;
                }
            }
            if (record->scaleStep != -1) {
                record->scale.x =
                    record->scaleFrom.x +
                    zgs_console_div((record->scaleTo.x - record->scaleFrom.x) * record->scaleStep, record->scaleCount);
                record->scale.y =
                    record->scaleFrom.y +
                    zgs_console_div((record->scaleTo.y - record->scaleFrom.y) * record->scaleStep, record->scaleCount);
                record->scale.z =
                    record->scaleFrom.z +
                    zgs_console_div((record->scaleTo.z - record->scaleFrom.z) * record->scaleStep, record->scaleCount);
                record->scaleStep++;
                if (record->scaleStep > record->scaleCount) {
                    record->scaleStep = -1;
                }
            }
            break;
        }
        if (record->body.actor != 0) {
            x2_XenoActorPushMatrix(record->body.actor);
        }
    }
    if (!(x2_gameWork.control & GAME_HIDE_MARKERS)) {
        for (j = 0; j < MAP_RECORD_COUNT; j++) {
            record = &x2_uwamonoRecords[j];
            if (record->kind < MAP_KIND_ACTOR || record->kind > MAP_KIND_FLAG) {
                continue;
            }
            x2_uwamonoUpdateInReach(x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor, j);
            if (record->state != 0) {
                markers[0] = record->handles[1];
                markers[1] = record->handles[2];
                if (record->flags & 0x80000) {
                    markers[1]->gate = 0;
                    markers[0]->gate = 0;
                } else {
                    if (record->state == 1) {
                        markers[0]->gate = 1;
                        markers[1]->gate = 0;
                        markers[0]->position.x = record->position.x + record->focusOffset.x;
                        markers[0]->position.y =
                            record->position.y + record->focusOffset.y + record->extent.y * 0.5f;
                        markers[0]->position.z = record->position.z + record->focusOffset.z;
                        markers[0]->scale.x = markers[0]->scale.y = markers[0]->scale.z =
                            x2_uwamonoRecords[x2_uwamonoCurrentIndex].form;
                    } else {
                        markers[0]->gate = 0;
                        markers[1]->gate = 1;
                        markers[1]->position.x = record->position.x + record->focusOffset.x;
                        markers[1]->position.y =
                            record->position.y + record->focusOffset.y + record->extent.y * 0.5f;
                        markers[1]->position.z = record->position.z + record->focusOffset.z;
                        markers[1]->scale.x = markers[1]->scale.y = markers[1]->scale.z =
                            x2_uwamonoRecords[x2_uwamonoCurrentIndex].form;
                    }
                    markers[0]->flags |= 4;
                    markers[1]->flags |= 4;
                }
            }
            if (record->motionKind != 0 && record->openerKind != 1 && record->openState == 0 &&
                x2_uwamonoCurrentIndex != -1) {
                if (record->partnerLink == -1) {
                    point = record->closedPosition.vector;
                } else {
                    x2_Get_MiddlePoint(&record->closedPosition.vector,
                                    &x2_uwamonoRecords[record->partnerLink].closedPosition.vector, 1, 2, &point);
                }
                if (x2_uwamonoRecords[x2_uwamonoCurrentIndex].form * 5.0f <=
                    x2_Get_Distance(&x2_uwamonoRecords[x2_uwamonoCurrentIndex].body.actor->position, &point)) {
                    x2_uwamonoSetPairMode(j, 1);
                }
            }
        }
    }
    x2_uwamonoUpdatePoints();
    x2_uwamonoUpdateItemPickups();
    x2_DispCollUwamono();
    return 1;
}

/*
 * PORT: the draws of DispMapObject alone, for a draw run between two logic frames
 * (x2_StepDrawRun): the models that the logic frame drew, with the transforms and tilts that it
 * left, and the backdrop while the map loads. Nothing moves, no timer runs and no effect starts.
 * The actors of the records are drawn with the others (x2_XenoActorDisp). The models are drawn
 * with the cameras that the logic frame's draws saw: the field camera moves after them.
 */
void x2_DispMapObjectDraw(void) {
    UwamonoRecord *record;
    MapModelHeader *header;
    MapModelHeader *source;
    PxyHeader *data;
    MainActive *active;
    int j;

    if (x2_mapTextureData == 0 || x2_mainObject == 0) {
        active = x2_gameLinks.active;
        if (active != 0 && active->pending != 0) {
            x2_mapBackdropDraw(active);
        }
        return;
    }
    x2_xglStudioDrawnCamerasSwap();
    for (j = 0; j < mapObjectDrawnCount; j++) {
        record = &x2_uwamonoRecords[mapObjectDrawn[j].index];
        if (record->type != -1) {
            Matrix4 shown;
            float tilt;

            x2_mapObjectStepFormAt(mapObjectDrawn[j].index, x2_StepShown, shown, &tilt);
            header = x2_nmlPacketSetAttributeAlloc16N(8);
            data = x2_mapObjectResources[MAP_MODEL_SLOT(record->type)];
            source = (MapModelHeader *)((u8 *)data + data->entryMatrixOffset);
            *header = *source;
            x2_xglMatrixStackLoad(header->matrices[1].rows);
            x2_xglMatrixStackRotX(tilt);
            x2_xglMatrixStackSave(header->matrices[1].rows);
            x2_nmlModelSetDrawMatrix(shown);
            x2_pxySetPartMatrices(header->matrices);
            x2_nmlModelSetTexProreal();
            x2_nmlModelSetTexture(x2_mapObjectResources[MAP_MODEL_SLOT(record->type) + 1]);
            x2_pxySubmitModel(x2_mapObjectResources[MAP_MODEL_SLOT(record->type)]);
        }
    }
    x2_xglStudioDrawnCamerasSwap();
}

/* PORT: the masks, the colour and the fog that the logic frame's draw of the map used, for the
 * draw runs between two logic frames (x2_StepDrawRun): what the logic frame changed after its
 * draw shows from the next logic frame on. */
static MapMaskBlock mapDrawnMasks;
static Vector4 mapDrawnColor;
static DoublewordAlignedVector4 mapDrawnFogDist;
static Vector4 mapDrawnFogColor;

static void mapObjectsDrawBody(void);

void x2_mapObjectsDraw(void) {
    MapMaskBlock masks;
    Vector4 color;
    DoublewordAlignedVector4 fogDist;
    Vector4 fogColor;

    if (!x2_StepDrawRun) {
        mapDrawnMasks = x2_mapMaskBlock;
        mapDrawnColor = x2_gameWork.mapColor;
        mapDrawnFogDist = x2_gameWork.fogDist;
        mapDrawnFogColor = x2_gameWork.fogColor;
        mapObjectsDrawBody();
        return;
    }
    masks = x2_mapMaskBlock;
    color = x2_gameWork.mapColor;
    fogDist = x2_gameWork.fogDist;
    fogColor = x2_gameWork.fogColor;
    x2_mapMaskBlock = mapDrawnMasks;
    x2_gameWork.mapColor = mapDrawnColor;
    x2_gameWork.fogDist = mapDrawnFogDist;
    x2_gameWork.fogColor = mapDrawnFogColor;
    mapObjectsDrawBody();
    x2_mapMaskBlock = masks;
    x2_gameWork.mapColor = color;
    x2_gameWork.fogDist = fogDist;
    x2_gameWork.fogColor = fogColor;
}

/*
 * PORT: the parts of the map itself between two logic frames. The second model of the map (x2_mapObjectTable) is
 * drawn with its own entry matrices, and the map's records of the model kind that name one of its entries write
 * their transform there once per logic frame: the fans, the gears, the doors and the platforms that are parts of
 * the map. The first draw of a logic frame keeps the entry matrices, and the ones it kept in the logic frame before
 * become their start. A picture at the part r below 1 of the logic frame (x2_StepShown) draws the model with a copy
 * of the matrices in which every entry that moved is on its way from its start (x2_XenoActorStepMatrixAt). The
 * model's own matrices stay the logic frame's, so the game's code reads what the original's reads. An entry is
 * shown at once when its move is far larger than its move in the logic frame before (twice it and a small step
 * more), as the map's other models are.
 */
static struct {
    PxyHeader *table;
    int count;
    unsigned long long logic, logicBefore;
    Matrix4 *now, *before;
    float *move;
    unsigned char *paired;
} mapParts = {0, 0, ~0ull, ~0ull, 0, 0, 0, 0};

static void mapPartsStepKeep(void) {
    const unsigned long long logic = x2_xglStepLogicFrame();
    PxyHeader *table = x2_mapObjectTable;
    const Matrix4 *entries = (const Matrix4 *)((u8 *)table + table->entryMatrixOffset);
    const int count = table->entryCount;
    Matrix4 *swap;
    int i;

    if (mapParts.table != table || mapParts.count != count) {
        free(mapParts.now);
        free(mapParts.before);
        free(mapParts.move);
        free(mapParts.paired);
        mapParts.now = count > 0 ? calloc((size_t)count, sizeof(Matrix4)) : 0;
        mapParts.before = count > 0 ? calloc((size_t)count, sizeof(Matrix4)) : 0;
        mapParts.move = count > 0 ? calloc((size_t)count, sizeof(float)) : 0;
        mapParts.paired = count > 0 ? calloc((size_t)count, 1) : 0;
        mapParts.table = table;
        mapParts.count = mapParts.now != 0 && mapParts.before != 0 && mapParts.move != 0 && mapParts.paired != 0 ? count : 0;
        mapParts.logic = mapParts.logicBefore = ~0ull;
    }
    if (mapParts.count == 0 || mapParts.logic == logic) {
        return;
    }
    swap = mapParts.before;
    mapParts.before = mapParts.now;
    mapParts.now = swap;
    mapParts.logicBefore = mapParts.logic;
    mapParts.logic = logic;
    memcpy(mapParts.now, entries, (size_t)count * sizeof(Matrix4));
    for (i = 0; i < count; i++) {
        const int follows = mapParts.logicBefore != ~0ull && mapParts.logicBefore + 1 == logic;
        const float move = follows ? mapObjectFormDistance(mapParts.before[i], mapParts.now[i]) : 0.0f;

        mapParts.paired[i] = follows && move <= 2.0f * mapParts.move[i] + MAP_STEP_PLACE;
        mapParts.move[i] = mapParts.paired[i] ? move : 0.0f;
    }
}

/* The matrices to draw the map's second model with at the part of the logic frame that the picture shows, or null
 * for the model's own. */
static Matrix *mapPartsStepShown(void) {
    const float r = x2_StepShown;
    Matrix4 *shown;
    int moved = 0;
    int i;

    if (mapParts.count == 0 || !(r < 1.0f) || mapParts.logic != x2_xglStepLogicFrame()) {
        return 0;
    }
    for (i = 0; i < mapParts.count && !moved; i++) {
        moved = mapParts.paired[i] && memcmp(mapParts.before[i], mapParts.now[i], sizeof(Matrix4)) != 0;
    }
    if (!moved) {
        return 0;
    }
    shown = x2_nmlPacketSetAttributeAlloc16N(mapParts.count * (int)(sizeof(Matrix4) / 16));
    if (shown == 0) {
        return 0;
    }
    for (i = 0; i < mapParts.count; i++) {
        if (mapParts.paired[i] && memcmp(mapParts.before[i], mapParts.now[i], sizeof(Matrix4)) != 0) {
            x2_XenoActorStepMatrixAt(shown[i], mapParts.before[i], mapParts.now[i], r);
        } else {
            memcpy(shown[i], mapParts.now[i], sizeof(Matrix4));
        }
    }
    return (Matrix *)shown;
}

static void mapObjectsDrawBody(void) {
    if (x2_mainObject == 0) {
        return;
    }
    if (x2_gameLinks.active != 0 && x2_gameLinks.active->pending != 0) {
        return;
    }
    if (x2_gameWork.nextMap != -1) {
        return;
    }
    if (x2_gameWork.fogDist.x != 0.0f && x2_gameWork.fogDist.y != 0.0f) {
        x2_nmlModelSetFogDist(x2_gameWork.fogDist.x, x2_gameWork.fogDist.y, x2_gameWork.fogDist.z, x2_gameWork.fogDist.w);
        x2_nmlModelSetFogCol(&x2_gameWork.fogColor);
    }
    x2_pxySetHideMask(&x2_mapMaskBlock.main);
    if (x2_mapTextureData != 0) {
        x2_nmlModelSetTexture((TxyBlock *)x2_mapTextureData);
    }
    x2_pxySetColorScale(&x2_gameWork.mapColor);
    x2_pxySubmitModel(x2_mainObject);
    if (x2_mainObject->subPackOffset != 0 && x2_mapObjectTable != 0) {
        x2_nmlModelSetParent(x2_mainObject);
        x2_pxySetHideMask(&x2_mapMaskBlock.second);
        x2_pxySetSecondPartMask(x2_mapMaskBlock.part);
        x2_nmlModelSetTexture((TxyBlock *)x2_mapTextureData);
        x2_pxySetColorScale(&x2_gameWork.mapColor);
        {
            Matrix *shown;

            mapPartsStepKeep();
            shown = mapPartsStepShown();
            if (shown != 0) {
                x2_pxySetPartMatrices(shown);
            }
        }
        x2_pxySubmitModel(x2_mapObjectTable);
    }
}

Vector4 x2_mapBackdropOriginVector = {0.0f, 0.0f, 0.0f, 1.0f};

float x2_negativeZeroFloat[1] = {-0.0f};

int x2_uwamonoSquareWaitCount = -1;

/* The map resource table (one entry per name of mapObjectResourceNames), zero until mapObjectResourcesLoad fills it. */
void *x2_mapObjectResources[MAP_RESOURCE_COUNT] = {0};

/* The data that follows the table up to 0x2B7CF0 (.data, address order). The names and types are those of the
 * files that read them; this file reads only the second part mask. */
MapMaskBlock x2_mapMaskBlock = {0};
