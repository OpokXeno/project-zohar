/*
 * KarakamaTest, the test program of the field programmer (karakama), and the debug switches of
 * the field object page (printflg, collflg, dispflg, lineflg).
 *
 * The original reached KarakamaTest only through the developers' title table. The test shows
 * a menu with three tests: CfTest (a field scene with a test actor and test map units),
 * TexTest (a texture shown in four pixel formats) and SePacketTest (sound effects played by
 * number). The port keeps the menu and the three tests with the original's buttons. What the
 * port changes is named at each place: TexTest's texture upload and sprite were hardware
 * transfers that the port has no equivalent of, and its texture file is not on the disc.
 */
#include "common.h"
#include "shared.h"
#include "main/xgl_sound.h"
#include "main/xgl_studio.h"
#include "main/control_entry.h"
#include "main/xgl_cd.h"
#include "main/res_get_path.h"
#include "main/act_1.h"
#include "main/act_3.h"
#include "main/karakama_test.h"
#include "main/act_2.h"
#include "main/enemy_system_init.h"
#include "main/game.h"
#include "main/game_camera.h"
#include "main/game_loop_state.h"
#include "main/init_uwamono_sys.h"
#include "main/look_at_player.h"
#include "main/map_1.h"
#include "main/map_2.h"
#include "main/msg_init.h"
#include "main/pause_menu_page_uwamono.h"
#include "main/twsys_init.h"
#include "main/xgl_2.h"
#include "main/xgl_font.h"
#include "main/xgl_light.h"
#include "main/xgl_pad.h"
#include "main/xgl_render.h"
#include "main/xgl_thread.h"
#include "xgl_render.h"

/* The camera code's own view of a studio camera, with its travel values (main/xgl_camera.c). */
typedef struct XglCamera XglCamera;
typedef struct XglCameraScreen XglCameraScreen;
#include "xgl_camera.h"

#include "x1_field_screens.h"

#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"

/* Scene id the CF test stores in the game loop flags. */
#define KARAKAMA_CF_SCENE_ID 770
#define KARAKAMA_CF_MAP_NO 19

/* sizeof() values the entry screen prints: the sizes of the original's records, printed as the
 * original printed them (the port's records have other sizes). */
#define KARAKAMA_SAVE_DATA_SIZE 0x163B0
#define KARAKAMA_ACTOR_SIZE 0xA70
#define KARAKAMA_MAP_UNIT_SIZE 0x300
#define KARAKAMA_ENEPC_SIZE 0x38B0
#define KARAKAMA_SEF_SCHEDULER_SIZE 0xAB0

/* Actor flag set by InitCf. */
#define KARAKAMA_ACTOR_FLAG_TEST 0x10000

/* Sound test defaults: volume 0..127, pan centred at 64. The effect id carries the bank in its
 * high halfword. */
#define KARAKAMA_SE_VOLUME_DEFAULT 127
#define KARAKAMA_SE_PAN_CENTER 64
#define KARAKAMA_SE_BANK_STEP 0x10000

/* Sound driver commands of the test: play with volume, pan and pitch, and play at a volume. */
#define KARAKAMA_SE_COMMAND_PLAY_PARAM 124
#define KARAKAMA_SE_COMMAND_PLAY_VOLUME 126

/* TexTest modes: the pixel format the texture is shown in. */
enum { TEXTEST_MODE_CLUT4, TEXTEST_MODE_CLUT8, TEXTEST_MODE_CT16, TEXTEST_MODE_CT32 };

/* The header of the test texture file (disc layout): its size in pixels, then the pixels. */
typedef struct TextureTransferHeader {
    u8 unmodeled_00[16];
    int width;  /* +0x10 */
    int height; /* +0x14 */
    u8 unmodeled_18[40];
    u8 payload[]; /* +0x40 */
} TextureTransferHeader;

/* The pad of port 1 (x1_PadData[0] of main/xgl_pad.c). */
extern XglPadRecord x1_PadData[2];

const char x1_saveDataSizeFormat[];
const char x1_actorSizeFormat[];
const char x1_mapUnitSizeFormat[];
const char x1_enepcSizeFormat[];
const char x1_sefSchedulerSizeFormat[];

/* EUC-JP circle, triangle and square font codes prefix these test labels. */
const char x1_cfTestText[];

const char x1_texTestText[];
const char x1_sePacketTestText[];
const char x1_returnText[];
const char x1_bufferAddressFormat[];
const char x1_registCfEffectName[];
const char x1_soVok05EffectName[];

/* EUC-JP sound-packet test label with the font's line-start control byte. */
const char x1_soundPacketTestText[];

const char x1_soundIdFormat[];
const char x1_soundPitchVolumePanFormat[];

/* Font control byte followed by the EUC-JP title 唐鎌. */
const char x1_karakamaText[];

const char x1_envVokEffectName[];
extern int x1_FrameCount;
const char x1_chaHitTexturePath[];
const char x1_texDataNotFoundFormat[];
const char x1_setMapUnitTestFormat[];
extern int x1_MapNo;
extern const char x1_initCfCompleteFormat[];
extern const char x1_initCompleteFormat[];
extern const char x1_mapUndulationFormat[];
extern const char x1_actorPositionFormat[];
extern const char x1_nameFormat[];

extern void x1_xglSoundLoadEffect(const char *file_name, void *buffer, int bank);
extern void x1_xglMakeSePacket(int command, ...);
extern void x1_xglRenderClearDepth(void);
static void CfTest(void);
extern void x1_SePacketTest(void);
static void TexTest(void);
extern void x1_xglFontDebugHex(int x, int y, unsigned int value, int digits);
void x1_TexTrans(TextureTransferHeader *texture);
extern void x1_InitCf(void);
extern void x1_SetMapUnitTest(void);
extern void x1_PrimTest(void);
extern void x1_xglStudioGetCamera(StudioCamera **camera_out, int camera_index);
extern void x1_GameDrawSync(void);
extern void x1_MSG_init(void);
extern void x1_TWSYS_init(void);
extern void x1_MAP_initUnit(void);
extern void x1_MAP_updateUnit(void);
extern CdCompletionCallback *x1_xglCdSetCallback(CdCompletionCallback *callback);
extern void x1_GameResourceInit(int unused_area, int size);

/* The colours of PrimTest's strip: red, then green (rgba_0 of the original, one byte per
 * channel). */
static const u8 primTestColors[2][4] = {{0xFF, 0x00, 0x00, 0x00}, {0x00, 0xFF, 0x00, 0x00}};

signed char x1_printflg;

signed char x1_collflg;

static Actor *tActor;

/* The exit chord of the test screens: SELECT held and START pressed. The original tested
 * both in one 64-bit read of the pad's button words. */
static int KarakamaExitHeld(void) {
    const XglPadRecord *pad = &x1_PadData[0];

    return (pad->buttons & PAD_SELECT) != 0 && (pad->pressed & PAD_START) != 0;
}

/* Sets the clear colour of the frame (ClearEnv) to black with the given alpha. */
static void KarakamaClearBlack(unsigned int alpha) {
    x1_ClearEnv.value.color_r = 0;
    x1_ClearEnv.value.color_g = 0;
    x1_ClearEnv.value.color_b = 0;
    x1_ClearEnv.value.color_a = alpha;
}

/*
 * Shows the test menu until exit: circle, triangle and square run their tests,
 * and cross or the exit button combination leaves the screen.
 */
void x1_KarakamaTest(void) {
    XglPadRecord *pad;

    x1_xglRenderClearFrame();
    x1_ClearEnv.value.color_a = 255;
    x1_ClearEnv.value.color_r = 0;
    x1_ClearEnv.value.color_g = 0;
    x1_ClearEnv.value.color_b = 0;
    printf(x1_saveDataSizeFormat, KARAKAMA_SAVE_DATA_SIZE);
    printf(x1_actorSizeFormat, KARAKAMA_ACTOR_SIZE);
    printf(x1_mapUnitSizeFormat, KARAKAMA_MAP_UNIT_SIZE);
    printf(x1_enepcSizeFormat, KARAKAMA_ENEPC_SIZE);
    printf(x1_sefSchedulerSizeFormat, KARAKAMA_SEF_SCHEDULER_SIZE);
    pad = &x1_PadData[0];

    for (;;) {
        x1_xglSleep();
        x1_xglFontDebugPrintf(0, 0, x1_karakamaText);
        x1_xglFontDebugPrintf(0, 16, x1_cfTestText);
        x1_xglFontDebugPrintf(0, 32, x1_texTestText);
        x1_xglFontDebugPrintf(0, 48, x1_sePacketTestText);
        x1_xglFontDebugPrintf(0, 64, x1_returnText);

        if (KarakamaExitHeld()) {
            break;
        }
        if (pad->pressed & PAD_CIRCLE) {
            CfTest();
        }
        if (pad->pressed & PAD_TRIANGLE) {
            TexTest();
        }
        if (pad->pressed & PAD_SQUARE) {
            x1_SePacketTest();
        }
        if (pad->pressed & PAD_CROSS) {
            break;
        }
        x1_xglRenderClearFrame();
        KarakamaClearBlack(0);
    }
    x1_xglRenderClearDepth();
}

/*
 * Sets up the CF test scene on map KARAKAMA_CF_MAP_NO, then moves the test actor
 * and its camera with the pad until the exit buttons are held.
 */
static void CfTest(void) {
    StudioCamera *studio;
    XglCamera *camera;
    StudioCamera *camera_after;
    Actor *actor;
    Actor *position_actor;
    XglCamera *view;
    u32 bits;
    u32 acc;
    int i;
    u16 held;
    int scene_id;
    int map;
    int map_no;
    GameLoopState *game;

    /* Initialize the scene, then set up the camera and game loop state. */
    x1_InitCf();
    printf(x1_initCfCompleteFormat);
    x1_xglStudioGetCamera(&studio, 0);
    camera = (XglCamera *)studio;
    camera->state = 3;
    camera->travel.position.y = 5.0f;
    camera->travel.chase_distance = 5.0f;
    x1_GameCameraReset();
    game = &x1_GameLoopState;
    scene_id = KARAKAMA_CF_SCENE_ID;
    if (scene_id == KARAKAMA_CF_SCENE_ID) {
        game->flags = scene_id;
    } else {
        game->flags = 1;
    }
    if (scene_id == KARAKAMA_CF_SCENE_ID) {
        game->camera_mode = 1;
    }
    game->camera_callback = x1_GameCamera;
    game->map_draw_callback = 0;
    game->actor_draw_callback = 0;
    map = 4;
    game->map_number = map;
    game = &x1_GameLoopState;
    game->flags = scene_id;
    game->map_number = -1;
    game->camera_callback = x1_GameCamera;
    camera->state = 4;
    game->kindDetail = 0;
    game->map = 0;
    game->frame_hook = 0;
    game->kind = 0;
    x1_MapNo = KARAKAMA_CF_MAP_NO;
    x1_UseTestPath = scene_id;
    x1_MapChange(KARAKAMA_CF_MAP_NO);
    x1_SetMapUnitTest();
    printf(x1_initCompleteFormat);
    while (!KarakamaExitHeld()) {
        held = x1_PadData[0].buttons;
        actor = tActor;
        /* Move the actor: left/right change x, triangle/cross y, up/down z. */
        if (held & PAD_LEFT) {
            actor->position.x -= 0.1f;
        }
        if (held & PAD_RIGHT) {
            actor->position.x += 0.1f;
        }
        if (held & PAD_TRIANGLE) {
            actor->position.y += 0.1f;
        }
        if (held & PAD_CROSS) {
            actor->position.y -= 0.1f;
        }
        if (held & PAD_UP) {
            actor->position.z -= 0.1f;
        }
        if (held & PAD_DOWN) {
            actor->position.z += 0.1f;
        }
        /* Aim the camera at the actor; triangle/cross change the distance, L2/R2 the height. */
        view = camera;
        view->travel.chase_reference.x = actor->position.x;
        view->travel.chase_reference.y = actor->position.y + 1.0f;
        view->travel.chase_reference.z = actor->position.z;
        if (held & PAD_TRIANGLE) {
            view->travel.chase_distance -= 0.1f;
        }
        if (held & PAD_CROSS) {
            view->travel.chase_distance += 0.1f;
        }
        if (held & PAD_L2) {
            view->travel.position.y += 0.1f;
        }
        if (held & PAD_R2) {
            view->travel.position.y -= 0.1f;
        }
        x1_GameCfPlayerMove();
        if (x1_PadData[0].buttons & PAD_CIRCLE) {
            /* JP: アイテム
             * EN: Item */
            char name[12] = "\xA5\xA2\xA5\xA4\xA5\xC6\xA5\xE0";

            x1_xglFontDebugPrintf(8, 80, x1_nameFormat, name);
        }
        /* Print the actor's 32 collision bits, one line of eight bits each. */
        bits = tActor->collision_bits;
        acc = 0;
        for (i = 0; i < 32; i++) {
            acc <<= 1;
            acc += bits & 1;
            bits >>= 1;
            if ((i & 7) == 7) {
                char line[32];

                line[0] = 17;
                line[1] = 2;
                line[2] = i & 7;
                line[3] = 0;
                line[4] = 0;
                line[5] = 0;
                line[6] = acc;
                line[7] = 0;
                x1_xglFontDebugPrintf((i & 0x18) * 6, (i & 8) >> 3, line);
            }
        }
        /* Draw the map number, undulation height and actor position. */
        map_no = x1_MapNo;
        x1_xglFontDebugPrintf(8, 8, x1_mapUndulationFormat, map_no, (double)tActor->translate_y);
        position_actor = tActor;
        x1_xglFontDebugPrintf(8, 176, x1_actorPositionFormat, (double)position_actor->position.x,
                              (double)position_actor->position.y, (double)position_actor->position.z);
        /* Run the camera callback once the camera is in state 4. */
        x1_xglStudioGetCamera(&camera_after, 0);
        if (camera_after->state == 4 && x1_GameLoopState.camera_callback != 0) {
            x1_GameLoopState.camera_callback();
        }
        x1_PrimTest();
        x1_ACT_update();
        x1_MAP_updateUnit();
        x1_DispDebugUwamono();
        x1_GameDrawSync();
    }
}

/*
 * Plays test sounds from the loaded effect banks; the pad picks the sound id,
 * pitch, volume and pan. Returns at once when the exit buttons are held.
 *
 * The original read the three banks into fixed memory at 16 MiB. The port reads them to the
 * end of the work area (WorkEnd), as the start-up's own bank load does. The driver keeps its
 * own copy of a bank once it is sent, so the three loads may share the buffer as they did.
 */
void x1_SePacketTest(void) {
    int sound_id = 0;
    int pitch = 0;
    int volume = KARAKAMA_SE_VOLUME_DEFAULT;
    int pan = KARAKAMA_SE_PAN_CENTER;
    u16 pressed;
    u16 repeat;
    u16 held;
    int lower_volume;
    void *buffer = x1_WorkEnd;

    printf(x1_bufferAddressFormat, (unsigned int)zref_from_ptr(buffer));
    x1_xglSoundLoadEffect(x1_registCfEffectName, buffer, 1);
    x1_xglSoundLoadEffect(x1_soVok05EffectName, buffer, 2);
    x1_xglSoundLoadEffect(x1_envVokEffectName, buffer, 3);
    if (KarakamaExitHeld()) {
        return;
    }

    do {
        int bank;

        x1_xglFontDebugPrintf(0, 0, x1_soundPacketTestText);
        x1_xglFontDebugPrintf(0, 16, x1_soundIdFormat, sound_id);
        x1_xglFontDebugPrintf(0, 32, x1_soundPitchVolumePanFormat, pitch, volume, pan);
        /* Circle plays with the volume and pan; cross plays at volume 500. The bank is the high
         * halfword of the id. Square lowers it below 0 and Triangle raises it past the last
         * bank: the original then read the handle from outside the bank table. The port plays
         * nothing for such an id. */
        bank = sound_id >> 16;
        pressed = x1_PadData[0].pressed;
        if ((pressed & (PAD_CIRCLE | PAD_CROSS)) && (bank < 0 || bank >= SOUND_EFFECT_BANKS)) {
            static int reported;

            if (!reported) {
                reported = 1;
                zlog_write(zlog_channel("x1"), ZLOG_WARN, "SePacketTest: bank %d is outside the bank table", bank);
            }
        } else {
            if (pressed & PAD_CIRCLE) {
                x1_xglMakeSePacket(KARAKAMA_SE_COMMAND_PLAY_PARAM,
                                   (x1_SoundWork.effect_banks[bank].handle << 16) + (sound_id & 0xffff), volume, pan,
                                   pitch);
            }
            pressed = x1_PadData[0].pressed;
            if (pressed & PAD_CROSS) {
                x1_xglMakeSePacket(KARAKAMA_SE_COMMAND_PLAY_VOLUME,
                                   (x1_SoundWork.effect_banks[bank].handle << 16) + (sound_id & 0xffff), 500, pitch);
            }
        }
        /* Left/right and up/down step the id and pitch on repeat; triangle and square step the bank. */
        pressed = x1_PadData[0].pressed;
        repeat = x1_PadData[0].repeated;
        if (repeat & PAD_RIGHT) {
            sound_id++;
        }
        if (repeat & PAD_LEFT && --sound_id < 0) {
            sound_id = 0;
        }
        if (repeat & PAD_UP) {
            pitch++;
        }
        if (repeat & PAD_DOWN && --pitch < 0) {
            pitch = 0;
        }
        if (pressed & PAD_TRIANGLE) {
            sound_id += KARAKAMA_SE_BANK_STEP;
        }
        if (pressed & PAD_SQUARE) {
            sound_id -= KARAKAMA_SE_BANK_STEP;
        }
        /* R1 raises the volume, R2 lowers it; L1 raises the pan and L2 lowers it. */
        held = x1_PadData[0].buttons;
        lower_volume = held & PAD_R2;
        if (held & PAD_R1) {
            volume++;
        }
        if (held & PAD_L1) {
            pan++;
        }
        pan -= held & PAD_L2;
        if (lower_volume) {
            volume--;
        }
        x1_xglSleep();
    } while (!KarakamaExitHeld());
}

/*
 * Draws a three-vertex Gouraud triangle strip, animated by FrameCount: the first vertex at the
 * top left corner of the picture in red, the second FrameCount pixels down and right of it in
 * green.
 *
 * The original passed its scratchpad to xglPrimAddGouraudStripN with the output buffer on the
 * third vertex, so the strip's own tag words were written over that vertex before it was read.
 * The third vertex therefore took the tag's words: x 0x8003 and y 0x4000 of the drawing space
 * (picture pixel 256 and -800), depth 0x51. Its colour was read from the bytes after the two
 * colours of rgba_0 (the zero bytes of printflg and collflg in the original data), so it is
 * black with alpha 0. The port draws that triangle. The strip had antialiasing set (bit 7 of
 * the primitive through the stride byte), which the render services do not have, and no
 * blending. It was a direct packet drawn with the field's depth test, here greater or equal.
 */
void x1_PrimTest(void) {
    ZrFrame *frame = x1_screen_frame();
    ZrState state;
    Zr2dVertex vertices[3];
    float frame_position;

    if (frame == 0) {
        return;
    }
    frame_position = x1_I2F(x1_FrameCount & 0xFFF) * 16.0f;
    zr_state_default(&state);
    state.depth_test = ZR_DEPTH_GEQUAL;
    state.depth_write = 1;
    zr_2d_set_state(frame, &state);
    x1_screen_vertex(&vertices[0], 0x7000, 0x7200, x1_screen_depth(0xFFFFFFFFu),
                     x1_screen_rgba(primTestColors[0][0], primTestColors[0][1], primTestColors[0][2],
                                    primTestColors[0][3]),
                     0.0f, 0.0f);
    x1_screen_vertex(&vertices[1], (int)(frame_position + 28672.0f), (int)(frame_position + 29184.0f),
                     x1_screen_depth(0xFFFFFFFFu),
                     x1_screen_rgba(primTestColors[1][0], primTestColors[1][1], primTestColors[1][2],
                                    primTestColors[1][3]),
                     0.0f, 0.0f);
    x1_screen_vertex(&vertices[2], 0x8003, 0x4000, x1_screen_depth(0x51), x1_screen_rgba(0, 0, 0, 0), 0.0f, 0.0f);
    zr_2d_strip(frame, vertices, 3);
}

/* Creates the fixed set of test map units. */
void x1_SetMapUnitTest(void) {
    float row_x;

    printf(x1_setMapUnitTestFormat);
    x1_CreateUwamono(10.0f, 0.0f, -14.0f, 0.0f, 0x7101);
    row_x = 8.22f;
    x1_CreateUwamono(row_x, -1.0f, 38.41f, 0.0f, 0x7102);
    x1_CreateUwamono(row_x, -1.0f, 44.47f, 0.0f, 0x7103);
    x1_CreateUwamono(6.97f, -1.0f, 53.46f, 0.0f, 0x7104);
    x1_CreateUwamono(0.19f, -1.0f, 45.12f, 0.0f, 0x7101);
    x1_CreateUwamono(11.0f, -0.34f, 67.74f, 0.0f, 0x7102);
    x1_CreateUwamono(-12.0f, 2.0f, 18.0f, 0.0f, 0x7001);
    x1_CreateUwamono(-12.0f, 4.0f, 18.0f, 0.0f, 0x7104);
    x1_CreateUwamono(-12.0f, 6.0f, 18.0f, 0.0f, 0x7103);
    x1_CreateUwamono(-12.0f, 8.0f, 18.0f, 0.0f, 0x7102);
    x1_CreateUwamono(-12.0f, 10.0f, 18.0f, 0.0f, 0x7101);
}

/*
 * Initializes the lighting, CD, resources and subsystems, then creates the test
 * actor tActor at x -14 and z 18 with its motion loaded.
 */
void x1_InitCf(void) {
    StudioLight *light;

    x1_xglStudioGetLight(&light);
    x1_xglLightSetDefault(light);
    x1_xglRenderClearFrame();
    KarakamaClearBlack(0);
    x1_xglCdInitial();
    x1_xglCdReset();
    x1_xglCdSetCallback(0);
    x1_GameResourceInit(GAME_RESOURCE_BASE_ADDRESS, GAME_RESOURCE_BUFFER_SIZE);
    x1_ACT_init();
    x1_ACT_DrawShadowInit();
    x1_MSG_init();
    x1_TWSYS_init();
    x1_MapInit();
    x1_MAP_initUnit();
    x1_Enemy_SystemInit();
    x1_InitUwamonoSys();
    x1_GameCfPlayerMoveInit();
    tActor = x1_ACT_create(0, 1);
    x1_ACT_initMotion(tActor);
    x1_ACT_loadMotion(tActor, 1, 1);
    x1_ACT_loadResource(tActor, 1);
    x1_ACT_setMotion(tActor, 2);
    x1_GameLoopState.controlled_actor = tActor;
    tActor->position.x = -14.0f;
    tActor->position.z = 18.0f;
    tActor->flags |= KARAKAMA_ACTOR_FLAG_TEST;
}

/*
 * Shows the test texture data\karakama\cha_hit.xtx and lets the pad cycle the pixel format it
 * is read in, the palette offset, the size and the scroll until exit. Returns when the file
 * cannot be read.
 *
 * The file is not on the disc (the formats documentation lists it with the files the code
 * names and the disc lacks), so with the user's data the test prints "tex data not found" and
 * returns, as the original did. When the file can be read, the port runs the loop with its
 * buttons and its hex lines, and draws no sprite: the original moved the raw file into
 * texture memory and drew a sprite that read those bytes as 4-bit, 8-bit, 16-bit or 32-bit
 * pixels with a palette taken from the same memory at the palette offset. That reading of
 * texture memory has no equivalent in the render services, and the file has no twin in the
 * render pack.
 */
static void TexTest(void) {
    int height;
    u8 *saved_work_end = x1_WorkEnd;
    TextureTransferHeader *texture;
    int status;
    int width;
    int mode = 1;
    int flip = 0;
    int clut_offset = 64;
    int scroll_x = 0;
    int scroll_y = 0;
    u16 pressed;
    u16 repeat;

    /* Load the texture past WorkEnd, 16-byte aligned; WorkEnd is restored on exit. */
    texture = (TextureTransferHeader *)__builtin_align_up(x1_WorkEnd, 16);
    x1_xglRenderClearFrame();
    KarakamaClearBlack(0);
    status = x1_xglCdReadFile(x1_chaHitTexturePath, texture, 0, 0);
    if (status < 0) {
        printf(x1_texDataNotFoundFormat, status);
        return;
    }

    width = texture->width;
    height = texture->height;
    while (!KarakamaExitHeld()) {
        pressed = x1_PadData[0].pressed;
        if (pressed & PAD_CIRCLE) {
            mode = (mode + 1) & 3;
        }
        repeat = x1_PadData[0].repeated;
        if (repeat & PAD_R1) {
            clut_offset += 4;
        }
        if (repeat & PAD_L1) {
            clut_offset -= 4;
        }
        if (repeat & PAD_R2) {
            clut_offset += 32;
        }
        if (repeat & PAD_L2) {
            clut_offset -= 32;
        }
        if (repeat & PAD_RIGHT) {
            scroll_x += 8;
        }
        if (repeat & PAD_LEFT) {
            scroll_x -= 8;
        }
        if (repeat & PAD_DOWN) {
            scroll_y += 8;
        }
        if (repeat & PAD_UP) {
            scroll_y -= 8;
        }
        if (pressed & PAD_SELECT) {
            flip ^= 1;
        }
        x1_TexTrans(texture);
        clut_offset &= 0x3FF;
        x1_xglFontDebugHex(0, 16, width, 3);
        x1_xglFontDebugHex(24, 16, height, 3);
        x1_xglFontDebugHex(0, 24, mode, 1);
        x1_xglFontDebugHex(0, 32, clut_offset, 3);
        x1_xglFontDebugHex(0, 40, scroll_x, 3);
        x1_xglFontDebugHex(0, 48, scroll_y, 3);
        x1_xglSleep();
    }
    (void)flip;
    x1_WorkEnd = saved_work_end;
}

/*
 * The original sent the texture to texture memory: an image transfer of width by height
 * pixels at a fixed place, then the pixels. The port has no texture memory to fill (see
 * TexTest), so the call keeps its place and does nothing.
 */
void x1_TexTrans(TextureTransferHeader *texture) {
    (void)texture;
}

/* Defined here, not with the data above: in the original object it follows data that the functions above emit into the
 * same section. */
const char x1_saveDataSizeFormat[] = "sizeof(sSaveData):%d\n";

const char x1_actorSizeFormat[] = "sizeof(sActor):%d\n";

const char x1_mapUnitSizeFormat[] = "sizeof(sMapUnit):%d\n";

const char x1_enepcSizeFormat[] = "sizeof(sEnepc):%d\n";

const char x1_sefSchedulerSizeFormat[] = "sizeof(sefScheduler)%d\n";

/* JP: ○ CF Test
 * EN: (Circle) CF Test */
const char x1_cfTestText[16] = "\xA1\xFB CF Test";

/* JP: △ Tex Test
 * EN: (Triangle) Tex Test */
const char x1_texTestText[16] = "\xA2\xA4 Tex Test";

/* JP: □ SePacket Test
 * EN: (Square) SePacket Test */
const char x1_sePacketTestText[24] = "\xA2\xA2 SePacket Test";

/* JP: × return
 * EN: (Cross) return */
const char x1_returnText[] = "\xA1\xDF return\0\0\0\0\0\0";

const char x1_bufferAddressFormat[] = "buffer:%08x\n";

const char x1_registCfEffectName[] = "REGISTCF";

const char x1_soVok05EffectName[] = "SO_VOK05";

/* JP: サウンドパケットテスト
 * EN: Sound packet test */
const char x1_soundPacketTestText[24] =
    "\x0B\xA5\xB5\xA5\xA6\xA5\xF3\xA5\xC9\xA5\xD1\xA5\xB1\xA5\xC3\xA5\xC8\xA5\xC6\xA5\xB9\xA5\xC8";

/* Text: {reset}SE=%8x\n */
const char x1_soundIdFormat[] = "\x0BSE=%8x\n";

/* Text: {reset}ID=%8x vol=%3d pan=%3d\n */
const char x1_soundPitchVolumePanFormat[] = "\x0BID=%8x vol=%3d pan=%3d\n";

/* JP: 唐鎌
 * EN: Karakama */
const char x1_karakamaText[] = "\x0B\xC5\xE2\xB3\xF9";

const char x1_envVokEffectName[] = "ENV_VOK";

signed char x1_printflg = 0;

signed char x1_collflg = 0;

const char x1_chaHitTexturePath[] = "data\\karakama\\cha_hit.xtx";

const char x1_texDataNotFoundFormat[] = "tex data not found %d\n";

const char x1_setMapUnitTestFormat[16] = "SetMapUnitTest\n";

const char x1_initCfCompleteFormat[24] = "InitCf complete\n";

const char x1_initCompleteFormat[16] = "Init Complete\n";

const char x1_mapUndulationFormat[16] = "MAP=%2d UNDU=%f";

const char x1_actorPositionFormat[16] = "SP = %f %f %f";

const char x1_nameFormat[8] = "%s ";

int x1_MapNo = 0;

signed char x1_dispflg = 0;

signed char x1_lineflg = 0;
