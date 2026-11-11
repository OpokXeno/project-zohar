/* The actors' shadows (main/act_3.c) and the model library's Gnosis and stealth filters
 * (main/nml_filter_set.c), drawn by the model library's flush on a graphics device.
 *
 * The scene of test_x1_nml_flush: the field map MC_VOK03 and KOS-MOS with her face model,
 * loaded through the game's resource system and entered as the map and actor draws enter
 * them, flushed into captured frames by the render thread's step. Then:
 *   - for each shadow kind 1 to 4, the shadow pass of the field (ACT_DrawShadowBegin,
 *     ACT_DrawShadow for her actor, ACT_DrawShadowEnd) between her entry and the flush.
 *     The floor under her must get darker inside the shadow's footprint and stay as it
 *     was elsewhere, and no pixel may get brighter
 *   - her body entered as ACT_filterStealth and ACT_filterGuno enter an actor, against the
 *     same entry without the filter: the picture may change only inside her silhouette
 * The frames are written to /tmp/claude-1000/shadow-check/ as PNG files for a look.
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
#include "main/act_1.h"
#include "main/act_3.h"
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

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#ifndef RENDER_PACK
#define RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#endif
#define PICTURE_FOLDER "/tmp/claude-1000/shadow-check"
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
    mkdir("/tmp/claude-1000", 0755);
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

/* What the body's entry adds to the plain actor draw. */
enum {
    BODY_PLAIN = 0,
    BODY_TRANSLUCENT = 1, /* the settings of the filter callbacks without the filter */
    BODY_STEALTH = 2,     /* ACT_filterStealth */
    BODY_GNOSIS = 3,      /* ACT_filterGuno */
    BODY_DROP_CIRCLE = 4, /* a texture-map shadow of kind 9 (nmlModelSetTexMap mode 0x30000) */
    BODY_DROP = 5,        /* a texture-map drop shadow (mode 0x10001, map units of kind 7) */
    BODY_PROJECTED_MAP = 6,  /* actor shadow kind 5: her silhouette projected onto the map (mode 1) */
    BODY_PROJECTED_ALL = 7,  /* kind 6: onto the map and the other models (mode 3) */
    BODY_PROJECTED_CIRCLE = 8 /* kind 8: the circle texture projected onto the map (mode 0x20001) */
};
#define FILTER_ALPHA 96.0f
#define FILTER_AMPLITUDE 48.0f
#define FILTER_TRANSPARENCY 0.7f

/* The actor draw of main/act_2.c for the body and then for the face, its child. */
static void enter_character(int body_mode) {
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
    /* The entrance lies 0.02 below the floor of the map's mesh, the actor update would put
     * her on it. The actor draw's switch "shadow height 0" (drawEnv flag 0x40) puts the
     * shadow at the floor's height. */
    if (body_mode == BODY_DROP_CIRCLE) {
        x1_nmlModelSetTexMap(0x30000, 80, 1.0f);
        x1_nmlModelSetShadowHeight(0.0f);
    }
    if (body_mode == BODY_DROP) {
        x1_nmlModelSetTexMap(0x10001, 80, 1.0f);
        x1_nmlModelSetShadowHeight(0.0f);
    }
    /* The modes main/act_2.c gives for the shadow kinds 5, 6 and 8. */
    if (body_mode == BODY_PROJECTED_MAP)
        x1_nmlModelSetTexMap(1, 80, 1.0f);
    if (body_mode == BODY_PROJECTED_ALL)
        x1_nmlModelSetTexMap(3, 80, 1.0f);
    if (body_mode == BODY_PROJECTED_CIRCLE)
        x1_nmlModelSetTexMap(0x20001, 80, 1.0f);
    if (body_mode >= BODY_TRANSLUCENT && body_mode <= BODY_GNOSIS) {
        /* main/near_dir.c's ACT_filterStealth and ACT_filterGuno. */
        x1_nmlModelSetToumei(1);
        x1_nmlModelSetZwrite(1);
        x1_nmlModelSetStencil(1);
        if (body_mode == BODY_STEALTH)
            x1_nmlModelSetFilter(2, FILTER_ALPHA, FILTER_AMPLITUDE);
        if (body_mode == BODY_GNOSIS)
            x1_nmlModelSetFilter(1, FILTER_ALPHA, FILTER_AMPLITUDE);
        x1_nmlModelSetTransparency(FILTER_TRANSPARENCY);
        x1_nmlModelSetReflTransparency(1.0f);
    }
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

/* ---- The actor whose shadow is drawn ---- */
static Actor actor;
static JntMatrix *joint_matrices;
static int joint_count;

/* GameDrawShadow of main/game.c for one actor. */
static void draw_shadows(void) {
    x1_ACT_DrawShadowBegin();
    x1_ACT_DrawShadow(&actor);
    x1_ACT_DrawShadowEnd();
}

/* One frame: the entries, the shadow pass when shadow_kind is not negative, then a turn of
 * the system threads, whose render step flushes the library into the frame and hands the
 * frame over. */
static void run_frame(int with_character, int body_mode, int shadow_kind) {
    enter_map();
    if (with_character)
        enter_character(body_mode);
    if (shadow_kind >= 0) {
        actor.shadow_kind = (u8)shadow_kind;
        draw_shadows();
    }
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

/* The first frame of the idle motion: the joint matrices (kept for the actor's shadow)
 * and the skin matrices of the body, which the face follows at the head. */
static int pose_character(FpkFcvPack *motion) {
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
    x1_JNT_setFlags(0x8000);
    x1_JNT_setModel(body_model, skeleton);
    x1_JNT_setMatrix(matrices);
    x1_JNT_setModelMatrix();

    for (j = 0; j < body_model->sampleCount; j++) {
        double difference = 0.0;

        for (k = 0; k < 16; k++)
            difference += fabs((double)joint_constant(body_model, j)[k] - joint_constant(face_model, 0)[k]);
        if (difference < best_difference) {
            best_difference = difference;
            best = j;
        }
    }
    printf("pose: %d joints from the first frame of the idle motion, the face follows body skin joint %d\n", joints,
           best);
    CHECK(best >= 0 && best_difference < 1e-3);
    if (best < 0)
        return -1;
    for (k = 0; k < face_model->sampleCount; k++)
        memcpy(skin_matrix(face_model, k), skin_matrix(body_model, best), 16 * sizeof(float));
    joint_matrices = matrices;
    joint_count = joints;
    return 0;
}

/* ---- The pictures compared ---- */
static unsigned char character_pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
static unsigned char silhouette[ZR_GAME_WIDTH * ZR_GAME_HEIGHT];

static int pixel_sum(const unsigned char *p) {
    return p[0] + p[1] + p[2];
}

/* The screen point of a world point through the camera: x and y in pixels. */
static int screen_point(const float point[3], float out[2]) {
    float clip[4];

    project(point, clip);
    if (clip[3] <= 0.0f)
        return -1;
    out[0] = (clip[0] / clip[3] * camera->screenScale.x + camera->screenOffset.x) - (2048.0f - ZR_GAME_WIDTH / 2);
    out[1] = (clip[1] / clip[3] * camera->screenScale.y + camera->screenOffset.y) - (2048.0f - ZR_GAME_HEIGHT / 2);
    return 0;
}

/* The footprint of a shadow: a rectangle of the picture around the ground under her (a
 * circle of the given radius), widened by the joints of the body flattened along the light
 * onto the ground for a shadow volume. */
static void footprint(float radius, int with_body, int box[4]) {
    float ground = actor.position.y;
    const float *light = &actor.shadow_offset.x;
    float minimum[2] = {1e9f, 1e9f};
    float maximum[2] = {-1e9f, -1e9f};
    int step;
    int j;

    for (step = 0; step < 16; step++) {
        float angle = (float)step * 3.14159265f / 8.0f;
        float point[3] = {actor.position.x + radius * cosf(angle), ground, actor.position.z + radius * sinf(angle)};
        float at[2];

        if (screen_point(point, at) == 0) {
            minimum[0] = fminf(minimum[0], at[0]);
            minimum[1] = fminf(minimum[1], at[1]);
            maximum[0] = fmaxf(maximum[0], at[0]);
            maximum[1] = fmaxf(maximum[1], at[1]);
        }
    }
    if (with_body) {
        for (j = 1; j < joint_count; j++) {
            const float *row = joint_matrices[j].elements[3];
            float world[3];
            float point[3];
            float at[2];
            int k;

            for (k = 0; k < 3; k++)
                world[k] = row[0] * character_place[0][k] + row[1] * character_place[1][k] +
                           row[2] * character_place[2][k] + character_place[3][k];
            /* The flatten matrix of DrawDropShadow, onto the plane 0.5 below the ground. */
            point[0] = world[0] + light[0] * ((ground - 0.5f) - world[1]);
            point[1] = ground;
            point[2] = world[2] + light[2] * ((ground - 0.5f) - world[1]);
            if (screen_point(point, at) == 0) {
                minimum[0] = fminf(minimum[0], at[0]);
                minimum[1] = fminf(minimum[1], at[1]);
                maximum[0] = fmaxf(maximum[0], at[0]);
                maximum[1] = fmaxf(maximum[1], at[1]);
            }
        }
    }
    box[0] = (int)minimum[0] - 12;
    box[1] = (int)minimum[1] - 12;
    box[2] = (int)maximum[0] + 12;
    box[3] = (int)maximum[1] + 12;
}

/* A shadow frame against the frame without the shadow pass: pixels darker inside the
 * footprint, darker or brighter outside it, darker on her own silhouette. */
static void compare_shadow(const char *name, const int box[4], int *darker_inside, int *changed_outside,
                           int *brighter, int *on_her) {
    int x;
    int y;

    *darker_inside = *changed_outside = *brighter = *on_her = 0;
    for (y = 0; y < ZR_GAME_HEIGHT; y++) {
        for (x = 0; x < ZR_GAME_WIDTH; x++) {
            int at = y * ZR_GAME_WIDTH + x;
            int difference = pixel_sum(&pixels[at * 4]) - pixel_sum(&character_pixels[at * 4]);
            int inside = x >= box[0] && x < box[2] && y >= box[1] && y < box[3];

            if (difference > 6)
                (*brighter)++;
            if (difference < -6 || difference > 6) {
                if (silhouette[at])
                    (*on_her)++;
                else if (inside)
                    (*darker_inside) += difference < -6;
                else
                    (*changed_outside)++;
            }
        }
    }
    printf("%s: footprint (%d, %d)-(%d, %d): %d floor pixels darker inside it, %d changed outside it, %d brighter, "
           "%d changed on her\n",
           name, box[0], box[1], box[2], box[3], *darker_inside, *changed_outside, *brighter, *on_her);
}

/* A filter frame against the same entry without the filter: changed pixels inside her
 * silhouette (grown by margin pixels) and outside it. */
static void compare_filter(const char *name, const unsigned char *reference, int margin, int *inside, int *outside) {
    int x;
    int y;

    *inside = *outside = 0;
    for (y = 0; y < ZR_GAME_HEIGHT; y++) {
        for (x = 0; x < ZR_GAME_WIDTH; x++) {
            int at = y * ZR_GAME_WIDTH + x;
            const unsigned char *a = &pixels[at * 4];
            const unsigned char *b = &reference[at * 4];
            int changed = abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]) > 6;
            int near = 0;
            int dy;
            int dx;

            if (!changed)
                continue;
            for (dy = -margin; dy <= margin && !near; dy++) {
                for (dx = -margin; dx <= margin && !near; dx++) {
                    int sx = x + dx;
                    int sy = y + dy;

                    if (sx >= 0 && sy >= 0 && sx < ZR_GAME_WIDTH && sy < ZR_GAME_HEIGHT &&
                        silhouette[sy * ZR_GAME_WIDTH + sx])
                        near = 1;
                }
            }
            if (near)
                (*inside)++;
            else
                (*outside)++;
        }
    }
    printf("%s: %d pixels changed inside her silhouette, %d outside it\n", name, *inside, *outside);
}

/* ---- The test ---- */
static int run_ok;

void x1_ControlEntry(void *argument) {
    FpkFcvPack *motion;
    const unsigned char *id;
    float entrance[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    float eye[3];
    float target[3];
    static unsigned char translucent_pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
    int silhouette_count = 0;
    int i;
    int kind;

    (void)argument;
    zrt_float_mode_enter();
    x1_xglSleep();
    x1_xglRenderDispOn();
    x1_xglRenderClearFrame();
    x1_xglRenderClearColor(0x80000000u | CLEAR_RGB);
    x1_GameResourceInit(0, AREA);
    x1_nmlModelInit();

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
    x1_nmlModelSetMapLastInit();
    x1_xglCullingMapSet(map->lex_file);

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

    /* The camera: in front of her and higher than in test_x1_nml_flush, so that the floor
     * around her feet is in the picture. */
    camera = x1_xglStudioSelectGetActiveCamera(0);
    CHECK(camera != 0);
    if (!camera) {
        zrt_coop_request_exit(0);
        return;
    }
    target[0] = entrance[0];
    target[1] = entrance[1] + 0.6f;
    target[2] = entrance[2];
    eye[0] = entrance[0] + character_place[2][0] * 3.6f;
    eye[1] = entrance[1] + 2.6f;
    eye[2] = entrance[2] + character_place[2][2] * 3.6f;
    camera_aim(eye, target);

    CHECK(pose_character(motion) == 0);
    if (!joint_matrices) {
        zrt_coop_request_exit(0);
        return;
    }

    /* Her actor as ACT_init and the actor update leave it: the root matrix is her placement. */
    memset(&actor, 0, sizeof(actor));
    actor.position.x = entrance[0];
    actor.position.y = entrance[1];
    actor.position.z = entrance[2];
    actor.position.w = 1.0f;
    actor.rotation.y = entrance[3];
    actor.inUseId = KOSMOS_ID;
    actor.translate_y = GROUND_HEIGHT_NONE;
    actor.body_radius = 0.35f;
    actor.jointMatrices = joint_matrices;
    memcpy(joint_matrices[0].elements, character_place, sizeof(Matrix4));
    for (i = 0; i < 3; i++)
        joint_matrices[0].elements[i][3] = 1.0f;
    actor.shadow_offset = x1_xglStudioGetLight2()->lights[0].direction;
    printf("light direction (%.3f, %.3f, %.3f), %d joints\n", actor.shadow_offset.x, actor.shadow_offset.y,
           actor.shadow_offset.z, joint_count);

    /* The map alone, then with her: two frames each, the first creates the images. */
    run_frame(0, BODY_PLAIN, -1);
    run_frame(0, BODY_PLAIN, -1);
    memcpy(map_pixels, pixels, sizeof(map_pixels));
    write_picture("map.png");
    run_frame(1, BODY_PLAIN, -1);
    run_frame(1, BODY_PLAIN, -1);
    memcpy(character_pixels, pixels, sizeof(character_pixels));
    write_picture("character.png");
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        const unsigned char *a = &character_pixels[i * 4];
        const unsigned char *b = &map_pixels[i * 4];

        silhouette[i] = abs(a[0] - b[0]) + abs(a[1] - b[1]) + abs(a[2] - b[2]) > 6;
        silhouette_count += silhouette[i];
    }
    printf("her silhouette: %d pixels\n", silhouette_count);
    CHECK(silhouette_count > 5000);

    /* The shadow kinds, each against the frame without the shadow pass. */
    for (kind = 1; kind <= 4; kind++) {
        static const int sizes[5] = {0, 80, 80, 80, 16};
        static const char *names[5] = {"", "kind 1 circle", "kind 2 zelda", "kind 3 drop circle",
                                       "kind 4 drop shadow"};
        char file[64];
        int box[4];
        int darker;
        int outside;
        int brighter;
        int on_her;
        int strength;

        for (strength = 0; strength < (kind == 4 ? 2 : 1); strength++) {
            actor.shadowSize = (u8)(strength ? 80 : sizes[kind]);
            run_frame(1, BODY_PLAIN, kind);
            snprintf(file, sizeof(file), "shadow_kind%d%s.png", kind, strength ? "_size80" : "");
            write_picture(file);
            footprint(kind == 3 ? 0.35f * 1.5f : 0.6f, kind == 4, box);
            compare_shadow(names[kind], box, &darker, &outside, &brighter, &on_her);
            CHECK_INT(brighter, 0);
            CHECK(outside < 20);
            if (kind == 2) {
                /* Her feet stand on the ground, but the Zelda shadow takes its strength from the
                 * height of joints 30 and 20 above it. */
                continue;
            }
            CHECK(darker > 200);
        }
    }
    {
        /* Without the shadow pass nothing of it remains in the next frame. */
        int box[4] = {0, 0, 0, 0};
        int darker;
        int outside;
        int brighter;
        int on_her;

        run_frame(1, BODY_PLAIN, -1);
        compare_shadow("no shadow pass", box, &darker, &outside, &brighter, &on_her);
        CHECK_INT(outside + on_her, 0);
    }

    /* The model library's own shadows of an actor: the drop circle of kind 9 and the drop
     * shadow of the DROP family. */
    {
        int box[4];
        int darker;
        int outside;
        int brighter;
        int on_her;

        run_frame(1, BODY_DROP_CIRCLE, -1);
        run_frame(1, BODY_DROP_CIRCLE, -1);
        write_picture("texmap_drop_circle.png");
        footprint(0.8f, 0, box);
        compare_shadow("texture-map drop circle", box, &darker, &outside, &brighter, &on_her);
        CHECK_INT(brighter, 0);
        CHECK(outside < 20);
        CHECK(darker > 200);

        run_frame(1, BODY_DROP, -1);
        run_frame(1, BODY_DROP, -1);
        write_picture("texmap_drop.png");
        footprint(0.6f, 1, box);
        compare_shadow("texture-map drop shadow (not checked)", box, &darker, &outside, &brighter, &on_her);
    }

    /* The projected shadows of the kinds 5, 6 and 8: her silhouette drawn into the texture
     * area and projected along the light onto the floor, and the circle texture projected
     * straight down. Each darkens the floor around and behind her feet and nothing else. */
    {
        static const struct {
            int mode;
            const char *name;
            const char *file;
            float radius;
            int with_body;
        } projected[3] = {
            {BODY_PROJECTED_MAP, "kind 5 projected silhouette", "texmap_kind5.png", 0.6f, 1},
            {BODY_PROJECTED_ALL, "kind 6 projected silhouette", "texmap_kind6.png", 0.6f, 1},
            {BODY_PROJECTED_CIRCLE, "kind 8 projected circle", "texmap_kind8.png", 0.9f, 0},
        };
        int box[4];
        int darker;
        int outside;
        int brighter;
        int on_her;

        for (i = 0; i < 3; i++) {
            run_frame(1, projected[i].mode, -1);
            run_frame(1, projected[i].mode, -1);
            write_picture(projected[i].file);
            footprint(projected[i].radius, projected[i].with_body, box);
            compare_shadow(projected[i].name, box, &darker, &outside, &brighter, &on_her);
            CHECK_INT(brighter, 0);
            CHECK(outside < 20);
            CHECK(darker > 200);
        }
    }

    /* The filters, each against the same entry without the filter. */
    run_frame(1, BODY_TRANSLUCENT, -1);
    run_frame(1, BODY_TRANSLUCENT, -1);
    memcpy(translucent_pixels, pixels, sizeof(translucent_pixels));
    write_picture("translucent.png");
    {
        int inside;
        int outside;

        run_frame(1, BODY_STEALTH, -1);
        run_frame(1, BODY_STEALTH, -1);
        write_picture("stealth.png");
        compare_filter("stealth filter", translucent_pixels, 2, &inside, &outside);
        CHECK(inside > 500);
        CHECK(outside < 20);

        run_frame(1, BODY_GNOSIS, -1);
        run_frame(1, BODY_GNOSIS, -1);
        write_picture("gnosis.png");
        compare_filter("Gnosis filter", translucent_pixels, 2, &inside, &outside);
        CHECK(inside > 500);
        CHECK(outside < 20);
    }
    CHECK(zr_gpu_error_count(zr_context_gpu(context)) == 0);

    run_ok = 1;
    x1_GameResourceInit(0, AREA);
    x1_resource_mem_close();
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
