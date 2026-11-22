/* The game's panels of the debug overlay, drawn with the overlay's C calls (zohar/zdbg.h).
 *
 *   x2.where          where the play is (tester): the sentence of the where text and its parts
 *   x2.tester         the actions as buttons (tester)
 *   x2.party          the party's members with their HP and EP (tester)
 *   x2.flags          the script flags and the event flags, and their changes (developer)
 *   x2.actors         the actor pool (developer)
 *   x2.objects        the map object records (developer)
 *   x2.camera         the game camera and the studio camera it moves (developer)
 * The records are only read. The script machine's panels are in x2_script_debug.c. */
#include "x2_debug_panels.h"
#include "x2_debug_world.h"

#include "x2_battle_tools.h"
#include "x2_debug_actions.h"
#include "x2_files.h"
#include "x2_debug_content.h"
#include "x2_debug_data.h"
#include "x2_debug_tools.h"
#include "x2_freecam.h"
#include "main/game_data.h"
#include "main/msg_balance.h"
#include "main/pt_member.h"
#include "main/xenoActor.h"
#include "main/xgl_camera.h"
#include "main/xgl_flags.h"
#include "main/xgl_mc_request.h"
#include "main/xgl_studio.h"
#include "main/ytachi_test.h"
#include "ov01/calc.h"
#include "ov01/sb_vm.h"
#include "ov01/unit_cmd.h"

#include "zohar/zdbg_content.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/* main/xenoActor.c, ov01/sb_vm.c */
extern XenoActor **x2_XenoActorActiveTable;
extern int x2_XenoActorPoolCount;
SbThread *x2_sbThreadTableGet(void);

#define FLAG_AREA_BITS (0x100 * 8)
#define FLAGS_PER_PAGE 256
#define EVENT_FLAG_COUNT 512
#define CHANGE_LOG_SIZE 64
/* The records of uwamonoRecords. */
#define RECORD_COUNT 256

static double watch_threads(void *user);

static const char *text(const char *key) {
    return zstr_get(key);
}

static void row(const char *label_key, const char *value, ZdbgState state, const char *tooltip_key) {
    zdbg_value_row(text(label_key), value, state);
    if (tooltip_key)
        zdbg_tooltip(text(tooltip_key));
}

/* ---- Where (tester) ---- */

static void draw_where(void *user) {
    char sentence[512], value[64], party[96];
    const char *wait;
    (void)user;

    x2_debug_where_text_translated(sentence, sizeof(sentence));
    zdbg_text_wrapped("%s", sentence);
    zdbg_separator();
    if (!x2_debug_in_game()) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    if (!zdbg_begin_table("where", 2, 0))
        return;
    row("x2.debug.where.mode", text(x2_battle_tools_in_battle() ? "x2.debug.mode.battle" : "x2.debug.mode.field"),
        ZDBG_STATE_PLAIN, "x2.debug.where.mode.help");
    snprintf(value, sizeof(value), "%d", x2_gameWork.mapId);
    row("x2.debug.where.place", value, ZDBG_STATE_PLAIN, "x2.debug.where.place.help");
    snprintf(value, sizeof(value), "%d", x2_gameWork.nextMap);
    row("x2.debug.where.next", value, ZDBG_STATE_PLAIN, "x2.debug.where.next.help");
    snprintf(value, sizeof(value), "%d", x2_gameWork.entryKey);
    row("x2.debug.where.entry", value, ZDBG_STATE_PLAIN, "x2.debug.where.entry.help");
    snprintf(value, sizeof(value), "0x%x", (unsigned int)x2_gameWork.control);
    row("x2.debug.where.control_word", value, ZDBG_STATE_PLAIN, "x2.debug.where.control_word.help");
    wait = x2_debug_gate_wait_reason();
    row("x2.debug.where.control", text(wait ? wait : "x2.debug.where.in_control"),
        wait ? ZDBG_STATE_WARNING : ZDBG_STATE_GOOD, "x2.debug.where.control.help");
    {
        float at[3];

        if (x2_debug_world_reference_point(at))
            snprintf(value, sizeof(value), "x %.2f, y %.2f, z %.2f", (double)at[0], (double)at[1], (double)at[2]);
        else
            snprintf(value, sizeof(value), "-");
        row("x2.debug.where.position", value, ZDBG_STATE_PLAIN, "x2.debug.where.position.help");
    }
    x2_debug_party_text(party, sizeof(party), 0);
    row("x2.debug.where.party", party, ZDBG_STATE_PLAIN, "x2.debug.where.party.help");
    x2_debug_play_time_text(value, sizeof(value));
    row("x2.debug.where.play_time", value, ZDBG_STATE_PLAIN, "x2.debug.where.play_time.help");
    snprintf(value, sizeof(value), "%d G", x2_msgBalanceGet());
    row("x2.debug.where.money", value, ZDBG_STATE_PLAIN, "x2.debug.where.money.help");
    zdbg_end_table();
    /* What a report or a bug search asks for beside the sentence: the disc, the frame and the requests that wait. */
    if (zdbg_collapsing_header(text("x2.debug.where.details"), false)) {
        const int discs = x2_files_discs();

        zdbg_text("%s: %d", text("x2.debug.where.disc"), discs);
        zdbg_text("%s: %llu", text("x2.debug.where.frame"), (unsigned long long)zrt_clock_frame_count());
        zdbg_text("%s: %d", text("x2.debug.where.pending"), (int)zdbg_actions_pending_count());
        zdbg_text("%s: %d / %d", text("x2.debug.where.threads"), (int)watch_threads(0), SB_THREAD_COUNT);
    }
}

/* ---- The actions as buttons (tester) ---- */

static int sFlagOffset, sFlagCount = 1, sFlagValue = 1;
static int sEventIndex, sEventValue = 1;
static int sMoneyAmount = 100000;

static void request(const char *format, ...) ZOHAR_PRINTF(1, 2);
static void request(const char *format, ...) {
    char line[96];
    va_list args;

    va_start(args, format);
    vsnprintf(line, sizeof(line), format, args);
    va_end(args);
    zdbg_action_request(line);
}

static void draw_tester(void *user) {
    const char *wait = x2_debug_gate_wait_reason();
    bool debug_text = x2_debug_tools_enabled() != 0;
    (void)user;

    if (wait)
        zdbg_text_colored(0xff40c0ffu, "%s", text(wait));
    else
        zdbg_text_colored(0xff60e060u, "%s", text("x2.debug.gate.ready"));
    zdbg_tooltip(text("x2.debug.gate.help"));
    if (zdbg_actions_pending_count() > 0)
        zdbg_text("%s", text("x2.debug.gate.pending"));
    zdbg_separator();

    zdbg_text("%s", text("x2.debug.action.flag"));
    zdbg_input_int(text("x2.debug.param.offset"), &sFlagOffset);
    zdbg_input_int(text("x2.debug.param.count"), &sFlagCount);
    zdbg_input_int(text("x2.debug.param.value"), &sFlagValue);
    if (zdbg_button(text("x2.debug.button.flag")))
        request("x2.flag offset=%d count=%d value=%d", sFlagOffset, sFlagCount, sFlagValue);
    zdbg_tooltip(text("x2.debug.action.flag.help"));
    zdbg_separator();

    zdbg_text("%s", text("x2.debug.action.event_flag"));
    zdbg_input_int(text("x2.debug.param.index"), &sEventIndex);
    zdbg_input_int(text("x2.debug.param.value"), &sEventValue);
    if (zdbg_button(text("x2.debug.button.event_flag")))
        request("x2.event_flag index=%d value=%d", sEventIndex, sEventValue);
    zdbg_tooltip(text("x2.debug.action.event_flag.help"));
    zdbg_separator();

    zdbg_text("%s", text("x2.debug.action.money"));
    zdbg_input_int(text("x2.debug.param.amount"), &sMoneyAmount);
    if (zdbg_button(text("x2.debug.button.money")))
        request("x2.money amount=%d", sMoneyAmount);
    zdbg_tooltip(text("x2.debug.action.money.help"));
    zdbg_separator();

    if (zdbg_button(text("x2.debug.button.recover")))
        zdbg_action_request("x2.recover");
    zdbg_tooltip(text("x2.debug.action.recover.help"));
    if (zdbg_checkbox(text("x2.debug.action.debug_text"), &debug_text))
        request("x2.debug_text on=%d", debug_text ? 1 : 0);
    zdbg_tooltip(text("x2.debug.action.debug_text.help"));
}

/* ---- The party (tester) ---- */

static void draw_party(void *user) {
    int slot;
    (void)user;

    if (!x2_debug_in_game() || x2_ptState.progress == 0) {
        zdbg_text_state(ZDBG_STATE_INACTIVE, "%s", text("x2.debug.where.outside"));
        return;
    }
    if (!zdbg_begin_table("party", 8, 0))
        return;
    zdbg_table_column(text("x2.debug.party.slot"));
    zdbg_table_column(text("x2.debug.party.member"));
    zdbg_table_column(text("x2.debug.party.name"));
    zdbg_table_column(text("x2.debug.party.level"));
    zdbg_table_column("HP");
    zdbg_table_column("max HP");
    zdbg_table_column("EP");
    zdbg_table_column("max EP");
    zdbg_table_headers();
    for (slot = 0; slot < PARTY_SLOTS; slot++) {
        const PartyMember *member = x2_ptState.slots[slot];
        const StatBlock *block;

        if (member == 0)
            continue;
        block = x2_battleSlotGet(member->id);
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d%s", slot, slot >= PARTY_FRONT_SLOTS ? " (back)" : "");
        zdbg_table_next_column();
        zdbg_text("%d", member->id);
        zdbg_table_next_column();
        {
            char name[48];

            zdbg_text("%s", x2_debug_member_name(member->id, name, sizeof(name)));
        }
        if (block == 0)
            continue;
        zdbg_table_next_column();
        zdbg_text("%d", (int)block->expLevel);
        zdbg_table_next_column();
        zdbg_text("%d", (int)block->hp);
        zdbg_table_next_column();
        zdbg_text("%d", (int)block->maxHp);
        zdbg_table_next_column();
        zdbg_text("%d", (int)block->ep);
        zdbg_table_next_column();
        zdbg_text("%d", (int)block->maxEp);
    }
    zdbg_end_table();
    zdbg_tooltip(text("x2.debug.party.help"));
}

/* ---- Flags (developer) ---- */

typedef struct FlagChange {
    unsigned long long frame;
    int kind; /* 0 script flag bit, 1 event flag */
    int index;
    int before, after;
} FlagChange;

static unsigned char sSeenFlags[0x100];
static signed char sSeenEvents[EVENT_FLAG_COUNT];
static int sSeenValid;
static FlagChange sChanges[CHANGE_LOG_SIZE];
static int sChangeCount;
static int sFlagPage, sFlagSearch, sFlagFirst, sFlagWidth = 1;

static void log_change(unsigned long long frame, int kind, int index, int before, int after) {
    FlagChange *c = &sChanges[sChangeCount % CHANGE_LOG_SIZE];

    c->frame = frame;
    c->kind = kind;
    c->index = index;
    c->before = before;
    c->after = after;
    sChangeCount++;
}

/* A check of the program's turn that only reads: the changes of the flags since the turn before.
 * A load of a save or a new game changes many at once; they are all logged. */
static void flags_track(void *user, const ZdbgDetectorContext *context) {
    int i;
    (void)user;

    if (!x2_debug_in_game()) {
        sSeenValid = 0;
        return;
    }
    if (sSeenValid) {
        for (i = 0; i < FLAG_AREA_BITS; i++) {
            int now = (x2_SaveData.scriptFlags[i >> 3] >> (i & 7)) & 1;
            int was = (sSeenFlags[i >> 3] >> (i & 7)) & 1;

            if (now != was)
                log_change(context->frame, 0, i, was, now);
        }
        for (i = 0; i < EVENT_FLAG_COUNT; i++) {
            if (x2_gameWork.eventFlags[i] != sSeenEvents[i])
                log_change(context->frame, 1, i, sSeenEvents[i], x2_gameWork.eventFlags[i]);
        }
    }
    memcpy(sSeenFlags, x2_SaveData.scriptFlags, sizeof(sSeenFlags));
    memcpy(sSeenEvents, x2_gameWork.eventFlags, sizeof(sSeenEvents));
    sSeenValid = 1;
}

static void draw_flags(void *user) {
    int pages = FLAG_AREA_BITS / FLAGS_PER_PAGE;
    int base, i, shown;
    (void)user;

    if (!x2_debug_in_game()) {
        zdbg_text("The game is not in a play session.");
        return;
    }
    zdbg_text("Script flags: bit offsets as the script natives setFlag and getFlag take them.");
    /* A flag by its number: whether it is set and the button that shows its page. */
    zdbg_input_int(text("x2.debug.flags.number"), &sFlagSearch);
    if (sFlagSearch < 0)
        sFlagSearch = 0;
    if (sFlagSearch >= FLAG_AREA_BITS)
        sFlagSearch = FLAG_AREA_BITS - 1;
    zdbg_same_line();
    if (zdbg_button(text("x2.debug.flags.show_page")))
        sFlagPage = sFlagSearch / FLAGS_PER_PAGE;
    zdbg_text("%d: %s", sFlagSearch,
              text((x2_SaveData.scriptFlags[sFlagSearch >> 3] >> (sFlagSearch & 7)) & 1 ? "x2.debug.flags.is_set"
                                                                                     : "x2.debug.flags.is_clear"));
    zdbg_input_int("page (256 bits)", &sFlagPage);
    if (sFlagPage < 0)
        sFlagPage = 0;
    if (sFlagPage >= pages)
        sFlagPage = pages - 1;
    base = sFlagPage * FLAGS_PER_PAGE;
    zdbg_text("Bits %d to %d that are set:", base, base + FLAGS_PER_PAGE - 1);
    shown = 0;
    for (i = base; i < base + FLAGS_PER_PAGE; i++) {
        if ((x2_SaveData.scriptFlags[i >> 3] >> (i & 7)) & 1) {
            zdbg_text("%d", i);
            if (++shown % 12 != 0)
                zdbg_same_line();
        }
    }
    if (shown == 0)
        zdbg_text_state(ZDBG_STATE_INACTIVE, "none");
    zdbg_separator();
    /* A group of flags read as one number, as the scripts read a field with getFlag and a count. */
    zdbg_input_int(text("x2.debug.flags.first"), &sFlagFirst);
    zdbg_input_int(text("x2.debug.flags.in_number"), &sFlagWidth);
    sFlagWidth = sFlagWidth < 1 ? 1 : sFlagWidth > 31 ? 31 : sFlagWidth;
    sFlagFirst = sFlagFirst < 0 ? 0 : sFlagFirst > FLAG_AREA_BITS - sFlagWidth ? FLAG_AREA_BITS - sFlagWidth : sFlagFirst;
    {
        const int number = x2_xglFlagsGet(sFlagFirst, sFlagWidth);

        zdbg_text("%s: %d (0x%x)", text("x2.debug.flags.their_number"), number, (unsigned int)number);
    }
    zdbg_separator();
    if (zdbg_collapsing_header("Event flags (gameWork.eventFlags) that are not 0", false)) {
        shown = 0;
        for (i = 0; i < EVENT_FLAG_COUNT; i++) {
            if (x2_gameWork.eventFlags[i] != 0) {
                zdbg_text("%d=%d", i, (int)x2_gameWork.eventFlags[i]);
                if (++shown % 10 != 0)
                    zdbg_same_line();
            }
        }
        if (shown == 0)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "none");
    }
    if (zdbg_collapsing_header("Changes since the session started", true)) {
        int count = sChangeCount < CHANGE_LOG_SIZE ? sChangeCount : CHANGE_LOG_SIZE;

        if (count == 0)
            zdbg_text_state(ZDBG_STATE_INACTIVE, "no change yet");
        if (count > 0 && zdbg_begin_table("flag_changes", 4, 200.0f)) {
            zdbg_table_column("frame");
            zdbg_table_column("flag");
            zdbg_table_column("index");
            zdbg_table_column("change");
            zdbg_table_headers();
            for (i = 0; i < count; i++) {
                const FlagChange *c = &sChanges[(sChangeCount - 1 - i) % CHANGE_LOG_SIZE];

                zdbg_table_next_row();
                zdbg_table_next_column();
                zdbg_text("%llu", c->frame);
                zdbg_table_next_column();
                zdbg_text("%s", c->kind ? "event" : "script");
                zdbg_table_next_column();
                zdbg_text("%d", c->index);
                zdbg_table_next_column();
                zdbg_text("%d -> %d", c->before, c->after);
            }
            zdbg_end_table();
        }
    }
}

/* ---- Actors, map objects (developer) ---- */

static const char *model_name(const XenoActor *actor) {
    const PxyHeader *pack = (const PxyHeader *)actor->rsrc[XAct_Rsrc_MDL];

    if (pack != 0 && pack->magic[0] == 'p' && pack->magic[1] == 'x' && pack->magic[2] == 'y')
        return pack->name;
    return "";
}

static int record_of_actor(const XenoActor *actor) {
    int i;

    for (i = 0; i < RECORD_COUNT; i++) {
        if (x2_uwamonoRecords[i].kind != MAP_KIND_FREE && x2_uwamonoRecords[i].body.actor == actor)
            return i;
    }
    return -1;
}

static void draw_actors(void *user) {
    int i, used = 0;
    (void)user;

    if (!x2_debug_in_game()) {
        zdbg_text("The game is not in a play session.");
        return;
    }
    if (!zdbg_begin_table("actors", 8, 0))
        return;
    zdbg_table_column("slot");
    zdbg_table_column("record");
    zdbg_table_column("position");
    zdbg_table_column("facing");
    zdbg_table_column("mode");
    zdbg_table_column("draw flags");
    zdbg_table_column("parent");
    zdbg_table_column("model");
    zdbg_table_headers();
    for (i = 0; i < x2_XenoActorPoolCount; i++) {
        const XenoActor *a = x2_XenoActorActiveTable[i];

        if (a == 0)
            continue;
        used++;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d", i);
        zdbg_table_next_column();
        zdbg_text("%d", record_of_actor(a));
        zdbg_table_next_column();
        zdbg_text("%.2f %.2f %.2f", (double)a->position.x, (double)a->position.y, (double)a->position.z);
        zdbg_table_next_column();
        zdbg_text("%.2f", (double)a->rotation.y);
        zdbg_table_next_column();
        zdbg_text("%d", a->mode);
        zdbg_table_next_column();
        zdbg_text("0x%x", (unsigned int)a->drawFlags);
        zdbg_table_next_column();
        zdbg_text("%s", a->parent ? "yes" : "-");
        zdbg_table_next_column();
        zdbg_text("%s", model_name(a));
    }
    zdbg_end_table();
    zdbg_text("%d of %d pool slots in use", used, x2_XenoActorPoolCount);
}

static const char *kind_name(int kind) {
    switch (kind) {
    case MAP_KIND_ACTOR: return "actor";
    case MAP_KIND_MODEL: return "model";
    case MAP_KIND_FLAG: return "flag";
    case MAP_KIND_ACTOR_STATIC: return "player";
    case MAP_KIND_PART: return "part";
    case MAP_KIND_EFFECT: return "effect";
    case MAP_KIND_MOVER: return "mover";
    case MAP_KIND_MODEL_REQUEST: return "model request";
    default: return "?";
    }
}

static void draw_objects(void *user) {
    int i, used = 0;
    (void)user;

    if (!x2_debug_in_game()) {
        zdbg_text("The game is not in a play session.");
        return;
    }
    if (!zdbg_begin_table("objects", 8, 0))
        return;
    zdbg_table_column("record");
    zdbg_table_column("id");
    zdbg_table_column("kind");
    zdbg_table_column("type");
    zdbg_table_column("key");
    zdbg_table_column("position");
    zdbg_table_column("event timer");
    zdbg_table_column("state");
    zdbg_table_headers();
    for (i = 0; i < RECORD_COUNT; i++) {
        const UwamonoRecord *r = &x2_uwamonoRecords[i];

        if (r->kind == MAP_KIND_FREE)
            continue;
        used++;
        zdbg_table_next_row();
        zdbg_table_next_column();
        zdbg_text("%d%s", i, i == x2_uwamonoCurrentIndex ? " *" : "");
        zdbg_table_next_column();
        zdbg_text("%d", (int)r->id);
        zdbg_table_next_column();
        zdbg_text("%s", kind_name(r->kind));
        zdbg_table_next_column();
        zdbg_text("%d", r->type);
        zdbg_table_next_column();
        zdbg_text("%d", r->key);
        zdbg_table_next_column();
        zdbg_text("%.2f %.2f %.2f", (double)r->positionCoords[0], (double)r->positionCoords[1],
                  (double)r->positionCoords[2]);
        zdbg_table_next_column();
        zdbg_text("%d", (int)r->eventTimer);
        zdbg_table_next_column();
        zdbg_text("%d", (int)r->state);
    }
    zdbg_end_table();
    zdbg_text("%d of %d records in use (* the player's)", used, RECORD_COUNT);
}

/* ---- Camera (developer) ---- */

static void vector_row(const char *label, float x, float y, float z, float w) {
    char value[96];

    snprintf(value, sizeof(value), "%.3f %.3f %.3f %.3f", (double)x, (double)y, (double)z, (double)w);
    zdbg_value_row(label, value, ZDBG_STATE_PLAIN);
}

static void draw_camera(void *user) {
    const GameWorkCamera *c = &x2_gameWork.camera;
    const XglCamera *studio;
    char value[96];
    (void)user;

    if (!x2_debug_in_game()) {
        zdbg_text("The game is not in a play session.");
        return;
    }
    if (zdbg_begin_table("camera", 2, 0)) {
        snprintf(value, sizeof(value), "0x%x", (unsigned int)c->flags);
        zdbg_value_row("flags", value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "type %d, record %d, track %d", c->cameraType, c->recordIndex, c->trackIndex);
        zdbg_value_row("camera", value, ZDBG_STATE_PLAIN);
        vector_row("position (w: field of view)", c->range.cameraPosition.x, c->range.cameraPosition.y,
                   c->range.cameraPosition.z, c->range.cameraPosition.w);
        vector_row("look-at (w: roll)", c->range.lookAt.x, c->range.lookAt.y, c->range.lookAt.z, c->range.lookAt.w);
        vector_row("angles (x pitch, y yaw, w distance)", c->range.angles.x, c->range.angles.y, c->range.angles.z,
                   c->range.angles.w);
        snprintf(value, sizeof(value), "%d, sub %d", c->range.anchorIndex, (int)c->range.anchorSubIndex);
        zdbg_value_row("anchor", value, ZDBG_STATE_PLAIN);
        snprintf(value, sizeof(value), "%.3f", (double)c->range.northAngle);
        zdbg_value_row("north angle", value, ZDBG_STATE_PLAIN);
        studio = x2_xglStudioGetCamera2(0);
        if (studio != 0) {
            snprintf(value, sizeof(value), "state %u, active %u", studio->state, studio->active);
            zdbg_value_row("studio camera 0", value, ZDBG_STATE_PLAIN);
            vector_row("drawn position", studio->travel.position.x, studio->travel.position.y,
                       studio->travel.position.z, 1.0f);
            snprintf(value, sizeof(value), "%.3f %.3f %.3f, fov %.3f", (double)studio->travel.rotation.x,
                     (double)studio->travel.rotation.y, (double)studio->travel.rotation.z,
                     (double)studio->travel.fov);
            zdbg_value_row("drawn rotation", value, ZDBG_STATE_PLAIN);
        }
        zdbg_value_row("free camera replaces the picture", x2_freecam_replacing() ? "yes" : "no",
                       x2_freecam_replacing() ? ZDBG_STATE_WARNING : ZDBG_STATE_PLAIN);
        zdbg_end_table();
    }
}

/* ---- Watch values ---- */

static double watch_map(void *user) {
    (void)user;
    return x2_debug_in_game() ? (double)x2_gameWork.mapId : -1.0;
}

static double watch_next_map(void *user) {
    (void)user;
    return x2_debug_in_game() ? (double)x2_gameWork.nextMap : -1.0;
}

static double watch_entry(void *user) {
    (void)user;
    return x2_debug_in_game() ? (double)x2_gameWork.entryKey : -1.0;
}

static double watch_control(void *user) {
    (void)user;
    return x2_debug_in_game() ? (double)(unsigned int)x2_gameWork.control : 0.0;
}

static void text_control(void *user, char *out, size_t size) {
    (void)user;
    snprintf(out, size, "0x%x", x2_debug_in_game() ? (unsigned int)x2_gameWork.control : 0u);
}

static double watch_balance(void *user) {
    (void)user;
    return x2_debug_in_game() ? (double)x2_msgBalanceGet() : 0.0;
}

static double watch_actors(void *user) {
    int i, used = 0;
    (void)user;

    if (!x2_debug_in_game() || x2_XenoActorActiveTable == 0)
        return 0.0;
    for (i = 0; i < x2_XenoActorPoolCount; i++)
        used += x2_XenoActorActiveTable[i] != 0;
    return (double)used;
}

static double watch_records(void *user) {
    int i, used = 0;
    (void)user;

    if (!x2_debug_in_game())
        return 0.0;
    for (i = 0; i < RECORD_COUNT; i++)
        used += x2_uwamonoRecords[i].kind != MAP_KIND_FREE;
    return (double)used;
}

static double watch_threads(void *user) {
    const SbThread *table = x2_sbThreadTableGet();
    int i, used = 0;
    (void)user;

    for (i = 0; table != 0 && i < SB_THREAD_COUNT; i++)
        used += table[i].image != 0;
    return (double)used;
}

static void add_panel(const char *id, const char *title, const char *group, ZdbgAudience audience, const char *help,
                      void (*draw)(void *user), unsigned flags) {
    ZdbgPanelDesc desc = {0};

    desc.id = id;
    desc.title_key = title;
    desc.group = group;
    desc.audience = audience;
    desc.help_key = help;
    desc.draw = draw;
    desc.flags = flags;
    zdbg_add_panel(&desc);
}

static void add_watch(const char *id, const char *label, ZdbgUnit unit, double limit, double (*get)(void *),
                      void (*text_of)(void *, char *, size_t)) {
    ZdbgWatchDesc watch = {0};

    watch.id = id;
    watch.label_key = label;
    watch.group = ZDBG_GROUP_STATE;
    watch.unit = unit;
    watch.limit = limit;
    watch.warn_at = limit > 0 ? limit * 0.9 : 0;
    watch.error_at = limit;
    watch.get = get;
    watch.text = text_of;
    zdbg_add_watch(&watch);
}

void x2_debug_panels_register(void) {
    ZdbgDetectorDesc detector = {0};

    add_panel("x2.where", "x2.debug.panel.where", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, "x2.debug.panel.where.help",
              draw_where, 0);
    add_panel("x2.tester", "x2.debug.panel.tester", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, "x2.debug.panel.tester.help",
              draw_tester, ZDBG_CHANGES_GAME);
    add_panel("x2.party", "x2.debug.panel.party", ZDBG_GROUP_TEST, ZDBG_FOR_TESTER, "x2.debug.panel.party.help",
              draw_party, 0);
    add_panel("x2.flags", "Flags", ZDBG_GROUP_STATE, ZDBG_FOR_DEVELOPER,
              "The script flags (the save image's bit area), the event flags of gameWork and their changes.",
              draw_flags, 0);
    add_panel("x2.actors", "Actor pool", ZDBG_GROUP_STATE, ZDBG_FOR_DEVELOPER,
              "The actors of the pool (map characters, enemies, party members, cut scene models) with their records.",
              draw_actors, 0);
    add_panel("x2.objects", "Map object records", ZDBG_GROUP_STATE, ZDBG_FOR_DEVELOPER,
              "The map object records (uwamonoRecords): the player, characters, models, movers and effects.",
              draw_objects, 0);
    add_panel("x2.camera", "Camera", ZDBG_GROUP_GRAPHICS, ZDBG_FOR_DEVELOPER,
              "The game camera's records, and the studio camera the picture is drawn with.", draw_camera, 0);

    /* A check of the program's turn that only reads: the flag changes. */
    detector.id = "x2.flags.changes";
    detector.label_key = "Records the changes of the flags for the Flags panel";
    detector.audience = ZDBG_FOR_DEVELOPER;
    detector.check = flags_track;
    zdbg_add_detector(&detector);

    add_watch("x2.map", "Current place", ZDBG_UNIT_NONE, 0, watch_map, 0);
    add_watch("x2.next_map", "Next place (-1 none)", ZDBG_UNIT_NONE, 0, watch_next_map, 0);
    add_watch("x2.entry_key", "Entry key", ZDBG_UNIT_NONE, 0, watch_entry, 0);
    add_watch("x2.control", "Control word", ZDBG_UNIT_NONE, 0, watch_control, text_control);
    add_watch("x2.balance", "Balance", ZDBG_UNIT_NONE, 0, watch_balance, 0);
    add_watch("x2.actors_in_use", "Actor pool slots in use", ZDBG_UNIT_COUNT, 0, watch_actors, 0);
    add_watch("x2.records_in_use", "Map object records in use", ZDBG_UNIT_COUNT, 256, watch_records, 0);
    add_watch("x2.script_threads_in_use", "Script threads in use", ZDBG_UNIT_COUNT, 80, watch_threads, 0);
}
