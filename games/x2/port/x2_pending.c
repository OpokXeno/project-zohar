/* Stand-ins for the functions of the boot path whose files are not ported yet.
 *
 * Each is weak, so the real function takes its place the moment its file joins the build, and
 * each starts with ZDBG_STAND_IN, which counts its calls for the report of an automated run
 * (zohar/zdbg_stand_in.h). An integration that ports a file removes its group from here. */
#include "x2_port.h"

#include "main/xgl_thread.h"
#include "main/control_entry.h"
#include "main/xgl_font.h"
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

/* ---- ov02/logo.c, ov02/title.c, main/game_data.c: the screens ---- */
/* The title's stand-in lasts one frame, so that the entry point's loop has a frame boundary. */
X2_PENDING unsigned int x2_Title(void) {
    ZDBG_STAND_IN();
    /* Until the title is ported: a line of the game's own font, to see that text draws. */
    x2_xglFontPrint(40, 200, -1, "Episode II: the title screen is not ported yet");
    x2_xglSleep();
    return TITLE_SELECT_NONE;
}
X2_PENDING void x2_Game(void) {
    ZDBG_STAND_IN();
}
