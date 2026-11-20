/* Stand-ins for the functions of the boot path whose files are not ported yet.
 *
 * Each is weak, so the real function takes its place the moment its file joins the build, and
 * each starts with ZDBG_STAND_IN, which counts its calls for the report of an automated run
 * (zohar/zdbg_stand_in.h). An integration that ports a file removes its group from here. */
#include "x2_port.h"

#include "main/xgl_thread.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
#include "main/game_data.h"
#include "main/menu_scene.h"
#include "main/nml_model_set.h"
#include "main/save_screen.h"
#include "main/sound_driver.h"
#include "main/xenoActor.h"
#include "x2_models.h"
#include "zohar/zlog.h"
#include "main/xgl_hdd.h"
#include "main/ysegf.h"
#include "ov02/title_hdd_install.h"
#include "main/xgl_mc_request.h"
#include "zohar/zdbg_stand_in.h"

#define X2_PENDING __attribute__((weak))

/* ---- main/xgl_light.c: the lights of the studio ---- */
X2_PENDING void x2_xglStudioLightReset(void *light) {
    ZDBG_STAND_IN();
    (void)light;
}

/* ---- main/nml_model_set.c: the model library's frame ---- */
X2_PENDING void x2_nmlModelConstruct(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_nmlModelFlushClear(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_xglRenderFrameBeginFlushEIrq(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_xglRenderFrameEndFlushEIrq(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_pxyBeginFrame(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_pxyFlush(void) {
    ZDBG_STAND_IN();
}

/* ---- main/sef.c, main/gifState.c: effects and screen effects ---- */
X2_PENDING void x2_sefDrawEffect(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_gifStateUpdateDrawHook(void) {
    ZDBG_STAND_IN();
}

/* ---- main/xgl_menu.c ---- */
X2_PENDING void x2_xglMenuInitial(void) {
    ZDBG_STAND_IN();
}

/* ---- main/movie_player.c ---- */
X2_PENDING void x2_moviePlayerLibraryInit(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_xglMovieInit(void) {
    ZDBG_STAND_IN();
}

/* ---- main/sound_driver.c, main/se_bank_load.c ---- */
X2_PENDING void x2_soundDriverInit(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_soundApplySettings(void) {
    ZDBG_STAND_IN();
}
X2_PENDING int x2_seBankLoad(int slot, const char *name, int bank_address) {
    ZDBG_STAND_IN();
    (void)slot;
    (void)name;
    (void)bank_address;
    return 0;
}

/* ---- main/xgl_mc.c, main/xgl_mc_request.c ----
 * The port keeps saves in slots of its own, so a card is always there with room on it: both
 * ports report a ready card, plenty of free space and no save yet. */
X2_PENDING void x2_xglMcInitial(void) {
    ZDBG_STAND_IN();
}
X2_PENDING int x2_xglMcMain(void) {
    ZDBG_STAND_IN();
    return (1 << 16) | 1;
}
X2_PENDING int x2_xglMcRequest(int port, int command, McRequestParam *param, int *result) {
    ZDBG_STAND_IN();
    (void)port;
    (void)param;
    if (result != 0)
        *result = command == 1 ? 8000 : 0;
    return 0;
}
X2_PENDING void x2_seVoiceStartDefault(int voice) {
    ZDBG_STAND_IN();
    (void)voice;
}

/* ---- main/game_data.c: the play session ---- */
X2_PENDING void x2_Game(void) {
    ZDBG_STAND_IN();
}

/* ---- main/xenoActor.c: the actors of a scene ----
 * Until the actors are ported the callers fill one actor that nothing draws. */
X2_PENDING struct XenoActor *x2_XenoActorAlloc(void) {
    static struct XenoActor actor;

    ZDBG_STAND_IN();
    memset(&actor, 0, sizeof(actor));
    return &actor;
}
X2_PENDING int x2_XenoActorAllocMatrices(struct XenoActor *actor) {
    ZDBG_STAND_IN();
    /* Until the actors are ported: the twins of the actor's two files are looked for, so
     * that a run shows in its log whether the render pack has them. */
    if (x2_model_twin(actor->rsrc[XAct_Rsrc_MDL]) != 0 && x2_texture_set_twin(actor->rsrc[XAct_Rsrc_TEX], 0) != 0)
        zlog_write(zlog_channel("x2.models"), ZLOG_INFO, "twins found for the model '%.32s'",
                   (const char *)actor->rsrc[XAct_Rsrc_MDL] + 0x10);
    return 0;
}
X2_PENDING void x2_XenoActorSetMode(struct XenoActor *actor, int mode) {
    ZDBG_STAND_IN();
    (void)actor;
    (void)mode;
}
X2_PENDING void x2_XenoActorPoolInitDefault(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_XenoActorDoit(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_XenoActorDisp(void) {
    ZDBG_STAND_IN();
}

/* ---- main/nml_model_set.c: the settings of the model library that a scene makes ---- */
X2_PENDING void x2_pxySetDefaultLight(XglLightSet *light) {
    ZDBG_STAND_IN();
    (void)light;
}
X2_PENDING void x2_nmlModelSetGlobalFogCol(Vector4 *value) {
    ZDBG_STAND_IN();
    (void)value;
}
X2_PENDING void x2_nmlModelSetGlobalFogDist(float fogNear, float fogFar, float fogMin, float fogMax) {
    ZDBG_STAND_IN();
    (void)fogNear;
    (void)fogFar;
    (void)fogMin;
    (void)fogMax;
}
X2_PENDING void x2_pxyRequestOverlayPass(void) {
    ZDBG_STAND_IN();
}

/* ---- main/sound_driver.c: the music slots ---- */
X2_PENDING void x2_soundSlotStartFile(int index, const char *fileKey) {
    ZDBG_STAND_IN();
    (void)index;
    (void)fileKey;
}
X2_PENDING void x2_soundSlotStop(int index) {
    ZDBG_STAND_IN();
    (void)index;
}
X2_PENDING int x2_soundSlotsRestart(void) {
    ZDBG_STAND_IN();
    return 0;
}
X2_PENDING int x2_soundSlotSetVolume(int index, int level, int extra) {
    ZDBG_STAND_IN();
    (void)index;
    (void)level;
    (void)extra;
    return 0;
}

/* ---- main/xgl_hdd.c, ov02/title_hdd_install.c: the hard disk ----
 * There is none: the mount reports that, and no save is found on it. */
X2_PENDING int x2_xglHddMount(void) {
    ZDBG_STAND_IN();
    return -1;
}
X2_PENDING int x2_xglHddMcExist(struct HddExistRequest *request) {
    ZDBG_STAND_IN();
    (void)request;
    return 0;
}
X2_PENDING void x2_TitleHddInstall(int command) {
    ZDBG_STAND_IN();
    (void)command;
}

/* ---- main/save_screen.c: the configuration screen and the load screen ---- */
X2_PENDING void x2_configScreenRun(void) {
    ZDBG_STAND_IN();
}
X2_PENDING int x2_MenuFileMain(int entryMode) {
    ZDBG_STAND_IN();
    (void)entryMode;
    return 0;
}

/* ---- What the start of a play session resets (ov02/title_game_init.c) ---- */
X2_PENDING void x2_menuSceneReset(void) {
    ZDBG_STAND_IN();
}
X2_PENDING void x2_yg2PathResetAll(void) {
    ZDBG_STAND_IN();
}

/* ---- Objects of files that are not ported yet ---- */
X2_PENDING GameWork x2_gameWork;         /* main/game_data.c */
X2_PENDING struct x2_SaveData x2_SaveData; /* main/xgl_mc_request.c */
X2_PENDING int x2_msgBalance;            /* main/msg_window_bind.c */
X2_PENDING int x2_padDebugSector;        /* main/uwamono_event_check.c */
X2_PENDING int x2_padDebugCount;
