#include "common.h"
#include "main/save_screen.h"
#include "shared.h"
#include "main/menu_scene.h"
#include "ov02/title.h"
#include "main/ysegf.h"
#include "main/msg_balance.h"
#include "main/xgl_flags.h"
#include "main/xgl_cd.h"
#include "main/se_bank_load.h"
#include "main/sound_driver.h"
#include "main/pad.h"
#include "main/xgl_camera.h"
#include "main/TiCameraSolver.h"
#include "main/xenoActor.h"
#include "main/xgl_2.h"
#include "main/xgl_mc_request.h"
#include "main/game_data.h"
#include "main/gr_screen.h"
#include "main/xgl_thread.h"
#include "main/nml_model_set.h"
#include "main/xgl_light.h"
#include "main/xgl_hdd.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "ov02/title_hdd_install.h"
#include "ov02/title_game_init.h"
#include "ov02/logo.h"
#include "main/xgl_render.h"
#include "main/step_loop.h"
#include "main/xgl_studio.h"
#include "main/get.h"
#include "main/save_party_init.h"
#include "x2_autosave.h"
#include "x2_frame.h"
#include "x2_picture.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zsv.h"

/* The title picture: raw pixels of the whole screen, four bytes each. */
#define TITLE_PICTURE_WIDTH 512
#define TITLE_PICTURE_HEIGHT 448
#define TITLE_PICTURE_BYTES (TITLE_PICTURE_WIDTH * TITLE_PICTURE_HEIGHT * 4)

/* Where the original read the title's three files, one behind the other. The demo scene's
 * table still counts its records against the address it had there (titleTableReadNotify). */
#define TITLE_ORIGINAL_FILE_BASE 0x01000000u

/* The window of the menu entries in the object texture: its first block, with a buffer width
 * of 8 (512 pixels) and 32-bit pixels. One entry is a row of 18 texels, 120 wide. */
#define TITLE_ENTRY_BASE_BLOCK 0
#define TITLE_ENTRY_BUFFER_WIDTH 8
#define TITLE_ENTRY_TEXELS_WIDE 0x780
#define TITLE_ENTRY_TEXELS_HIGH 0x120

/* PORT: the entry of the options the port adds (titleOptionsImage), after the rows of the object texture: 0 new game,
 * 1 continue, 2 install, 3 uninstall, 4 exit, 5 theater. */
#define TITLE_SLOT_OPTIONS 6

/* The drawing origin of the original's vertices, in sixteenths of a pixel, and the corners of
 * a sprite over the whole picture: from (-0.5, -0.5625) to (511.5, 447.4375). */
#define TITLE_ORIGIN_X 0x7000
#define TITLE_ORIGIN_Y 0x7200
#define TITLE_LEFT 0x6FF8
#define TITLE_TOP 0x71F7
#define TITLE_RIGHT 0x8FF8
#define TITLE_BOTTOM 0x8DF7
#define TITLE_COLOR_NEUTRAL 0x00808080u

/* The fade level (titleState.fade_level) starts at TITLE_FADE_MAX and drops TITLE_FADE_STEP per frame. */
#define TITLE_FADE_MAX 128
#define TITLE_FADE_STEP 4
/* The steps of the cover of the demo scene and of the title's alpha per logic frame. */
#define TITLE_COVER_STEP 4
#define TITLE_ALPHA_STEP 2

/* Frames a press is ignored after startup or a cursor move. */
#define TITLE_PREROLL_FRAMES 4

/* Title sound ids: the cursor move and the accept/start press. */
enum { TITLE_SE_CURSOR_MOVE = 0x1000001, TITLE_SE_ACCEPT = 0x1000002 };

/* A 16-byte slot of three floats: the title light and camera vectors. */
typedef struct TitleVec3Slot {
    float x;
    float y;
    float z;
    unsigned char unmodeled_0c[0x04];
} TitleVec3Slot;

/* The title table block at titleTable: a ready flag, the list index, a count, the table pointer, the record in use and
 * its frame counter. */
typedef struct TitleTableState {
    unsigned char table_ready;
    unsigned char list_index;
    unsigned char unmodeled_02;
    unsigned char table_count;
    /* The table as read: word 0 is its size in bytes, the others are offsets of records and
     * resources. The original turned them into addresses in place. The port leaves them and
     * keeps where they count from. */
    u32 *words;
    u8 *data;               /* the end of the table rounded up to 64 bytes: entry 0, and the base of the offsets */
    u32 original_address;   /* where the original had the table */
    TiCameraRecord *record;
    short frame;
    short frame_end;
    /* 0x10: the light set of the title scene (0x180 bytes, up to the end of the block). The code fills it row by row:
     * rows 0-6 (the directions and the view direction) from the rotated titleLightDirection, rows 7-14 (the colors
     * and both ambient colors) copied from titleLightVectors; the shadow and point light rows stay as they are. */
    union {
        XglLightSet set;
        XglFVector rows[24];
    } lights;
} TitleTableState;
/* titleTable.table_ready: where the title scene is in its table. */
enum {
    TITLE_TABLE_IDLE = 0,
    TITLE_TABLE_READY = 1,      /* enough records are loaded for the scene to start */
    TITLE_TABLE_BEGIN_LIST = 2, /* picks the list at list_index and places its actors */
    TITLE_TABLE_PLAYING = 3     /* steps the frames of the current record */
};
/* table_count holds this value until the offsets of the table are relocated into pointers. */
#define TITLE_TABLE_UNRELOCATED 255
/* Each title list (titleTableLists, and the entries after its two header bytes) ends with this byte. */
#define TITLE_LIST_END 0xFF
/* Records the table must hold before the scene starts; bytes read before the offsets are checked. */
#define TITLE_TABLE_MIN_RECORDS 13
#define TITLE_TABLE_MIN_READ 2048
extern TitleVec3Slot x2_titleLightVectors[];

/* The title state block at titleState: the fade level halfword sits at +0x10. */
typedef struct TitleState {
    u8 *texture;       /* the title picture as read */
    u8 *object_buffer; /* the title object file as read: the texture set of the menu entries */
    int selected_group;
    int hdd_stage; /* 0x0C: the HDD mount stage from xglHddMount (-1 none) */
    s16 fade_level;
    s16 scene_cover; /* weight of the white cover over the 3D scene, 128 down to 0 */
    s16 field_14;
    unsigned char viewer_timer; /* timer of the hidden viewer mode */
    unsigned char unmodeled_17[0x09];
    signed char group_slot[4];
    unsigned char unmodeled_24[0x0c];
    Vector4 pan; /* 0x30: the camera pan the title scrolls by */
} TitleState;
#include "title_options_label.inc"

/* PORT: the title comes back to the options entry when the options page that it opened closes. */
static int titleBackToOptions;

/* PORT: the picture of the options entry, as the rows of the object texture are: the grey levels of the label on the
 * bar's alpha, on the scale of the texture set's images (255 opaque), as the entries of the object texture are.
 * Filled when it is made: x2_Title releases it. */
static ZrImage *titleOptionsFilled;

static ZrImage *titleOptionsImage(void) {
    static unsigned char pixels[sizeof(titleOptionsGrey) * 4];
    ZrImage *image = x2_picture_image(titleOptionsGrey, 120, 18);
    int x;
    int y;

    if (image == 0 || image == titleOptionsFilled) {
        return image;
    }
    for (y = 0; y < 18; y++) {
        for (x = 0; x < 120; x++) {
            unsigned char *texel = &pixels[(y * 120 + x) * 4];
            int alpha = titleOptionsAcross[x] * titleOptionsDown[y] / 255;

            texel[0] = texel[1] = texel[2] = titleOptionsGrey[y * 120 + x];
            texel[3] = (unsigned char)alpha;
        }
    }
    zr_image_update(image, pixels);
    titleOptionsFilled = image;
    return image;
}

/* Title state storage: the static block of this TU (titleState, titleTable and the two gaps around them). */
static unsigned char titleStateLeadGap[8];
static TitleState titleState;
static TitleTableState titleTable;

/* The memory of the title's files, for as long as the title runs. */
static ZmemScope *titleScope;

/* Read-only data of this TU, in address order (before the functions whose switch tables follow it). */
const char x2_titleMusicPath[16] = "yajima\\M-01.adx";
const char x2_titleObjectTexturePath[24] = "yajima\\titleobj.xtx";
const char x2_titleDisc1Path[24] = "yajima\\title.bin";
const char x2_titleDisc2Path[24] = "yajima\\title2.bin";
const char x2_titleBg2Path[24] = "yajima\\titlebg2.bin";

int x2_titleGroupMinus2Dummy(void) {
    return 0;
}

/*
 * Keeps the picture that is on screen. The original copied the displayed buffer into the draw
 * buffer and into the work buffer with two transfers inside video memory, so that the picture
 * stayed visible while the title loaded and could be mixed with the title afterwards. The
 * render services keep the picture of the frame before in the game target by themselves, so
 * only the copy for the later mix remains: the capture slot that stands for the work buffer.
 */
void x2_copyframe(void) {
    x2_xglRenderCopyDisp2Flip();
}

/* One sprite between two corners given in the original's vertex coordinates, sixteenths of a
 * pixel from its drawing origin. The texture coordinates are fractions of the texture's size.
 * Depth 0, as in the original's vertices. */
static void titleSprite(ZrFrame *frame, int x0, int y0, int x1, int y1, float s0, float t0, float s1, float t1,
                        u32 rgba) {
    Zr2dVertex corners[2];

    memset(corners, 0, sizeof(corners));
    corners[0].x = x0 - TITLE_ORIGIN_X;
    corners[0].y = y0 - TITLE_ORIGIN_Y;
    corners[0].s = s0;
    corners[0].t = t0;
    corners[1].x = x1 - TITLE_ORIGIN_X;
    corners[1].y = y1 - TITLE_ORIGIN_Y;
    corners[1].s = s1;
    corners[1].t = t1;
    corners[0].rgba = corners[1].rgba = rgba;
    corners[0].q = corners[1].q = 1.0f;
    corners[0].fog = corners[1].fog = 255;
    zr_2d_sprite(frame, corners);
}

/* The state of a sprite that shows the picture kept by copyframe: the capture as a texture
 * without alpha, over the whole wide picture. */
static void titleKeptPictureState(ZrState *state) {
    zr_state_default(state);
    state->depth_test = ZR_DEPTH_ALWAYS;
    state->depth_write = 1;
    state->mask_write = ZR_MASK_SET;
    state->texture_function = ZR_TFX_MODULATE;
    state->texture_alpha = 0;
    state->filter_linear = 1;
    state->clamp_u = 1;
    state->clamp_v = 1;
    state->texture.kind = ZR_TEXTURE_CAPTURE;
    state->texture.slot = X2_FRAME_CAPTURE_FLIP;
}

/* Entry index of the demo scene's table: a record or a resource. Entry 0 is the start of the
 * data behind the table. */
static void *titleTableEntry(u32 index) {
    if (index == 0)
        return titleTable.data;
    return titleTable.data + titleTable.words[index];
}

void x2_titleFrameHookDummy(void) {}

extern const char x2_titleMusicPath[];

/* Starts the title music: opens titleMusicPath and starts it in sound slot 0. */
void x2_titleStartBgm(void) {
    x2_soundSlotSetVolume(0, -1, 0);
    x2_soundSlotStartFile(0, x2_titleMusicPath);
}

/*
 * CdCompletionCallback of the titleBg2Path read: event 3 relocates the table offsets once and marks the table
 * ready after TITLE_TABLE_MIN_RECORDS records; event 4 resets table_count.
 */
void x2_titleTableReadNotify(int event, int size, int tag) {
    u32 *words;
    u32 entries;
    u32 pad;
    u32 index;
    int count;

    (void)tag;
    switch (event) {
    case 3:
        if (size < TITLE_TABLE_MIN_READ) {
            return;
        }
        words = titleTable.words;
        if (titleTable.table_count == TITLE_TABLE_UNRELOCATED) {
            titleTable.data = (u8 *)words + ((words[0] + 63) & ~63u);
            titleTable.table_count = 0;
        }
        /*
         * Counts the entries whose data has arrived. The original had turned the offsets of
         * the table into addresses and compared each word with the address of the end of the
         * read. It did not stop at the end of the table: the words behind it are compared as
         * they are, against the address the read ended at in the original's memory. The port
         * stops at the end of what was read.
         */
        entries = words[0] >> 2;
        pad = (u32)(titleTable.data - (u8 *)words);
        count = 0;
        for (index = 1; (index + 1) * 4 <= (u32)size; index++) {
            if (index < entries) {
                if (pad + words[index] > (u32)size) {
                    break;
                }
            } else if (words[index] > titleTable.original_address + (u32)size) {
                break;
            }
            count++;
        }
        titleTable.table_count = count;
        if (titleTable.table_ready != 0 || count < TITLE_TABLE_MIN_RECORDS) {
            return;
        }
        titleTable.table_ready = TITLE_TABLE_READY;
        break;
    case 4: titleTable.table_count = TITLE_TABLE_UNRELOCATED; break;
    }
}

/* One 24-byte layout record: a position triple, then the rotation triple (titleActorPlacements[0] + 0xC). */
typedef struct TitleLayoutRecord {
    float position[3];
    float rotation[3];
} TitleLayoutRecord;
extern TitleLayoutRecord x2_titleActorPlacements[];

/* The camera angle pairs (x, y) of the seven light rounds. */
extern float x2_titleLightAngles[][2];

extern u8 *x2_titleTableLists[];
extern Vector4 x2_titleLightDirection;
extern Vector4 x2_titleFogColor;
extern float x2_titleFogDistances[4];
extern int x2_padDebugCount;

/*
 * Title scene step, called every frame by Title: BEGIN_LIST places the actors and light rows of the current list,
 * PLAYING steps the camera and the actors through the current record, then the debug-code check runs.
 */
void x2_titleRunScene(void) {
    struct XenoActor *actor;
    u8 *cur;
    u8 *entries;
    u32 head;
    u32 raw;
    u32 key;
    u32 pos;
    int n;
    int light_round;
    int prev_count;
    int new_count;
    float rate;
    Vector4 tmp;
    Matrix4 saved;
    u32 entry;
    XglCamera *camera;
    int shot_cut = 0;

    switch (titleTable.table_ready) {
    case TITLE_TABLE_READY: titleTable.table_ready = TITLE_TABLE_BEGIN_LIST; titleTable.list_index = 0;
    case TITLE_TABLE_BEGIN_LIST:
        shot_cut = 1;
        cur = x2_titleTableLists[titleTable.list_index];
        while (cur == 0 || titleTable.table_count < cur[1]) {
            x2_titleStartBgm();
            titleTable.list_index = 0;
            cur = x2_titleTableLists[0];
        }
        entries = cur + 2;
        head = cur[0];
        while (*cur++ != TITLE_LIST_END) {
        }
        x2_XenoActorPoolInitDefault();
        for (n = 0; entries[n] != TITLE_LIST_END; n++) {
        }
        titleTable.record = titleTableEntry(2 * n + head);
        titleTable.frame = titleTable.record->frameStart;
        titleTable.frame_end = titleTable.record->frameEnd;

        while (1) {
            actor = x2_XenoActorAlloc();
            actor->position.x =
                actor->position.y =
                    actor->position.z = 0.0f;
            actor->rotation.x =
                actor->rotation.y =
                    actor->rotation.z = 0.0f;
            actor->drawFlags |= 1;
            key = *cur++;
            raw = key;
            if (raw == 0xFF) {
                key = 0;
            }
            if (raw == 0xFA) {
                key = 19;
            }
            actor->rsrc[XAct_Rsrc_MDL] = titleTableEntry(key);
            actor->rsrc[XAct_Rsrc_TEX] = titleTableEntry(key + 1);
            if (key == 0) {
                break;
            }
            actor->rsrc[XAct_Rsrc_XHR] = titleTableEntry(key + 2);
            for (pos = 0; (entry = entries[pos]) != TITLE_LIST_END; pos++) {
                if (entry == raw) {
                    key = (head + 2 * pos) & 0xFF;
                    break;
                }
            }
            actor->rsrc[XAct_Rsrc_3] = titleTableEntry(key);
            actor->rsrc[XAct_Rsrc_SlotEntry] = titleTableEntry(key + 1);
            key = *cur;
            actor->position.x = x2_titleActorPlacements[key].position[0];
            actor->position.y = x2_titleActorPlacements[key].position[1];
            actor->position.z = x2_titleActorPlacements[key].position[2];
            actor->rotation.x = x2_titleActorPlacements[key].rotation[0];
            actor->rotation.y = x2_titleActorPlacements[key].rotation[1];
            actor->rotation.z = x2_titleActorPlacements[key].rotation[2];
            cur++;
            if (titleTable.list_index == 7 && ((key + 250) & 0xFF) < 2) {
                actor->shadowType = 1;
                actor->drawParam = 0.8f;
            }
            x2_XenoActorAllocMatrices(actor);
            x2_XenoActorSetMode(actor, 0);
        }
        for (light_round = 0; light_round < 7; light_round++) {
            x2_xglMatrixStackUnit();
            x2_xglMatrixStackRotX(x2_titleLightAngles[light_round][0]);
            x2_xglMatrixStackRotY(x2_titleLightAngles[light_round][1]);
            x2_xglMatrixStackSave(saved);
            x2_xglVectorMulMat(&tmp, saved, &x2_titleLightDirection);
            titleTable.lights.rows[light_round][0] = tmp.x;
            titleTable.lights.rows[light_round][1] = tmp.y;
            titleTable.lights.rows[light_round][2] = tmp.z;
        }
        for (light_round = 0; light_round < 8; light_round++) {
            titleTable.lights.rows[7 + light_round][0] = x2_titleLightVectors[light_round].x;
            titleTable.lights.rows[7 + light_round][1] = x2_titleLightVectors[light_round].y;
            titleTable.lights.rows[7 + light_round][2] = x2_titleLightVectors[light_round].z;
        }
        titleState.pan.x = titleState.pan.y = titleState.pan.z = titleState.pan.w = 0.0f;
        titleTable.table_ready = titleTable.table_ready + 1;
    case TITLE_TABLE_PLAYING:
        if (titleState.scene_cover > 0) {
            titleState.scene_cover -= 4;
            if (titleState.scene_cover < 0) {
                titleState.scene_cover = 0;
            }
        }
        x2_pxySetDefaultLight(&titleTable.lights.set);
        x2_nmlModelSetGlobalFogCol(&x2_titleFogColor);
        x2_nmlModelSetGlobalFogDist(x2_titleFogDistances[0], x2_titleFogDistances[1], x2_titleFogDistances[2],
                                 x2_titleFogDistances[3]);
        x2_pxyRequestOverlayPass();
        camera = x2_xglStudioGetCamera2(0);
        x2_tiCameraReadRecord(camera, titleTable.record, x2_I2F(titleTable.frame));
        if (titleState.field_14 == 0) {
            rate = 0.0003f;
            titleState.pan.x -= x2_I2F(x2_PadData[0].leftY) * rate;
            camera->travel.rotation.x = camera->travel.rotation.x + titleState.pan.x;
            titleState.pan.y -= x2_I2F(x2_PadData[0].leftX) * rate;
            camera->travel.rotation.y = camera->travel.rotation.y + titleState.pan.y;
        }
        x2_xglCameraMove(camera);
        x2_XenoActorDoit();
        /* PORT: keep and apply the picture camera before XenoActorDisp so model culling
         * matches the camera pxyFlush draws with, and notify on camera cuts. */
        x2_xglStudioStepKeep(x2_xglStepLogicFrame());
        if (shot_cut || x2_xglStudioStepCut(0)) {
            x2_frame_camera_cut();
        }
        x2_xglStudioStepShow(x2_StepShown);
        x2_XenoActorDisp();
        titleTable.frame = titleTable.frame + 1;
        if (titleTable.frame < titleTable.frame_end) {
            break;
        }
        titleTable.table_ready = TITLE_TABLE_BEGIN_LIST;
        titleTable.list_index = titleTable.list_index + 1;
        break;
    case TITLE_TABLE_IDLE:
    case 255: break;
    }

    if (titleState.field_14 == 0) {
        if (x2_PadData[0].held & PAD_R3) {
            titleState.viewer_timer = 64;
        }
        if (titleState.viewer_timer != 0) {
            titleState.viewer_timer = titleState.viewer_timer - 1;
        }
        if (titleState.viewer_timer == 0) {
            x2_padDebugCount = 0;
            titleState.field_14 = 2;
        }
    } else if (titleState.field_14 == 128) {
        prev_count = x2_padDebugCount;
        new_count = x2_padRightStickRotate(12);
        if (prev_count != new_count) {
            titleState.viewer_timer = 30;
        }
        if (titleState.viewer_timer != 0) {
            titleState.viewer_timer = titleState.viewer_timer - 1;
            if (x2_padDebugCount >= 3) {
                titleState.field_14 = 0;
                titleState.viewer_timer = 64;
            }
        }
        if (titleState.viewer_timer == 0) {
            x2_padDebugCount = 0;
        }
    } else {
        if (titleState.field_14 < 128) {
            titleState.field_14 = titleState.field_14 + 2;
        }
        if (titleState.field_14 >= 129) {
            titleState.field_14 = 128;
        }
    }
}

/*
 * PORT: the pictures between two logic frames. The fade of the kept picture, the cover of the demo scene and the
 * alpha of the title and its entries move by a small step once per logic frame (20 a second here); a picture at
 * the part r of a logic frame shows each on its way from the value that the logic frame before drew. A value that
 * jumps (the title that appears or goes at once) shows the logic frame's value. The draw runs queue the title's draw
 * again in place of the kept text of the logic frame (titleDrawRun).
 */
static s16 titleDrawnFade;
static s16 titleDrawnCover;
static s16 titleDrawnAlpha;

/* The value a picture at the part of the logic frame it shows draws: on its way from before when the step is no
 * larger than step. */
static int titleShown(int before, int now, int step) {
    if (now - before > step || before - now > step) {
        return now;
    }
    return x2_StepShownBetween(before, now, x2_StepShown);
}

/* The values that the logic frame before drew: kept at the start of each logic frame of the title. */
static void titleKeepDrawn(void) {
    titleDrawnFade = titleState.fade_level;
    titleDrawnCover = titleState.scene_cover;
    titleDrawnAlpha = titleState.field_14;
}

/*
 * Draws the title over the demo scene. It runs as a draw callback of the font layer, after
 * the 3D scene, and adds in this order: the cover of the scene, the title picture, the menu
 * entries and the mix with the picture kept by copyframe.
 */
void x2_titleDrawFrame(FontDrawCursor *cursor, void *argument) {
    ZrFrame *frame = cursor->frame;
    ZrState state;
    ZrImage *picture;
    ZrImage *entries;
    int entries_width;
    int entries_height;
    int visible;
    int pos_y;
    int pos_x;
    int width;
    int height;
    int slot;
    int group_index;
    const int fade = titleShown(titleDrawnFade, titleState.fade_level, TITLE_FADE_STEP);
    const int cover = titleShown(titleDrawnCover, titleState.scene_cover, TITLE_COVER_STEP);
    const u32 alpha = (u32)titleShown(titleDrawnAlpha, titleState.field_14, TITLE_ALPHA_STEP);

    (void)argument;
    if (frame == 0) {
        return;
    }
    /*
     * The cover of the demo scene: a white sprite over the whole picture, mixed as
     * (Cs - Cd) * FIX + Cd with FIX the cover value. The depth test always passes.
     */
    if (cover > 0) {
        zr_state_default(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = (u8)cover;
        state.depth_test = ZR_DEPTH_ALWAYS;
        state.depth_write = 1;
        zr_2d_set_state(frame, &state);
        x2_frame_anchor_set(ZR_ANCHOR_FILL);
        titleSprite(frame, TITLE_LEFT, TITLE_TOP, TITLE_RIGHT, TITLE_BOTTOM, 0.0f, 0.0f, 0.0f, 0.0f, 0x80FFFFFFu);
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    }
    /*
     * The title picture. The original sent it to texture memory in two halves and drew each
     * as a sprite over the upper and the lower 224 lines: the texels with their own alpha,
     * multiplied by the alpha of the title, mixed as (Cs - Cd) * As + Cd. Each texel lies on
     * one pixel.
     */
    picture = x2_picture_image(titleState.texture, TITLE_PICTURE_WIDTH, TITLE_PICTURE_HEIGHT);
    zr_state_default(&state);
    state.blend = ZR_BLEND_NORMAL;
    state.depth_test = ZR_DEPTH_ALWAYS;
    state.depth_write = 1;
    state.texture_function = ZR_TFX_MODULATE;
    state.texture_alpha = 1;
    state.clamp_u = 1;
    state.clamp_v = 1;
    if (picture != 0) {
        state.texture.kind = ZR_TEXTURE_IMAGE;
        state.texture.image = picture;
        zr_2d_set_state(frame, &state);
        titleSprite(frame, TITLE_LEFT, TITLE_TOP, TITLE_RIGHT, TITLE_BOTTOM, 0.0f, 0.0f, 1.0f, 1.0f,
                    TITLE_COLOR_NEUTRAL | (alpha << 24));
    }
    /*
     * The menu entries, from the object texture: the same mix, with a linear filter. The
     * entry under the cursor is drawn at its full size, the others smaller.
     */
    entries = x2_picture_set_image(titleState.object_buffer, TITLE_ENTRY_BASE_BLOCK, TITLE_ENTRY_BUFFER_WIDTH,
                                   &entries_width, &entries_height);
    visible = 0;
    for (group_index = 0; group_index < 4; group_index++) {
        if (titleState.group_slot[group_index] != -1) {
            visible++;
        }
    }
    if (entries != 0) {
        state.filter_linear = 1;
        state.texture.kind = ZR_TEXTURE_IMAGE;
        state.texture.image = entries;
        zr_2d_set_state(frame, &state);
    }
    for (group_index = 0; group_index < 5; group_index++) {
        pos_x = 0xC4;
        if (visible < 5 && group_index < 4) {
            pos_y = (0x48 / (visible + 1)) + (group_index * (0x48 / visible)) + 0x120;
        } else {
            pos_y = group_index * 0x12 + 0x120;
        }
        width = 0x78;
        height = 0x12;
        if (titleState.selected_group != group_index) {
            pos_x = 0xD8;
            width = 0x50;
            pos_y += 3;
            height = 0xC;
        }
        if (group_index == 4) {
            break;
        }
        slot = titleState.group_slot[group_index];
        if (slot == TITLE_SLOT_OPTIONS) {
            ZrImage *options = titleOptionsImage();
            int x_pos = pos_x * 16 + TITLE_LEFT;
            int y_pos = pos_y * 16 + TITLE_TOP;

            if (options != 0) {
                state.filter_linear = 1;
                state.texture.kind = ZR_TEXTURE_IMAGE;
                state.texture.image = options;
                zr_2d_set_state(frame, &state);
                titleSprite(frame, x_pos, y_pos, x_pos + width * 16, y_pos + height * 16, 0.0f, 0.0f, 1.0f, 1.0f,
                            TITLE_COLOR_NEUTRAL | (alpha << 24));
                if (entries != 0) {
                    state.texture.image = entries;
                    zr_2d_set_state(frame, &state);
                }
            }
        } else if (slot != -1 && entries != 0) {
            int slot_offset = slot * TITLE_ENTRY_TEXELS_HIGH;
            int x_pos = pos_x * 16 + TITLE_LEFT;
            int y_pos = pos_y * 16 + TITLE_TOP;

            titleSprite(frame, x_pos, y_pos, x_pos + width * 16, y_pos + height * 16, 0.0f,
                        (float)slot_offset / (float)(entries_height * 16),
                        (float)TITLE_ENTRY_TEXELS_WIDE / (float)(entries_width * 16),
                        (float)(slot_offset + TITLE_ENTRY_TEXELS_HIGH) / (float)(entries_height * 16),
                        TITLE_COLOR_NEUTRAL | (alpha << 24));
        }
    }
    /*
     * The picture kept by copyframe, over the whole frame, mixed as (Cs - Cd) * FIX + Cd with
     * FIX the fade value: the title appears out of the picture that was shown before it.
     */
    if (fade > 0) {
        x2_frame_layer_begin(ZR_LAYER_POST);
        titleKeptPictureState(&state);
        state.blend = ZR_BLEND_FIXED;
        state.fixed_alpha = (u8)fade;
        zr_2d_set_state(frame, &state);
        x2_frame_anchor_set(ZR_ANCHOR_FILL);
        titleSprite(frame, TITLE_LEFT, TITLE_TOP, TITLE_RIGHT, TITLE_BOTTOM, 0.0f, 0.0f, 1.0f, 1.0f,
                    TITLE_COLOR_NEUTRAL | 0x80000000u);
        x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
        x2_frame_layer_end();
    }
    return x2_xglFontReloadTexture(cursor, 0);
}

/* Title fade transition: steps the fade level down until it reaches zero. */
/* The picture kept by copyframe over the whole frame, its colours multiplied by the three
 * levels (128 leaves them as they are). No mixing. */
static void titleDrawKeptPicture(int red, int green, int blue) {
    ZrFrame *frame = x2_frame_session() != 0 ? x2_frame_current() : 0;
    ZrState state;

    if (frame == 0) {
        return;
    }
    x2_frame_layer_begin(ZR_LAYER_POST);
    titleKeptPictureState(&state);
    zr_2d_set_state(frame, &state);
    x2_frame_anchor_set(ZR_ANCHOR_FILL);
    titleSprite(frame, TITLE_LEFT, TITLE_TOP, TITLE_RIGHT, TITLE_BOTTOM, 0.0f, 0.0f, 1.0f, 1.0f,
                (u32)red | ((u32)green << 8) | ((u32)blue << 16) | 0x80000000u);
    x2_frame_anchor_set(ZR_ANCHOR_CENTRE);
    x2_frame_layer_end();
}

/*
 * PORT: the fade when the title is left runs as a loop of pieces: each picture shows the levels of the kept picture on
 * their way from the logic frame before's to the logic frame's (the first logic frame shows its own levels).
 */
static int titleFadeFrom[3];
static int titleFadeTo[3];

static void titleDrawFadeShown(void) {
    titleDrawKeptPicture(x2_StepShownBetween(titleFadeFrom[0], titleFadeTo[0], x2_StepShown),
                         x2_StepShownBetween(titleFadeFrom[1], titleFadeTo[1], x2_StepShown),
                         x2_StepShownBetween(titleFadeFrom[2], titleFadeTo[2], x2_StepShown));
}

/* The pictures before the next logic frame's start, then the frame that holds it. */
static void titleFadeFrameBegin(void) {
    while (!x2_StepLoopFrameBegin()) {
        x2_StepLoopDrawRunBegin();
        titleDrawFadeShown();
        x2_StepLoopDrawRunEnd();
    }
}

/* The levels of the logic frame: the levels before are those of the logic frame before, or these for the first. */
static void titleFadeLevels(int red, int green, int blue, int first) {
    titleFadeFrom[0] = first ? red : titleFadeTo[0];
    titleFadeFrom[1] = first ? green : titleFadeTo[1];
    titleFadeFrom[2] = first ? blue : titleFadeTo[2];
    titleFadeTo[0] = red;
    titleFadeTo[1] = green;
    titleFadeTo[2] = blue;
}

void x2_titleFadeTransition(int mode) {
    int full_level;
    int red;
    int green;
    int blue;
    int first = 1;

    titleState.fade_level = TITLE_FADE_MAX;
    full_level = TITLE_FADE_MAX;
    do {
        titleFadeFrameBegin();
        if (mode == 0) {
            titleState.fade_level -= 16;
        } else {
            titleState.fade_level -= TITLE_FADE_STEP;
        }
        if (titleState.fade_level < 0) {
            titleState.fade_level = 0;
        }
        if (mode == 0) {
            red = green = blue = titleState.fade_level;
        } else {
            int progress = full_level - titleState.fade_level;
            int scaled = progress * 3;

            blue = titleState.fade_level;
            red = full_level - progress * 2;
            if (red < 0) {
                red = 0;
            }
            green = full_level - scaled / 2;
            if (green < 0) {
                green = 0;
            }
        }
        titleFadeLevels(red, green, blue, first);
        first = 0;
        titleDrawFadeShown();
        x2_StepLoopFrameEnd();
        if (titleState.fade_level == 0) {
            titleFadeFrameBegin();
            titleFadeLevels(red, green, blue, 0);
            titleDrawFadeShown();
            x2_StepLoopFrameEnd();
        }
    } while (titleState.fade_level > 0);
    x2_StepLoopFinish(titleDrawFadeShown);
    x2_copyframe();
    x2_xglSleep();
}

/* The two halfwords of the memory card state that xglMcMain returns; 255 and 128 mean not ready. */
typedef struct TitleMcStatus {
    short status;
    short detail;
} TitleMcStatus;

/* The pad pair as one word: the store goes through this union (alias set 0) so it stays ahead of the halfword reads. */
typedef union TitleMcWord {
    int word;
    TitleMcStatus pair;
} TitleMcWord;

extern const char *x2_titleObjectPathPointer;
extern const char x2_titleBg2Path[];
extern const char x2_titleDisc1Path[];
extern const char x2_titleDisc2Path[];

/* The title screen: loads the title assets, then runs the menu until it returns where to go next
 * (TITLE_SELECT_ in main/control_entry.h). */
/*
 * PORT: a frame that holds no start of a logic frame draws the demo scene again as the logic frame
 * before it left it, with no time gone by (x2_StepDrawRun), as the battle's loop does: the cameras
 * and the actors at the part of the logic frame that the picture shows, the settings of the model
 * library's frame that the logic frame gave, and in the render step what the logic frame's text
 * and the title's picture drew.
 */
static void titleDrawRun(void) {
    x2_StepDrawRun = 1;
    x2_StepShown = x2_StepReached;
    x2_xglStudioStepShow(x2_StepShown);
    x2_pxyFrameSettingsAgain();
    x2_XenoActorDrawAgainBegin();
    x2_XenoActorDisp();
    /* The title's text is queued again and drawn at the part of the logic frame, in place of the logic frame's
     * kept text. */
    x2_xglFontPrintExtFunc(0, x2_titleDrawFrame, 0);
    x2_xglRenderFontAgain = 1;
    x2_xglSleepFrame();
    x2_xglRenderFontAgain = 0;
    x2_StepDrawRun = 0;
}

static unsigned int titleRun(void) {
    int save_found[3];
    int object_size;
    int picture_size;
    int scene_size;
    TitleMcStatus mc_status;
    McRequestParam mc_request;
    struct HddExistRequest hdd_request;
    int disc;
    const char *path;
    int size;
    int input_lockout;
    int move_dir;
    int pad_repeat;
    int prev_group;
    int next_group;
    int result;

    x2_xglRenderClearDepth();
    x2_copyframe();
    do {
        ((TitleMcWord *)&mc_status)->word = x2_xglMcMain();
    } while (mc_status.status == 255 || mc_status.status == 128 || mc_status.detail == 255 || mc_status.detail == 128);

    mc_request.file = -1;
    mc_request.data = x2_WorkEnd;
    x2_xglMcRequest(0, 2, &mc_request, &save_found[0]);
    x2_xglMcRequest(1, 2, &mc_request, &save_found[1]);
    hdd_request.saveNumber = -1;
    hdd_request.found = x2_WorkEnd;
    save_found[2] = x2_xglHddMcExist(&hdd_request);
    x2_xglFontLoad(1, CD_NOTIFY_DUMMY);

    /*
     * Waits for a disc and takes its title picture. The original asked the drive again and
     * again, and knew only the two retail discs. The port has the converted discs: with both
     * of them the title is the first disc's, and while there is none a frame passes between
     * two checks.
     */
    for (;;) {
        disc = x2_xglCdDiskCheck();
        if (disc == CD_DISC_FLAG_ARC10 || disc == CD_DISC_FLAGS_DUAL_LAYER) {
            path = x2_titleDisc1Path;
            break;
        }
        if (disc == CD_DISC_FLAG_ARC20) {
            path = x2_titleDisc2Path;
            break;
        }
        x2_xglSleep();
    }

    /*
     * The three files of the title. The original read them one behind the other from the
     * start of the resource memory, each rounded up to 64 bytes. The port takes a block for
     * each, and the title picture is always given the room of a whole picture.
     */
    object_size = x2_xglCdGetFileSize(x2_titleObjectPathPointer);
    picture_size = x2_xglCdGetFileSize(path);
    scene_size = x2_xglCdGetFileSize(x2_titleBg2Path);
    size = picture_size > TITLE_PICTURE_BYTES ? picture_size : TITLE_PICTURE_BYTES;
    titleState.object_buffer = zmem_alloc(titleScope, (size_t)((object_size + 2047) & ~2047), 64, "title objects");
    titleState.texture = zmem_alloc(titleScope, (size_t)((size + 2047) & ~2047), 64, "title picture");
    titleTable.words = zmem_alloc(titleScope, (size_t)((scene_size + 2047) & ~2047), 64, "title scene");
    if (titleState.object_buffer == 0 || titleState.texture == 0 || titleTable.words == 0 || object_size <= 0 ||
        picture_size <= 0 || scene_size < TITLE_TABLE_MIN_READ) {
        return 0;
    }
    memset(titleState.texture, 0, TITLE_PICTURE_BYTES);
    memset(titleTable.words, 0, TITLE_TABLE_MIN_READ);
    x2_xglCdReadFile(x2_titleObjectPathPointer, titleState.object_buffer, 1, CD_NOTIFY_DUMMY);
    x2_xglCdReadFile(path, titleState.texture, 1, CD_NOTIFY_DUMMY);
    titleTable.table_count = TITLE_TABLE_UNRELOCATED;
    titleTable.data = 0;
    titleTable.original_address = TITLE_ORIGINAL_FILE_BASE + (((u32)object_size + 63) & ~63u) +
                                  (((u32)picture_size + 63) & ~63u);

    do {
        ((TitleMcWord *)&mc_status)->word = x2_xglMcMain();
        x2_xglSleep();
    } while (x2_xglCdServiceIfPending() != 0 || mc_status.status == 255 || mc_status.status == 128 ||
             mc_status.detail == 255 || mc_status.detail == 128);

    /* The two files are in memory: the pictures the title draws from them. */
    x2_picture_set_load(titleState.object_buffer, x2_titleObjectPathPointer);
    {
        ZrImage *picture = x2_picture_image(titleState.texture, TITLE_PICTURE_WIDTH, TITLE_PICTURE_HEIGHT);

        if (picture != 0) {
            zr_image_update(picture, titleState.texture);
        }
    }

    /* PORT: an autosave (x2_autosave.h) is a save to continue from too. */
    if (save_found[0] > 0 || save_found[1] > 0 || save_found[2] > 0 || x2_autosave_slot_state(0) == ZSV_SLOT_VALID) {
        titleState.selected_group = 1;
    } else {
        titleState.selected_group = 0;
    }

    switch (x2_xglHddMount()) {
    case 0: titleState.hdd_stage = 0; break;
    case -2: titleState.hdd_stage = 2; break;
    case -3: titleState.hdd_stage = 3; break;
    case -4: titleState.hdd_stage = 4; break;
    case -5:
    case 1: titleState.hdd_stage = 1; break;
    default: titleState.hdd_stage = -1; break;
    }
    titleState.group_slot[2] = -1;
    titleState.group_slot[3] = -1;
    titleState.group_slot[0] = 0;
    titleState.group_slot[1] = 1;
    if (titleState.hdd_stage != -1) {
        if (titleState.hdd_stage != 1) {
            titleState.group_slot[2] = 2;
        } else {
            titleState.group_slot[2] = 3;
        }
    }
    /* PORT: the options entry after the others, chosen again when the options page it opened closes. */
    titleState.group_slot[titleState.group_slot[2] == -1 ? 2 : 3] = TITLE_SLOT_OPTIONS;
    if (titleBackToOptions) {
        titleState.selected_group = titleState.group_slot[2] == TITLE_SLOT_OPTIONS ? 2 : 3;
        titleBackToOptions = 0;
    }

    titleTable.table_ready = TITLE_TABLE_IDLE;
    input_lockout = TITLE_PREROLL_FRAMES;
    x2_soundSlotStop(0);
    x2_soundSlotStop(1);
    x2_titleStartBgm();
    x2_xglCdReadFile(x2_titleBg2Path, titleTable.words, 1, x2_titleTableReadNotify);
    x2_xglRenderVSyncInterval = 3;
    x2_copyframe();
    titleState.fade_level = TITLE_FADE_MAX;
    titleState.scene_cover = 128;
    titleState.field_14 = 128;
    titleState.viewer_timer = 0;
    x2_padDebugCount = 0;
    titleKeepDrawn();

    for (;;) {
        /* PORT: a frame that holds no start of a logic frame draws the demo scene again at the part of
         * the logic frame it shows (titleDrawRun). */
        if (!x2_GameStepFrameBegin()) {
            titleDrawRun();
            continue;
        }
        x2_StepShown = x2_StepReached;
        titleKeepDrawn();
        if (titleState.field_14 != 0) {
            if (input_lockout > 0) {
                input_lockout--;
            } else if (titleState.fade_level == 0 && (x2_PadData[0].pressed & (PAD_START | PAD_CIRCLE)) != 0) {
                x2_seVoiceStartDefault(TITLE_SE_ACCEPT);
                x2_xglRenderVSyncInterval = 2;
                x2_soundSlotsRestart();
                x2_xglCdReadCancel(0);
                x2_XenoActorPoolInitDefault();
                x2_copyframe();
                x2_xglSleep();
                break;
            }

            move_dir = 0;
            pad_repeat = x2_PadData[0].directionRepeated;
            if ((pad_repeat & PAD_UP) != 0) {
                move_dir = -1;
            }
            if ((pad_repeat & PAD_DOWN) != 0) {
                move_dir = 1;
            }
            if (move_dir != 0) {
                prev_group = titleState.selected_group;
                next_group = prev_group;
                for (;;) {
                    next_group += move_dir;
                    if (next_group < 0) {
                        next_group = 0;
                        break;
                    }
                    if (next_group >= 4) {
                        next_group = titleState.selected_group;
                        break;
                    }
                    if (titleState.group_slot[next_group] != -1) {
                        break;
                    }
                }
                if (next_group != titleState.selected_group) {
                    titleState.selected_group = next_group;
                    x2_seVoiceStartDefault(TITLE_SE_CURSOR_MOVE);
                    if (input_lockout < TITLE_PREROLL_FRAMES) {
                        input_lockout = TITLE_PREROLL_FRAMES;
                    }
                }
            }
        }

        if (titleState.fade_level > 0) {
            titleState.fade_level -= TITLE_FADE_STEP;
            if (titleState.fade_level < 0) {
                titleState.fade_level = 0;
            }
        }
        x2_titleRunScene();
        x2_titleFrameHookDummy();
        x2_xglFontPrintExtFunc(0, x2_titleDrawFrame, 0);
        /* PORT: what the logic frame set in the model library and the cameras it left, for the
         * pictures of the rest of the logic frame, and the cameras of this picture. */
        x2_pxyFrameSettingsKeep();
        x2_xglStudioStepKeep(x2_xglStepLogicFrame());
        x2_xglStudioStepShow(x2_StepShown);
        x2_xglSleepFrame();
    }
    switch (titleState.selected_group) {
    case -2: return x2_titleGroupMinus2Dummy();
    case -1: return TITLE_SELECT_LOGO_SLIDES;
    case 0:
    case 1:
    case 2:
    case 3:
        switch (titleState.group_slot[titleState.selected_group]) {
        case 0:
            x2_TitleGameInit();
            x2_titleFadeTransition(0);
            x2_configScreenRun();
            if ((x2_gameWork.control & CONTROL_SOFT_RESET) != 0) {
                return 0;
            }
            x2_gameWork.nextMap = 7001;
            x2_gameWork.loadStage = 0;
            return TITLE_SELECT_GAME;
        case 1:
            x2_TitleGameInit();
            x2_titleFadeTransition(0);
            result = x2_MenuFileMain(1);
            if (result == 1) {
                x2_gameWork.loadStage = result;
                return TITLE_SELECT_GAME;
            }
            return 0;
        case 2:
        case 3:
            if (titleState.hdd_stage >= 0) {
                x2_TitleHddInstall(titleState.hdd_stage);
            }
            return 0;
        case 4: x2_titleFadeTransition(1); return -1;
        case TITLE_SLOT_OPTIONS:
            /* PORT: the main menu's options page, with the program's settings after the game's own options. */
            x2_TitleGameInit();
            x2_titleFadeTransition(0);
            x2_menuConfigTitleRun();
            if ((x2_gameWork.control & CONTROL_SOFT_RESET) == 0) {
                titleBackToOptions = 1;
            }
            return 0;
        case 5:
        default: return 0;
        }
    case 4:
        x2_menuRequestLoad();
        x2_TitleGameInit();
        x2_gameWork.nextMap = 10;
        x2_gameWork.loadStage = 0;
        return TITLE_SELECT_GAME;
    default: return 0;
    }
}

/* Initialized data of this TU, in address order. */
TitleLayoutRecord x2_titleActorPlacements[10] = {{{0.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}},
                                              {{0.3310075f, 0.0f, 3.6509488f}, {0.0f, 0.0f, 0.0f}},
                                              {{8.446873f, 0.0f, 3.655942f}, {0.0f, 0.0f, 0.0f}},
                                              {{-8.376025f, 0.0f, 3.6576529f}, {0.0f, 0.0f, 0.0f}},
                                              {{-0.25603572f, 0.0f, 3.7308059f}, {0.0f, 0.0f, 0.0f}},
                                              {{0.03792591f, 0.7523239f, -4.097623f}, {2.792527f, 0.0f, 3.1415927f}},
                                              {{-9.9662895f, 0.0f, 3.6576529f}, {0.0f, 0.0f, 0.0f}},
                                              {{1.3410023f, 0.0f, 3.7308059f}, {0.0f, 0.0f, 0.0f}},
                                              {{22.52556f, 0.0f, 17.207914f}, {0.0f, -1.5707964f, 0.0f}},
                                              {{1.7654405f, 0.0f, 0.0f}, {0.0f, 0.0f, 0.0f}}};
u8 x2_titleActorList00[24] = {0x08, 0x0D, 0x02, 0x05, 0xFF, 0x02, 0x00, 0x05, 0x00, 0x02, 0x01, 0x05,
                           0x02, 0x02, 0x03, 0x05, 0x04, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList01[24] = {0x1C, 0x29, 0xFA, 0x0D, 0x10, 0x13, 0x16, 0x19, 0xFF, 0xFA, 0x00, 0x0D,
                           0x00, 0x10, 0x00, 0x13, 0x00, 0x16, 0x00, 0x19, 0x00, 0xFF, 0x00, 0x00};
u8 x2_titleActorList02[24] = {0x29, 0x36, 0xFA, 0x0D, 0x10, 0x13, 0x16, 0x19, 0xFF, 0xFA, 0x00, 0x0D,
                           0x00, 0x10, 0x00, 0x13, 0x00, 0x16, 0x00, 0x19, 0x00, 0xFF, 0x00, 0x00};
u8 x2_titleActorList03[32] = {0x39, 0x48, 0xFA, 0x36, 0x0D, 0x10, 0x13, 0x16, 0x19, 0xFF, 0xFA,
                           0x00, 0x36, 0x00, 0x0D, 0x00, 0x10, 0x00, 0x13, 0x00, 0x16, 0x00,
                           0x19, 0x00, 0x36, 0x05, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList04[24] = {0x48, 0x53, 0x0D, 0x10, 0x13, 0x16, 0x19, 0xFF, 0x0D, 0x00, 0x10, 0x00,
                           0x13, 0x00, 0x16, 0x00, 0x19, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList05[24] = {0x53, 0x5E, 0x0D, 0x10, 0x13, 0x16, 0x19, 0xFF, 0x0D, 0x00, 0x10, 0x00,
                           0x13, 0x00, 0x16, 0x00, 0x19, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList06[24] = {0x5E, 0x69, 0x0D, 0x10, 0x13, 0x16, 0x19, 0xFF, 0x0D, 0x00, 0x10, 0x00,
                           0x13, 0x00, 0x16, 0x00, 0x19, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList07[24] = {0x69, 0x70, 0x02, 0x05, 0x0D, 0xFF, 0x0D, 0x00, 0x02, 0x00, 0x05, 0x00,
                           0x02, 0x01, 0x05, 0x02, 0x02, 0x06, 0x05, 0x07, 0xFF, 0x00, 0x00, 0x00};
u8 x2_titleActorList08[24] = {0x73, 0x7E, 0x0D, 0x10, 0x13, 0x16, 0x70, 0xFF, 0x0D, 0x00, 0x10, 0x00,
                           0x13, 0x00, 0x16, 0x00, 0x70, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList09[24] = {0x7E, 0x8B, 0x05, 0x0D, 0x10, 0x13, 0x16, 0x70, 0xFF, 0x0D, 0x00, 0x10,
                           0x00, 0x13, 0x00, 0x16, 0x00, 0x70, 0x00, 0x05, 0x00, 0x05, 0x08, 0xFF};
u8 x2_titleActorList10[32] = {0x8E, 0x9D, 0x36, 0x0D, 0x10, 0x13, 0x16, 0x8B, 0x70, 0xFF, 0x36,
                           0x00, 0x0D, 0x00, 0x10, 0x00, 0x13, 0x00, 0x16, 0x00, 0x8B, 0x00,
                           0x70, 0x00, 0x36, 0x09, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList11[32] = {0x9D, 0xAC, 0x36, 0x0D, 0x10, 0x13, 0x16, 0x8B, 0x70, 0xFF, 0x36,
                           0x00, 0x0D, 0x00, 0x10, 0x00, 0x13, 0x00, 0x16, 0x00, 0x8B, 0x00,
                           0x70, 0x00, 0x36, 0x09, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 x2_titleActorList12[32] = {0xAF, 0xBE, 0xFA, 0x0D, 0x10, 0x13, 0x16, 0x8B, 0xAC, 0xFF, 0xFA,
                           0x00, 0x0D, 0x00, 0x10, 0x00, 0x13, 0x00, 0x16, 0x00, 0x8B, 0x00,
                           0xAC, 0x00, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00};
u8 *x2_titleTableLists[14] = {x2_titleActorList00, x2_titleActorList01,
                           x2_titleActorList02, x2_titleActorList03,
                           x2_titleActorList04, x2_titleActorList05,
                           x2_titleActorList06, x2_titleActorList07,
                           x2_titleActorList08, x2_titleActorList09,
                           x2_titleActorList10, x2_titleActorList11,
                           x2_titleActorList12, 0};
float x2_titleLightAngles[7][2] = {
    {-0.261956f, 0.531208f}, {2.356194f, 1.273357f}, {0.349066f, 3.786631f}, {0.0f, 0.0f}, {0.0f, 0.0f}, {0.0f, 0.0f},
    {1.570796f, 0.0f}};
TitleVec3Slot x2_titleLightVectors[8] = {{0.8f, 0.8f, 0.8f},    {0.5f, 0.5f, 0.5f},   {0.5f, 0.5f, 0.5f},
                                      {0.0f, 0.0f, 0.0f},    {0.0f, 0.0f, 0.0f},   {0.0f, 0.0f, 0.0f},
                                      {0.25f, 0.25f, 0.25f}, {0.25f, 0.25f, 0.25f}};
Vector4 x2_titleLightDirection = {0.0f, 0.0f, 1.0f, 1.0f};
Vector4 x2_titleFogColor = {178.5f, 186.15001f, 255.0f, 0.0f};
float x2_titleFogDistances[4] = {0.0f, 3e+01f, 0.3f, 0.39f};
const char *x2_titleObjectPathPointer = x2_titleObjectTexturePath;

/*
 * The title screen. The memory of its files and the pictures made from them last until the
 * title returns: the original left them in the resource memory, which the next screen took
 * over from its start.
 */
unsigned int x2_Title(void) {
    unsigned int selection;

    titleScope = zmem_scope_open(ZMEM_SCREEN, "x2 title");
    selection = titleRun();
    x2_xglCdReadCancel(0);
    x2_XenoActorPoolInitDefault();
    titleTable.table_ready = TITLE_TABLE_IDLE;
    if (titleState.object_buffer != 0) {
        x2_picture_set_release(titleState.object_buffer);
    }
    if (titleState.texture != 0) {
        x2_picture_release(titleState.texture);
    }
    x2_picture_release(titleOptionsGrey);
    titleOptionsFilled = 0;
    titleState.object_buffer = 0;
    titleState.texture = 0;
    titleTable.words = 0;
    titleTable.data = 0;
    titleTable.record = 0;
    zmem_scope_close(titleScope);
    titleScope = 0;
    return selection;
}
