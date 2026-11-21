/* The tester's tools of the debug overlay, see x2_debug_tester.h. */
#include "x2_debug_tester.h"

#include "x2_battle_pilot.h"
#include "x2_battle_tools.h"
#include "x2_boot.h"
#include "x2_debug_actions.h"
#include "x2_debug_content.h"
#include "x2_sound_internal.h"
#include "main/game_camera.h"
#include "main/game_data.h"
#include "main/pt_member.h"
#include "main/res_get_path.h"
#include "main/save_screen.h"
#include "main/se_bank_load.h"
#include "main/sound_driver.h"
#include "main/xgl_cd.h"
#include "main/gr_screen.h"
#include "main/xgl_render.h"
#include "ov01/data_box.h"
#include "ov01/calc.h"

#include "zohar/za.h"
#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zstr.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define MEMBER_ID_LAST 10
#define LEVEL_MAX 99
#define POINTS_MAX 99999999
#define ITEM_CATEGORY_LAST 4
#define ITEM_ID_MAX 255
#define ITEM_COUNT_MAX 99
#define PLAY_HOURS_MAX 999
#define ENEMY_SET_MAX 32767
/* The bank slot of the audio probe actions, as the sound probe's default. */
#define SOUND_SLOT 3

extern int x2_seBankAddressTable[];

/* ---- Helpers ---- */

static void number_text(char *out, size_t size, int value) {
    snprintf(out, size, "%d", value);
}

static void result_text(char *result, size_t size, const char *key, const char *const *args, int count) {
    x2_debug_format(result, size, 1, key, args, count);
}

static const char *text(const char *key) {
    return zstr_get(key);
}

static void request(const char *format, ...) ZOHAR_PRINTF(1, 2);
static void request(const char *format, ...) {
    char line[128];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

/* ---- The party ---- */

static int run_party_add(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16];
    const char *args[1] = {id};
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (x2_ptFindRecord(values[0]) != 0) {
        result_text(result, size, "x2.debug.party_add.already", args, 1);
        return Z_OK;
    }
    x2_ptAddMember(values[0]);
    x2_ptRefresh();
    result_text(result, size, x2_ptFindRecord(values[0]) ? "x2.debug.party_add.done" : "x2.debug.party_add.full", args, 1);
    return Z_OK;
}

static int run_party_remove(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16];
    const char *args[1] = {id};
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (x2_ptFindRecord(values[0]) == 0) {
        result_text(result, size, "x2.debug.party_remove.absent", args, 1);
        return Z_OK;
    }
    x2_ptRemoveMember(values[0]);
    x2_ptRefresh();
    result_text(result, size, "x2.debug.party_remove.done", args, 1);
    return Z_OK;
}

static int run_leader(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16];
    const char *args[1] = {id};
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    x2_ptPlaceMember(values[0]);
    x2_debug_action_take_frame();
    result_text(result, size, "x2.debug.leader.done", args, 1);
    return Z_OK;
}

static int run_level(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16], level[16];
    const char *args[2] = {id, level};
    int reached;
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    reached = x2_battle_tools_raise_member(values[0], values[1]);
    number_text(level, sizeof(level), reached);
    if (reached < 0) {
        result_text(result, size, "x2.debug.level.none", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    result_text(result, size, "x2.debug.level.done", args, 2);
    return Z_OK;
}

static int run_points(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char id[16], exp[16], skill[16], klass[16];
    const char *args[4] = {id, exp, skill, klass};
    const PartyMember *member = x2_ptFindRecord(values[0]);
    (void)user;
    (void)texts;

    number_text(id, sizeof(id), values[0]);
    if (member == 0 || member->limits == 0) {
        result_text(result, size, "x2.debug.points.absent", args, 1);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (values[1] >= 0)
        member->limits->total_exp = values[1];
    if (values[2] >= 0)
        member->limits->skillPoints = values[2];
    if (values[3] >= 0)
        member->limits->classPoints = values[3];
    number_text(exp, sizeof(exp), member->limits->total_exp);
    number_text(skill, sizeof(skill), member->limits->skillPoints);
    number_text(klass, sizeof(klass), member->limits->classPoints);
    result_text(result, size, "x2.debug.points.done", args, 4);
    return Z_OK;
}

/* ---- Items ---- */

static int run_item(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char category[16], id[16], before[16], after[16];
    const char *args[4] = {category, id, before, after};
    int have, want;
    (void)user;
    (void)texts;

    number_text(category, sizeof(category), values[0]);
    number_text(id, sizeof(id), values[1]);
    have = x2_dataBoxChk(values[0], values[1]);
    number_text(before, sizeof(before), have);
    want = values[2];
    /* The data box's own calls move one at a time and keep the cap of the original. */
    while (have < want && x2_dataBoxInc(values[0], values[1]) != 0)
        have++;
    while (have > want && x2_dataBoxDec(values[0], values[1]) != 0)
        have--;
    number_text(after, sizeof(after), x2_dataBoxChk(values[0], values[1]));
    result_text(result, size, "x2.debug.item.done", args, 4);
    return Z_OK;
}

/* ---- Play time, save and load ---- */

static int run_play_time(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char hours[16], minutes[16], seconds[16];
    const char *args[3] = {hours, minutes, seconds};
    XglClock now;
    (void)user;
    (void)texts;

    if (x2_ptState.progress == 0) {
        result_text(result, size, "x2.debug.play_time.none", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    /* The menus show the clock now less this stored time: the stored time is now less the wanted time. */
    x2_xglClockRead(&now);
    x2_ptState.progress->playTime =
        x2_xglClockDayTime2UInt(&now) - (unsigned int)(values[0] * 3600 + values[1] * 60 + values[2]);
    number_text(hours, sizeof(hours), values[0]);
    number_text(minutes, sizeof(minutes), values[1]);
    number_text(seconds, sizeof(seconds), values[2]);
    result_text(result, size, "x2.debug.play_time.done", args, 3);
    return Z_OK;
}

/* What the field does when Circle is pressed on a save point (game_data.c): the screen runs until the
 * person leaves it, saved or not. */
static int run_save(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    /* The screen refuses to open while a fade runs (a save point is not used then either). */
    if (x2_sRender.fade_update_callback != 0) {
        result_text(result, size, "x2.debug.save.fading", 0, 0);
        return Z_ERROR_BUSY;
    }
    x2_resResetScriptState();
    x2_GameCameraStateSave();
    x2_soundSetMuted(1);
    x2_MenuFileMain(0);
    x2_soundSetMuted(0);
    x2_GameCameraStateRestore();
    x2_debug_action_take_frame();
    result_text(result, size, "x2.debug.save.closed", 0, 0);
    return Z_OK;
}

/* The title's Continue: the load screen; a save that was loaded takes the party to its place at the
 * stored position. */
static int run_load(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    int loaded;
    (void)user;
    (void)values;
    (void)texts;
    if (x2_sRender.fade_update_callback != 0) {
        result_text(result, size, "x2.debug.save.fading", 0, 0);
        return Z_ERROR_BUSY;
    }
    x2_resResetScriptState();
    x2_GameCameraStateSave();
    x2_soundSetMuted(1);
    loaded = x2_MenuFileMain(1) == 1;
    x2_soundSetMuted(0);
    x2_GameCameraStateRestore();
    if (loaded) {
        x2_gameWork.nextMap = x2_gameWork.mapId;
        x2_gameWork.entryKey = -2;
    }
    x2_debug_action_take_frame();
    result_text(result, size, loaded ? "x2.debug.load.loaded" : "x2.debug.load.closed", 0, 0);
    return Z_OK;
}

/* ---- The battle ---- */

static int run_battle(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char set[16];
    const char *args[1] = {set};
    (void)user;
    (void)texts;

    number_text(set, sizeof(set), values[0]);
    if (!x2_boot_encounter(values[0])) {
        result_text(result, size, "x2.debug.battle.no_script", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    x2_debug_action_take_frame();
    result_text(result, size, "x2.debug.battle.started", args, 1);
    return Z_OK;
}

static int run_switches(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char pilot[16], invincible[16], ichigeki[16], stock[16];
    const char *args[4] = {pilot, invincible, ichigeki, stock};
    (void)user;
    (void)texts;

    x2_battle_pilot_enable(values[0]);
    x2_battle_tools_set_invincible(values[1]);
    x2_battle_tools_set_ichigeki(values[2]);
    x2_battle_tools_set_stock(values[3]);
    snprintf(pilot, sizeof(pilot), "%s", zstr_english(values[0] ? "x2.debug.on" : "x2.debug.off"));
    number_text(invincible, sizeof(invincible), values[1]);
    snprintf(ichigeki, sizeof(ichigeki), "%s", zstr_english(values[2] ? "x2.debug.on" : "x2.debug.off"));
    snprintf(stock, sizeof(stock), "%s", zstr_english(values[3] ? "x2.debug.on" : "x2.debug.off"));
    result_text(result, size, "x2.debug.switches.done", args, 4);
    return Z_OK;
}

static int invincible_choices(void *user, ZdbgChoice *out, int max) {
    static const ZdbgChoice choices[] = {
        {X2_INVINCIBLE_NONE, "off", 0},
        {X2_INVINCIBLE_PARTY, "party", 0},
        {X2_INVINCIBLE_ENEMY, "enemy", 0},
        {X2_INVINCIBLE_BOTH, "both", 0},
    };
    int i;
    (void)user;

    for (i = 0; i < 4 && i < max; i++)
        out[i] = choices[i];
    return 4;
}

/* ---- Sound ---- */

static int run_sound_effect(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char bank[48], slot[16], note[16];
    const char *args[3] = {bank, slot, note};
    (void)user;

    if (texts[0] == 0 || texts[0][0] == 0) {
        result_text(result, size, "x2.debug.sound.no_bank", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    snprintf(bank, sizeof(bank), "%s", texts[0]);
    number_text(slot, sizeof(slot), values[1]);
    number_text(note, sizeof(note), values[2]);
    if (x2_seBankLoad(values[1], bank, x2_seBankAddressTable[values[1]]) <= 0) {
        result_text(result, size, "x2.debug.sound.not_loaded", args, 2);
        return Z_ERROR_NOT_FOUND;
    }
    x2_seVoiceStartDefault((values[1] << 24) | values[2]);
    result_text(result, size, "x2.debug.sound.effect", args, 3);
    return Z_OK;
}

static int run_sound_music(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    char name[48];
    const char *args[1] = {name};
    (void)user;
    (void)values;

    if (texts[0] == 0 || texts[0][0] == 0) {
        result_text(result, size, "x2.debug.sound.no_name", 0, 0);
        return Z_ERROR_INVALID_ARGUMENT;
    }
    snprintf(name, sizeof(name), "%s", texts[0]);
    x2_seBgmPlay(0x20001, name, 0x19000);
    result_text(result, size, "x2.debug.sound.music", args, 1);
    return Z_OK;
}

static int run_sound_stop(void *user, const int *values, const char *const *texts, char *result, size_t size) {
    (void)user;
    (void)values;
    (void)texts;
    x2_seBgmStop();
    x2_snd_all_sound_off();
    result_text(result, size, "x2.debug.sound.stopped", 0, 0);
    return Z_OK;
}

/* ---- Registration of the actions ---- */

static void add(const char *id, const char *name, const ZdbgParam *params, int count,
                int (*run)(void *, const int *, const char *const *, char *, size_t), ZdbgSafePoint point,
                unsigned flags) {
    ZdbgActionDesc a;
    char *label, *help;
    static char labels[40][64];
    static int used;

    memset(&a, 0, sizeof(a));
    label = labels[used++];
    help = labels[used++];
    snprintf(label, 64, "x2.debug.action.%s", name);
    snprintf(help, 64, "x2.debug.action.%s.help", name);
    a.id = id;
    a.label_key = label;
    a.help_key = help;
    a.audience = ZDBG_FOR_TESTER;
    a.params = params;
    a.param_count = count;
    a.safe_point = point;
    a.unavailable = point == ZDBG_AT_GAME_GATE ? x2_debug_action_at_gate : 0;
    a.run = run;
    a.flags = flags;
    zdbg_add_action(&a);
}

/* ---- The panels of the tester ---- */

static int sBattleSet = 1;
static bool sPilot, sStock, sIchigeki;
static int sInvincible;
static int sMemberId = 1, sLevel = 20, sExp = -1, sSkill = -1, sClass = -1;
static int sItemCategory = 1, sItemId = 1, sItemCount = 10;
static int sHours, sMinutes, sSeconds;

static void draw_battle(void *user) {
    ZdbgChoice choices[4];
    const char *wait = x2_debug_gate_wait_reason();
    (void)user;

    invincible_choices(0, choices, 4);
    choices[0].label = text("x2.debug.battle.off");
    choices[1].label = text("x2.debug.battle.party");
    choices[2].label = text("x2.debug.battle.enemy");
    choices[3].label = text("x2.debug.battle.both");
    if (x2_battle_tools_in_battle())
        zdbg_text("%s", text("x2.debug.battle.running"));
    zdbg_input_int(text("x2.debug.battle.set"), &sBattleSet);
    if (wait)
        zdbg_begin_disabled(text(wait));
    if (zdbg_button(text("x2.debug.battle.start")))
        request("x2.battle set=%d", sBattleSet);
    zdbg_tooltip(text("x2.debug.action.battle.help"));
    if (wait)
        zdbg_end_disabled();
    zdbg_separator();
    sPilot = x2_battle_pilot_enabled() != 0;
    sInvincible = x2_battle_tools_invincible();
    sIchigeki = x2_battle_tools_ichigeki() != 0;
    sStock = x2_battle_tools_stock() != 0;
    if (zdbg_checkbox(text("x2.debug.battle.pilot"), &sPilot))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.pilot.help"));
    if (zdbg_combo(text("x2.debug.battle.invincible"), choices, 4, &sInvincible))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.invincible.help"));
    if (zdbg_checkbox(text("x2.debug.battle.ichigeki"), &sIchigeki))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.ichigeki.help"));
    if (zdbg_checkbox(text("x2.debug.battle.stock"), &sStock))
        request("x2.battle_switches pilot=%d invincible=%d ichigeki=%d stock=%d", sPilot, sInvincible, sIchigeki, sStock);
    zdbg_tooltip(text("x2.debug.battle.stock.help"));
}

static void draw_members(void *user) {
    (void)user;
    if (!x2_debug_in_game() || x2_ptState.progress == 0) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    zdbg_input_int(text("x2.debug.members.member"), &sMemberId);
    if (zdbg_button(text("x2.debug.members.add")))
        request("x2.party_add id=%d", sMemberId);
    zdbg_tooltip(text("x2.debug.action.party_add.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.members.remove")))
        request("x2.party_remove id=%d", sMemberId);
    zdbg_tooltip(text("x2.debug.action.party_remove.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.members.leader")))
        request("x2.leader id=%d", sMemberId);
    zdbg_tooltip(text("x2.debug.action.leader.help"));
    zdbg_separator();
    zdbg_input_int(text("x2.debug.members.level"), &sLevel);
    if (zdbg_button(text("x2.debug.members.set_level")))
        request("x2.level id=%d level=%d", sMemberId, sLevel);
    zdbg_tooltip(text("x2.debug.action.level.help"));
    zdbg_separator();
    zdbg_input_int(text("x2.debug.members.exp"), &sExp);
    zdbg_input_int(text("x2.debug.members.skill"), &sSkill);
    zdbg_input_int(text("x2.debug.members.class"), &sClass);
    if (zdbg_button(text("x2.debug.members.set_points")))
        request("x2.points id=%d exp=%d skill=%d class=%d", sMemberId, sExp, sSkill, sClass);
    zdbg_tooltip(text("x2.debug.action.points.help"));
}

static void draw_items(void *user) {
    (void)user;
    zdbg_input_int(text("x2.debug.items.category"), &sItemCategory);
    zdbg_input_int(text("x2.debug.items.id"), &sItemId);
    zdbg_input_int(text("x2.debug.items.count"), &sItemCount);
    if (x2_debug_in_game() && sItemCategory >= 1 && sItemCategory <= ITEM_CATEGORY_LAST && sItemId >= 0 && sItemId <= ITEM_ID_MAX)
        zdbg_text("%s: %d", text("x2.debug.items.have"), x2_dataBoxChk(sItemCategory, sItemId));
    if (zdbg_button(text("x2.debug.items.set")))
        request("x2.item category=%d id=%d count=%d", sItemCategory, sItemId, sItemCount);
    zdbg_tooltip(text("x2.debug.action.item.help"));
}

static void draw_time_save(void *user) {
    char now[32];
    (void)user;

    x2_debug_play_time_text(now, sizeof(now));
    zdbg_text("%s: %s", text("x2.debug.where.play_time"), now);
    zdbg_input_int(text("x2.debug.time.hours"), &sHours);
    zdbg_input_int(text("x2.debug.time.minutes"), &sMinutes);
    zdbg_input_int(text("x2.debug.time.seconds"), &sSeconds);
    if (zdbg_button(text("x2.debug.time.set")))
        request("x2.play_time h=%d m=%d s=%d", sHours, sMinutes, sSeconds);
    zdbg_tooltip(text("x2.debug.action.play_time.help"));
    zdbg_separator();
    zdbg_text_wrapped("%s", text("x2.debug.save.intro"));
    if (zdbg_button(text("x2.debug.save.open")))
        request("x2.save");
    zdbg_tooltip(text("x2.debug.action.save.help"));
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.save.load")))
        request("x2.load");
    zdbg_tooltip(text("x2.debug.action.load.help"));
}

/* ---- The audio panel ---- */

static float sPeakHold[2];
static float sPeakHistory[120];
static int sPeakNext;
static int sOnlyActive = 1;

static const char *phase_name(int phase) {
    static const char *const names[] = {"off", "attack", "decay", "sustain", "release"};

    return phase >= 0 && phase < 5 ? names[phase] : "?";
}

static void peak_bar(const char *side, int peak, float *hold) {
    char line[64];
    const float level = (float)peak / 32768.0f;
    const float db = peak > 0 ? 20.0f * (float)log10((double)level) : -99.0f;

    if (level > *hold)
        *hold = level;
    else
        *hold *= 0.97f;
    snprintf(line, sizeof(line), "%s %6.1f dB  (%.0f %%)", side, (double)db, (double)(*hold * 100.0f));
    zdbg_progress_bar(level > 1.0f ? 1.0f : level, 0, line);
}

static void draw_audio(void *user) {
    ZaBank *bank = x2_snd_bank();
    int peak[2];
    int voices, v, stream, active = 0;
    bool only_active = sOnlyActive != 0;
    (void)user;

    if (bank == 0) {
        zdbg_text("%s", text("x2.debug.audio.none"));
        return;
    }
    voices = za_bank_voice_count(bank);
    za_bank_take_peak(bank, &peak[0], &peak[1]);
    peak_bar("L", peak[0], &sPeakHold[0]);
    zdbg_tooltip(text("x2.debug.audio.peak.help"));
    peak_bar("R", peak[1], &sPeakHold[1]);
    sPeakHistory[sPeakNext] = (float)(peak[0] > peak[1] ? peak[0] : peak[1]) / 32768.0f;
    sPeakNext = (sPeakNext + 1) % 120;
    zdbg_plot_lines("##peak", sPeakHistory, 120, sPeakNext, 0.0f, 1.0f, 40.0f);
    for (stream = 0; stream < ZA_PCM_STREAMS; stream++) {
        ZaPcmStreamInfo info;

        za_pcm_stream_info(bank, stream, &info);
        if (info.pulled || info.queued > 0)
            zdbg_text(text("x2.debug.audio.stream_on"), stream + 1, (double)info.queued / 48000.0);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, text("x2.debug.audio.stream_off"), stream + 1);
    }
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;

        za_voice_info(bank, v, &info);
        if (info.active)
            active++;
    }
    zdbg_text(text("x2.debug.audio.voices"), active, voices);
    if (zdbg_checkbox(text("x2.debug.audio.only_active"), &only_active))
        sOnlyActive = only_active;
    if (!zdbg_begin_table("x2voices", 6, 0))
        return;
    zdbg_table_column(text("x2.debug.audio.col.voice"));
    zdbg_table_column(text("x2.debug.audio.col.plays"));
    zdbg_table_column(text("x2.debug.audio.col.envelope"));
    zdbg_table_column(text("x2.debug.audio.col.unit"));
    zdbg_table_column(text("x2.debug.audio.col.pitch"));
    zdbg_table_column(text("x2.debug.audio.col.volume"));
    zdbg_table_headers();
    for (v = 0; v < voices; v++) {
        ZaVoiceInfo info;
        X2SndVoice driver;
        char line[64];

        za_voice_info(bank, v, &info);
        if (sOnlyActive && !info.active && info.phase == ZA_PHASE_OFF)
            continue;
        x2_snd_lock();
        driver = v < X2_SND_VOICES ? x2_snd.voices[v] : (X2SndVoice){0};
        x2_snd_unlock();
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", v);
        zdbg_table_next_column();
        if (driver.used)
            zdbg_text("slot %d, note %d, layer %d", driver.slot, driver.note, driver.layer);
        else
            zdbg_text_state(ZDBG_STATE_INACTIVE, "-");
        zdbg_table_next_column();
        snprintf(line, sizeof(line), "%s %.0f %%", info.active ? phase_name(info.phase) : "idle",
                 100.0 * (double)info.envelope / ZA_ENVELOPE_MAX);
        zdbg_push_id(v);
        zdbg_progress_bar((float)info.envelope / (float)ZA_ENVELOPE_MAX, 140.0f, line);
        zdbg_pop_id();
        zdbg_table_next_column();
        if (driver.used)
            zdbg_text("%d / %d%s", driver.unit, driver.channel, driver.player >= 0 ? " (song)" : "");
        else
            zdbg_text("-");
        zdbg_table_next_column();
        zdbg_text("%.2f x", info.pitch > 0 ? (double)info.pitch / (double)ZA_PITCH_UNITY : 0.0);
        zdbg_table_next_column();
        zdbg_text("%.0f %% / %.0f %%", 100.0 * fabs((double)info.volume_left) / 0x7FFF,
                  100.0 * fabs((double)info.volume_right) / 0x7FFF);
    }
    zdbg_end_table();
}

static void add_panel(const char *id, const char *title, const char *group, ZdbgAudience audience, void (*draw)(void *),
                      unsigned flags) {
    ZdbgPanelDesc desc = {0};
    static char helps[8][64];
    static int used;

    snprintf(helps[used], sizeof(helps[used]), "%s.help", title);
    desc.id = id;
    desc.title_key = title;
    desc.group = group;
    desc.audience = audience;
    desc.help_key = helps[used++];
    desc.draw = draw;
    desc.flags = flags;
    zdbg_add_panel(&desc);
}

void x2_debug_tester_register(void) {
    static const ZdbgParam id_only[] = {{"id", ZDBG_PARAM_INT, 1, 15, 1, 0}};
    static const ZdbgParam level[] = {{"id", ZDBG_PARAM_INT, 1, 15, 1, 0}, {"level", ZDBG_PARAM_INT, 1, LEVEL_MAX, 20, 0}};
    static const ZdbgParam points[] = {
        {"id", ZDBG_PARAM_INT, 1, 15, 1, 0},
        {"exp", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
        {"skill", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
        {"class", ZDBG_PARAM_INT, -1, POINTS_MAX, -1, 0},
    };
    static const ZdbgParam item[] = {
        {"category", ZDBG_PARAM_INT, 1, ITEM_CATEGORY_LAST, 1, 0},
        {"id", ZDBG_PARAM_INT, 0, ITEM_ID_MAX, 1, 0},
        {"count", ZDBG_PARAM_INT, 0, ITEM_COUNT_MAX, 10, 0},
    };
    static const ZdbgParam play_time[] = {
        {"h", ZDBG_PARAM_INT, 0, PLAY_HOURS_MAX, 0, 0},
        {"m", ZDBG_PARAM_INT, 0, 59, 0, 0},
        {"s", ZDBG_PARAM_INT, 0, 59, 0, 0},
    };
    static const ZdbgParam battle[] = {{"set", ZDBG_PARAM_INT, 0, ENEMY_SET_MAX, 1, 0}};
    static const ZdbgParam switches[] = {
        {"pilot", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"invincible", ZDBG_PARAM_CHOICE, 0, 0, X2_INVINCIBLE_NONE, invincible_choices},
        {"ichigeki", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
        {"stock", ZDBG_PARAM_BOOL, 0, 0, 0, 0},
    };
    static const ZdbgParam effect[] = {
        {"bank", ZDBG_PARAM_TEXT, 0, 0, 0, 0},
        {"slot", ZDBG_PARAM_INT, 1, 21, SOUND_SLOT, 0},
        {"note", ZDBG_PARAM_INT, 0, 127, 1, 0},
    };
    static const ZdbgParam music[] = {{"name", ZDBG_PARAM_TEXT, 0, 0, 0, 0}};

    add("x2.party_add", "party_add", id_only, 1, run_party_add, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.party_remove", "party_remove", id_only, 1, run_party_remove, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.leader", "leader", id_only, 1, run_leader, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.level", "level", level, 2, run_level, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.points", "points", points, 4, run_points, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.item", "item", item, 3, run_item, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.play_time", "play_time", play_time, 3, run_play_time, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.save", "save", 0, 0, run_save, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.load", "load", 0, 0, run_load, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    add("x2.battle", "battle", battle, 1, run_battle, ZDBG_AT_GAME_GATE, ZDBG_CHANGES_GAME);
    /* The switches touch no record of the game: they run between two frames. */
    add("x2.battle_switches", "battle_switches", switches, 4, run_switches, ZDBG_AT_ANY_FRAME, 0);
    add("x2.sound_effect", "sound_effect", effect, 3, run_sound_effect, ZDBG_AT_ANY_FRAME, 0);
    add("x2.sound_music", "sound_music", music, 1, run_sound_music, ZDBG_AT_ANY_FRAME, 0);
    add("x2.sound_stop", "sound_stop", 0, 0, run_sound_stop, ZDBG_AT_ANY_FRAME, 0);

    add_panel("x2.battle", "x2.debug.panel.battle", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_battle, ZDBG_CHANGES_GAME);
    add_panel("x2.members", "x2.debug.panel.members", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_members, ZDBG_CHANGES_GAME);
    add_panel("x2.items", "x2.debug.panel.items", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_items, ZDBG_CHANGES_GAME);
    add_panel("x2.time_save", "x2.debug.panel.time_save", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, draw_time_save,
              ZDBG_CHANGES_GAME);
    add_panel("x2.audio", "x2.debug.panel.audio", ZDBG_GROUP_SOUND, ZDBG_FOR_DEVELOPER, draw_audio, 0);
}
