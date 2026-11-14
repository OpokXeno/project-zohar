/* The flush of the model library against the converted data, on a graphics device.
 *
 * A field map (MC_VOK03) and character 2 with its face model are loaded through the game's
 * resource system, which registers the twins of the models and texture sets. They are
 * entered with nmlModelEntry as the map and actor draws enter them, with a camera of the
 * game's camera module and the lights of its light module, and the render thread's step
 * flushes them through nmlModelFlush into the frame. The test then reads the draw items
 * of that frame back from the scene renderer's inspector and checks them against the
 * group lists of the entry, by the flush order of documentation/libraries/nml.md:
 *   - the opaque groups come first, in their order, one block after the other in slot order
 *   - then the alpha groups, sorted far to near (equal distances keep their entry order)
 *     with the groups of the map's last entry list behind them. Each group draws its depth
 *     pass (blocks of a part flagged in its matrix, blocks with material bit 0x8000, or
 *     all blocks of a ZWRITE model, never blocks with material bit 2) and then its color
 *     pass, both from the group's first slot downward
 *   - a block that is drawn on both sides in two programs gives two items of one block
 * The frames are written to the folder flush-check of the test output as PNG files for a look.
 *
 * The keys of the items (x1_item_key.h) are checked over frames in which another character is
 * entered before the first one, culled behind the camera or drawn beside her, and leaves again:
 * the first character's and the map's keys stay the same.
 *
 * Character 2 stands in the pose of the first frame of its first field motion
 * (data\motion\kosmos_cf.fpk), computed by the skeleton code and written into her model
 * as the actor draw does. Her face model follows her head joint rigidly: each of its skin
 * matrices is the body's skin matrix of the joint whose constant matrix equals the
 * face's first one.
 *
 * Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/game_loop_state.h"
#include "main/sef.h"
#include "main/exm_2.h"
#include "main/play.h"
#include "ssd/ssd_wave.h"
#include "ov01/m_cam.h"
#include "ov01/m_ef_create.h"
#include "ssd/ssd.h"
#include "ssd/ssd_dma.h"
#include "ssd/ssd_musc.h"
#include "ssd/ssd_seq.h"
#include "main/anm.h"
#include "main/jnt.h"
#include "main/nml_model_set.h"
#include "main/res_get_path.h"
#include "main/xgl_camera.h"
#include "main/xgl_cd.h"
#include "main/xgl_light.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "jnt.h"
#include "res_get_path.h"
#include "nml_model_set.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_item_key.h"
#include "x1_nml.h"
#include "x1_resource.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#ifndef RENDER_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#endif
#define PICTURE_FOLDER X1_TEST_OUTPUT("flush-check")
#define AREA 0x01000000
#define MAP_VOK03 18 /* group 0: VOK01 is map 16 */
#define KOSMOS_ID 2
#define FACE_ID 0x10000
#define FRAME_TIME (1.0f / 30.0f)
#define CLEAR_RGB 0x00102030u /* red 0x30, green 0x20, blue 0x10 */

void x1_xglRenderDispOn(void);
void x1_xglRenderClearFrame(void);
void x1_xglRenderClearColor(unsigned int color);
void x1_xglCullingMapSet(const void *cullingMap);
void x1_xglMatrixUnit4s(Matrix4 destination);
StudioLight *x1_xglStudioGetLight2(void);
void x1_overlay_init(void);
void x1_overlay_load(int overlay);

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s\n", __LINE__, #condition);                                                  \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value,                 \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

/* ---- Stand-ins for game symbols of files that this test does not link ---- */
#define STAND_IN __attribute__((weak))

STAND_IN GameLoopState x1_GameLoopState;
STAND_IN u8 *x1_WorkEnd;

STAND_IN void x1_sefDrawEffect(void) {}
STAND_IN void x1_sefDrawEffect3D(void) {}
STAND_IN void x1_nmlFilterStealthMake(int partIndex, StudioCamera *camera, LayoutStore *layout, float widthScale) {
    (void)partIndex;
    (void)camera;
    (void)layout;
    (void)widthScale;
}
STAND_IN int x1_SCRIPT_getCfTime(void) {
    return 10;
}
/* The hair of the skeleton code holds its rest values in this test. */
STAND_IN void x1_EXM_PresetHair(JntWork *work) {
    (void)work;
}
STAND_IN JntStaticChannel *x1_EXM_CalcExMotion(JntWork *work, JntStaticChannel *channel) {
    work->current_index++;
    return channel + 1;
}

/* Data of files that the linked files name and this test does not run. */
STAND_IN unsigned char x1_EvtItemTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_ItemBoxTbl[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_PauseMenuFieldObjectLabel[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_collflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_dispflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_lineflg[0x10000] __attribute__((aligned(16)));
STAND_IN unsigned char x1_printflg[0x10000] __attribute__((aligned(16)));

/* Functions that the linked files name and this test never reaches. */
#define NOT_REACHED_NOTE(name)                                                                                         \
    do {                                                                                                               \
        printf("FAILED: the stand-in of %s was called\n", #name);                                                      \
        failures++;                                                                                                    \
    } while (0)
STAND_IN void x1_ACT_updateEnemy(Actor *self) {
    NOT_REACHED_NOTE(x1_ACT_updateEnemy);
}
STAND_IN void x1_actTalkAfter(SceneObject object) {
    NOT_REACHED_NOTE(x1_actTalkAfter);
}
STAND_IN int x1_CheckActorExist(Actor *x1_actor) {
    NOT_REACHED_NOTE(x1_CheckActorExist);
    return (int){0};
}
STAND_IN void x1_drawBox2(Matrix4 *matrix, int color_index) {
    NOT_REACHED_NOTE(x1_drawBox2);
}
STAND_IN void x1_drawRect2(Matrix4 *matrix, int color_index) {
    NOT_REACHED_NOTE(x1_drawRect2);
}
STAND_IN void x1_Enemy_Command_Freeze(Actor *target, int command) {
    NOT_REACHED_NOTE(x1_Enemy_Command_Freeze);
}
STAND_IN int x1_Enemy_Command_LookAt(Actor *enemy_actor, int target) {
    NOT_REACHED_NOTE(x1_Enemy_Command_LookAt);
    return (int){0};
}
STAND_IN void x1_Game(void) {
    NOT_REACHED_NOTE(x1_Game);
}
STAND_IN void x1_GameDefocusSet(int index, int type, const int *settings) {
    NOT_REACHED_NOTE(x1_GameDefocusSet);
}
STAND_IN int x1_GameDiskChange(int disk_number) {
    NOT_REACHED_NOTE(x1_GameDiskChange);
    return (int){0};
}
STAND_IN void x1_GamePauseDispBG(void) {
    NOT_REACHED_NOTE(x1_GamePauseDispBG);
}
STAND_IN void x1_GamePauseDispEvent(void) {
    NOT_REACHED_NOTE(x1_GamePauseDispEvent);
}
STAND_IN int x1_Get_EffectCode(int attr) {
    (void)attr;
    printf("FAILED: the stand-in of x1_Get_EffectCode was called\n");
    failures++;
    return 0;
}
STAND_IN const char * x1_GetItemName(int category, int id) {
    NOT_REACHED_NOTE(x1_GetItemName);
    return (const char *){0};
}
STAND_IN int x1_getScriptFlag(SceneObject object) {
    NOT_REACHED_NOTE(x1_getScriptFlag);
    return (int){0};
}
STAND_IN int x1_HexToStr(int value, char *result) {
    NOT_REACHED_NOTE(x1_HexToStr);
    return (int){0};
}
STAND_IN int x1_HitCheckMapUnit(struct Actor *x1_actor) {
    NOT_REACHED_NOTE(x1_HitCheckMapUnit);
    return (int){0};
}
STAND_IN int x1_HitCheckMapUnitPosSize(const Vector4 *position, float radius) {
    NOT_REACHED_NOTE(x1_HitCheckMapUnitPosSize);
    return (int){0};
}
STAND_IN int x1_HitCheckMapUnitWithNyuru(struct Actor *x1_actor) {
    NOT_REACHED_NOTE(x1_HitCheckMapUnitWithNyuru);
    return (int){0};
}
STAND_IN void x1_InitCfSystem(void) {
    NOT_REACHED_NOTE(x1_InitCfSystem);
}
STAND_IN void x1_initCursor(void) {
    NOT_REACHED_NOTE(x1_initCursor);
}
STAND_IN void x1_initLight2(void) {
    NOT_REACHED_NOTE(x1_initLight2);
}
STAND_IN void x1_initLight3(void) {
    NOT_REACHED_NOTE(x1_initLight3);
}
STAND_IN void x1_Intermission(int chapter) {
    NOT_REACHED_NOTE(x1_Intermission);
}
STAND_IN void x1_LoadMap2(int map_id, int event_index) {
    NOT_REACHED_NOTE(x1_LoadMap2);
}
STAND_IN void x1_Logo(void) {
    NOT_REACHED_NOTE(x1_Logo);
}
STAND_IN void x1_mapDispOff(int value) {
    NOT_REACHED_NOTE(x1_mapDispOff);
}
STAND_IN void x1_mapDispOn(int value) {
    NOT_REACHED_NOTE(x1_mapDispOn);
}
STAND_IN Vector4 * x1_MCamGetCurrentCoord(Vector4 *coord, int point) {
    NOT_REACHED_NOTE(x1_MCamGetCurrentCoord);
    return (Vector4 *){0};
}
STAND_IN void x1_MCamSet(unsigned int point, MCamPointParams *params) {
    NOT_REACHED_NOTE(x1_MCamSet);
}
STAND_IN int x1_MEfCreate(MEfCreateParam *param) {
    NOT_REACHED_NOTE(x1_MEfCreate);
    return (int){0};
}
STAND_IN int x1_MMvIsPlaying(void) {
    NOT_REACHED_NOTE(x1_MMvIsPlaying);
    return (int){0};
}
STAND_IN int x1_MMvPlay(const char *filename) {
    NOT_REACHED_NOTE(x1_MMvPlay);
    return (int){0};
}
STAND_IN int x1_nusumeGet(void) {
    NOT_REACHED_NOTE(x1_nusumeGet);
    return (int){0};
}
STAND_IN void x1_sdvClearSpecialWork(void) {
    NOT_REACHED_NOTE(x1_sdvClearSpecialWork);
}
STAND_IN void x1_sdvDestroyAlters(void) {
    NOT_REACHED_NOTE(x1_sdvDestroyAlters);
}
STAND_IN void x1_sdvDrawSpecial(SefTimeline *special, SefSpecialWork *work) {
    NOT_REACHED_NOTE(x1_sdvDrawSpecial);
}
STAND_IN void x1_sdvExecAlters(void) {
    NOT_REACHED_NOTE(x1_sdvExecAlters);
}
STAND_IN void x1_sdvExecAmbient(void) {
    NOT_REACHED_NOTE(x1_sdvExecAmbient);
}
STAND_IN void x1_sdvExecSpecial(SefTimeline *special, SefSpecialWork *work) {
    NOT_REACHED_NOTE(x1_sdvExecSpecial);
}
STAND_IN void x1_sdvInitAlters(void) {
    NOT_REACHED_NOTE(x1_sdvInitAlters);
}
STAND_IN void x1_sdvInitAmbient(void) {
    NOT_REACHED_NOTE(x1_sdvInitAmbient);
}
STAND_IN void x1_sdvInitSpecialWork(void) {
    NOT_REACHED_NOTE(x1_sdvInitSpecialWork);
}
STAND_IN void x1_sdvScheduleAlter(SefTimeline *alter, SefEffectRequest *request) {
    NOT_REACHED_NOTE(x1_sdvScheduleAlter);
}
STAND_IN void x1_sdvScheduleCamera(SefCameraWork *camera) {
    NOT_REACHED_NOTE(x1_sdvScheduleCamera);
}
STAND_IN void x1_sdvScheduleSound(SefTimeline *sound) {
    NOT_REACHED_NOTE(x1_sdvScheduleSound);
}
STAND_IN int x1_sdvSelectCamera(SefCameraWork *choice, short *table, const unsigned short *cameraTable) {
    NOT_REACHED_NOTE(x1_sdvSelectCamera);
    return (int){0};
}
STAND_IN void x1_sdvSetAmbState(int state, int effect_no) {
    NOT_REACHED_NOTE(x1_sdvSetAmbState);
}
STAND_IN void x1_sdvSetAmbState2(int state, int effect_no) {
    NOT_REACHED_NOTE(x1_sdvSetAmbState2);
}
STAND_IN void x1_ShootMapUnit(void) {
    NOT_REACHED_NOTE(x1_ShootMapUnit);
}
STAND_IN int x1_ssd_SsdAddEffectData(SsdEffectData *effect) {
    NOT_REACHED_NOTE(x1_ssd_SsdAddEffectData);
    return (int){0};
}
STAND_IN int x1_ssd_SsdAddSeqEffectData(SsdMusicData *data) {
    NOT_REACHED_NOTE(x1_ssd_SsdAddSeqEffectData);
    return (int){0};
}
STAND_IN int x1_ssd_SsdAddSequenceData(SsdMusicData *data) {
    NOT_REACHED_NOTE(x1_ssd_SsdAddSequenceData);
    return (int){0};
}
STAND_IN int x1_ssd_SsdAddWaveData(void *data, int size, int spu_address) {
    NOT_REACHED_NOTE(x1_ssd_SsdAddWaveData);
    return (int){0};
}
STAND_IN int x1_ssd_SsdCheckEffectData(int file_id) {
    NOT_REACHED_NOTE(x1_ssd_SsdCheckEffectData);
    return (int){0};
}
STAND_IN int x1_ssd_SsdCheckPlayEffect(unsigned int effect_id, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdCheckPlayEffect);
    return (int){0};
}
STAND_IN int x1_ssd_SsdCheckPlayEffectAll(void) {
    NOT_REACHED_NOTE(x1_ssd_SsdCheckPlayEffectAll);
    return (int){0};
}
STAND_IN int x1_ssd_SsdCheckPlayEffectFileID(int file_id) {
    NOT_REACHED_NOTE(x1_ssd_SsdCheckPlayEffectFileID);
    return (int){0};
}
STAND_IN int x1_ssd_SsdCheckSpuMemory(int verbose) {
    NOT_REACHED_NOTE(x1_ssd_SsdCheckSpuMemory);
    return (int){0};
}
STAND_IN int x1_ssd_SsdCheckWaveData(int bank) {
    NOT_REACHED_NOTE(x1_ssd_SsdCheckWaveData);
    return (int){0};
}
STAND_IN void x1_ssd_SsdContinueOneEffect(unsigned int effect_id, int duration, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdContinueOneEffect);
}
STAND_IN void x1_ssd_SsdDisposeEffectData(int file_id) {
    NOT_REACHED_NOTE(x1_ssd_SsdDisposeEffectData);
}
STAND_IN void x1_ssd_SsdDisposeSampling(void) {
    NOT_REACHED_NOTE(x1_ssd_SsdDisposeSampling);
}
STAND_IN int x1_ssd_SsdDisposeSequence(int sequence_id) {
    NOT_REACHED_NOTE(x1_ssd_SsdDisposeSequence);
    return (int){0};
}
STAND_IN int x1_ssd_SsdDisposeWaveBank(unsigned short bank) {
    NOT_REACHED_NOTE(x1_ssd_SsdDisposeWaveBank);
    return (int){0};
}
STAND_IN void x1_ssd_SsdFadeoutEffect(unsigned int effect_id, int duration, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdFadeoutEffect);
}
STAND_IN void x1_ssd_SsdFadeoutEffectFileID(int file_id, int duration) {
    NOT_REACHED_NOTE(x1_ssd_SsdFadeoutEffectFileID);
}
STAND_IN int x1_ssd_SsdGetMemoryFreeSize(void) {
    NOT_REACHED_NOTE(x1_ssd_SsdGetMemoryFreeSize);
    return (int){0};
}
STAND_IN int x1_ssd_SsdGetSeqPlayStatus(int sequence_id) {
    NOT_REACHED_NOTE(x1_ssd_SsdGetSeqPlayStatus);
    return (int){0};
}
STAND_IN void x1_ssd_SsdGetTimeCode(unsigned int ticks, SsdTimeCode *timeCode) {
    NOT_REACHED_NOTE(x1_ssd_SsdGetTimeCode);
}
STAND_IN void * x1_ssd_SsdInit(void *memory, unsigned int size, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdInit);
    return (void *){0};
}
STAND_IN void x1_ssd_SsdInitSampling(int voice_count, unsigned int spu_address, unsigned int buffer_size) {
    NOT_REACHED_NOTE(x1_ssd_SsdInitSampling);
}
STAND_IN int x1_ssd_SsdNextWaveData(void *data, int size) {
    NOT_REACHED_NOTE(x1_ssd_SsdNextWaveData);
    return (int){0};
}
STAND_IN void x1_ssd_SsdPauseSequence(int sequence_id, int fade) {
    NOT_REACHED_NOTE(x1_ssd_SsdPauseSequence);
}
STAND_IN void x1_ssd_SsdPlayEffectNormal(unsigned int effect, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdPlayEffectNormal);
}
STAND_IN void x1_ssd_SsdPlayEffectParam(unsigned int effect_id, int volume, int pan, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdPlayEffectParam);
}
STAND_IN void x1_ssd_SsdPlayPcmStream(int volume, int duration) {
    NOT_REACHED_NOTE(x1_ssd_SsdPlayPcmStream);
}
STAND_IN void x1_ssd_SsdPlaySampling(int channel, int pitch, int volume, int pan) {
    NOT_REACHED_NOTE(x1_ssd_SsdPlaySampling);
}
STAND_IN int x1_ssd_SsdPlaySequence(void *data, int volume, int fade) {
    NOT_REACHED_NOTE(x1_ssd_SsdPlaySequence);
    return (int){0};
}
STAND_IN void x1_ssd_SsdPlayWaveNormal(unsigned int wave, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdPlayWaveNormal);
}
STAND_IN void x1_ssd_SsdPlayWaveParam(unsigned int wave, int volume, int pan, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdPlayWaveParam);
}
STAND_IN void * x1_ssd_SsdQuit(void) {
    NOT_REACHED_NOTE(x1_ssd_SsdQuit);
    return (void *){0};
}
STAND_IN void x1_ssd_SsdResetSegmentAllocMode(unsigned int address) {
    NOT_REACHED_NOTE(x1_ssd_SsdResetSegmentAllocMode);
}
STAND_IN void x1_ssd_SsdResume(void) {
    NOT_REACHED_NOTE(x1_ssd_SsdResume);
}
STAND_IN void x1_ssd_SsdSetCDVolume(int volume, int frames) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetCDVolume);
}
STAND_IN int x1_ssd_SsdSetEffectParam(unsigned int effect_id, int volume, int pan, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetEffectParam);
    return (int){0};
}
STAND_IN void x1_ssd_SsdSetOutputMode(int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetOutputMode);
}
STAND_IN void x1_ssd_SsdSetPcmStreamVolume(int volume, int duration) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetPcmStreamVolume);
}
STAND_IN void x1_ssd_SsdSetPlayEffectParam(unsigned int effect, int volume, int pan, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetPlayEffectParam);
}
STAND_IN int x1_ssd_SsdSetReverbParameter(int mode, int depth, int delay, int feedback) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetReverbParameter);
    return (int){0};
}
STAND_IN void x1_ssd_SsdSetSampleDmaCallback(SsdDmaCallback callback) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSampleDmaCallback);
}
STAND_IN void x1_ssd_SsdSetSampleKeyoffCallback(void (*callback)(int result, int channel, int argument)) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSampleKeyoffCallback);
}
STAND_IN void x1_ssd_SsdSetSamplingEffect(int channel, int dry, int reverb) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSamplingEffect);
}
STAND_IN void x1_ssd_SsdSetSamplingParam(int channel, int pitch, int volume, int pan) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSamplingParam);
}
STAND_IN void x1_ssd_SsdSetSegmentAllocMode(unsigned int address, int size) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSegmentAllocMode);
}
STAND_IN void x1_ssd_SsdSetSeqMasterNote(int sequence_id, int note, int duration) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqMasterNote);
}
STAND_IN void x1_ssd_SsdSetSeqMasterPanpot(int sequence_id, int pan, int duration) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqMasterPanpot);
}
STAND_IN void x1_ssd_SsdSetSeqMasterTempo(int id, int bpm, int ticks) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqMasterTempo);
}
STAND_IN void x1_ssd_SsdSetSeqMasterVolume(int id, int volume, int ticks) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqMasterVolume);
}
STAND_IN void x1_ssd_SsdSetSeqMute(int sequence_id, int mute_mask) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqMute);
}
STAND_IN void x1_ssd_SsdSetSeqNoteFader(int id, int track, short fader) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqNoteFader);
}
STAND_IN void x1_ssd_SsdSetSeqPanpotFader(int id, int track, signed char fader) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqPanpotFader);
}
STAND_IN void x1_ssd_SsdSetSeqPatchNumber(int sequence_id, int patch_number) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqPatchNumber);
}
STAND_IN void x1_ssd_SsdSetSeqSignal(int sequence_id, int signal) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqSignal);
}
STAND_IN void x1_ssd_SsdSetSequenceOutputVolume(int volume, int unused) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSequenceOutputVolume);
}
STAND_IN void x1_ssd_SsdSetSeqVolumeFader(int sequence_id, int track_index, int volume) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSeqVolumeFader);
}
STAND_IN void x1_ssd_SsdSetSpuVolume(int volume, int frames) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetSpuVolume);
}
STAND_IN void x1_ssd_SsdSetTrackPatchSet(int id, const SsdTrackPatchSet *patches) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetTrackPatchSet);
}
STAND_IN void x1_ssd_SsdSetVagStreamPanpot(int channel, int pan) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetVagStreamPanpot);
}
STAND_IN void x1_ssd_SsdSetVagStreamParam(int channel, int pitch, int volume, int pan) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetVagStreamParam);
}
STAND_IN void x1_ssd_SsdSetVagStreamPitch(int channel, int pitch) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetVagStreamPitch);
}
STAND_IN void x1_ssd_SsdSetVagStreamVolume(int channel, int volume, int ticks) {
    NOT_REACHED_NOTE(x1_ssd_SsdSetVagStreamVolume);
}
STAND_IN void x1_ssd_SsdStartSequence(int sequence_id, int volume, int fade) {
    NOT_REACHED_NOTE(x1_ssd_SsdStartSequence);
}
STAND_IN void x1_ssd_SsdStopAllEffect(void) {
    NOT_REACHED_NOTE(x1_ssd_SsdStopAllEffect);
}
STAND_IN void x1_ssd_SsdStopPcmStream(int duration) {
    NOT_REACHED_NOTE(x1_ssd_SsdStopPcmStream);
}
STAND_IN void x1_ssd_SsdStopSampling(int channel) {
    NOT_REACHED_NOTE(x1_ssd_SsdStopSampling);
}
STAND_IN void x1_ssd_SsdStopSequence(int sequence_id) {
    NOT_REACHED_NOTE(x1_ssd_SsdStopSequence);
}
STAND_IN void x1_ssd_SsdStopWave(int effect, int mode) {
    NOT_REACHED_NOTE(x1_ssd_SsdStopWave);
}
STAND_IN void x1_ssd_SsdSuspend(void) {
    NOT_REACHED_NOTE(x1_ssd_SsdSuspend);
}
STAND_IN void x1_ssd_SsdTransferSampling(int channel, const void *data, unsigned int size) {
    NOT_REACHED_NOTE(x1_ssd_SsdTransferSampling);
}
STAND_IN void x1_SsdDisposeEEPcmStream(void) {
    NOT_REACHED_NOTE(x1_SsdDisposeEEPcmStream);
}
STAND_IN void x1_SsdDisposeEEVagStream(void) {
    NOT_REACHED_NOTE(x1_SsdDisposeEEVagStream);
}
STAND_IN void x1_SsdEEClearRingBuffer(int index) {
    NOT_REACHED_NOTE(x1_SsdEEClearRingBuffer);
}
STAND_IN int x1_SsdEETakeStreamFinished(void) {
    NOT_REACHED_NOTE(x1_SsdEETakeStreamFinished);
    return (int){0};
}
STAND_IN void x1_SsdEnableReverbParam(int core) {
    NOT_REACHED_NOTE(x1_SsdEnableReverbParam);
}
STAND_IN int x1_SsdGetEEPcmStreamStatus(void) {
    NOT_REACHED_NOTE(x1_SsdGetEEPcmStreamStatus);
    return (int){0};
}
STAND_IN int x1_SsdGetEEVagStreamStatusAll(int *status, int capacity) {
    NOT_REACHED_NOTE(x1_SsdGetEEVagStreamStatusAll);
    return (int){0};
}
STAND_IN int x1_SsdGetEEVagStreamStatusMono(int channel, int *pitch, int *volume, int *pan) {
    NOT_REACHED_NOTE(x1_SsdGetEEVagStreamStatusMono);
    return (int){0};
}
STAND_IN int x1_SsdGetEEVagStreamStatusStereo(void) {
    NOT_REACHED_NOTE(x1_SsdGetEEVagStreamStatusStereo);
    return (int){0};
}
STAND_IN int x1_SsdGetFuncErrorCode(void) {
    NOT_REACHED_NOTE(x1_SsdGetFuncErrorCode);
    return (int){0};
}
STAND_IN int x1_SsdGetMemoryBlockCount(void) {
    NOT_REACHED_NOTE(x1_SsdGetMemoryBlockCount);
    return (int){0};
}
STAND_IN SsdWaveBank * x1_SsdGetWSPtrBank(int bank) {
    NOT_REACHED_NOTE(x1_SsdGetWSPtrBank);
    return (SsdWaveBank *){0};
}
STAND_IN void x1_SsdInitEEPcmStream(int chunk_size, int slots) {
    NOT_REACHED_NOTE(x1_SsdInitEEPcmStream);
}
STAND_IN void x1_SsdInitEEVagStreamMono(int chunk_size, int channels, int slots) {
    NOT_REACHED_NOTE(x1_SsdInitEEVagStreamMono);
}
STAND_IN void x1_SsdInitEEVagStreamStereo(int chunk_size, int slots) {
    NOT_REACHED_NOTE(x1_SsdInitEEVagStreamStereo);
}
STAND_IN void x1_SsdPlayEEVagStream(int volume, int ticks, int pitch) {
    NOT_REACHED_NOTE(x1_SsdPlayEEVagStream);
}
STAND_IN void x1_SsdResetFuncErrorCode(void) {
    NOT_REACHED_NOTE(x1_SsdResetFuncErrorCode);
}
STAND_IN int x1_SsdReverbClearCompleted(int core, int wait) {
    NOT_REACHED_NOTE(x1_SsdReverbClearCompleted);
    return (int){0};
}
STAND_IN int x1_SsdSetEEPcmStreamData(const void *data, int size) {
    NOT_REACHED_NOTE(x1_SsdSetEEPcmStreamData);
    return (int){0};
}
STAND_IN int x1_SsdSetEEVagStreamDataMono(int channel, const void *data, int size) {
    NOT_REACHED_NOTE(x1_SsdSetEEVagStreamDataMono);
    return (int){0};
}
STAND_IN int x1_SsdSetEEVagStreamDataStereo(int channel, const void *data, int size) {
    NOT_REACHED_NOTE(x1_SsdSetEEVagStreamDataStereo);
    return (int){0};
}
STAND_IN void x1_SsdSetEffectOutputVolume(int volume, int unused) {
    NOT_REACHED_NOTE(x1_SsdSetEffectOutputVolume);
}
STAND_IN void x1_SsdSetWaveTransCallback(SsdWaveTransferCallback callback, void *argument) {
    NOT_REACHED_NOTE(x1_SsdSetWaveTransCallback);
}
STAND_IN void x1_SsdStopEEVagStream(int ticks) {
    NOT_REACHED_NOTE(x1_SsdStopEEVagStream);
}
STAND_IN void x1_svAddImageMapper(int type, int width, void *chunk, int height) {
    NOT_REACHED_NOTE(x1_svAddImageMapper);
}
STAND_IN void x1_svDeleteImageMapper(int type) {
    NOT_REACHED_NOTE(x1_svDeleteImageMapper);
}
STAND_IN void x1_svDrawScheduler(void) {
    NOT_REACHED_NOTE(x1_svDrawScheduler);
}
STAND_IN void x1_svDrawScheduler2D(void) {
    NOT_REACHED_NOTE(x1_svDrawScheduler2D);
}
STAND_IN void x1_svDrawScheduler3D(void) {
    NOT_REACHED_NOTE(x1_svDrawScheduler3D);
}
STAND_IN int x1_svFileLoadScript(int cfId, int effectNo) {
    NOT_REACHED_NOTE(x1_svFileLoadScript);
    return (int){0};
}
STAND_IN void * x1_svGetImageListItem(int type, unsigned int flags) {
    NOT_REACHED_NOTE(x1_svGetImageListItem);
    return (void *){0};
}
STAND_IN SvTypeListEntry * x1_svGetScript(int effectId) {
    NOT_REACHED_NOTE(x1_svGetScript);
    return (SvTypeListEntry *){0};
}
STAND_IN void x1_svInitImageMapper(void) {
    NOT_REACHED_NOTE(x1_svInitImageMapper);
}
STAND_IN PlayTCHCurveSet * x1_TCH_getInfo(void *time_chart, unsigned short key_index) {
    NOT_REACHED_NOTE(x1_TCH_getInfo);
    return (PlayTCHCurveSet *){0};
}
STAND_IN void x1_unit6003_update(MapUnitRecord *unit) {
    NOT_REACHED_NOTE(x1_unit6003_update);
}
STAND_IN void x1_UnlockMapUnit(void) {
    NOT_REACHED_NOTE(x1_UnlockMapUnit);
}
STAND_IN void x1_updateLight(int mode) {
    NOT_REACHED_NOTE(x1_updateLight);
}
STAND_IN void x1_updateWind(EXM_WindState *wind) {
    NOT_REACHED_NOTE(x1_updateWind);
}
STAND_IN int x1_xglTaskRemove(XglTaskPrefix *task) {
    NOT_REACHED_NOTE(x1_xglTaskRemove);
    return (int){0};
}

/* The battle overlay's table of think files: this map gets none. */
STAND_IN int x1_dataThinkNameGet(char *path, int scene_id) {
    (void)scene_id;
    path[0] = 0;
    return 0;
}
STAND_IN int x1_dataThinkDataSet(int thinkNo, const void *data) {
    (void)thinkNo;
    (void)data;
    return 0;
}

/* The same for the ones that a header of this test declares. */
static void not_reached(const char *name) {
    printf("FAILED: the stand-in of %s was called\n", name);
    failures++;
}
STAND_IN int x1_CrossPointUwamono(const Vector4 *position, const Vector4 *previous, float radius, Vector4 *result) {
    (void)position;
    (void)previous;
    (void)radius;
    (void)result;
    not_reached(__func__);
    return 0;
}
STAND_IN int x1_Get_ActorNumber(int target) {
    (void)target;
    not_reached(__func__);
    return 0;
}
STAND_IN XglTaskPrefix *x1_xglTaskEntryNext(XglTaskScheduler *scheduler, int (*callback)(XglTaskPrefix *task),
                                            XglTaskPrefix *entry) {
    (void)scheduler;
    (void)callback;
    (void)entry;
    not_reached(__func__);
    return 0;
}
STAND_IN int x1_HitCheckMapUnitPos(const Vector4 *position) {
    (void)position;
    not_reached(__func__);
    return 0;
}

/* ---- The device, the session and the picture ---- */
static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        rgb[i * 3 + 0] = pixels[i * 4 + 0];
        rgb[i * 3 + 1] = pixels[i * 4 + 1];
        rgb[i * 3 + 2] = pixels[i * 4 + 2];
    }
    mkdir(ZOHAR_TEST_OUTPUT_DIR, 0755);
    mkdir(PICTURE_FOLDER, 0755);
    snprintf(path, sizeof(path), "%s/%s", PICTURE_FOLDER, name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("wrote %s\n", path);
}

/* Pixels of the last frame that differ from the clear color. */
static int drawn_pixels(int x0, int y0, int x1, int y1) {
    int count = 0;
    int x;
    int y;

    for (y = y0; y < y1; y++) {
        for (x = x0; x < x1; x++) {
            const unsigned char *p = &pixels[(y * ZR_GAME_WIDTH + x) * 4];

            if (abs(p[0] - 0x30) > 4 || abs(p[1] - 0x20) > 4 || abs(p[2] - 0x10) > 4)
                count++;
        }
    }
    return count;
}

/* Pixels that differ from the picture of the map alone, inside and outside a rectangle. */
static unsigned char map_pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static void changed_pixels(int x0, int y0, int x1, int y1, int *inside, int *outside) {
    int x;
    int y;

    *inside = *outside = 0;
    for (y = 0; y < ZR_GAME_HEIGHT; y++) {
        for (x = 0; x < ZR_GAME_WIDTH; x++) {
            const unsigned char *a = &pixels[(y * ZR_GAME_WIDTH + x) * 4];
            const unsigned char *b = &map_pixels[(y * ZR_GAME_WIDTH + x) * 4];
            int changed = abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]) > 6;

            if (x >= x0 && x < x1 && y >= y0 && y < y1)
                *inside += changed;
            else
                *outside += changed;
        }
    }
}

/* ---- The camera and the placements ---- */
static StudioCamera *camera;

/* A point as a row vector through the camera's view and projection. */
static void project(const float point[3], float clip[4]) {
    int column;

    for (column = 0; column < 4; column++)
        clip[column] = point[0] * camera->viewMatrix[0][column] + point[1] * camera->viewMatrix[1][column] +
                       point[2] * camera->viewMatrix[2][column] + camera->viewMatrix[3][column];
}

/* Puts the camera at eye and turns it to the target: the turn about y that brings the
 * target nearest to the middle of the picture, and the tilt about x likewise. */
static void camera_aim(const float eye[3], const float target[3]) {
    float best = 1e30f;
    float best_yaw = 0.0f;
    float best_pitch = 0.0f;
    int step;
    int tilt;

    camera->position.vector.x = eye[0];
    camera->position.vector.y = eye[1];
    camera->position.vector.z = eye[2];
    camera->position.vector.w = 1.0f;
    for (step = 0; step < 360; step++) {
        for (tilt = -20; tilt <= 20; tilt++) {
            float clip[4];
            float off;

            camera->rotation.vector.x = (float)tilt * 0.02f;
            camera->rotation.vector.y = (float)step * 3.14159265f / 180.0f;
            camera->rotation.vector.z = 0.0f;
            x1_xglCameraMove(camera);
            project(target, clip);
            if (clip[3] <= 0.0f)
                continue;
            off = fabsf(clip[0] / clip[3]) + fabsf(clip[1] / clip[3]);
            if (off < best) {
                best = off;
                best_yaw = camera->rotation.vector.y;
                best_pitch = camera->rotation.vector.x;
            }
        }
    }
    camera->rotation.vector.x = best_pitch;
    camera->rotation.vector.y = best_yaw;
    x1_xglCameraMove(camera);
}

/* A placement: a turn about y and a translation. */
static void placement(Matrix4 out, float yaw, const float position[3]) {
    float c = cosf(yaw);
    float s = sinf(yaw);

    memset(out, 0, sizeof(Matrix4));
    out[0][0] = c;
    out[0][2] = -s;
    out[1][1] = 1.0f;
    out[2][0] = s;
    out[2][2] = c;
    out[3][0] = position[0];
    out[3][1] = position[1];
    out[3][2] = position[2];
    out[3][3] = 1.0f;
}

/* ---- The entry side's lists, read before the flush ---- */
typedef struct Expected {
    uint16_t pass;
    uint64_t key;
} Expected;

static Expected expected[8192];
static int expected_count;
static int last_entry_groups;
static int opaque_slots;
static int alpha_slots;

static uint64_t slot_key(const NmlEntrySlotInfo *slot) {
    return x1_key_item(slot->layout->fields.modelIndex, slot->blockIndex);
}

static void expect(int pass, uint64_t key) {
    if (expected_count < (int)(sizeof(expected) / sizeof(expected[0]))) {
        expected[expected_count].pass = (uint16_t)pass;
        expected[expected_count].key = key;
        expected_count++;
    }
}

/* Whether the depth pass draws the block: the condition of the flush and a program in
 * the depth pass row of its family. */
static int depth_pass_draws(const NmlEntrySlotInfo *slot) {
    const NmlModelBlock *block = slot->block;
    const LayoutStore *layout = slot->layout;

    if ((layout->fields.weightedMatrices[block->partId].part.flags & 1) == 0 && (block->materialFlags & 0x8000) == 0 &&
        (layout->fields.render_status & NML_RENDER_ZWRITE) == 0)
        return 0;
    if (block->materialFlags & 2)
        return 0;
    return slot->family == NML_FAMILY_PLAIN || slot->family == NML_FAMILY_ENV || slot->family == NML_FAMILY_ADD_ENV;
}

/* The order the flush must draw in, from the group lists of the entry. */
static void expect_flush(void) {
    NmlEntryGroupInfo groups[512];
    int order[512];
    int count;
    int g;
    int i;

    expected_count = 0;
    opaque_slots = 0;
    alpha_slots = 0;
    count = x1_nmlModelGroupCount(0);
    for (g = 0; g < count; g++) {
        NmlEntryGroupInfo group;

        if (x1_nmlModelGroupInfo(0, g, &group) != 0 || (group.flags & (NML_GROUP_PROREAL | NML_GROUP_CULLED)))
            continue;
        for (i = group.firstSlot; i < group.firstSlot + group.blockCount; i++) {
            NmlEntrySlotInfo slot;

            if (x1_nmlModelSlotInfo(i, &slot) == 0 && (slot.cull & ZR_CULL_REASONS) == 0 &&
                slot.layout->fields.modelTwin) {
                expect(NML_PASS_OPAQUE, slot_key(&slot));
                opaque_slots++;
            }
        }
    }
    /* The alpha groups, sorted as AlphaGroupSort does: far to near, stable. Blocks the view test
     * left out are not drawn in the game's own view. */
    count = x1_nmlModelGroupCount(1);
    for (g = 0; g < count && g < 512; g++) {
        x1_nmlModelGroupInfo(1, g, &groups[g]);
        order[g] = g;
    }
    for (g = 1; g < count; g++) {
        int moving = order[g];
        int at = g;

        while (at > 0 && groups[order[at - 1]].sortDistance < groups[moving].sortDistance) {
            order[at] = order[at - 1];
            at--;
        }
        order[at] = moving;
    }
    for (g = 0; g < count; g++) {
        const NmlEntryGroupInfo *group = &groups[order[g]];

        if (group->flags & (NML_GROUP_PROREAL | NML_GROUP_CULLED))
            continue;
        for (i = group->firstSlot; i > group->firstSlot - group->blockCount; i--) {
            NmlEntrySlotInfo slot;

            if (x1_nmlModelSlotInfo(i, &slot) == 0 && (slot.cull & ZR_CULL_REASONS) == 0 &&
                slot.layout->fields.modelTwin && depth_pass_draws(&slot))
                expect(NML_PASS_ALPHA_DEPTH, slot_key(&slot));
        }
        for (i = group->firstSlot; i > group->firstSlot - group->blockCount; i--) {
            NmlEntrySlotInfo slot;

            if (x1_nmlModelSlotInfo(i, &slot) == 0 && (slot.cull & ZR_CULL_REASONS) == 0 &&
                slot.layout->fields.modelTwin) {
                expect(NML_PASS_ALPHA_COLOR, slot_key(&slot));
                alpha_slots++;
            }
        }
    }
    last_entry_groups = x1_nmlModelLastEntryCount();
}

/* ---- The items of the last frame against the expected order ---- */
static ZrSceneItemRecord records[ZR_SCENE_RECORD_LIMIT];
static ZrSceneLightSet light_sets[ZR_SCENE_LIGHT_SET_LIMIT];

/* The light sets of the last frame: the map and the character are entered with the studio's
 * light, whose directions are the columns of its normal matrix (the entry turns them into rows)
 * and whose colors and ambient are the rows of its color matrix. The map's vertex color programs
 * take no light, every other item takes that set. */
static void check_light_sets(int total) {
    const StudioLight *light = x1_xglStudioGetLight2();
    int count = zr_scene_last_light_sets(light_sets, ZR_SCENE_LIGHT_SET_LIMIT);
    int lit = 0;
    int unlit = 0;
    int i;
    int row;
    int lane;

    CHECK(count >= 0 && count <= ZR_SCENE_LIGHT_SET_LIMIT);
    if (count > ZR_SCENE_LIGHT_SET_LIMIT)
        return;
    for (row = 0; count > 0 && row < 3; row++) {
        for (lane = 0; lane < 3; lane++) {
            CHECK(light_sets[0].direction[row][lane] == light->normal_matrix[lane][row]);
        }
        CHECK(light_sets[0].direction[row][3] == 0.0f);
        CHECK(memcmp(light_sets[0].color[row], light->color_modifier_matrix[row], 4 * sizeof(float)) == 0);
    }
    if (count > 0) {
        CHECK(memcmp(light_sets[0].ambient, light->color_modifier_matrix[3], 3 * sizeof(float)) == 0);
        CHECK_INT(light_sets[0].key_light, 0);
        CHECK_INT(light_sets[0].point_count, 0);
    }
    for (i = 0; i < total; i++) {
        const ZrSceneItemRecord *r = &records[i];

        CHECK(r->light_set <= (uint32_t)count);
        if (r->variant == ZR_VARIANT_VERTEX_COLOR && r->family != ZR_FAMILY_ADD && r->family != ZR_FAMILY_ADD_ENV) {
            CHECK_INT(r->light_set, 0);
            unlit++;
        } else if (r->light_set != 0) {
            lit++;
        }
    }
    CHECK(unlit > 0);
    /* One light for everything: one set, and it exists only when an item takes it. */
    CHECK_INT(count, lit > 0 ? 1 : 0);
    printf("  light sets: %d, %d items take one, %d map items take none\n", count, lit, unlit);
}

static void check_items(const char *what, int models) {
    int total;
    int at = 0;
    int i;
    int matched = 0;
    int mismatch = -1;
    int drawn = 0;
    int textured = 0;
    int by_pass[8] = {0};
    int last_pass = 0;
    int order_ok = 1;
    int collapsed = 0;
    int extra = 0;
    ZrSceneStats stats;

    /* With the stage on the card the last frame is complete once the card's counts came back. */
    zr_scene_settle(context);
    total = zr_scene_last_items(records, ZR_SCENE_RECORD_LIMIT);
    zr_scene_last_stats(&stats);
    CHECK(total > 0 && total <= ZR_SCENE_RECORD_LIMIT);
    if (total > ZR_SCENE_RECORD_LIMIT)
        total = ZR_SCENE_RECORD_LIMIT;
    for (i = 0; i < total; i++) {
        const ZrSceneItemRecord *r = &records[i];
        int pass = r->pass & 0xff;

        if (pass < 8)
            by_pass[pass]++;
        drawn += r->drawn != 0;
        textured += r->textured != 0;
        CHECK_INT(r->pass >> 8, 0);
        /* The depth pass of an alpha group draws the surface its color pass shows. */
        CHECK_INT(r->role, pass == NML_PASS_ALPHA_DEPTH ? ZR_ROLE_DEPTH_PREPASS : ZR_ROLE_MAIN);
        /* The opaque pass comes before the alpha passes. */
        if (pass == NML_PASS_OPAQUE && last_pass != 0 && last_pass != NML_PASS_OPAQUE)
            order_ok = 0;
        last_pass = pass;
        /* Two items in a row of one block in one pass are its two programs. */
        if (i > 0 && records[i - 1].key == r->key && records[i - 1].pass == r->pass) {
            collapsed++;
            continue;
        }
        if (at < expected_count && expected[at].pass == pass && expected[at].key == r->key) {
            matched++;
            at++;
        } else if (at >= expected_count && pass == NML_PASS_ALPHA_COLOR) {
            extra++; /* the groups of the map's last entry list */
        } else if (mismatch < 0) {
            mismatch = i;
        }
    }
    CHECK(order_ok);
    check_light_sets(total);
    CHECK_INT(mismatch, -1);
    CHECK_INT(matched, expected_count);
    CHECK(extra <= last_entry_groups);
    CHECK_INT(by_pass[NML_PASS_SILHOUETTE] + by_pass[NML_PASS_PROREAL] + by_pass[NML_PASS_DROP], 0);
    if (mismatch >= 0) {
        printf("  first difference at item %d: pass %d key %016llx, expected pass %d key %016llx\n", mismatch,
               records[mismatch].pass, (unsigned long long)records[mismatch].key,
               at < expected_count ? expected[at].pass : -1,
               at < expected_count ? (unsigned long long)expected[at].key : 0ull);
    }
    printf("%s: %d models, %d items (%d opaque, %d alpha depth, %d alpha color; %d second programs of a block), "
           "%d drawn, %d textured; the entry listed %d opaque and %d alpha slots, %d last entry groups\n",
           what, models, total, by_pass[NML_PASS_OPAQUE], by_pass[NML_PASS_ALPHA_DEPTH], by_pass[NML_PASS_ALPHA_COLOR],
           collapsed, drawn, textured, opaque_slots, alpha_slots, last_entry_groups);
    printf("  scene: %u items (%u skipped), %u vertices (%u skinned, %u blended), triangles %u in, %u drawn, %u "
           "clipped, %u by the face test, %u untextured runs, highlight strips %u, reflection strips %u, %.2f ms\n",
           stats.items, stats.items_skipped, stats.vertices_in, stats.vertices_skinned, stats.vertices_blended,
           stats.triangles_in, stats.triangles_out, stats.triangles_rejected, stats.triangles_culled,
           stats.untextured_runs, stats.highlight_strips, stats.reflection_strips,
           (double)stats.cpu_microseconds / 1000.0);
    if (stats.triangles_card)
        printf("  of them on the graphics card: %u vertices, %u triangles, kept or dropped there\n", stats.vertices_card,
               stats.triangles_card);
    /* The card's counts of the triangles it kept or dropped are in these counters too. */
    CHECK(stats.triangles_out > 0);
    CHECK(stats.triangles_out + stats.triangles_rejected + stats.triangles_culled == stats.triangles_in);
    CHECK(drawn > 0);
    CHECK(textured > 0);
}

/* ---- The scene ---- */
static SubMapLoadState *map;
static ResourceFileSet *body;
static ResourceFileSet *face;

/* The map draw of main/map_1.c (MapDraw) with a white render color. */
static void enter_map(void) {
    StudioLight *light = x1_xglStudioGetLight2();
    Vector4 white = {1.0f, 1.0f, 1.0f, 1.0f};

    x1_xglLightCalcMatrix(light);
    x1_nmlModelSetLight(&light->color_modifier_matrix, &light->normal_matrix);
    if (map->texture_file != 0)
        x1_nmlModelSetTexture(map->texture_file);
    x1_nmlModelSetMapEntry();
    x1_nmlModelSetMulColor(&white);
    x1_nmlModelSetRenderLevel(0);
    x1_nmlModelSetPlace((Matrix4 *)map->matrix);
    x1_nmlModelSetClip(2);
    x1_nmlModelEntry(map->lex_file);
}

static Matrix4 character_place;

/* The actor draw of main/act_2.c for the body and then for the face, its child. */
static void enter_character(void) {
    StudioLight *light = x1_xglStudioGetLight2();
    Vector4 scale = {1.0f, 1.0f, 1.0f, 1.0f};

    x1_xglLightCalcMatrix(light);
    x1_nmlModelSetLight(&light->color_modifier_matrix, &light->normal_matrix);
    x1_nmlModelSetScale(&scale);
    x1_nmlModelSetWindow(0);
    x1_nmlModelSetRenderLevel(0);
    x1_nmlModelSetFaceModel(0);
    x1_nmlModelSetHumanModel(1);
    x1_nmlModelSetSortOffset(0.0f);
    x1_nmlModelSetTexture(body->second_file);
    x1_nmlModelSetPlace(&character_place);
    x1_nmlModelEntry(body->first_file);

    x1_xglLightCalcMatrix(light);
    x1_nmlModelSetLight(&light->color_modifier_matrix, &light->normal_matrix);
    x1_nmlModelSetScale(&scale);
    x1_nmlModelSetParent(body->first_file);
    x1_nmlModelSetWindow(0);
    x1_nmlModelSetRenderLevel(0);
    x1_nmlModelSetFaceModel(1);
    x1_nmlModelSetHumanModel(1);
    x1_nmlModelSetSortOffset(0.0f);
    x1_nmlModelSetTexture(body->second_file);
    x1_nmlModelSetPlace(&character_place);
    x1_nmlModelEntry(face->first_file);
}

/* ---- Keys that stay when other models enter, leave or are culled ---- */

/* The keys and passes of the last frame's items, sorted. */
typedef struct KeyPass {
    uint64_t key;
    uint16_t pass;
} KeyPass;

static int key_pass_order(const void *a, const void *b) {
    const KeyPass *x = a, *y = b;
    if (x->key != y->key)
        return x->key < y->key ? -1 : 1;
    return (int)x->pass - (int)y->pass;
}

static int last_keys(KeyPass *out, int capacity) {
    int total;
    int i;

    zr_scene_settle(context);
    total = zr_scene_last_items(records, ZR_SCENE_RECORD_LIMIT);
    if (total > capacity)
        total = capacity;
    for (i = 0; i < total; i++) {
        out[i].key = records[i].key;
        out[i].pass = records[i].pass;
    }
    qsort(out, (size_t)total, sizeof(out[0]), key_pass_order);
    return total;
}

static KeyPass keys_alone[ZR_SCENE_RECORD_LIMIT], keys_with_other[ZR_SCENE_RECORD_LIMIT];

/* One frame: the entries, then a turn of the system threads, whose render step flushes
 * the library into the frame and hands the frame over. */
static void run_frame(int with_character) {
    enter_map();
    if (with_character)
        enter_character();
    expect_flush();
    x1_xglSleep();
    CHECK(zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) == 0);
}

/* ---- The pose ---- */

/* The skin matrices of a model: one per skin joint, behind the two arrays of the parts. */
static float *skin_matrix(void *model, int joint) {
    NmlModel *m = model;

    return (float *)((unsigned char *)model + m->skinMatrixOffset) + joint * 16;
}

static const float *joint_constant(const void *model, int joint) {
    const NmlModel *m = model;

    return (const float *)((const unsigned char *)model + m->jointMatrixOffset) + joint * 16;
}

static int pose_character(FpkFcvPack *motion) {
    JntWork *work = x1_JNT_getWork();
    JntHairIdSource *skeleton = body->third_file;
    FCV2CurveData *idle = x1_PACK_getEntry(motion, 0);
    NmlModel *face_model = face->first_file;
    NmlModel *body_model = body->first_file;
    JntProducer producer;
    JntMatrix *matrices;
    int joints;
    int best = -1;
    double best_difference = 1e30;
    int j;
    int k;

    if (!skeleton || !idle)
        return -1;
    joints = skeleton->channel_limit;
    matrices = zmem_alloc(x1_resource_scope(), (size_t)joints * sizeof(JntMatrix), 16, "test joint matrices");
    if (!matrices)
        return -1;
    memset(matrices, 0, (size_t)joints * sizeof(JntMatrix));
    x1_xglMatrixUnit4s(matrices[0].elements);
    memset(&producer, 0, sizeof(producer));
    x1_JNT_initProducer(&producer);
    x1_JNT_addConsumer(&producer, 0, x1_JNT_computeMatrix, 0);
    x1_JNT_setFlags(0x8000);
    x1_JNT_animSetFlags(0x40000000);
    x1_JNT_setClipR(0.0f);
    x1_JNT_setModel(0, skeleton);
    x1_JNT_setFCurve(idle, 0x1ff);
    x1_JNT_setMatrix(matrices);
    x1_JNT_setCurve(0, 0);
    x1_JNT_startProduction(idle->first_frame * FRAME_TIME, &producer, 0);
    /* The actor draw: the joint matrices into the model's skin matrices. */
    x1_JNT_setFlags(0x8000);
    x1_JNT_setModel(body_model, skeleton);
    x1_JNT_setMatrix(matrices);
    x1_JNT_setModelMatrix();
    (void)work;

    /* The head: the body's joint with the face's first constant matrix. */
    for (j = 0; j < body_model->sampleCount; j++) {
        double difference = 0.0;

        for (k = 0; k < 16; k++)
            difference += fabs((double)joint_constant(body_model, j)[k] - joint_constant(face_model, 0)[k]);
        if (difference < best_difference) {
            best_difference = difference;
            best = j;
        }
    }
    printf("pose: %d joints from the first frame of the idle motion, the face follows body skin joint %d (constant "
           "matrices differ by %.3g)\n",
           joints, best, best_difference);
    CHECK(best >= 0 && best_difference < 1e-3);
    if (best < 0)
        return -1;
    for (k = 0; k < face_model->sampleCount; k++)
        memcpy(skin_matrix(face_model, k), skin_matrix(body_model, best), 16 * sizeof(float));
    return 0;
}

/* ---- The test ---- */
static int run_ok;

void x1_ControlEntry(void *argument) {
    FpkFcvPack *motion;
    const unsigned char *id;
    float entrance[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float eye[3];
    float target[3];
    int drawn_map;
    float clip[4];

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep(); /* the render and studio threads initialise on their first turn */
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u | CLEAR_RGB);
    x1_GameResourceInit(0, AREA);
    x1_nmlModelInit();

    /* The files, through the resource system: it registers the twins. */
    map = x1_RES_loadFile(RES_LOAD_ANY_BLOCK, RES_TYPE_MAP, MAP_VOK03, 0);
    body = x1_RES_loadFile(RES_LOAD_ANY_BLOCK, RES_TYPE_MODEL, KOSMOS_ID, 0);
    face = x1_RES_loadFile(RES_LOAD_ANY_BLOCK, RES_TYPE_MODEL, FACE_ID + KOSMOS_ID, 0);
    motion = x1_RES_loadFile(RES_LOAD_ANY_BLOCK, RES_TYPE_MOTION, (1 << 24) + KOSMOS_ID, 0);
    CHECK(map && map->lex_file && map->texture_file && map->id_file);
    CHECK(body && body->first_file && body->second_file && body->third_file);
    CHECK(face && face->first_file);
    CHECK(motion != 0);
    if (!map || !map->lex_file || !body || !body->first_file || !face || !face->first_file || !motion) {
        zrt_coop_request_exit(0);
        return;
    }
    printf("map \"%.16s\", body \"%.16s\", face \"%.16s\"\n", (const char *)map->lex_file + 0x10,
           (const char *)body->first_file + 0x10, (const char *)face->first_file + 0x10);
    CHECK(strncmp((const char *)map->lex_file + 0x11, "MC_VOK03", 8) == 0);
    CHECK(x1_nml_twin_get(map->lex_file) != 0);
    CHECK(x1_nml_twin_get(map->texture_file) != 0);
    CHECK(x1_nml_twin_get(body->first_file) != 0);
    CHECK(x1_nml_twin_get(body->second_file) != 0);
    CHECK(x1_nml_twin_get(face->first_file) != 0);
    printf("twins registered: %d\n", x1_nml_twin_file_count());
    {
        ZrModelInfo info;
        const NmlModel *models[3] = {map->lex_file, body->first_file, face->first_file};
        int m;

        for (m = 0; m < 3; m++) {
            ZrModel *twin = x1_nml_twin_get(models[m]);

            if (twin) {
                zr_model_info(twin, &info);
                CHECK_INT(info.block_count, models[m]->blockCount);
            }
        }
    }

    /* The map as MapReset installs it: no last entries yet and its culling volumes. */
    x1_nmlModelSetMapLastInit();
    x1_xglCullingMapSet(map->lex_file);

    /* The first entrance of the map's .id file: x, y, z and a yaw. */
    id = map->id_file;
    if (id[3] >= 2) {
        unsigned int groups;
        unsigned int locators;

        memcpy(&groups, id + 0x0C, 4);
        memcpy(&locators, id + groups + 8 + 4, 4);
        memcpy(entrance, id + locators, sizeof(entrance));
    }
    printf("entrance 0 at (%.2f, %.2f, %.2f), yaw %.2f\n", entrance[0], entrance[1], entrance[2], entrance[3]);
    placement(character_place, entrance[3], entrance);

    /* The camera of studio 0: in front of character 2 (its model faces +z), aimed at its chest. */
    camera = x1_xglStudioSelectGetActiveCamera(0);
    CHECK(camera != 0);
    if (!camera) {
        zrt_coop_request_exit(0);
        return;
    }
    target[0] = entrance[0];
    target[1] = entrance[1] + 1.1f;
    target[2] = entrance[2];
    eye[0] = entrance[0] + character_place[2][0] * 3.6f;
    eye[1] = entrance[1] + 1.5f;
    eye[2] = entrance[2] + character_place[2][2] * 3.6f;
    camera_aim(eye, target);
    project(target, clip);
    printf("camera at (%.2f, %.2f, %.2f) turned (%.3f, %.3f), the target at (%.3f, %.3f) of the picture\n", eye[0],
           eye[1], eye[2], camera->rotation.vector.x, camera->rotation.vector.y, clip[0] / clip[3], clip[1] / clip[3]);

    CHECK(pose_character(motion) == 0);

    /* The map alone. Two frames: the first creates the images. */
    run_frame(0);
    run_frame(0);
    check_items("map", 1);
    drawn_map = drawn_pixels(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT);
    printf("map: %d of %d pixels drawn\n", drawn_map, ZR_GAME_WIDTH * ZR_GAME_HEIGHT);
    CHECK(drawn_map > ZR_GAME_WIDTH * ZR_GAME_HEIGHT / 4);
    write_picture("map.png");
    memcpy(map_pixels, pixels, sizeof(map_pixels));

    /* Character 2 in front of the map. */
    run_frame(1);
    check_items("map and character", 3);
    printf("map and character: %d pixels drawn\n", drawn_pixels(0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT));
    write_picture("map_character.png");
    {
        int inside;
        int outside;

        /* She stands in the middle of the picture and changes nothing else of it. */
        changed_pixels(ZR_GAME_WIDTH / 2 - 80, ZR_GAME_HEIGHT / 2 - 160, ZR_GAME_WIDTH / 2 + 80,
                       ZR_GAME_HEIGHT / 2 + 200, &inside, &outside);
        printf("map and character: %d pixels changed around the middle, %d elsewhere\n", inside, outside);
        CHECK(inside > 5000);
        CHECK(outside < 200);
    }
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);

    /* The keys of the map and the character, owned by actor slot 2, do not change when another
     * character (slot 5) is entered before them, which moves their entry numbers, whether it is
     * culled (far behind the camera) or drawn, nor when it leaves again. */
    {
        Matrix4 kept_place;
        int alone;
        int with_other;
        int i;
        int found;
        ZrSceneStats stats;

        memcpy(kept_place, character_place, sizeof(kept_place));
        x1_key_born(X1_KEY_ACTOR, 2);
        x1_key_born(X1_KEY_ACTOR, 5);
        X1_KEY_OWNER(X1_KEY_MAP, 0);
        enter_map();
        X1_KEY_OWNER(X1_KEY_ACTOR, 2);
        enter_character();
        X1_KEY_OWNER_END();
        x1_xglSleep();
        alone = last_keys(keys_alone, ZR_SCENE_RECORD_LIMIT);
        CHECK(alone > 0);
        for (int other_visible = 0; other_visible < 2; other_visible++) {
            /* The other character: behind the camera, or beside the first one. */
            character_place[3][0] =
                kept_place[3][0] + (other_visible ? kept_place[0][0] * 0.8f : kept_place[2][0] * 60.0f);
            character_place[3][2] =
                kept_place[3][2] + (other_visible ? kept_place[0][2] * 0.8f : kept_place[2][2] * 60.0f);
            X1_KEY_OWNER(X1_KEY_ACTOR, 5);
            enter_character();
            memcpy(character_place, kept_place, sizeof(kept_place));
            X1_KEY_OWNER(X1_KEY_MAP, 0);
            enter_map();
            X1_KEY_OWNER(X1_KEY_ACTOR, 2);
            enter_character();
            X1_KEY_OWNER_END();
            x1_xglSleep();
            with_other = last_keys(keys_with_other, ZR_SCENE_RECORD_LIMIT);
            zr_scene_last_stats(&stats);
            printf("keys: %d items alone, %d with the other character %s (%u models culled)\n", alone, with_other,
                   other_visible ? "beside her" : "behind the camera", stats.models_culled_by_caller);
            if (other_visible)
                CHECK(with_other > alone);
            else
                CHECK(stats.models_culled_by_caller >= 1);
            found = 0;
            for (i = 0; i < alone; i++)
                found += bsearch(&keys_alone[i], keys_with_other, (size_t)with_other, sizeof(keys_with_other[0]),
                                 key_pass_order) != 0;
            CHECK_INT(found, alone);
        }
        /* The other leaves: the same keys as before it came. */
        X1_KEY_OWNER(X1_KEY_MAP, 0);
        enter_map();
        X1_KEY_OWNER(X1_KEY_ACTOR, 2);
        enter_character();
        X1_KEY_OWNER_END();
        x1_xglSleep();
        with_other = last_keys(keys_with_other, ZR_SCENE_RECORD_LIMIT);
        CHECK_INT(with_other, alone);
        CHECK(memcmp(keys_alone, keys_with_other, (size_t)alone * sizeof(keys_alone[0])) == 0);
        /* A new actor in slot 2 is another object: its keys differ. */
        x1_key_born(X1_KEY_ACTOR, 2);
        X1_KEY_OWNER(X1_KEY_ACTOR, 2);
        enter_character();
        X1_KEY_OWNER_END();
        x1_xglSleep();
        with_other = last_keys(keys_with_other, ZR_SCENE_RECORD_LIMIT);
        found = 0;
        for (i = 0; i < with_other; i++)
            found +=
                bsearch(&keys_with_other[i], keys_alone, (size_t)alone, sizeof(keys_alone[0]), key_pass_order) != 0;
        CHECK(with_other > 0);
        CHECK_INT(found, 0);
    }

    run_ok = 1;
    x1_GameResourceInit(0, AREA);
    x1_resource_mem_close();
    CHECK_INT(x1_nml_twin_file_count(), 0);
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

    /* The battle overlay is resident during field play: the map loader calls into it. */
    x1_overlay_init();
    x1_overlay_load(1);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("%d checks, %d failures\n", checks, failures);
    if (!run_ok)
        return 1;
    return failures ? 1 : 0;
}
