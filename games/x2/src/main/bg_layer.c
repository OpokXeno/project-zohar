#include "common.h"
#include "shared.h"
#include "main/bg_layer.h"
#include "main/gr_screen.h"
#include "main/xgl_studio.h"
#include "main/xgl_cd.h"
#include "main/fade_ctrl.h"
#include "main/xgl_cd_arena.h"
#include "main/xenoActor.h"
#include "x2_frame.h"

/* The scissor of the font draws that follow set back to the whole frame: the columns 0..width - 1 and the rows
 * 0..height - 1 (the frame size of sRender), at its place among the font draws (x2_grScissorRecord). */
static void bgEmitScissorReset(FontDrawCursor *cursor, int width, int height) {
    (void)cursor;
    x2_grScissorRecord(0, width - 1, 0, height - 1);
}

/* The xglFontPrintExtFunc callback that resets the scissor of the font drawing to the whole frame. */
void x2_ScissorReset(FontDrawCursor *cursor, void *argument) {
    (void)argument;
    bgEmitScissorReset(cursor, x2_sRender.reso.frame_width, x2_sRender.reso.frame_height);
}

unsigned char bgLayerState0[8];

/* Layer state: BG_LAYER_DONE (include/main/bg_layer.h) marks a finished layer; BG_LAYER_READY_STATE means its start
 * and both files are in. */
#define BG_LAYER_READY_STATE 3
/* The XenoActor flag bgLayerCameraSetup sets on every pool record and bgLayerRelease clears; its meaning is not shown.
 */
#define BG_LAYER_FLAG 0x400
#define BG_LAYER_FADE_IN_FRAMES 8
#define BG_LAYER_WINDOW_WIDTH 512
#define BG_LAYER_WINDOW_HEIGHT 448

static struct XenoActor *bgLayerObjects[4];

/* PORT: the layers of the backdrop reach this far across the picture, in drawing units, at the camera's place and field
 * of view: more than the original picture's 512 and less than a wide picture. */
#define BG_LAYER_SPAN 698

/* PORT: on a picture wider than the backdrop its layers are enlarged evenly about the middle of the picture so that
 * they cover it. They are scaled across and up about the camera's axis, which enlarges their picture without changing
 * its shape: the rings stay round. The camera itself is the one the menu's own models are drawn with, which keep their
 * size. */
static void bgLayerCover(struct XenoActor *layer) {
    const int width = x2_frame_picture_width();
    const float scale = width > BG_LAYER_SPAN ? (float)width / (float)BG_LAYER_SPAN : 1.0f;

    layer->scale.x = scale;
    layer->scale.y = scale;
}

void x2_bgLayerPictureWidth(void) {
    int i;

    for (i = 0; i < BG_OBJECT_COUNT; i++) {
        if (bgLayerObjects[i] != 0) {
            bgLayerCover(bgLayerObjects[i]);
        }
    }
}
static void *bgLayerPxyData[4];
static void *bgLayerTxyData[8];

XglCamera *x2_bgLayerCamera = 0;
void x2_bgLayerLoad(int index);

/*
 * Clears the three layer slots (coordinate data, object) and the four state
 * bytes, starts loading the menu background and clears the camera gate.
 * State byte BG_BACK is written twice, as in the original.
 */
void x2_bgLayerInit(void) {
    bgLayerState0[BG_BACK] = 0;
    bgLayerPxyData[BG_BACK] = 0;
    bgLayerTxyData[BG_BACK] = 0;
    bgLayerObjects[BG_BACK] = 0;
    bgLayerPxyData[BG_MIDDLE] = 0;
    bgLayerTxyData[BG_MIDDLE] = 0;
    bgLayerObjects[BG_MIDDLE] = 0;
    bgLayerState0[BG_MENUBG] = 0;
    bgLayerState0[BG_FRONT] = 0;
    bgLayerState0[BG_MIDDLE] = 0;
    bgLayerPxyData[BG_FRONT] = 0;
    bgLayerTxyData[BG_FRONT] = 0;
    bgLayerObjects[BG_FRONT] = 0;
    bgLayerState0[BG_BACK] = 0;
    x2_bgLayerLoad(BG_MENUBG);
    x2_bgLayerCamera = 0;
}

/* Buffer sizes of the background layer files, in bytes, given to xglCdSectorAlloc: [0] the pxy data and [1] the txy
 * data of BG_BACK, then BG_MIDDLE and BG_FRONT. */
extern int x2_bgLayerFilePaths[];
extern char x2_bgBackPxyPath[];
extern char x2_bgBackTxyPath[];
extern char x2_bgMiddlePxyPath[];
extern char x2_bgMiddleTxyPath[];
extern char x2_bgFrontPxyPath[];
extern char x2_bgFrontTxyPath[];
extern const char x2_bgMiddleHierarchyPath[];
extern const char x2_bgFrontHierarchyPath[];
extern const char x2_bgMenuAnimationPath[];

/* One 512-byte hierarchy block, copied out of the read buffer. */
typedef struct BgLayerHierarchy {
    unsigned long long words[64];
} BgLayerHierarchy;

static _Alignas(16) unsigned char bgLayerReadBuffer[2048];
static BgLayerHierarchy bgLayerMiddleHierarchy;
static BgLayerHierarchy bgLayerFrontHierarchy;

/* Starts loading background layer `index` (BG_BACK, BG_MIDDLE, BG_FRONT: its pxy and txy files; BG_MENUBG: the menu
 * background hierarchies). */
void x2_bgLayerLoad(int index) {
    switch (index) {
    case BG_BACK:
        if (bgLayerState0[BG_BACK] == 0) {
            bgLayerPxyData[BG_BACK] = x2_xglCdSectorAlloc(x2_bgLayerFilePaths[0]);
            bgLayerTxyData[BG_BACK] = x2_xglCdSectorAlloc(x2_bgLayerFilePaths[1]);
            if (bgLayerPxyData[BG_BACK] != 0) {
                x2_xglCdReadFileAsync(x2_bgBackPxyPath, bgLayerPxyData[BG_BACK], 2, 0);
            }
            if (bgLayerTxyData[BG_BACK] != 0) {
                x2_xglCdReadFileAsync(x2_bgBackTxyPath, bgLayerTxyData[BG_BACK], 2, 1);
            }
            bgLayerState0[BG_BACK]++;
        }
        break;
    case BG_MIDDLE:
        if (bgLayerState0[BG_MIDDLE] == 0) {
            bgLayerPxyData[BG_MIDDLE] = x2_xglCdSectorAlloc(x2_bgLayerFilePaths[2]);
            bgLayerTxyData[BG_MIDDLE] = x2_xglCdSectorAlloc(x2_bgLayerFilePaths[3]);
            if (bgLayerPxyData[BG_MIDDLE] != 0) {
                x2_xglCdReadFileAsync(x2_bgMiddlePxyPath, bgLayerPxyData[BG_MIDDLE], 2, 2);
            }
            if (bgLayerTxyData[BG_MIDDLE] != 0) {
                x2_xglCdReadFileAsync(x2_bgMiddleTxyPath, bgLayerTxyData[BG_MIDDLE], 2, 3);
            }
            bgLayerState0[BG_MIDDLE]++;
        }
        break;
    case BG_FRONT:
        if (bgLayerState0[BG_FRONT] == 0) {
            bgLayerPxyData[BG_FRONT] = x2_xglCdSectorAlloc(x2_bgLayerFilePaths[4]);
            bgLayerTxyData[BG_FRONT] = x2_xglCdSectorAlloc(x2_bgLayerFilePaths[5]);
            if (bgLayerPxyData[BG_FRONT] != 0) {
                x2_xglCdReadFileAsync(x2_bgFrontPxyPath, bgLayerPxyData[BG_FRONT], 2, 4);
            }
            if (bgLayerTxyData[BG_FRONT] != 0) {
                x2_xglCdReadFileAsync(x2_bgFrontTxyPath, bgLayerTxyData[BG_FRONT], 2, 5);
            }
            bgLayerState0[BG_FRONT]++;
        }
        break;
    case BG_MENUBG:
        if (bgLayerState0[BG_MENUBG] == 0) {
            x2_xglCdReadFile(x2_bgMiddleHierarchyPath, bgLayerReadBuffer, 1, CD_NOTIFY_CURRENT);
            while (x2_xglCdServiceIfPending() != 0) {
            }
            bgLayerMiddleHierarchy = *(BgLayerHierarchy *)bgLayerReadBuffer;
            x2_xglCdReadFile(x2_bgFrontHierarchyPath, bgLayerReadBuffer, 1, CD_NOTIFY_CURRENT);
            while (x2_xglCdServiceIfPending() != 0) {
            }
            bgLayerFrontHierarchy = *(BgLayerHierarchy *)bgLayerReadBuffer;
            x2_xglCdReadFile(x2_bgMenuAnimationPath, bgLayerReadBuffer, 1, CD_NOTIFY_CURRENT);
            while (x2_xglCdServiceIfPending() != 0) {
            }
        }
        bgLayerState0[BG_MENUBG] = BG_LAYER_DONE;
        break;
    }
}

/* Loads the four background layers: back, menu background, middle, front. */
void x2_bgLayerLoadAll(void) {
    x2_bgLayerLoad(BG_BACK);
    x2_bgLayerLoad(BG_MENUBG);
    x2_bgLayerLoad(BG_MIDDLE);
    x2_bgLayerLoad(BG_FRONT);
}

const char x2_bgMiddleHierarchyPath[32] = "yosikawa\\model\\midle.xhr";
const char x2_bgFrontHierarchyPath[32] = "yosikawa\\model\\front.xhr";
const char x2_bgMenuAnimationPath[32] = "yosikawa\\model\\menubg.xap";

/*
 * Counts a finished file of a layer (index 0..5: two files per layer) and,
 * once both files of a layer are in (state BG_LAYER_READY_STATE and up), creates its object at
 * the origin. The middle and front layers wait for the menu background (its state is BG_LAYER_DONE)
 * and get the hierarchies bgLayerLoad copied out; BG_LAYER_DONE marks a layer done.
 */
void x2_bgLayerAdvance(int index) {
    switch ((unsigned char)index) {
    case 0:
    case 1: bgLayerState0[BG_BACK]++; break;
    case 2:
    case 3: bgLayerState0[BG_MIDDLE]++; break;
    case 4:
    case 5: bgLayerState0[BG_FRONT]++; break;
    }

    if (bgLayerState0[BG_BACK] != BG_LAYER_DONE && bgLayerState0[BG_BACK] >= BG_LAYER_READY_STATE) {
        if (bgLayerObjects[BG_BACK] == 0) {
            struct XenoActor *layer = x2_XenoActorAlloc();
            void *pxy_data;
            void *txy_data;

            bgLayerObjects[BG_BACK] = layer;
            pxy_data = bgLayerPxyData[BG_BACK];
            txy_data = bgLayerTxyData[BG_BACK];
            layer->position.x = 0.0f;
            layer->rsrc[XAct_Rsrc_TEX] = txy_data;
            layer->rsrc[XAct_Rsrc_MDL] = pxy_data;
            bgLayerObjects[BG_BACK]->position.y = 0.0f;
            bgLayerObjects[BG_BACK]->position.z = 0.0f;
            bgLayerObjects[BG_BACK]->rotation.x = 0.0f;
            bgLayerObjects[BG_BACK]->rotation.y = 0.0f;
            bgLayerObjects[BG_BACK]->rotation.z = 0.0f;
            bgLayerCover(bgLayerObjects[BG_BACK]);
        }
        bgLayerState0[BG_BACK] = BG_LAYER_DONE;
    }

    if (bgLayerState0[BG_MENUBG] == BG_LAYER_DONE) {
        if (bgLayerState0[BG_MIDDLE] != BG_LAYER_DONE && bgLayerState0[BG_MIDDLE] >= BG_LAYER_READY_STATE) {
            if (bgLayerObjects[BG_MIDDLE] == 0) {
                struct XenoActor *layer = x2_XenoActorAlloc();
                void *pxy_data;
                void *txy_data;

                pxy_data = bgLayerPxyData[BG_MIDDLE];
                txy_data = bgLayerTxyData[BG_MIDDLE];
                layer->rsrc[XAct_Rsrc_XHR] = &bgLayerMiddleHierarchy;
                layer->rsrc[XAct_Rsrc_MDL] = pxy_data;
                layer->rsrc[XAct_Rsrc_TEX] = txy_data;
                layer->rsrc[XAct_Rsrc_XAP] = bgLayerReadBuffer;
                bgLayerObjects[BG_MIDDLE] = layer;
                x2_XenoActorAllocMatrices(layer);
                x2_XenoActorSetBlendFrames(bgLayerObjects[BG_MIDDLE], 0.0f);
                x2_XenoActorSetBlendLocal(bgLayerObjects[BG_MIDDLE]);
                x2_XenoActorSetMode(bgLayerObjects[BG_MIDDLE], 1);
                bgLayerObjects[BG_MIDDLE]->position.x = 0.0f;
                bgLayerObjects[BG_MIDDLE]->position.y = 0.0f;
                bgLayerObjects[BG_MIDDLE]->position.z = 0.0f;
                bgLayerObjects[BG_MIDDLE]->rotation.x = 0.0f;
                bgLayerObjects[BG_MIDDLE]->rotation.y = 0.0f;
                bgLayerObjects[BG_MIDDLE]->rotation.z = 0.0f;
                bgLayerCover(bgLayerObjects[BG_MIDDLE]);
            }
            bgLayerState0[BG_MIDDLE] = BG_LAYER_DONE;
        }
        if (bgLayerState0[BG_MENUBG] == BG_LAYER_DONE) {
            if (bgLayerState0[BG_FRONT] != BG_LAYER_DONE && bgLayerState0[BG_FRONT] >= BG_LAYER_READY_STATE) {
                if (bgLayerObjects[BG_FRONT] == 0) {
                    struct XenoActor *layer = x2_XenoActorAlloc();
                    void *pxy_data;
                    void *txy_data;

                    pxy_data = bgLayerPxyData[BG_FRONT];
                    txy_data = bgLayerTxyData[BG_FRONT];
                    layer->rsrc[XAct_Rsrc_XHR] = &bgLayerFrontHierarchy;
                    layer->rsrc[XAct_Rsrc_MDL] = pxy_data;
                    layer->rsrc[XAct_Rsrc_TEX] = txy_data;
                    layer->rsrc[XAct_Rsrc_XAP] = bgLayerReadBuffer;
                    bgLayerObjects[BG_FRONT] = layer;
                    x2_XenoActorAllocMatrices(layer);
                    x2_XenoActorSetBlendFrames(bgLayerObjects[BG_FRONT], 0.0f);
                    x2_XenoActorSetBlendLocal(bgLayerObjects[BG_FRONT]);
                    x2_XenoActorSetMode(bgLayerObjects[BG_FRONT], 0);
                    bgLayerObjects[BG_FRONT]->position.x = 0.0f;
                    bgLayerObjects[BG_FRONT]->position.y = 0.0f;
                    bgLayerObjects[BG_FRONT]->position.z = 0.0f;
                    bgLayerObjects[BG_FRONT]->rotation.x = 0.0f;
                    bgLayerObjects[BG_FRONT]->rotation.y = 0.0f;
                    bgLayerObjects[BG_FRONT]->rotation.z = 0.0f;
                    bgLayerCover(bgLayerObjects[BG_FRONT]);
                }
                bgLayerState0[BG_FRONT] = BG_LAYER_DONE;
            }
        }
    }
}

/* Zeroes the first three words of both coordinate tables, the three layer state bytes and the camera gate. */
void x2_bgLayerResetState(void) {
    bgLayerPxyData[BG_FRONT] = 0;
    bgLayerTxyData[BG_FRONT] = 0;
    bgLayerState0[BG_BACK] = 0;
    bgLayerPxyData[BG_BACK] = 0;
    bgLayerTxyData[BG_BACK] = 0;
    bgLayerPxyData[BG_MIDDLE] = 0;
    bgLayerTxyData[BG_MIDDLE] = 0;
    bgLayerState0[BG_FRONT] = 0;
    bgLayerState0[BG_MIDDLE] = 0;
    x2_bgLayerCamera = 0;
}

float x2_bgLayerCameraFov = 0.6981317400932312f;

/* Sets up the background camera on first use, then resets the actor flags and the fade-in. */
void x2_bgLayerCameraSetup(void) {
    XglCamera *camera;

    if (x2_bgLayerCamera == 0) {
        camera = x2_xglStudioSelectGetActiveCamera(0);
        x2_bgLayerCamera = camera;
        camera->travel.position.z = 14.0f;
        camera->travel.fov = x2_bgLayerCameraFov;
        camera->travel.position.x = 0.0f;
        camera->travel.position.y = 0.0f;
        camera->travel.rotation.x = 0.0f;
        camera->travel.rotation.y = 0.0f;
        camera->travel.rotation.z = 0.0f;
        x2_xglCameraSetWindow(camera, 0, 0, BG_LAYER_WINDOW_WIDTH, BG_LAYER_WINDOW_HEIGHT);
    }
    x2_XenoActorSetFlagAll(BG_LAYER_FLAG);
    x2_frame_set_cinema(0);
    x2_fadeReset();
    x2_fadeStartIn(BG_LAYER_FADE_IN_FRAMES);
}

/* Releases the layer objects and clears the BG_LAYER_FLAG flag of every pool record. */
void x2_bgLayerRelease(void) {
    int i;
    int pool_count;
    struct XenoActor *actor;

    for (i = 0; i < BG_OBJECT_COUNT; i++) {
        if (bgLayerObjects[i] != 0) {
            x2_XenoActorRelease(bgLayerObjects[i]);
        }
        bgLayerObjects[i] = 0;
    }
    pool_count = x2_XenoActorGetPoolCount();
    for (i = 0; i < pool_count; i++) {
        actor = x2_XenoActorPoolGet(i);
        if (actor != 0) {
            actor->drawFlags &= ~BG_LAYER_FLAG;
        }
    }
}

/* Clears bits 0x400 and 0x2 of the flags of background layer `index`, when the camera gate is set. */
void x2_bgLayerClearFlags(int index) {
    struct XenoActor *layer;

    if (x2_bgLayerCamera != 0) {
        x2_frame_set_cinema(0);
        layer = bgLayerObjects[index];
        if (layer != 0) {
            layer->drawFlags &= ~0x402;
        }
    }
}

/* Clears the flags of the three layers 0..2. */
void x2_bgLayerClearAllFlags(void) {
    x2_bgLayerClearFlags(0);
    x2_bgLayerClearFlags(1);
    x2_bgLayerClearFlags(2);
}

char x2_bgBackPxyPath[32] = "yosikawa\\model\\back.pxy";
char x2_bgBackTxyPath[32] = "yosikawa\\model\\back.txy";
char x2_bgMiddlePxyPath[32] = "yosikawa\\model\\midle.pxy";
char x2_bgMiddleTxyPath[32] = "yosikawa\\model\\midle.txy";
char x2_bgFrontPxyPath[32] = "yosikawa\\model\\front.pxy";
char x2_bgFrontTxyPath[32] = "yosikawa\\model\\front.txy";

int x2_bgLayerFilePaths[8] = {22528, 92160, 86016, 26624, 51200, 10240, 0, 0};
