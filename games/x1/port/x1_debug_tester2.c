/* The game's tester panels of the debug overlay, part 2 (x1_debug_actions.h): equipment,
 * abilities (ethers, skills, tech attacks), A.G.W.S., story flags, events and movies, the
 * original's collision display, the sound test and the text check.
 *
 * The panels only read the game's records. A button queues a request of an action
 * (x1_debug_actions2.c) with the same text the console and the command line take. Names come
 * from the game's own tables. */
#include "x1_debug_actions.h"

#include "x1_debug_text.h"
#include "x1_files.h"
#include "x1_overlay.h"
#include "main/data.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/menu_1.h"
#include "main/party.h"
#include "main/save_block.h"
#include "main/xgl_sound.h"

#include "zohar/zdbg_content.h"
#include "zohar/zfs.h"
#include "zohar/zrt.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

/* main/menu_1.c, main/menu_para_pt_rate_get.c, main/karakama_test.c */
int x1_MenuScenarioNoGet(void);
int x1_MenuWeaponEquipCheck(int charId, int weaponId);
int x1_MenuAccessoryEquipCheck(int charId, int accessoryId, int slotIndex);
int x1_MenuFrameEquipCheck(int charId, int frameId);
int x1_MenuEngineEquipCheck(int charId, int engineId);
int x1_xglFlagsGet(int bit_offset, int bit_count);
extern unsigned char x1_SaveData[];
extern signed char x1_collflg;
extern signed char x1_dispflg;
extern signed char x1_lineflg;

/* ov01 */
void *x1_dataUnitOrgGet(int unitOrgId);

#define OVERLAY_FIELD 1
#define COLOR_DIM 0xFFA0A0A0u
#define COLOR_GOOD 0xFF60E060u
#define COLOR_WARN 0xFF40C0FFu
#define TEXT_SIZE 256

/* ---- Small helpers ---- */

static const char *text(const char *key) {
    return zstr_get(key);
}

static void format1(char *out, size_t size, const char *key, const char *a) {
    const char *args[1] = {a};
    x1_debug_format(out, size, 0, key, args, 1);
}

static void format2(char *out, size_t size, const char *key, const char *a, const char *b) {
    const char *args[2] = {a, b};
    x1_debug_format(out, size, 0, key, args, 2);
}

static int in_field(void) {
    return x1_overlay_current() == OVERLAY_FIELD;
}

static const char *need_field(void *user) {
    (void)user;
    return in_field() ? 0 : "x1.debug.wait.not_field";
}

/* The line of the last request and the gate's state, as the part 1 panels show it. */
static void status_line(void) {
    const char *wait = x1_debug_gate_wait_reason();
    int pending = zdbg_actions_pending_count();
    int records = zdbg_action_record_count();
    ZdbgActionRecord record;
    char line[TEXT_SIZE * 2], number[16];

    if (wait) {
        format1(line, sizeof(line), "x1.debug.gate.waits", text(wait));
        zdbg_text_wrapped("%s", line);
    } else {
        zdbg_text_colored(COLOR_GOOD, "%s", text("x1.debug.gate.ready"));
    }
    zdbg_tooltip(text("x1.debug.gate.help"));
    if (pending > 0) {
        snprintf(number, sizeof(number), "%d", pending);
        format1(line, sizeof(line), "x1.debug.gate.pending", number);
        zdbg_text_colored(COLOR_WARN, "%s", line);
    }
    if (records > 0 && zdbg_action_record(records - 1, &record)) {
        format2(line, sizeof(line), "x1.debug.gate.last", record.line, x1_debug_result_translated(record.result));
        if (record.status != Z_OK)
            zdbg_badge(text("x1.debug.gate.refused"), ZDBG_STATE_WARNING);
        zdbg_text_wrapped("%s", line);
    }
    zdbg_separator();
}

static void request(const char *line) {
    zdbg_action_request(line);
}

static void name_or_none(char *out, size_t size, const char *name, int id) {
    if (id == 0)
        snprintf(out, size, "%s", text("x1.debug.none"));
    else if (name)
        snprintf(out, size, "%s (%d)", name, id);
    else
        snprintf(out, size, "%d", id);
}

static int sCharacter = 1;

/* The character list of the panels: the playable characters. Returns the record or null. */
static MenuUnitOrg *character_combo(void) {
    static ZdbgChoice characters[16];
    int count = x1_debug_playable_choices(characters, 16);

    zdbg_combo(text("x1.debug.character.who"), characters, count, &sCharacter);
    if (sCharacter < 1 || sCharacter > 7)
        sCharacter = 1;
    return (MenuUnitOrg *)x1_dataUnitOrgGet(sCharacter);
}

/* ---- Equipment ---- */

static int sAccessorySlot = 1;

static void draw_equipment(void *user) {
    char value[TEXT_SIZE], line[160], label[96];
    const MenuUnitOrg *org;
    int slot, id, shown;
    (void)user;

    status_line();
    org = character_combo();
    if (!org)
        return;
    if (zdbg_begin_table("equipped", 2, 0)) {
        id = org->weapon[sCharacter == 2 || sCharacter == 5 ? 1 : 0];
        name_or_none(value, sizeof(value), x1_debug_item_name(ITEM_CATEGORY_WEAPON, id), id);
        zdbg_value_row(text("x1.debug.equip.weapon"), value, ZDBG_STATE_PLAIN);
        for (slot = 0; slot < 3; slot++) {
            char number[8];
            id = org->accessory[slot];
            snprintf(number, sizeof(number), "%d", slot + 1);
            format1(label, sizeof(label), "x1.debug.equip.accessory_slot", number);
            name_or_none(value, sizeof(value), x1_debug_item_name(ITEM_CATEGORY_ACCESSORY, id), id);
            zdbg_value_row(label, value, ZDBG_STATE_PLAIN);
        }
        zdbg_end_table();
    }
    zdbg_text_wrapped("%s", text("x1.debug.equip.intro"));
    if (zdbg_collapsing_header(text("x1.debug.equip.weapons"), true)) {
        shown = 0;
        for (id = 1; id <= x1_debug_item_last_id(ITEM_CATEGORY_WEAPON); id++) {
            const char *name;
            int held = x1_dataBoxChk(ITEM_CATEGORY_WEAPON, id);
            if (held <= 0 || !x1_MenuWeaponEquipCheck(sCharacter, id))
                continue;
            name = x1_debug_item_name(ITEM_CATEGORY_WEAPON, id);
            snprintf(label, sizeof(label), "%s (%d) x%d##w%d", name ? name : "?", id, held, id);
            if (zdbg_button(label)) {
                snprintf(line, sizeof(line), "x1.equip_weapon character=%d weapon=%d", sCharacter, id);
                request(line);
            }
            zdbg_tooltip(text("x1.debug.action.equip_weapon.help"));
            shown++;
        }
        if (!shown)
            zdbg_text_colored(COLOR_DIM, "%s", text("x1.debug.equip.no_weapons"));
    }
    if (zdbg_collapsing_header(text("x1.debug.equip.accessories"), true)) {
        zdbg_input_int(text("x1.debug.equip.slot"), &sAccessorySlot);
        sAccessorySlot = sAccessorySlot < 1 ? 1 : sAccessorySlot > 3 ? 3 : sAccessorySlot;
        snprintf(line, sizeof(line), "x1.equip_accessory character=%d slot=%d accessory=0", sCharacter, sAccessorySlot);
        if (zdbg_button(text("x1.debug.equip.take_off")))
            request(line);
        shown = 0;
        for (id = 1; id <= x1_debug_item_last_id(ITEM_CATEGORY_ACCESSORY); id++) {
            const char *name;
            int held = x1_dataBoxChk(ITEM_CATEGORY_ACCESSORY, id);
            if (held <= 0 || !x1_MenuAccessoryEquipCheck(sCharacter, id, -1))
                continue;
            name = x1_debug_item_name(ITEM_CATEGORY_ACCESSORY, id);
            snprintf(label, sizeof(label), "%s (%d) x%d##a%d", name ? name : "?", id, held, id);
            if (zdbg_button(label)) {
                snprintf(line, sizeof(line), "x1.equip_accessory character=%d slot=%d accessory=%d", sCharacter,
                         sAccessorySlot, id);
                request(line);
            }
            zdbg_tooltip(text("x1.debug.action.equip_accessory.help"));
            shown++;
        }
        if (!shown)
            zdbg_text_colored(COLOR_DIM, "%s", text("x1.debug.equip.no_accessories"));
    }
}

/* ---- Abilities ---- */

static int sAbilityKind = X1_ABILITY_ETHER, sAbilitySlot = 1;

static void draw_abilities(void *user) {
    static const struct {
        int kind;
        const char *key, *word;
        int slots;
    } kinds[3] = {
        {X1_ABILITY_ETHER, "x1.debug.ability.ethers", "ether", 12},
        {X1_ABILITY_SKILL, "x1.debug.ability.skills", "skill", 3},
        {X1_ABILITY_TECH, "x1.debug.ability.techs", "tech", 6},
    };
    static ZdbgChoice kindChoices[3];
    const MenuUnitOrg *org;
    const short *slots;
    char value[TEXT_SIZE], line[160], label[96];
    int i, id, first = 1, last, slot_count, k = 0;
    (void)user;

    status_line();
    org = character_combo();
    if (!org)
        return;
    for (i = 0; i < 3; i++) {
        kindChoices[i].value = kinds[i].kind;
        kindChoices[i].name = kinds[i].word;
        kindChoices[i].label = text(kinds[i].key);
        if (kinds[i].kind == sAbilityKind)
            k = i;
    }
    zdbg_combo(text("x1.debug.ability.kind"), kindChoices, 3, &sAbilityKind);
    slot_count = kinds[k].slots;
    slots = sAbilityKind == X1_ABILITY_ETHER ? org->etherId : sAbilityKind == X1_ABILITY_SKILL ? org->skillId : org->techniqueId;
    if (zdbg_begin_table("slots", 2, 0)) {
        for (i = 0; i < slot_count; i++) {
            char number[8];
            snprintf(number, sizeof(number), "%d", i + 1);
            format1(label, sizeof(label), "x1.debug.ability.slot", number);
            name_or_none(value, sizeof(value), slots[i] ? x1_debug_ability_name(sAbilityKind, slots[i]) : 0, slots[i]);
            zdbg_value_row(label, value, slots[i] ? ZDBG_STATE_PLAIN : ZDBG_STATE_INACTIVE);
        }
        zdbg_end_table();
    }
    zdbg_input_int(text("x1.debug.ability.target_slot"), &sAbilitySlot);
    sAbilitySlot = sAbilitySlot < 1 ? 1 : sAbilitySlot > slot_count ? slot_count : sAbilitySlot;
    snprintf(line, sizeof(line), "x1.set_ability character=%d kind=%s slot=%d id=0", sCharacter, kinds[k].word,
             sAbilitySlot);
    if (zdbg_button(text("x1.debug.ability.clear_slot")))
        request(line);
    if (sAbilityKind == X1_ABILITY_ETHER || sAbilityKind == X1_ABILITY_TECH) {
        zdbg_badge(text("x1.debug.attention"), ZDBG_STATE_WARNING);
        zdbg_text_wrapped("%s", text(sAbilityKind == X1_ABILITY_ETHER ? "x1.debug.ability.ether_rules"
                                                                       : "x1.debug.ability.tech_rules"));
    }
    zdbg_separator();
    last = x1_debug_ability_last(sAbilityKind);
    if (sAbilityKind == X1_ABILITY_TECH && !x1_debug_tech_range(sCharacter, &first, &last))
        return;
    if (zdbg_begin_table("abilities", 3, 260)) {
        zdbg_table_column(text("x1.debug.ability.name_column"));
        zdbg_table_column(text("x1.debug.ability.learned_column"));
        zdbg_table_column(text("x1.debug.ability.do_column"));
        zdbg_table_headers();
        for (id = first; id <= last; id++) {
            const char *name = x1_debug_ability_name(sAbilityKind, id);
            int learned;
            if (!name)
                continue;
            learned = x1_debug_ability_learned(sCharacter, sAbilityKind, id);
            zdbg_push_id(id);
            zdbg_table_next_row();
            zdbg_table_next_column();
            zdbg_text("%s", name);
            zdbg_same_line();
            zdbg_text_colored(COLOR_DIM, "%d", id);
            zdbg_table_next_column();
            zdbg_text_state(learned ? ZDBG_STATE_GOOD : ZDBG_STATE_INACTIVE, "%s",
                            text(learned ? "x1.debug.ability.yes" : "x1.debug.ability.no"));
            zdbg_table_next_column();
            if (!learned) {
                if (zdbg_button(text("x1.debug.ability.learn"))) {
                    snprintf(line, sizeof(line), "x1.learn character=%d kind=%s id=%d", sCharacter, kinds[k].word, id);
                    request(line);
                }
                zdbg_tooltip(text("x1.debug.action.learn.help"));
            } else {
                if (zdbg_button(text("x1.debug.ability.put_in_slot"))) {
                    snprintf(line, sizeof(line), "x1.set_ability character=%d kind=%s slot=%d id=%d", sCharacter,
                             kinds[k].word, sAbilitySlot, id);
                    request(line);
                }
                zdbg_tooltip(text("x1.debug.action.set_ability.help"));
            }
            zdbg_pop_id();
        }
        zdbg_end_table();
    }
}

/* ---- A.G.W.S. ---- */

static int sAgws = 17, sPartKind = X1_ABILITY_FRAME, sAgwsHp = -1;

static void draw_agws(void *user) {
    static ZdbgChoice units[16];
    static ZdbgChoice partKinds[2];
    char value[TEXT_SIZE], line[160], label[96];
    int count, i, id;
    (void)user;

    status_line();
    count = x1_debug_agws_choices(units, 16);
    if (zdbg_begin_table("units", 5, 220)) {
        zdbg_table_column(text("x1.debug.agws.unit_column"));
        zdbg_table_column(text("x1.debug.agws.owned_column"));
        zdbg_table_column(text("x1.debug.agws.frame_column"));
        zdbg_table_column(text("x1.debug.agws.engine_column"));
        zdbg_table_column(text("x1.debug.agws.hp_column"));
        zdbg_table_headers();
        for (i = 0; i < count; i++) {
            const MenuUnitOrg *org = (const MenuUnitOrg *)x1_dataUnitOrgGet(units[i].value);
            bool owned = x1_PartyTakeAgwsCheck(units[i].value) != 0;
            zdbg_push_id(units[i].value);
            zdbg_table_next_row();
            zdbg_table_next_column();
            zdbg_text("%s", units[i].label);
            zdbg_table_next_column();
            if (zdbg_checkbox("##owned", &owned)) {
                snprintf(line, sizeof(line), "x1.agws_own unit=%d own=%d", units[i].value, owned ? 1 : 0);
                request(line);
            }
            zdbg_tooltip(text("x1.debug.action.agws_own.help"));
            zdbg_table_next_column();
            name_or_none(value, sizeof(value), x1_debug_ability_name(X1_ABILITY_FRAME, org->frameId), org->frameId);
            zdbg_text("%s", value);
            zdbg_table_next_column();
            name_or_none(value, sizeof(value), x1_debug_ability_name(X1_ABILITY_ENGINE, org->engineId), org->engineId);
            zdbg_text("%s", value);
            zdbg_table_next_column();
            zdbg_text("%d / %d", org->hp, org->maxHp);
            zdbg_tooltip(text("x1.debug.agws.hp_column.help"));
            zdbg_pop_id();
        }
        zdbg_end_table();
    }
    zdbg_separator();
    zdbg_combo(text("x1.debug.agws.unit"), units, count, &sAgws);
    partKinds[0].value = X1_ABILITY_FRAME;
    partKinds[0].name = "frame";
    partKinds[0].label = text("x1.debug.agws.frame_column");
    partKinds[1].value = X1_ABILITY_ENGINE;
    partKinds[1].name = "engine";
    partKinds[1].label = text("x1.debug.agws.engine_column");
    zdbg_combo(text("x1.debug.agws.part_kind"), partKinds, 2, &sPartKind);
    zdbg_text_wrapped("%s", text("x1.debug.agws.parts_intro"));
    for (id = 1; id <= x1_debug_ability_last(sPartKind); id++) {
        const char *name = x1_debug_ability_name(sPartKind, id);
        int fits = sPartKind == X1_ABILITY_FRAME ? x1_MenuFrameEquipCheck(sAgws, id) : x1_MenuEngineEquipCheck(sAgws, id);
        if (!name || !fits)
            continue;
        snprintf(label, sizeof(label), "%s (%d)##p%d", name, id, id);
        if (zdbg_button(label)) {
            snprintf(line, sizeof(line), "x1.agws_part unit=%d kind=%s part=%d", sAgws,
                     sPartKind == X1_ABILITY_FRAME ? "frame" : "engine", id);
            request(line);
        }
        zdbg_tooltip(text("x1.debug.action.agws_part.help"));
    }
    zdbg_separator();
    zdbg_input_int(text("x1.debug.agws.new_hp"), &sAgwsHp);
    zdbg_tooltip(text("x1.debug.action.agws_hp.help"));
    snprintf(line, sizeof(line), "x1.agws_hp unit=%d hp=%d", sAgws, sAgwsHp < -1 ? -1 : sAgwsHp);
    if (zdbg_button(text("x1.debug.agws.set_hp")))
        request(line);
}

/* ---- Story flags ---- */

#define FLAG_BYTES X1_SAVE_FLAGS_SIZE
#define CHANGE_LOG 64

static unsigned char sFlagSeen[FLAG_BYTES];
static int sFlagSeenValid;
static struct {
    uint64_t frame;
    int bit;
    int was, now;
} sChanges[CHANGE_LOG];
static int sChangeCount;
static int sFlagBit, sFlagCount = 1, sFlagValue = 1;
static bool sOnlySet = true;

/* The flag bytes that changed since the panel last drew, bit by bit, into the change log. */
static void track_changes(void) {
    const unsigned char *flags = x1_SaveData + X1_SAVE_FLAGS;
    int i, b;

    if (!sFlagSeenValid) {
        memcpy(sFlagSeen, flags, FLAG_BYTES);
        sFlagSeenValid = 1;
        return;
    }
    for (i = 0; i < FLAG_BYTES; i++) {
        unsigned char diff = (unsigned char)(flags[i] ^ sFlagSeen[i]);
        if (!diff)
            continue;
        for (b = 0; b < 8; b++) {
            int slot;
            if (!(diff >> b & 1))
                continue;
            slot = sChangeCount % CHANGE_LOG;
            sChanges[slot].frame = zrt_clock_frame_count();
            sChanges[slot].bit = i * 8 + b;
            sChanges[slot].was = sFlagSeen[i] >> b & 1;
            sChanges[slot].now = flags[i] >> b & 1;
            sChangeCount++;
        }
        sFlagSeen[i] = flags[i];
    }
}

static void draw_story_flags(void *user) {
    char value[TEXT_SIZE], line[TEXT_SIZE * 4], number[32], second[32];
    int calls, fields, i, shown = 0;
    (void)user;

    status_line();
    track_changes();
    snprintf(number, sizeof(number), "%d", x1_MenuScenarioNoGet());
    format1(line, sizeof(line), "x1.debug.flags.story", number);
    zdbg_text("%s", line);
    zdbg_tooltip(text("x1.debug.where.story.help"));
    calls = x1_debug_flag_scripts_build();
    snprintf(number, sizeof(number), "%d", calls);
    snprintf(second, sizeof(second), "%d", x1_debug_flag_scripts_volumes());
    format2(line, sizeof(line), "x1.debug.flags.index", number, second);
    zdbg_text_wrapped("%s", line);
    snprintf(number, sizeof(number), "%d", x1_debug_flag_scripts_computed());
    format1(line, sizeof(line), "x1.debug.flags.computed", number);
    zdbg_text_colored(COLOR_DIM, "%s", line);
    zdbg_separator();
    /* One flag field. */
    zdbg_input_int(text("x1.debug.flags.bit"), &sFlagBit);
    zdbg_input_int(text("x1.debug.flags.count"), &sFlagCount);
    sFlagCount = sFlagCount < 1 ? 1 : sFlagCount > 32 ? 32 : sFlagCount;
    sFlagBit = sFlagBit < 0 ? 0 : sFlagBit > FLAG_BYTES * 8 - sFlagCount ? FLAG_BYTES * 8 - sFlagCount : sFlagBit;
    snprintf(number, sizeof(number), "%d", x1_xglFlagsGet(sFlagBit, sFlagCount));
    format1(line, sizeof(line), "x1.debug.flags.value_now", number);
    zdbg_text("%s", line);
    if (x1_debug_flag_scripts_text(sFlagBit, sFlagCount, 0, value, sizeof(value)) > 0)
        format1(line, sizeof(line), "x1.debug.flags.scripts", value);
    else
        snprintf(line, sizeof(line), "%s", text("x1.debug.flags.no_scripts"));
    zdbg_text_wrapped("%s", line);
    zdbg_input_int(text("x1.debug.flags.new_value"), &sFlagValue);
    snprintf(line, sizeof(line), "x1.flag bit=%d count=%d value=%d", sFlagBit, sFlagCount, sFlagValue);
    if (zdbg_button(text("x1.debug.flags.set")))
        request(line);
    zdbg_tooltip(line);
    zdbg_same_line();
    snprintf(line, sizeof(line), "x1.flag bit=%d count=%d value=0", sFlagBit, sFlagCount);
    if (zdbg_button(text("x1.debug.flags.clear")))
        request(line);
    zdbg_tooltip(line);
    zdbg_badge(text("x1.debug.attention"), ZDBG_STATE_WARNING);
    zdbg_text_wrapped("%s", text("x1.debug.flags.warning"));
    if (zdbg_button(text("x1.debug.flags.keep")))
        request("x1.flags_copy keep=1");
    zdbg_tooltip(text("x1.debug.action.flags_copy.help"));
    zdbg_same_line();
    zdbg_begin_disabled(x1_debug_flags_copy_kept() ? 0 : text("x1.debug.flags.no_copy"));
    if (zdbg_button(text("x1.debug.flags.restore")))
        request("x1.flags_copy keep=0");
    zdbg_end_disabled();
    /* The fields the scripts name. */
    if (zdbg_collapsing_header(text("x1.debug.flags.used"), true)) {
        zdbg_checkbox(text("x1.debug.flags.only_set"), &sOnlySet);
        fields = x1_debug_flag_scripts_field_count();
        if (zdbg_begin_table("fields", 3, 240)) {
            zdbg_table_column(text("x1.debug.flags.field_column"));
            zdbg_table_column(text("x1.debug.flags.value_column"));
            zdbg_table_column(text("x1.debug.flags.scripts_column"));
            zdbg_table_headers();
            for (i = 0; i < fields && shown < 500; i++) {
                int bit, count, v;
                if (!x1_debug_flag_scripts_used(i, &bit, &count))
                    break;
                v = x1_xglFlagsGet(bit, count);
                if (sOnlySet && v == 0)
                    continue;
                zdbg_push_id(i);
                zdbg_table_next_row();
                zdbg_table_next_column();
                if (count == 1)
                    snprintf(value, sizeof(value), "%d", bit);
                else
                    snprintf(value, sizeof(value), "%d+%d", bit, count);
                if (zdbg_selectable(value, bit == sFlagBit)) {
                    sFlagBit = bit;
                    sFlagCount = count;
                }
                zdbg_table_next_column();
                zdbg_text("%d", v);
                zdbg_table_next_column();
                x1_debug_flag_scripts_text(bit, count, 0, value, sizeof(value));
                zdbg_text("%s", value);
                zdbg_pop_id();
                shown++;
            }
            zdbg_end_table();
        }
    }
    if (zdbg_collapsing_header(text("x1.debug.flags.changes"), true)) {
        int first = sChangeCount > CHANGE_LOG ? sChangeCount - CHANGE_LOG : 0;
        if (sChangeCount == 0)
            zdbg_text_colored(COLOR_DIM, "%s", text("x1.debug.flags.no_changes"));
        for (i = sChangeCount - 1; i >= first; i--) {
            const char *args[4];
            char bit[16], was[8], now[8], frame[24];
            int slot = i % CHANGE_LOG;
            snprintf(bit, sizeof(bit), "%d", sChanges[slot].bit);
            snprintf(was, sizeof(was), "%d", sChanges[slot].was);
            snprintf(now, sizeof(now), "%d", sChanges[slot].now);
            args[0] = bit;
            args[1] = was;
            args[2] = now;
            snprintf(frame, sizeof(frame), "%llu", (unsigned long long)sChanges[slot].frame);
            args[3] = frame;
            x1_debug_format(line, sizeof(line), 0, "x1.debug.flags.change", args, 4);
            zdbg_text("%s", line);
        }
    }
}

/* ---- Events and movies ---- */

static int sEvent = -1, sMovie;

static void draw_events(void *user) {
    static ZdbgChoice scenes[1200], events[600], movies[128];
    char line[160], scene[16];
    int count, i, n = 0, origin, entrance;
    (void)user;

    status_line();
    count = x1_debug_scene_choices(scenes, 1200);
    for (i = 0; i < count && n < 600; i++) {
        if (scenes[i].value & 0x10000000)
            events[n++] = scenes[i];
    }
    if (sEvent < 0 && n > 0)
        sEvent = events[0].value;
    zdbg_text_wrapped("%s", text("x1.debug.events.intro"));
    zdbg_combo(text("x1.debug.events.event"), events, n, &sEvent);
    snprintf(scene, sizeof(scene), "ev%04d", (sEvent & 0x0FFFFFFF) % 10000);
    snprintf(line, sizeof(line), "x1.travel scene=%s entrance=-1", scene);
    if (zdbg_button(text("x1.debug.events.play")))
        request(line);
    zdbg_tooltip(line);
    zdbg_badge(text("x1.debug.attention"), ZDBG_STATE_WARNING);
    zdbg_text_wrapped("%s", text("x1.debug.travel.event_warning"));
    if (x1_debug_travel_origin(&origin, &entrance)) {
        char where[48];
        snprintf(where, sizeof(where), "cf%04d", origin % 10000);
        format1(line, sizeof(line), "x1.debug.events.back", where);
        if (zdbg_button(line))
            request("x1.travel_back");
        zdbg_tooltip(text("x1.debug.action.travel_back.help"));
    } else {
        zdbg_text_colored(COLOR_DIM, "%s", text("x1.debug.events.back_none"));
    }
    zdbg_separator();
    count = x1_debug_movie_count();
    for (i = 0; i < count && i < 128; i++) {
        movies[i].value = i;
        movies[i].name = x1_debug_movie_name(i);
        movies[i].label = x1_debug_movie_name(i);
    }
    zdbg_combo(text("x1.debug.events.movie"), movies, count, &sMovie);
    snprintf(line, sizeof(line), "x1.movie name=%s", x1_debug_movie_name(sMovie) ? x1_debug_movie_name(sMovie) : "");
    if (zdbg_button(text("x1.debug.events.play_movie")))
        request(line);
    zdbg_tooltip(line);
    zdbg_text_wrapped("%s", text("x1.debug.events.movie_return"));
}

/* ---- Collision and triggers ---- */

static void draw_collision(void *user) {
    bool collision = x1_collflg != 0, objects = x1_dispflg != 0, shots = x1_lineflg != 0;
    bool tags = (x1_GameLoopState.flags & GAME_FLAG_DISP_TAG) != 0;
    bool changed = false;
    char line[128];
    (void)user;

    status_line();
    zdbg_text_wrapped("%s", text("x1.debug.display.intro"));
    changed |= zdbg_checkbox(text("x1.debug.display.collision"), &collision);
    zdbg_tooltip(text("x1.debug.display.collision.help"));
    changed |= zdbg_checkbox(text("x1.debug.display.objects"), &objects);
    zdbg_tooltip(text("x1.debug.display.objects.help"));
    changed |= zdbg_checkbox(text("x1.debug.display.shots"), &shots);
    zdbg_tooltip(text("x1.debug.display.shots.help"));
    changed |= zdbg_checkbox(text("x1.debug.display.tags"), &tags);
    zdbg_tooltip(text("x1.debug.display.tags.help"));
    zdbg_text_wrapped("%s", text("x1.debug.display.needs_debug"));
    if (changed) {
        snprintf(line, sizeof(line), "x1.display collision=%d objects=%d shots=%d tags=%d", collision, objects, shots,
                 tags);
        request(line);
    }
    zdbg_separator();
    zdbg_text_wrapped("%s", text("x1.debug.display.not_feasible"));
    if (zdbg_button(text("x1.world.open_world")))
        zdbg_action_request("base.panel panel=base.world open=1");
}

/* ---- Sound test ---- */

static int sBank, sEffect, sVolume = 127, sPan = 64, sVoice = 1, sChannel;

static void draw_sound(void *user) {
    char line[160], label[64];
    int i, any = 0;
    (void)user;

    status_line();
    zdbg_text_wrapped("%s", text("x1.debug.sound.intro"));
    if (zdbg_collapsing_header(text("x1.debug.sound.effects"), true)) {
        zdbg_text("%s", text("x1.debug.sound.banks"));
        for (i = 0; i < SOUND_EFFECT_BANKS; i++) {
            if (x1_SoundWork.effect_banks[i].handle == SOUND_HANDLE_NONE)
                continue;
            snprintf(label, sizeof(label), "%d##bank%d", i, i);
            if (any)
                zdbg_same_line();
            if (zdbg_selectable(label, sBank == i))
                sBank = i;
            any = 1;
        }
        if (!any)
            zdbg_text_colored(COLOR_DIM, "%s", text("x1.debug.sound.no_banks"));
        zdbg_input_int(text("x1.debug.sound.bank"), &sBank);
        zdbg_input_int(text("x1.debug.sound.effect"), &sEffect);
        zdbg_input_int(text("x1.debug.sound.volume"), &sVolume);
        zdbg_input_int(text("x1.debug.sound.pan"), &sPan);
        sBank = sBank < 0 ? 0 : sBank > SOUND_EFFECT_BANKS - 1 ? SOUND_EFFECT_BANKS - 1 : sBank;
        sEffect = sEffect < 0 ? 0 : sEffect > 0xFFFF ? 0xFFFF : sEffect;
        sVolume = sVolume < 0 ? 0 : sVolume > 127 ? 127 : sVolume;
        sPan = sPan < 0 ? 0 : sPan > 127 ? 127 : sPan;
        snprintf(line, sizeof(line), "x1.sound_effect bank=%d id=%d volume=%d pan=%d", sBank, sEffect, sVolume, sPan);
        if (zdbg_button(text("x1.debug.sound.play_effect")))
            request(line);
        zdbg_tooltip(line);
    }
    if (zdbg_collapsing_header(text("x1.debug.sound.voices"), true)) {
        zdbg_input_int(text("x1.debug.sound.voice"), &sVoice);
        zdbg_tooltip(text("x1.debug.sound.voice.help"));
        sVoice = sVoice < 0 ? 0 : sVoice > 1999999 ? 1999999 : sVoice;
        snprintf(line, sizeof(line), "x1.sound_voice id=%d volume=%d", sVoice, sVolume);
        if (zdbg_button(text("x1.debug.sound.play_voice")))
            request(line);
        zdbg_tooltip(line);
    }
    if (zdbg_collapsing_header(text("x1.debug.sound.music"), true)) {
        any = 0;
        for (i = 0; i < SOUND_SEQUENCE_CHANNELS; i++) {
            if (x1_SoundWork.channels[i].sequence == SOUND_HANDLE_NONE)
                continue;
            snprintf(label, sizeof(label), "%d##channel%d", i, i);
            if (any)
                zdbg_same_line();
            if (zdbg_selectable(label, sChannel == i))
                sChannel = i;
            any = 1;
        }
        if (!any)
            zdbg_text_colored(COLOR_DIM, "%s", text("x1.debug.sound.no_music_loaded"));
        snprintf(line, sizeof(line), "x1.sound_music channel=%d volume=%d", sChannel, sVolume);
        if (zdbg_button(text("x1.debug.sound.play_music")))
            request(line);
        zdbg_tooltip(line);
        zdbg_text_wrapped("%s", text("x1.debug.sound.music_note"));
    }
    if (zdbg_button(text("x1.debug.sound.stop")))
        request("x1.sound_stop");
    zdbg_tooltip(text("x1.debug.action.sound_stop.help"));
}

/* ---- Text check ---- */

/* The units of the game text tables and the languages the reader may choose. */
static const char *const kUnits[] = {"main", "ov01", "ov02", "ov10", "ov11", "ov12", "ssd"};
static const char *const kLanguages[] = {"en", "es", "fr", "de", "it", "ja"};
#define UNIT_COUNT 7
#define LANGUAGE_COUNT 6

static int sUnit, sLanguage;
static char sFilter[64];
static char *sTable;      /* the table file of sUnit in sLanguage, read when they change */
static int sTableUnit = -1, sTableLanguage = -1;
static int sLanguageFound[LANGUAGE_COUNT], sLanguagesProbed;

static char *read_table(int unit, int language) {
    ZfsSystem *fs = x1_files_system();
    char path[64];
    ZfsFile *file;
    char *data = 0;
    int64_t size;

    snprintf(path, sizeof(path), "text\\%s.%s.txt", kUnits[unit], kLanguages[language]);
    file = fs ? zfs_open(fs, path) : 0;
    if (!file)
        return 0;
    size = zfs_size(file);
    if (size > 0 && size < (16 << 20))
        data = malloc((size_t)size + 1);
    if (data && zfs_read(file, 0, data, size) != Z_OK) {
        free(data);
        data = 0;
    }
    if (data)
        data[size] = 0;
    zfs_close(file);
    return data;
}

/* One C string literal of the table into bytes, with the escapes of C. Returns past it. */
static const char *unquote(const char *p, unsigned char *out, size_t size, size_t *used) {
    p++;
    while (*p && *p != '"') {
        unsigned int c = (unsigned char)*p++;
        if (c == '\\' && *p) {
            char e = *p++;
            if (e >= '0' && e <= '7') {
                int digits = 1;
                c = (unsigned int)(e - '0');
                while (digits < 3 && *p >= '0' && *p <= '7') {
                    c = c * 8 + (unsigned int)(*p++ - '0');
                    digits++;
                }
            } else if (e == 'x') {
                c = 0;
                while ((*p >= '0' && *p <= '9') || (*p >= 'a' && *p <= 'f') || (*p >= 'A' && *p <= 'F')) {
                    c = c * 16 + (unsigned int)(*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10);
                    p++;
                }
            } else {
                c = e == 'n' ? '\n' : e == 't' ? '\t' : e == 'r' ? '\r' : (unsigned char)e;
            }
        }
        if (*used + 1 < size)
            out[(*used)++] = (unsigned char)c;
    }
    out[*used] = 0;
    return *p == '"' ? p + 1 : p;
}

/* The bytes of a text with its control codes written out in words. */
static void resolve(const unsigned char *bytes, char *out, size_t size) {
    size_t used = 0;
    char key[48], word[96];

    out[0] = 0;
    while (*bytes && used + 1 < size) {
        if (*bytes < 32) {
            size_t operands = x1_debug_text_operands(bytes), k;
            int n = 0;
            snprintf(key, sizeof(key), "x1.debug.text.code.%d", *bytes);
            if (zstr_get(key) && strcmp(zstr_get(key), key) != 0)
                n = snprintf(word, sizeof(word), "{%s", zstr_get(key));
            else
                n = snprintf(word, sizeof(word), "{%u", *bytes);
            for (k = 1; k <= operands && bytes[k - 1] != 0 && n < (int)sizeof(word) - 6; k++)
                n += snprintf(word + n, sizeof(word) - (size_t)n, " %u", bytes[k]);
            snprintf(word + n, sizeof(word) - (size_t)n, "}");
            used += (size_t)snprintf(out + used, size - used, "%s", word);
            for (k = 0; k <= operands && *bytes; k++)
                bytes++;
            continue;
        }
        out[used++] = (char)*bytes++;
        out[used] = 0;
    }
    if (used >= size)
        out[size - 1] = 0;
}

/* The same bytes as the menus' label printer reads them (end_print.c, PrintTagFont): a first
 * code 1 aligns the label to the right, code 3 and a byte move on by that many pixels. */
static void resolve_tag(const unsigned char *bytes, char *out, size_t size) {
    size_t used = 0;

    out[0] = 0;
    if (*bytes == 1) {
        used += (size_t)snprintf(out, size, "{%s}", text("x1.debug.text.right_aligned"));
        bytes++;
    }
    while (*bytes && used + 1 < size) {
        if (*bytes == 3 && bytes[1]) {
            char number[8];
            snprintf(number, sizeof(number), "%u", bytes[1]);
            used += (size_t)snprintf(out + used, size - used, "{%s %s}", text("x1.debug.text.advance"), number);
            bytes += 2;
        } else if (*bytes < 32) {
            used += (size_t)snprintf(out + used, size - used, "{%u}", *bytes);
            bytes++;
        } else {
            out[used++] = (char)*bytes++;
            out[used] = 0;
        }
    }
    if (used >= size)
        out[size - 1] = 0;
}

static int sReader;

static void draw_text_check(void *user) {
    static ZdbgChoice units[UNIT_COUNT], languages[LANGUAGE_COUNT];
    int i, shown = 0, language_count = 0;
    const char *line;
    (void)user;

    if (!sLanguagesProbed) {
        /* The languages that have the main table: the game's own and any translation mounted. */
        for (i = 0; i < LANGUAGE_COUNT; i++) {
            char *table = read_table(0, i);
            sLanguageFound[i] = table != 0;
            free(table);
        }
        sLanguagesProbed = 1;
    }
    for (i = 0; i < UNIT_COUNT; i++) {
        units[i].value = i;
        units[i].name = kUnits[i];
        units[i].label = kUnits[i];
    }
    for (i = 0; i < LANGUAGE_COUNT; i++) {
        if (!sLanguageFound[i])
            continue;
        languages[language_count].value = i;
        languages[language_count].name = kLanguages[i];
        languages[language_count].label = kLanguages[i];
        language_count++;
    }
    zdbg_text_wrapped("%s", text("x1.debug.text.intro"));
    zdbg_combo(text("x1.debug.text.unit"), units, UNIT_COUNT, &sUnit);
    zdbg_combo(text("x1.debug.text.language"), languages, language_count, &sLanguage);
    zdbg_tooltip(text("x1.debug.text.language.help"));
    {
        static ZdbgChoice readers[2];
        readers[0].value = 0;
        readers[0].name = "font";
        readers[0].label = text("x1.debug.text.reader.font");
        readers[1].value = 1;
        readers[1].name = "labels";
        readers[1].label = text("x1.debug.text.reader.labels");
        zdbg_combo(text("x1.debug.text.reader"), readers, 2, &sReader);
        zdbg_tooltip(text("x1.debug.text.reader.help"));
    }
    zdbg_input_text(text("x1.debug.text.filter"), sFilter, sizeof(sFilter));
    if (sTableUnit != sUnit || sTableLanguage != sLanguage) {
        free(sTable);
        sTable = read_table(sUnit, sLanguage);
        sTableUnit = sUnit;
        sTableLanguage = sLanguage;
    }
    if (!sTable) {
        zdbg_text_colored(COLOR_DIM, "%s", text("x1.debug.text.no_table"));
        return;
    }
    if (!zdbg_begin_table("texts", 2, 360))
        return;
    zdbg_table_column(text("x1.debug.text.key_column"));
    zdbg_table_column(text("x1.debug.text.shown_column"));
    zdbg_table_headers();
    for (line = sTable; line && *line && shown < 400;) {
        const char *end = strchr(line, '\n');
        const char *space, *p;
        char key[96], raw[512], shown_text[512];
        unsigned char bytes[512];
        size_t used = 0, k, r = 0;

        if (*line != '#' && *line != '\n' && (space = strchr(line, ' ')) != 0 && (!end || space < end) &&
            (size_t)(space - line) < sizeof(key)) {
            memcpy(key, line, (size_t)(space - line));
            key[space - line] = 0;
            p = space + 1;
            while (p && *p == '"') {
                p = unquote(p, bytes, sizeof(bytes), &used);
                while (*p == ' ')
                    p++;
            }
            if (!sFilter[0] || strstr(key, sFilter) || strstr((const char *)bytes, sFilter)) {
                for (k = 0; bytes[k] && r + 5 < sizeof(raw); k++)
                    r += (size_t)snprintf(raw + r, sizeof(raw) - r, bytes[k] < 32 || bytes[k] > 126 ? "\\%03o" : "%c",
                                          bytes[k]);
                raw[r] = 0;
                if (sReader)
                    resolve_tag(bytes, shown_text, sizeof(shown_text));
                else
                    resolve(bytes, shown_text, sizeof(shown_text));
                zdbg_table_next_row();
                zdbg_table_next_column();
                zdbg_text("%s", key);
                zdbg_table_next_column();
                zdbg_text_wrapped("%s", shown_text);
                if (strcmp(raw, shown_text) != 0)
                    zdbg_text_colored(COLOR_DIM, "%s %s", text("x1.debug.text.raw_column"), raw);
                shown++;
            }
        }
        line = end ? end + 1 : 0;
    }
    zdbg_end_table();
}

/* ---- Registration ---- */

static void add_panel(const char *id, const char *key, void (*draw)(void *), ZdbgUnavailable unavailable,
                      unsigned flags) {
    ZdbgPanelDesc p;
    char title[96], help[96];

    memset(&p, 0, sizeof(p));
    snprintf(title, sizeof(title), "x1.debug.%s.title", key);
    snprintf(help, sizeof(help), "x1.debug.%s.help", key);
    p.id = id;
    p.title_key = title;
    p.group = ZDBG_GROUP_TEST;
    p.audience = ZDBG_FOR_TESTER;
    p.help_key = help;
    p.draw = draw;
    p.unavailable = unavailable;
    p.flags = flags;
    zdbg_add_panel(&p);
}

void x1_debug_tester2_register(void) {
    add_panel("x1.equipment", "equipment", draw_equipment, need_field, ZDBG_CHANGES_GAME);
    add_panel("x1.abilities", "abilities", draw_abilities, need_field, ZDBG_CHANGES_GAME);
    add_panel("x1.agws", "agws", draw_agws, need_field, ZDBG_CHANGES_GAME);
    add_panel("x1.story_flags", "story_flags", draw_story_flags, need_field, ZDBG_CHANGES_GAME);
    add_panel("x1.events", "events", draw_events, 0, ZDBG_CHANGES_GAME);
    add_panel("x1.collision", "collision", draw_collision, need_field, ZDBG_CHANGES_GAME);
    add_panel("x1.sound_test", "sound_test", draw_sound, need_field, ZDBG_CHANGES_GAME);
    add_panel("x1.text_check", "text_check", draw_text_check, 0, 0);
}
