/* Episode II's data tables for mods: see x2_tables.h. */
#include "x2_tables.h"

#include "x2_text_forms.h"

#include "engine/zgc_data_table.h"
#include "engine/zgc_game_text.h"
#include "zohar/zmod.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

namespace x2 {

namespace {

using zgc::DataField;
using zgc::FieldBit;
using zgc::FieldName;
using zgc::FieldType;

/* ---- The battle data file ----
 *
 * yamamoto\batdat.us, as dataBatDatLoad (ov01 data_file_load.c) reads it into a buffer of
 * BAT_DAT_BUF_SIZE bytes and the getters of data_record_get.c read its tables: a word with the
 * number of tables (19), a word with the size of the file, then the offset of each table from the
 * start of the file. Each table is its records, then the texts its records point at (a record's
 * first halfwords are the offsets of its name and its description from the start of its table),
 * each ended by a zero byte, the table padded to four bytes. */

const char kBatDatPath[] = "yamamoto\\batdat.us";
const char kBatDatPathJapanese[] = "yamamoto\\batdat.bin";
const size_t kBatDatRoom = 0x21D40; /* BAT_DAT_BUF_SIZE */
const int kBatDatTables = 19;
/* The longest name: the battle composes "<acquired> <name>..." in a buffer of 128 bytes
 * (cmd_exec.c, itemPickText). */
const size_t kNameRoom = 100;
const size_t kDescriptionRoom = 512;

enum Section {
    S_PARTY = 0,
    S_ENEMY,
    S_TECHNIQUE,
    S_THINK_ROWS,
    S_EFFECT_LISTS,
    S_CHILD_PAIRS,
    S_ETHER,
    S_SKILL,
    S_ACCESSORY,
    S_ITEM,
    S_SECRET_KEY,
    S_KEY_ITEM,
    S_DOUBLE_TECH,
    S_SPECIAL_ATTACK,
    S_ES_SPECIAL,
    S_ENEMY_REWARD,
    S_EXPERIENCE,
    S_GROWTH,
    S_MESSAGES
};

/* The size of each table's records and how many texts each record has (the messages: one offset
 * of two bytes per text). */
const uint32_t kRecordSize[kBatDatTables] = {0x5C, 0x5C, 32, 20, 6, 12, 12, 12, 16, 16, 4, 8, 16, 16, 16, 16, 4, 32, 2};
const int kTextSlots[kBatDatTables] = {1, 1, 0, 0, 0, 0, 2, 2, 2, 2, 2, 2, 2, 2, 2, 0, 0, 0, 1};

struct BatTable {
    std::vector<uint8_t> records;                /* count * record size */
    std::vector<std::vector<std::string>> texts; /* per record, per slot: the bytes */
    std::vector<uint8_t> tail;                   /* a table without texts: the bytes after its records */
    int count = 0;
};

struct BatDat {
    BatTable tables[kBatDatTables];
};

int16_t s16(const uint8_t *p) {
    return static_cast<int16_t>(zgc::read_le(p, 2));
}

bool read_text(const std::vector<uint8_t> &d, size_t table, size_t end, int16_t offset, std::string &out) {
    if (offset < 0 || table + static_cast<size_t>(offset) >= end)
        return false;
    const uint8_t *p = d.data() + table + offset;
    const void *zero = std::memchr(p, 0, end - (table + static_cast<size_t>(offset)));
    if (!zero)
        return false;
    out.assign(reinterpret_cast<const char *>(p), static_cast<const uint8_t *>(zero) - p);
    return true;
}

bool parse_batdat(const std::vector<uint8_t> &d, BatDat &bat, std::string &error) {
    if (d.size() < 8 + 4 * kBatDatTables || zgc::read_le(d.data(), 4) != kBatDatTables) {
        error = std::string(kBatDatPath) + " is not the battle data file: it does not start with 19 tables";
        return false;
    }
    uint32_t offsets[kBatDatTables + 1];
    for (int t = 0; t < kBatDatTables; t++)
        offsets[t] = zgc::read_le(d.data() + 8 + 4 * t, 4);
    offsets[kBatDatTables] = static_cast<uint32_t>(d.size());
    for (int t = 0; t < kBatDatTables; t++) {
        if (offsets[t] > offsets[t + 1] || offsets[t + 1] > d.size()) {
            error = std::string(kBatDatPath) + ": table " + std::to_string(t) + " lies outside the file";
            return false;
        }
        BatTable &table = bat.tables[t];
        const size_t start = offsets[t], end = offsets[t + 1], size = end - start, rs = kRecordSize[t];
        if (kTextSlots[t] == 0) {
            table.count = static_cast<int>(size / rs);
            table.records.assign(d.begin() + start, d.begin() + start + table.count * rs);
            table.tail.assign(d.begin() + start + table.count * rs, d.begin() + end);
            continue;
        }
        if (size < 2) {
            error = std::string(kBatDatPath) + ": table " + std::to_string(t) + " is empty";
            return false;
        }
        const int16_t first = s16(d.data() + start);
        table.count = first > 0 ? static_cast<int>(static_cast<size_t>(first) / rs) : 0;
        if (table.count <= 0 || table.count * rs > size) {
            error = std::string(kBatDatPath) + ": table " + std::to_string(t) + " has no records";
            return false;
        }
        table.records.assign(d.begin() + start, d.begin() + start + table.count * rs);
        table.texts.resize(static_cast<size_t>(table.count));
        for (int r = 0; r < table.count; r++)
            for (int k = 0; k < kTextSlots[t]; k++) {
                std::string text;
                if (!read_text(d, start, end, s16(d.data() + start + r * rs + 2 * k), text)) {
                    error = std::string(kBatDatPath) + ": record " + std::to_string(r + 1) + " of table " +
                            std::to_string(t) + " has a text outside its table";
                    return false;
                }
                table.texts[static_cast<size_t>(r)].push_back(text);
            }
    }
    return true;
}

/* The file of the tables: each table's records, its texts in the order of its records, a zero
 * byte after each, the table padded to four bytes. */
bool build_batdat(const BatDat &bat, std::vector<uint8_t> &out, std::string &error) {
    out.assign(8 + 4 * kBatDatTables, 0);
    zgc::write_le(out.data(), 4, kBatDatTables);
    for (int t = 0; t < kBatDatTables; t++) {
        const BatTable &table = bat.tables[t];
        const size_t start = out.size();
        zgc::write_le(out.data() + 8 + 4 * t, 4, static_cast<uint32_t>(start));
        std::vector<uint8_t> records = table.records;
        std::vector<uint8_t> texts;
        if (kTextSlots[t] == 0) {
            out.insert(out.end(), records.begin(), records.end());
            out.insert(out.end(), table.tail.begin(), table.tail.end());
            continue;
        }
        const size_t rs = kRecordSize[t];
        for (int r = 0; r < table.count; r++)
            for (int k = 0; k < kTextSlots[t]; k++) {
                const size_t at = records.size() + texts.size();
                if (at > 0x7FFF) {
                    error =
                        "the texts of table " + std::to_string(t) + " outgrow the 32,767 bytes their offsets can reach";
                    return false;
                }
                zgc::write_le(records.data() + r * rs + 2 * k, 2, static_cast<uint16_t>(at));
                const std::string &text = table.texts[static_cast<size_t>(r)][static_cast<size_t>(k)];
                texts.insert(texts.end(), text.begin(), text.end());
                texts.push_back(0);
            }
        out.insert(out.end(), records.begin(), records.end());
        out.insert(out.end(), texts.begin(), texts.end());
        while (out.size() % 4)
            out.push_back(0);
    }
    zgc::write_le(out.data() + 4, 4, static_cast<uint32_t>(out.size()));
    if (out.size() > kBatDatRoom) {
        error = std::string(kBatDatPath) + " would be " + std::to_string(out.size()) +
                " bytes, more than the game's buffer of " + std::to_string(kBatDatRoom) + " bytes for it";
        return false;
    }
    return true;
}

/* ---- Names of values ---- */

/* The attribute bits of a technique (TecRecord.attributeBits) and the units' reaction to each (the
 * same order): the low byte the elements and kinds of a hit, then Down and Air (calcHitStateStep). */
const char *const kAttributeNames[8] = {"beam", "aura", "thunder", "fire", "ice", "pierce", "slash", "strike"};
const FieldBit kAttributeBits[] = {{0x01, "beam"},  {0x02, "aura"},   {0x04, "thunder"}, {0x08, "fire"},
                                   {0x10, "ice"},   {0x20, "pierce"}, {0x40, "slash"},   {0x80, "strike"},
                                   {0x100, "down"}, {0x200, "air"}};
/* TecRecord.flags: the side, self, all (calcTgtUnitTbl), the flagged units (calcTgtUnitTbl takes the
 * units the script flagged) and the script event (cmdExecute keeps the unit in place and reports the
 * technique to the script; calcHitRate lowers the hit rate of such a technique against a unit with
 * row 4 bit 0x2000). */
const FieldBit kTargetBits[] = {{0x01, "allies"}, {0x02, "enemies"}, {0x04, "self"},
                                {0x08, "all"},    {0x10, "flagged"}, {0x20, "script_event"}};
/* TecRecord.hitFlags: what each bit does in calc.c, cmd_exec.c and unit_cmd.c. */
const FieldBit kHitBits[] = {
    {0x0001, "special_flow"},          /* eventAttackRun runs the attack through flowSpecProc */
    {0x0004, "no_status_roll"},        /* calcStatusHitRoll and actLevelChanceRoll give 0 */
    {0x0008, "cannot_be_evaded"},      /* calcHitRate never returns an evasion */
    {0x0010, "no_hit_roll"},           /* calcHitRate returns 0 at once */
    {0x0020, "second_hit_mode"},       /* calcHit takes the second hit mode of its kind */
    {0x0100, "holds_phase"},           /* unitCmdSetPhase sets the unit's flag 0x2000 */
    {0x0200, "reaches_stand_off"},     /* cmdExecute: hits a target standing off (keys 2 and 4) */
    {0x0400, "damage_from_target_hp"}, /* calcHpDmg: power / 20 of the target's max HP */
};
/* TecRecord.modeGuard[mode]: bit 0 blocks the hit, bit 1 halves its damage, bit 2 adds 50 to the
 * critical chance (calcHitRowGate, calcDmg, calcCrit), against a unit of that mode. */
const FieldBit kModeBits[] = {{0x01, "blocked"}, {0x02, "half_damage"}, {0x04, "critical_up"}};
/* TecRecord.kind with the type item: the effects calcUseItem applies, one bit each. */
const FieldBit kItemEffects[] = {{0x01, "hp"},       {0x02, "ep"},           {0x04, "cure_status"},
                                 {0x08, "hp_again"}, {0x10, "skill_points"}, {0x20, "class_points"},
                                 {0x40, "boost"}};
/* TecRecord.techClass values the battle code tells apart (cmd_exec.c); 6, 7 and 8 are taken as
 * single by the hit code. */
const FieldName kTechClasses[] = {{0, "single"},     {1, "pair"},         {2, "slot_mark"},     {3, "combined_ether"},
                                  {4, "show_child"}, {5, "target_model"}, {10, "current_drain"}};
/* TecRecord.type: compared with the physical and ether paths of calcHitDmg; 2 takes calcHitItem. */
const FieldName kTechTypes[] = {{0, "physical"}, {1, "ether"}, {2, "item"}};
/* The data box categories of a drop (dataBoxInc): usable items, accessories, key items, secret keys. */
const FieldName kDropKinds[] = {{0, "none"}, {1, "item"}, {2, "accessory"}, {3, "key_item"}, {4, "secret_key"}};
/* What a treasure box hands out (runtime.c, uwamonoEventTable type). */
const FieldName kTreasureKinds[] = {{0, "none"}, {1, "item"}, {2, "accessory"}, {3, "secret_key"}, {4, "key_item"}};
/* UsableItemRecord.flags: only 0x4000 is read (the battle's item menu offers the item). */
const FieldBit kItemBits[] = {
    {0x1000, "unused_1000"}, {0x2000, "unused_2000"}, {0x4000, "battle"}, {0x8000, "unused_8000"}};
/* EtherRecord.flags: 0x4000 gives the ether to the E.S. its pilot rides (calcCopyParaMake). */
const FieldBit kEtherBits[] = {{0x4000, "shared_with_es"}, {0x8000, "unused_8000"}};
/* SkillRecord.slotFlags: 0x2000 the skill acts from the slot table (calcSkillInit, calcSkillEquChk),
 * 0x8000 it goes to the E.S. its pilot rides (calcCopyParaMake). */
const FieldBit kSlotBits[] = {{0x2000, "slot"}, {0x4000, "unused_4000"}, {0x8000, "shared_with_es"}};
/* SkillRecord.flags above the low byte: the group calcSkill asks for (turn_start: unitCmd at a unit's
 * turn, rewards: the battle's result, battle: the hit code) and the three kinds calcSkillInitSub
 * applies at the start of a battle. */
const FieldBit kSkillBits[] = {{0x0100, "unused_0100"}, {0x0200, "turn_start"},  {0x0400, "rewards"},
                               {0x0800, "battle"},      {0x1000, "unused_1000"}, {0x2000, "resistance"},
                               {0x4000, "protection"},  {0x8000, "stat_bonus"}};
/* SkillRecord.code above its amount, by the skill's group (the code masks of each calcSkill call). */
const FieldBit kBonusStats[] = {{0x0080, "scale"},         {0x0100, "max_hp_ep_percent"}, {0x0200, "speed"},
                                {0x0400, "ether_defence"}, {0x0800, "ether_attack"},      {0x1000, "evasion"},
                                {0x2000, "hit_rate"},      {0x4000, "physical_defence"},  {0x8000, "physical_attack"}};
const FieldBit kTurnEffects[] = {
    {0x0800, "hp_recovery"}, {0x1000, "es_energy"}, {0x2000, "stock_chance"}, {0x8000, "ep_recovery"}};
const FieldBit kRewardEffects[] = {{0x2000, "drop_rate"}, {0x4000, "skill_points"}, {0x8000, "exp"}};
const FieldBit kBattleEffects[] = {{0x0400, "critical_rate"},  {0x0800, "status_turns"},   {0x1000, "guard_reduction"},
                                   {0x2000, "stock_on_break"}, {0x4000, "status_inflict"}, {0x8000, "hp_effect"}};
/* StatBlock.flags above the mode: what each bit does (calc.c, unit_cmd.c, cmd_exec.c, battle_init.c,
 * menu_wep_sp_panel.c). */
const FieldBit kUnitBits[] = {
    {0x0010, "break_from_behind_only"}, /* calcHitRowGate: a Break only from a back attack */
    {0x0020, "guards_every_hit"},       /* calcHitRate returns 0 */
    {0x0040, "cannot_evade"},           /* calcHitRate skips the evasion roll */
    {0x0080, "stays_when_defeated"},    /* unitCmd: a defeated enemy does not fade out */
    {0x0100, "unused_0100"},
    {0x0200, "analysis_weak_physical"}, /* the analysis panel's line "Weak vs. Physical Attacks." */
    {0x0400, "analysis_weak_ether"},    /* "Weak vs. Ether Attacks." */
    {0x0800, "counter_gauge"},          /* the panel shows the counter gauge; calcStatusHitRoll rolls it */
    {0x1000, "unused_1000"},
    {0x2000, "no_move_effect"}, /* unitCmd: no move effect when the unit acts */
    {0x4000, "untargetable"},   /* left out of the targets and of the effects of techniques */
    {0x8000, "unused_8000"},
};

/* The statuses of the four rows (StatBlock.activeMask, calcStatGet(row 1 to 4)), by bit, as the
 * battle's status line names them (statBitValues into the messages): row 1 the L statuses, row 2
 * the H statuses, row 3 the supports, row 4 the veils and stances. A bit no message names keeps no
 * name. */
const FieldBit kStatusRow1[] = {{0x0001, "l_stop"},      {0x0002, "l_poison"},
                                {0x0004, "l_blind"},     {0x0008, "l_heavy"},
                                {0x0010, "l_weak"},      {0x0020, "l_slow"},
                                {0x0040, "l_ether_pd"},  {0x0080, "l_ether_dd"},
                                {0x0100, "l_poison_ep"}, {0x0200, "l_resistance_down"},
                                {0x0400, "l_junk"},      {0x4000, "l_charge_down"}};
const FieldBit kStatusRow2[] = {
    {0x0001, "h_stop"}, {0x0002, "h_poison"},     {0x0004, "h_blind"},    {0x0008, "h_heavy"},      {0x0010, "h_weak"},
    {0x0020, "h_slow"}, {0x0040, "h_ether_pd"},   {0x0080, "h_ether_dd"}, {0x0100, "h_poison_ep"},  {0x0200, "h_bind"},
    {0x0400, "h_lost"}, {0x0800, "h_boost_lock"}, {0x1000, "curse"},      {0x4000, "h_charge_down"}};
const FieldBit kStatusRow3[] = {{0x0001, "beam_sword"},      {0x0002, "aura_sword"},   {0x0004, "thunder_sword"},
                                {0x0008, "flame_sword"},     {0x0010, "ice_sword"},    {0x0020, "vaccine"},
                                {0x0040, "speed_25"},        {0x0080, "speed_50"},     {0x0100, "charge_time"},
                                {0x0200, "curse_reflect"},   {0x0400, "safety_level"}, {0x0800, "best_ally"},
                                {0x1000, "ep_auto_recover"}, {0x2000, "auto_reflect"}};
const FieldBit kStatusRow4[] = {{0x0001, "beam_veil"},    {0x0002, "aura_veil"},   {0x0004, "thunder_veil"},
                                {0x0008, "flame_veil"},   {0x0010, "ice_veil"},    {0x0100, "burst_veil"},
                                {0x0200, "ether_shield"}, {0x0400, "ether_spear"}, {0x0800, "defender"},
                                {0x1000, "attacker"},     {0x2000, "d_field"}};
struct StatusRow {
    const FieldBit *bits;
    int count;
};
const StatusRow kStatusRows[5] = {{nullptr, 0},
                                  {kStatusRow1, static_cast<int>(sizeof(kStatusRow1) / sizeof(kStatusRow1[0]))},
                                  {kStatusRow2, static_cast<int>(sizeof(kStatusRow2) / sizeof(kStatusRow2[0]))},
                                  {kStatusRow3, static_cast<int>(sizeof(kStatusRow3) / sizeof(kStatusRow3[0]))},
                                  {kStatusRow4, static_cast<int>(sizeof(kStatusRow4) / sizeof(kStatusRow4[0]))}};
/* The pilots of an E.S. attack (EsSpecialRecord.entryMask against calcTables.entryMasks of the sub
 * pilot 1 to 7). */
const FieldBit kPilotBits[] = {{0x0200, "jr"},    {0x0400, "momo"},    {0x0800, "ziggy"}, {0x1000, "jin"},
                               {0x2000, "shion"}, {0x4000, "kos_mos"}, {0x8000, "chaos"}};

#define LIST(a) a, static_cast<int>(sizeof(a) / sizeof(a[0]))

/* What a column refers to: its value names a record of a table, whose name the cell shows beside it. */
enum Reference {
    REF_NONE,
    REF_TECHNIQUE, /* a row of techniques.csv, 0 for none */
    REF_COMMAND,   /* a think row's entry: a row of techniques.csv when above 0 */
    REF_SKILL,     /* a row of skills.csv, 0 for none */
    REF_ETHER,     /* a row of ethers.csv, 0 for none */
    REF_UNIT,      /* a unit key: characters.csv 1 to 15, enemies.csv 16 to 140 */
    REF_CHARACTER, /* a unit key of the party, 1 to 15 */
    REF_DROP,      /* the item of a drop kind (a byte of the record) */
    REF_TREASURE   /* the item of a treasure kind (a halfword of the record) */
};

struct Column {
    DataField field = {};
    Reference reference = REF_NONE;
    /* REF_DROP and REF_TREASURE: the offset and size of the kind in the record. */
    uint32_t kind_offset = 0;
    int kind_size = 0;
    /* A field whose names or bits depend on other fields of the record (the statuses of a row, the
     * effects of a skill's group): gives the field for a record. */
    DataField (*resolve)(const DataField &field, const uint8_t *record) = nullptr;
};

FieldType integer_type(uint32_t size, bool is_signed) {
    if (size == 1)
        return is_signed ? FieldType::S8 : FieldType::U8;
    if (size == 2)
        return is_signed ? FieldType::S16 : FieldType::U16;
    return is_signed ? FieldType::S32 : FieldType::U32;
}

/* A number; min > max for every value of its type. */
Column num(const char *name, uint32_t offset, uint32_t size, bool is_signed, int64_t min = 1, int64_t max = 0,
           Reference reference = REF_NONE) {
    Column c;
    c.field.name = name;
    c.field.offset = offset;
    c.field.type = integer_type(size, is_signed);
    c.field.min = min;
    c.field.max = max;
    c.reference = reference;
    return c;
}

Column flags(const char *name, uint32_t offset, uint32_t size, const FieldBit *bits, int count, uint32_t mask = 0) {
    Column c = num(name, offset, size, false);
    c.field.bits = bits;
    c.field.bit_count = count;
    c.field.mask = mask;
    return c;
}

Column choice(const char *name, uint32_t offset, uint32_t size, const FieldName *names, int count, int64_t max) {
    Column c = num(name, offset, size, false, 0, max);
    c.field.names = names;
    c.field.name_count = count;
    return c;
}

Column masked(const char *name, uint32_t offset, uint32_t size, uint32_t mask) {
    Column c = num(name, offset, size, false);
    c.field.mask = mask;
    return c;
}

Column bytes(const char *name, uint32_t offset, uint32_t size) {
    Column c;
    c.field.name = name;
    c.field.offset = offset;
    c.field.type = FieldType::Bytes;
    c.field.size = size;
    return c;
}

Column real(const char *name, uint32_t offset) {
    Column c;
    c.field.name = name;
    c.field.offset = offset;
    c.field.type = FieldType::F32;
    return c;
}

/* Names that live as long as the program: the columns made from lists. */
const char *keep(const std::string &text) {
    static std::set<std::string> names;
    return names.insert(text).first->c_str();
}

/* The status bits of a technique, named by its status row (+0x17). */
DataField technique_statuses(const DataField &field, const uint8_t *record) {
    DataField f = field;
    const int row = static_cast<int8_t>(record[0x17]);
    if (row >= 1 && row <= 4) {
        f.bits = kStatusRows[row].bits;
        f.bit_count = kStatusRows[row].count;
    }
    return f;
}

/* The item effects of a technique of the type item (+0x06), its kind as flags. */
DataField technique_kind(const DataField &field, const uint8_t *record) {
    DataField f = field;
    if (record[0x06] == 2) {
        f.bits = kItemEffects;
        f.bit_count = static_cast<int>(sizeof(kItemEffects) / sizeof(kItemEffects[0]));
        f.type = FieldType::U8;
        f.min = 1, f.max = 0;
    }
    return f;
}

/* The code of a skill above its amount, named by the skill's group (+0x08): the stats of a stat
 * bonus, the effects of a group calcSkill asks for, or the statuses of the row (low four bits of the
 * flags) a protection or a resistance takes, whose code is a status mask of all sixteen bits. */
DataField skill_effect(const DataField &field, const uint8_t *record) {
    DataField f = field;
    const uint32_t group = zgc::read_le(record + 0x08, 2);
    if (group & 0x6000) {
        const int row = static_cast<int>(group & 0xF);
        f.mask = 0xFFFF;
        f.bits = row >= 1 && row <= 4 ? kStatusRows[row].bits : nullptr;
        f.bit_count = row >= 1 && row <= 4 ? kStatusRows[row].count : 0;
    } else if (group & 0x8000) {
        f.bits = kBonusStats, f.bit_count = static_cast<int>(sizeof(kBonusStats) / sizeof(kBonusStats[0]));
    } else if (group & 0x0800) {
        f.bits = kBattleEffects, f.bit_count = static_cast<int>(sizeof(kBattleEffects) / sizeof(kBattleEffects[0]));
    } else if (group & 0x0400) {
        f.bits = kRewardEffects, f.bit_count = static_cast<int>(sizeof(kRewardEffects) / sizeof(kRewardEffects[0]));
    } else if (group & 0x0200) {
        f.bits = kTurnEffects, f.bit_count = static_cast<int>(sizeof(kTurnEffects) / sizeof(kTurnEffects[0]));
    }
    return f;
}

/* The fields of a unit record (the first 0x5C bytes of a StatBlock, battleEntryLoad), after its name. */
std::vector<Column> unit_columns() {
    std::vector<Column> c = {
        num("max_hp", 0x02, 4, true, 0, 0x7FFFFFFF),
        num("max_ep", 0x06, 2, true, 0, 0x7FFF),
        num("physical_attack", 0x08, 2, true, 0, 0x7FFF),
        num("physical_defence", 0x0A, 2, true, 0, 0x7FFF),
        num("ether_attack", 0x0C, 2, true, 0, 0x7FFF),
        num("ether_defence", 0x0E, 2, true, 0, 0x7FFF),
        num("hit_rate", 0x10, 1, true),
        num("evasion", 0x11, 1, true),
        num("speed", 0x12, 1, true),
        /* the entry of the experience table (dataPlUnitInit); growth divides by 100 - level */
        num("level", 0x13, 1, true, 0, 98),
        num("pose", 0x14, 1, true),
        num("move_kind", 0x15, 1, true),
        num("counter_boost_chance", 0x16, 1, true, 0, 100),
        num("inflict_base", 0x17, 1, true),
        num("height_zone", 0x18, 1, true),
        bytes("unused_19", 0x19, 1),
        num("slide_percent", 0x1A, 2, true),
        /* the low two bits of the flags: the mode that picks mode_guard_N of a technique */
        masked("mode", 0x1C, 2, 0x0003),
        flags("unit_flags", 0x1C, 2, LIST(kUnitBits), 0xFFFC),
        num("sequence", 0x1E, 2, true),
    };
    for (int k = 0; k < 4; k++)
        c.push_back(num(keep("break_zone_" + std::to_string(k + 1)), 0x20 + k, 1, true));
    for (int k = 0; k < 8; k++)
        c.push_back(num(keep(std::string("reaction_") + kAttributeNames[k]), 0x24 + k, 1, true));
    for (int k = 0; k < 8; k++)
        c.push_back(num(keep(std::string("reaction_chance_") + kAttributeNames[k]), 0x2C + k, 1, true, 0, 100));
    for (int k = 0; k < 4; k++)
        c.push_back(num(keep("skill_" + std::to_string(k + 1)), 0x34 + k, 1, true, 0, 104, REF_SKILL));
    /* the resistance to each status of rows 1 and 2 (calcStatResist), by the status's name */
    for (int row = 1; row <= 2; row++)
        for (int bit = 0; bit < 16; bit++) {
            std::string name;
            for (int b = 0; b < kStatusRows[row].count; b++)
                if (kStatusRows[row].bits[b].mask == (1u << bit))
                    name = kStatusRows[row].bits[b].name;
            if (name.empty())
                name = std::string(row == 1 ? "l" : "h") + "_bit" + std::to_string(bit);
            c.push_back(num(keep("resist_" + name), 0x38 + 16 * (row - 1) + bit, 1, true));
        }
    /* the statuses of rows 3 and 4 the unit always has (StatBlock.altMask[3], [4]; calcStatGet) */
    c.push_back(flags("always_supports", 0x58, 2, LIST(kStatusRow3)));
    c.push_back(flags("always_veils", 0x5A, 2, LIST(kStatusRow4)));
    return c;
}

/* The reward record of an enemy (EnemyRewardRecord): what the battle's result and a steal give. */
std::vector<Column> reward_columns() {
    std::vector<Column> c = {
        num("exp", 0x00, 4, true, 0, 0x7FFFFFFF),
        num("skill_points", 0x04, 2, true, 0, 0x7FFF),
        num("class_points", 0x06, 2, true, 0, 0x7FFF),
        num("rare_drop_chance", 0x09, 1, false, 0, 100),
        choice("rare_drop_kind", 0x0B, 1, LIST(kDropKinds), 4),
        num("rare_drop_id", 0x0D, 1, false, 1, 0, REF_DROP),
        num("drop_chance", 0x08, 1, false, 0, 100),
        choice("drop_kind", 0x0A, 1, LIST(kDropKinds), 4),
        num("drop_id", 0x0C, 1, false, 1, 0, REF_DROP),
        bytes("unused_0e", 0x0E, 2),
    };
    c[5].kind_offset = 0x0B;
    c[5].kind_size = 1;
    c[8].kind_offset = 0x0A;
    c[8].kind_size = 1;
    return c;
}

std::vector<Column> technique_columns() {
    std::vector<Column> c = {
        flags("target", 0x00, 1, LIST(kTargetBits)),
        num("range_code", 0x01, 1, true),
        num("range_scale", 0x02, 2, true),
        num("evade_threshold", 0x04, 1, true),
        num("guard_threshold", 0x05, 1, true),
        choice("type", 0x06, 1, LIST(kTechTypes), 255),
        num("kind", 0x07, 1, true),
        flags("hit_flags", 0x08, 2, LIST(kHitBits)),
        num("ep_cost", 0x0A, 1, true),
        num("wait_weight", 0x0B, 1, true),
        flags("attributes", 0x0C, 2, LIST(kAttributeBits)),
        num("power", 0x0E, 1, false),
    };
    c[6].resolve = technique_kind;
    for (int k = 0; k < 3; k++)
        c.push_back(flags(keep("mode_guard_" + std::to_string(k)), 0x0F + k, 1, LIST(kModeBits)));
    for (int k = 0; k < 4; k++)
        c.push_back(num(keep("strike_zone_" + std::to_string(k + 1)), 0x12 + k, 1, true));
    c.push_back(num("inflict_rate", 0x16, 1, true));
    c.push_back(num("status_row", 0x17, 1, true, 0, 4));
    Column statuses = flags("statuses", 0x18, 2, nullptr, 0);
    statuses.resolve = technique_statuses;
    c.push_back(statuses);
    c.push_back(num("effect_record", 0x1A, 2, true));
    c.push_back(choice("class", 0x1C, 1, LIST(kTechClasses), 255));
    c.push_back(num("phase", 0x1D, 1, true));
    c.push_back(num("motion", 0x1E, 2, true));
    return c;
}

std::vector<Column> ether_columns() {
    return {bytes("unused_04", 0x04, 2), flags("ether_flags", 0x06, 2, LIST(kEtherBits)),
            num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE),
            num("first_ether", 0x0A, 1, false, 0, 255, REF_ETHER),
            num("second_ether", 0x0B, 1, false, 0, 255, REF_ETHER)};
}

/* The code of a skill shares its halfword: the amount in the low 7 bits, the effect above them; the
 * low byte of its flags holds a status row and a resistance step. */
std::vector<Column> skill_columns() {
    Column effect = flags("effect", 0x0A, 2, nullptr, 0, 0xFF80);
    effect.resolve = skill_effect;
    return {bytes("unused_04", 0x04, 2),
            flags("slot_flags", 0x06, 2, LIST(kSlotBits)),
            flags("group", 0x08, 2, LIST(kSkillBits), 0xFF00),
            masked("status_row", 0x08, 2, 0x000F),
            masked("resist_step", 0x08, 2, 0x00F0),
            masked("amount", 0x0A, 2, 0x007F),
            effect};
}

std::vector<Column> accessory_columns() {
    return {bytes("unused_04", 0x04, 6), num("skill", 0x0A, 2, true, 0, 104, REF_SKILL),
            num("map_model_1", 0x0C, 1, true), num("map_model_2", 0x0D, 1, true), bytes("unused_0e", 0x0E, 2)};
}

std::vector<Column> item_columns() {
    return {flags("item_flags", 0x04, 2, LIST(kItemBits)),
            bytes("unused_06", 0x06, 2),
            num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE),
            num("map_model_1", 0x0A, 1, true),
            num("map_model_2", 0x0B, 1, true),
            num("amount", 0x0C, 2, true),
            bytes("unused_0e", 0x0E, 2)};
}

std::vector<Column> key_item_columns() {
    return {num("map_model_1", 0x04, 1, true), num("map_model_2", 0x05, 1, true), bytes("unused_06", 0x06, 2)};
}

std::vector<Column> double_tech_columns() {
    return {bytes("unused_04", 0x04, 4), num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE),
            num("required_stock", 0x0A, 2, true, 0, 3), num("first_character", 0x0C, 2, true, 0, 15, REF_CHARACTER),
            num("second_character", 0x0E, 2, true, 0, 15, REF_CHARACTER)};
}

std::vector<Column> es_attack_columns() {
    return {bytes("unused_04", 0x04, 4), num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE),
            num("required_es_energy", 0x0A, 2, true, 0, 0x7FFF), flags("pilots", 0x0C, 2, LIST(kPilotBits)),
            bytes("unused_0e", 0x0E, 2)};
}

std::vector<Column> es_special_columns() {
    return {bytes("unused_04", 0x04, 4), num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE),
            num("model", 0x0A, 2, true), num("model_joint", 0x0C, 2, false),
            num("required_stock", 0x0E, 2, true, 0, 3)};
}

std::vector<Column> halfword_columns(const char *stem, int count, uint32_t base, bool is_signed,
                                     Reference reference = REF_NONE) {
    std::vector<Column> c;
    for (int k = 0; k < count; k++) {
        c.push_back(num(keep(std::string(stem) + std::to_string(k + 1)), base + 2 * k, 2, is_signed));
        c.back().reference = reference;
    }
    return c;
}

std::vector<Column> child_pair_columns() {
    std::vector<Column> c;
    for (int k = 0; k < 3; k++) {
        c.push_back(num(keep("child_" + std::to_string(k + 1) + "_model"), 4 * k, 2, false));
        c.push_back(num(keep("child_" + std::to_string(k + 1) + "_joint"), 4 * k + 2, 2, false));
    }
    return c;
}

/* The eight growth values (unitGrowthStep): each feeds one stat. */
std::vector<Column> growth_columns() {
    static const char *const kStats[8] = {"physical_attack", "physical_defence", "ether_attack", "ether_defence",
                                          "hit_rate",        "evasion",          "max_hp",       "max_ep"};
    std::vector<Column> c;
    for (int k = 0; k < 8; k++)
        c.push_back(num(keep(std::string("start_") + kStats[k]), 2 * k, 2, false));
    for (int k = 0; k < 8; k++)
        c.push_back(num(keep(std::string("target_") + kStats[k]), 16 + 2 * k, 2, false));
    return c;
}

/* What the information column [name] of a table without names shows for a row. */
enum RowName { NAME_NONE, NAME_UNIT, NAME_TECHNIQUE };

/* A table of the battle data file: which of its tables, the first record's id, its columns, the table
 * whose record of the same place adds columns to the row (the enemies' rewards) and the name the
 * information column gives a row. */
struct BatTableSpec {
    const char *file;
    int section;
    int first_id;
    std::vector<Column> columns;
    int joined = -1;
    std::vector<Column> joined_columns = {};
    RowName row_name = NAME_NONE;
};

const std::vector<BatTableSpec> &bat_specs() {
    static const std::vector<BatTableSpec> specs = [] {
        std::vector<BatTableSpec> s;
        s.push_back({"battle/characters.csv", S_PARTY, 1, unit_columns()});
        BatTableSpec enemies = {"battle/enemies.csv", S_ENEMY, 16, unit_columns()};
        enemies.joined = S_ENEMY_REWARD;
        enemies.joined_columns = reward_columns();
        s.push_back(enemies);
        BatTableSpec techniques = {"battle/techniques.csv", S_TECHNIQUE, 1, technique_columns()};
        techniques.row_name = NAME_TECHNIQUE;
        s.push_back(techniques);
        BatTableSpec think = {"battle/think_rows.csv", S_THINK_ROWS, 1,
                              halfword_columns("command_", 10, 0, true, REF_COMMAND)};
        think.row_name = NAME_UNIT;
        s.push_back(think);
        s.push_back({"battle/effect_lists.csv", S_EFFECT_LISTS, 1, halfword_columns("effect_", 3, 0, true)});
        BatTableSpec children = {"battle/character_children.csv", S_CHILD_PAIRS, 1, child_pair_columns()};
        children.row_name = NAME_UNIT;
        s.push_back(children);
        s.push_back({"battle/ethers.csv", S_ETHER, 1, ether_columns()});
        s.push_back({"battle/skills.csv", S_SKILL, 1, skill_columns()});
        s.push_back({"items/accessories.csv", S_ACCESSORY, 1, accessory_columns()});
        s.push_back({"items/items.csv", S_ITEM, 1, item_columns()});
        s.push_back({"items/secret_keys.csv", S_SECRET_KEY, 1, {}});
        s.push_back({"items/key_items.csv", S_KEY_ITEM, 1, key_item_columns()});
        s.push_back({"battle/double_techs.csv", S_DOUBLE_TECH, 1, double_tech_columns()});
        s.push_back({"battle/es_attacks.csv", S_SPECIAL_ATTACK, 1, es_attack_columns()});
        s.push_back({"battle/es_special_attacks.csv", S_ES_SPECIAL, 1, es_special_columns()});
        s.push_back({"battle/experience.csv", S_EXPERIENCE, 0, {num("exp", 0, 4, true, 0, 0x7FFFFFFF)}});
        BatTableSpec growth = {"battle/growth.csv", S_GROWTH, 1, growth_columns()};
        growth.row_name = NAME_UNIT;
        s.push_back(growth);
        s.push_back({"battle/messages.csv", S_MESSAGES, 1, {}});
        return s;
    }();
    return specs;
}

const char *const kNameColumn = "name";
const char *const kDescriptionColumn = "description";
const char *const kTextColumn = "text";
const char *const kInfoNameColumn = "[name]";

/* The names of a table's text columns. */
std::vector<std::string> text_columns(int section) {
    if (section == S_MESSAGES)
        return {kTextColumn};
    if (kTextSlots[section] == 1)
        return {kNameColumn};
    if (kTextSlots[section] == 2)
        return {kNameColumn, kDescriptionColumn};
    return {};
}

/* ---- Files of the field ---- */

/* A file of records of one size: the treasure boxes, the enemy order, the field enemies' behaviour. */
struct FileTableSpec {
    std::string file;
    std::string source;
    uint32_t record_size;
    int first_id;
    std::vector<Column> columns;
};

/* matumoto\treasurebox.dat: uwamonoEventTable, what each treasure box of the map objects hands out
 * (runtime.c, uwamono_record.c). */
std::vector<Column> treasure_columns() {
    std::vector<Column> c = {bytes("unused_00", 0, 2), choice("kind", 2, 2, LIST(kTreasureKinds), 4),
                             num("item_id", 4, 2, true, 0, 0x7FFF, REF_TREASURE), num("count", 6, 2, true, 0, 99)};
    c[2].kind_offset = 2;
    c[2].kind_size = 2;
    return c;
}

/* matumoto\enemyorder.dat: uwamonoKeyRowTable, the field's enemies (runtime.c): the row whose key a
 * place's script names, whether the enemy appears again once beaten (read while bit 11 of the control
 * word is clear or set), the map object record it makes, and the eight enemy groups one of which
 * the encounter picks at random (setNumbers, set_motion.c). */
std::vector<Column> enemy_order_columns() {
    std::vector<Column> c = {num("key", 0, 2, true), num("returns_when_beaten", 2, 1, false),
                             num("returns_when_beaten_bit11", 3, 1, false), num("record_key", 4, 4, true)};
    for (int k = 0; k < 8; k++)
        c.push_back(num(keep("encounter_" + std::to_string(k + 1)), 8 + k, 1, false));
    return c;
}

/* cf\*.ene: enepcParamSets, the presets of a field enemy's movement that the script's setParams
 * native hands to enepcStoreParams (runtime_enepc.c). */
std::vector<Column> behaviour_columns() {
    return {real("height", 0x00),
            real("extent", 0x04),
            real("wander_step", 0x08),
            real("leash_range", 0x0C),
            real("move_speed", 0x10),
            real("pursuit_speed", 0x14),
            real("fan_angle", 0x18),
            real("fan_length", 0x1C),
            real("notice_range", 0x20),
            bytes("unused_24", 0x24, 4),
            num("wander_time", 0x28, 2, true),
            num("pick_count_a", 0x2A, 2, true),
            num("wait_time", 0x2C, 2, true),
            num("pick_count_b", 0x2E, 2, true)};
}

const char kTreasurePath[] = "matumoto\\treasurebox.dat";
const char kEnemyOrderPath[] = "matumoto\\enemyorder.dat";
/* The field enemies' presets on the discs: the files the places' resource scripts name with the
 * command enemy (x2_xglCdLoadEneFile). */
const char *const kBehaviourFiles[] = {"enemy001", "enemy010", "enemy_001", "npc_001"};

std::vector<FileTableSpec> file_specs() {
    std::vector<FileTableSpec> s;
    s.push_back({"field/treasure_boxes.csv", kTreasurePath, 8, 0, treasure_columns()});
    s.push_back({"field/enemy_order.csv", kEnemyOrderPath, 16, 0, enemy_order_columns()});
    for (const char *name : kBehaviourFiles)
        s.push_back({std::string("field/enemy_behaviour/") + name + ".csv", std::string("cf\\") + name + ".ene", 0x30,
                     0, behaviour_columns()});
    return s;
}

/* ---- Names of records ---- */

/* The names of the records the references name, decoded with the data's font. */
struct Names {
    std::vector<std::string> techniques, skills, ethers, units, items, accessories, key_items, secret_keys;
};

void fill_names(const BatDat &bat, const zgc::GameTextFont &font, Names &names) {
    auto texts = [&](int section, std::vector<std::string> &out) {
        const BatTable &t = bat.tables[section];
        out.assign(static_cast<size_t>(t.count), std::string());
        for (int r = 0; r < t.count; r++)
            out[static_cast<size_t>(r)] = zgc::decode_game_text(font, t.texts[static_cast<size_t>(r)][0]);
    };
    texts(S_SKILL, names.skills);
    texts(S_ETHER, names.ethers);
    texts(S_ITEM, names.items);
    texts(S_ACCESSORY, names.accessories);
    texts(S_KEY_ITEM, names.key_items);
    texts(S_SECRET_KEY, names.secret_keys);
    std::vector<std::string> party, enemies;
    texts(S_PARTY, party);
    texts(S_ENEMY, enemies);
    names.units.assign(141, std::string());
    for (size_t k = 0; k < party.size() && k + 1 < 16; k++)
        names.units[k + 1] = party[k];
    for (size_t k = 0; k < enemies.size() && k + 16 < 141; k++)
        names.units[k + 16] = enemies[k];
    /* A technique has no name of its own: the name of the first record that uses it. */
    names.techniques.assign(static_cast<size_t>(bat.tables[S_TECHNIQUE].count), std::string());
    const struct {
        int section;
        uint32_t offset;
    } users[] = {
        {S_ETHER, 0x08}, {S_ITEM, 0x08}, {S_DOUBLE_TECH, 0x08}, {S_SPECIAL_ATTACK, 0x08}, {S_ES_SPECIAL, 0x08}};
    for (const auto &u : users) {
        const BatTable &t = bat.tables[u.section];
        for (int r = 0; r < t.count; r++) {
            const int16_t tec = s16(t.records.data() + r * kRecordSize[u.section] + u.offset);
            if (tec >= 1 && tec <= static_cast<int>(names.techniques.size()) &&
                names.techniques[static_cast<size_t>(tec - 1)].empty())
                names.techniques[static_cast<size_t>(tec - 1)] =
                    zgc::decode_game_text(font, t.texts[static_cast<size_t>(r)][0]);
        }
    }
}

std::string name_at(const std::vector<std::string> &list, long index) {
    return index >= 0 && index < static_cast<long>(list.size()) ? list[static_cast<size_t>(index)] : std::string();
}

/* The name of the record a reference names, empty for none. */
std::string reference_name(const Column &c, long value, const uint8_t *record, const Names *names) {
    if (!names || c.reference == REF_NONE)
        return std::string();
    switch (c.reference) {
    case REF_TECHNIQUE:
    case REF_COMMAND: return name_at(names->techniques, value - 1);
    case REF_SKILL: return name_at(names->skills, value - 1);
    case REF_ETHER: return name_at(names->ethers, value - 1);
    case REF_UNIT:
    case REF_CHARACTER: return name_at(names->units, value);
    case REF_DROP:
    case REF_TREASURE: {
        const uint32_t kind = zgc::read_le(record + c.kind_offset, c.kind_size);
        const bool drop = c.reference == REF_DROP;
        if (kind == 1)
            return name_at(names->items, value - 1);
        if (kind == 2)
            return name_at(names->accessories, value - 1);
        if (kind == (drop ? 3u : 4u))
            return name_at(names->key_items, value - 1);
        if (kind == (drop ? 4u : 3u))
            return name_at(names->secret_keys, value - 1);
        return std::string();
    }
    default: return std::string();
    }
}

/* ---- Reading and writing ---- */

bool read_file(ZfsSystem *files, const std::string &path, std::vector<uint8_t> &out) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return false;
    out.resize(static_cast<size_t>(zfs_size(f)));
    const bool ok = out.empty() || zfs_read(f, 0, out.data(), static_cast<int64_t>(out.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

void copy_error(char *error, size_t size, const std::string &text) {
    if (error && size)
        std::snprintf(error, size, "%s", text.c_str());
}

DataField field_of(const Column &c, const uint8_t *record) {
    return c.resolve ? c.resolve(c.field, record) : c.field;
}

/* The cell of a column: the value, and the name of the record a reference names beside it. */
std::string cell_of(const Column &c, const uint8_t *record, const Names *names) {
    std::string cell = zgc::format_field(field_of(c, record), record, nullptr);
    if (c.reference != REF_NONE) {
        const std::string name = reference_name(c, std::strtol(cell.c_str(), nullptr, 10), record, names);
        if (!name.empty())
            cell += " (" + name + ")";
    }
    return cell;
}

void record_cells(const std::vector<Column> &columns, const uint8_t *record, const Names *names,
                  std::vector<std::string> &cells) {
    for (const Column &c : columns)
        cells.push_back(cell_of(c, record, names));
}

void export_bat(const char *bat_path, const zgc::GameTextFont &font, const BatDat &bat, const Names &names,
                const BatTableSpec &spec, void (*table)(void *user, const ZGameTable *table), void *user) {
    zgc::DataTable out;
    out.name = spec.file;
    out.source = bat_path;
    out.columns = {"id"};
    if (spec.row_name != NAME_NONE)
        out.columns.push_back(kInfoNameColumn);
    const std::vector<std::string> texts = text_columns(spec.section);
    for (const std::string &t : texts)
        out.columns.push_back(t);
    for (const Column &c : spec.columns)
        out.columns.push_back(c.field.name);
    for (const Column &c : spec.joined_columns)
        out.columns.push_back(c.field.name);
    const BatTable &t = bat.tables[spec.section];
    const uint32_t rs = kRecordSize[spec.section];
    for (int r = 0; r < t.count; r++) {
        const int id = spec.first_id + r;
        std::vector<std::string> cells = {std::to_string(id)};
        if (spec.row_name == NAME_UNIT)
            cells.push_back(name_at(names.units, id));
        else if (spec.row_name == NAME_TECHNIQUE)
            cells.push_back(name_at(names.techniques, id - 1));
        for (size_t k = 0; k < texts.size(); k++)
            cells.push_back(zgc::decode_game_text(font, t.texts[static_cast<size_t>(r)][k]));
        record_cells(spec.columns, t.records.data() + r * rs, &names, cells);
        if (spec.joined >= 0) {
            const BatTable &j = bat.tables[spec.joined];
            const uint32_t js = kRecordSize[spec.joined];
            std::vector<uint8_t> zero(js, 0);
            record_cells(spec.joined_columns, r < j.count ? j.records.data() + r * js : zero.data(), &names, cells);
        }
        out.rows.push_back(std::move(cells));
    }
    zgc::give_table(out, table, user);
}

void export_file(const FileTableSpec &spec, const std::vector<uint8_t> &data, const Names *names,
                 void (*table)(void *user, const ZGameTable *table), void *user) {
    zgc::DataTable out;
    out.name = spec.file;
    out.source = spec.source;
    out.columns = {"id"};
    for (const Column &c : spec.columns)
        out.columns.push_back(c.field.name);
    const size_t count = data.size() / spec.record_size;
    for (size_t r = 0; r < count; r++) {
        std::vector<std::string> cells = {std::to_string(spec.first_id + static_cast<int>(r))};
        record_cells(spec.columns, data.data() + r * spec.record_size, names, cells);
        out.rows.push_back(std::move(cells));
    }
    zgc::give_table(out, table, user);
}

/* The record of a row's id, -1 for no record of the table. */
int record_of(const std::string &id, int first_id, int count) {
    char *end = nullptr;
    const long value = std::strtol(id.c_str(), &end, 10);
    if (id.empty() || !end || *end || std::to_string(value) != id)
        return -1;
    const long r = value - first_id;
    return r >= 0 && r < count ? static_cast<int>(r) : -1;
}

/* Whether a value of a reference column names a record: techniques, skills, ethers, units, the item
 * of a kind. */
bool reference_ok(const Column &c, const uint8_t *record, const BatDat *bat, std::string &why) {
    if (c.reference == REF_NONE || !bat)
        return true;
    const long value = std::strtol(zgc::format_field(field_of(c, record), record, nullptr).c_str(), nullptr, 10);
    auto count = [&](int section) { return bat->tables[section].count; };
    auto in = [&](int section, const char *table) {
        if (value >= 0 && value <= count(section))
            return true;
        why = std::string("the ") + table + " " + std::to_string(value) + " does not exist (" + table +
              "s.csv has 1 to " + std::to_string(count(section)) + ", 0 for none)";
        return false;
    };
    switch (c.reference) {
    case REF_TECHNIQUE: return in(S_TECHNIQUE, "technique");
    case REF_COMMAND:
        if (value <= count(S_TECHNIQUE))
            return true;
        why = "the technique " + std::to_string(value) + " does not exist (techniques.csv has 1 to " +
              std::to_string(count(S_TECHNIQUE)) + ")";
        return false;
    case REF_SKILL: return in(S_SKILL, "skill");
    case REF_ETHER: return in(S_ETHER, "ether");
    case REF_UNIT:
        if (value >= 0 && value < 141)
            return true;
        why = "the unit " + std::to_string(value) + " does not exist (1 to 15 characters, 16 to 140 enemies)";
        return false;
    case REF_CHARACTER:
        if (value >= 0 && value < 16)
            return true;
        why = "the character " + std::to_string(value) + " does not exist (characters.csv has 1 to 15)";
        return false;
    case REF_DROP:
    case REF_TREASURE: {
        const uint32_t kind = zgc::read_le(record + c.kind_offset, c.kind_size);
        if (value == 0)
            return true;
        /* The getters take items and accessories below 0x29, key items and secret keys below 0x64. */
        int section = -1, limit = 0;
        const char *name = "";
        const bool drop = c.reference == REF_DROP;
        if (kind == 1) {
            section = S_ITEM, limit = 40, name = "items.csv";
        } else if (kind == 2) {
            section = S_ACCESSORY, limit = 40, name = "accessories.csv";
        } else if (kind == (drop ? 3u : 4u)) {
            section = S_KEY_ITEM, limit = 99, name = "key_items.csv";
        } else if (kind == (drop ? 4u : 3u)) {
            section = S_SECRET_KEY, limit = 99, name = "secret_keys.csv";
        }
        if (section < 0)
            return true; /* the game reads no record for the kind none */
        const int last = std::min(limit, count(section));
        if (value >= 1 && value <= last)
            return true;
        why = "the id " + std::to_string(value) + " is no record of " + name + " (1 to " + std::to_string(last) + ")";
        return false;
    }
    default: return true;
    }
}

/* An edit of a field of a row. */
struct RowEdit {
    int cell;
    const Column *column;
    bool joined;
    std::string value;
};

using Problem = std::function<void(int cell, const std::string &text)>;

/* Applies the edits of one row to copies of its record (and the joined record): first the fields
 * other fields depend on, then those whose names depend on them; checks the references after all of
 * them, and takes into the records the fields of the edits not refused. A name written beside a
 * reference is no part of its value. Returns whether a value changed. */
bool apply_row(const std::vector<RowEdit> &edits, uint8_t *record, uint32_t size, uint8_t *joined, uint32_t joined_size,
               const BatDat *bat, const std::string &table, const std::string &id, const Problem &problem) {
    std::vector<uint8_t> copy(record, record + size), joined_copy;
    if (joined)
        joined_copy.assign(joined, joined + joined_size);
    std::set<int> refused;
    auto where = [&](const RowEdit &e) { return table + " row " + id + " column " + e.column->field.name + ": "; };
    auto target_of = [&](const RowEdit &e) { return e.joined ? joined_copy.data() : copy.data(); };
    for (int pass = 0; pass < 2; pass++)
        for (const RowEdit &e : edits) {
            if ((e.column->resolve != nullptr) != (pass == 1))
                continue;
            uint8_t *target = target_of(e);
            const DataField field = field_of(*e.column, target);
            const std::string value =
                field.bits || field.type == FieldType::Bytes ? e.value : zgc::reference_value(e.value);
            std::string why;
            if (zgc::format_field(field, target, nullptr) == value)
                continue;
            if (!zgc::parse_field(field, value, target, nullptr, why)) {
                problem(e.cell, where(e) + why);
                refused.insert(e.cell);
            }
        }
    for (const RowEdit &e : edits) {
        std::string why;
        if (!refused.count(e.cell) && !reference_ok(*e.column, target_of(e), bat, why)) {
            problem(e.cell, where(e) + why);
            refused.insert(e.cell);
        }
    }
    /* The fields of the edits taken, the first pass first, as they were applied. */
    bool changed = false;
    for (int pass = 0; pass < 2; pass++)
        for (const RowEdit &e : edits) {
            if (refused.count(e.cell) || (e.column->resolve != nullptr) != (pass == 1))
                continue;
            uint8_t *to = e.joined ? joined : record;
            const uint8_t *from = target_of(e);
            const DataField field = field_of(*e.column, from);
            const std::string value = zgc::format_field(field, from, nullptr);
            std::string why;
            if (zgc::format_field(field, to, nullptr) != value && zgc::parse_field(field, value, to, nullptr, why))
                changed = true;
        }
    return changed;
}

/* ---- The K-2 debt quest ----
 *
 * The script of place 1610, cf\sc1610.sb, opens the K-2 sale window with the engine call
 * talk.menuDeptQuest(names, values, balance, mode) twice: mode 0 for the usable items, mode 1 for
 * the accessories. names and values are globals of the image whose value is the global index of a
 * list of 40 words (x2_menuDeptQuest reads them with vmEntryGet); entry i of a list is the item or
 * accessory i + 1 (its count is dataBoxChkCategory1 or 2 of i + 1), and the value is what selling
 * one takes off the debt (x2_msgSaleUpdate). The table holds those 80 words; an import rewrites
 * them in place and nothing else of the image. */

const char kQuestScriptPath[] = "cf\\sc1610.sb";
const char kQuestTable[] = "quests/k2-debt.csv";
const int kQuestEntries = 40;

/* The instructions of the script machine by their length in 16-bit words (0 for switch, whose
 * length is 5 + 4 per case), as x2_text_forms.cpp reads them. */
const int kOpLength[] = {1, 3, 3, 3, 3, 3, 3, 3, 3, 3, 1, 1, 1, 1, 3, 3, 3, 1, 3, 1, 1, 3, 1,
                         1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 1, 1, 1, 1, 1};

/* Where the two value lists of the quest lie in the image: byte offsets of their first words. */
struct QuestLists {
    size_t values[2] = {0, 0}; /* [0] items, [1] accessories */
};

bool find_quest_lists(const std::vector<uint8_t> &d, QuestLists &lists, std::string &why) {
    if (d.size() < 0x40 || std::memcmp(d.data(), "SB  ", 4) != 0) {
        why = std::string(kQuestScriptPath) + " is no script image";
        return false;
    }
    const uint32_t import_count = zgc::read_le(d.data() + 16, 4), code_offset = zgc::read_le(d.data() + 20, 4),
                   global_offset = zgc::read_le(d.data() + 24, 4), name_offset = zgc::read_le(d.data() + 32, 4),
                   import_offset = zgc::read_le(d.data() + 36, 4);
    if (code_offset != 0x40 || global_offset < code_offset || name_offset < global_offset || name_offset > d.size() ||
        import_offset + 4ull * import_count > d.size()) {
        why = std::string(kQuestScriptPath) + " has another layout than the game's images";
        return false;
    }
    const uint32_t globals = (name_offset - global_offset) / 4;
    auto global = [&](uint32_t i) { return static_cast<int32_t>(zgc::read_le(d.data() + global_offset + 4 * i, 4)); };
    /* The import of the engine call. */
    const size_t strings = import_offset + 4ull * import_count;
    int quest = -1;
    for (uint32_t i = 0; i < import_count; i++) {
        const uint32_t word = zgc::read_le(d.data() + import_offset + 4 * i, 4);
        const size_t owner = strings + (word >> 16), method = strings + (word & 0xFFFF);
        if (owner < d.size() && method < d.size() &&
            std::strcmp(reinterpret_cast<const char *>(d.data() + owner), "talk") == 0 &&
            std::strcmp(reinterpret_cast<const char *>(d.data() + method), "menuDeptQuest") == 0)
            quest = static_cast<int>(i);
    }
    if (quest < 0) {
        why = std::string(kQuestScriptPath) + " makes no call talk.menuDeptQuest";
        return false;
    }
    struct Ins {
        int op;
        int32_t operand;
    };
    std::vector<Ins> code;
    for (uint32_t at = code_offset; at + 1 < global_offset;) {
        const int op = static_cast<int>(zgc::read_le(d.data() + at, 2));
        if (op >= static_cast<int>(sizeof(kOpLength) / sizeof(kOpLength[0]))) {
            why = std::string(kQuestScriptPath) + ": an instruction the machine does not know";
            return false;
        }
        uint32_t length = static_cast<uint32_t>(kOpLength[op]);
        int32_t operand = 0;
        if (op == 0x25)
            length = 5 + 4 * zgc::read_le(d.data() + at + 2, 4);
        else if (length == 3)
            operand = static_cast<int32_t>(zgc::read_le(d.data() + at + 2, 4));
        code.push_back({op, operand});
        at += 2 * length;
    }
    /* Each call: count 4 pushed last; before it the pairs (value, type) of the four arguments, the
     * names and the values as globals (push_global 0x08 with type 0x2C), the mode as a constant. */
    int found[2] = {0, 0};
    for (size_t k = 9; k < code.size(); k++) {
        if (code[k].op != 0x15 || code[k].operand != quest)
            continue;
        /* ... names 0x2C values 0x2C balance type mode type count call */
        const Ins &count = code[k - 1], &mode = code[k - 3], &values = code[k - 7], &names = code[k - 9];
        const bool shape = count.op == 0x04 && count.operand == 4 && values.op == 0x08 && code[k - 6].op == 0x2C &&
                           names.op == 0x08 && code[k - 8].op == 0x2C;
        int m = -1;
        if (mode.op == 0x26 || mode.op == 0x27)
            m = 0;
        else if (mode.op == 0x04 && (mode.operand == 0 || mode.operand == 1))
            m = mode.operand;
        if (!shape || m < 0 || values.operand < 0 || static_cast<uint32_t>(values.operand) >= globals) {
            why = std::string(kQuestScriptPath) + ": a call talk.menuDeptQuest whose lists the table cannot follow";
            return false;
        }
        const int32_t start = global(static_cast<uint32_t>(values.operand));
        if (start != values.operand + 1 || static_cast<uint32_t>(start) + kQuestEntries > globals) {
            why = std::string(kQuestScriptPath) + ": the values of a call talk.menuDeptQuest are no list of 40 words";
            return false;
        }
        lists.values[m] = global_offset + 4ull * static_cast<uint32_t>(start);
        found[m]++;
    }
    if (found[0] != 1 || found[1] != 1) {
        why =
            std::string(kQuestScriptPath) + ": the image does not open the item list and the accessory list once each";
        return false;
    }
    return true;
}

const char *const kQuestKinds[2] = {"item", "accessory"};

void export_quest(const std::vector<uint8_t> &d, const QuestLists &lists, const Names *names,
                  void (*table)(void *user, const ZGameTable *table), void *user) {
    zgc::DataTable out;
    out.name = kQuestTable;
    out.source = kQuestScriptPath;
    out.columns = {"id", kInfoNameColumn, "debt_value"};
    for (int m = 0; m < 2; m++)
        for (int i = 0; i < kQuestEntries; i++) {
            const std::string name = names ? name_at(m == 0 ? names->items : names->accessories, i) : std::string();
            out.rows.push_back(
                {std::string(kQuestKinds[m]) + ":" + std::to_string(i + 1), name,
                 std::to_string(static_cast<int32_t>(zgc::read_le(d.data() + lists.values[m] + 4 * i, 4)))});
        }
    zgc::give_table(out, table, user);
}

/* The row of an id "item:<n>" or "accessory:<n>": the byte offset of its word, 0 for none. */
size_t quest_place(const QuestLists &lists, const std::string &id) {
    for (int m = 0; m < 2; m++) {
        const std::string prefix = std::string(kQuestKinds[m]) + ":";
        if (id.rfind(prefix, 0) != 0)
            continue;
        const int n = record_of(id.substr(prefix.size()), 1, kQuestEntries);
        return n < 0 ? 0 : lists.values[m] + 4ull * static_cast<size_t>(n);
    }
    return 0;
}

} // namespace

int table_export(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user, char *error,
                 size_t error_size) {
    if (!files || !table)
        return Z_ERROR_INVALID_ARGUMENT;
    int tables = 0;
    std::vector<uint8_t> data;
    std::unique_ptr<Names> names;
    const char *bat_path = kBatDatPath;
    if (!read_file(files, bat_path, data)) {
        bat_path = kBatDatPathJapanese;
        read_file(files, bat_path, data);
    }
    if (!data.empty()) {
        BatDat bat;
        std::string why;
        if (!parse_batdat(data, bat, why)) {
            copy_error(error, error_size, why);
            return Z_ERROR_FORMAT;
        }
        const zgc::GameTextFont &font = text_font(files);
        names = std::make_unique<Names>();
        fill_names(bat, font, *names);
        for (const BatTableSpec &spec : bat_specs()) {
            export_bat(bat_path, font, bat, *names, spec, table, user);
            tables++;
        }
    }
    for (const FileTableSpec &spec : file_specs()) {
        if (!read_file(files, spec.source, data))
            continue;
        export_file(spec, data, names.get(), table, user);
        tables++;
    }
    if (read_file(files, kQuestScriptPath, data)) {
        QuestLists lists;
        std::string why;
        if (!find_quest_lists(data, lists, why)) {
            copy_error(error, error_size, why);
            return Z_ERROR_FORMAT;
        }
        export_quest(data, lists, names.get(), table, user);
        tables++;
    }
    return tables;
}

int table_import(ZfsSystem *files, const ZGameTableCell *cells, int count,
                 void (*file)(void *user, const char *key, const void *data, size_t size),
                 void (*problem)(void *user, int cell, const char *text), void *user, char *error, size_t error_size) {
    if (!files || count < 0 || (count > 0 && !cells))
        return Z_ERROR_INVALID_ARGUMENT;
    const Problem report = [&](int cell, const std::string &text) {
        if (problem)
            problem(user, cell, text.c_str());
    };
    std::map<std::string, std::vector<zgc::CellEdit>> by_table = zgc::cells_by_table(cells, count);
    /* The information columns change nothing. */
    for (auto &t : by_table) {
        std::vector<zgc::CellEdit> kept;
        for (zgc::CellEdit &e : t.second)
            if (!zmod_table_column_is_info(e.column.c_str()))
                kept.push_back(std::move(e));
        t.second = std::move(kept);
    }
    {
        std::set<std::string> known;
        for (const BatTableSpec &spec : bat_specs())
            known.insert(spec.file);
        for (const FileTableSpec &spec : file_specs())
            known.insert(spec.file);
        known.insert(kQuestTable);
        for (const auto &t : by_table)
            if (!known.count(t.first))
                for (const zgc::CellEdit &e : t.second)
                    report(e.index, "the game has no table " + t.first);
    }
    std::vector<uint8_t> data;
    /* The battle data file. */
    BatDat bat;
    bool bat_read = false, bat_changed = false;
    const char *bat_path = kBatDatPath;
    const zgc::GameTextFont &font = text_font(files);
    auto read_bat = [&]() -> int {
        if (bat_read)
            return Z_OK;
        std::vector<uint8_t> bytes;
        std::string why;
        bat_path = kBatDatPath;
        if (!read_file(files, bat_path, bytes)) {
            bat_path = kBatDatPathJapanese;
            if (!read_file(files, bat_path, bytes)) {
                copy_error(error, error_size, std::string("cannot read ") + kBatDatPath);
                return Z_ERROR_IO;
            }
        }
        if (!parse_batdat(bytes, bat, why)) {
            copy_error(error, error_size, why);
            return Z_ERROR_FORMAT;
        }
        bat_read = true;
        return Z_OK;
    };
    for (const BatTableSpec &spec : bat_specs()) {
        auto found = by_table.find(spec.file);
        if (found == by_table.end() || found->second.empty())
            continue;
        const int r = read_bat();
        if (r != Z_OK)
            return r;
        BatTable &t = bat.tables[spec.section];
        const uint32_t rs = kRecordSize[spec.section];
        const std::vector<std::string> texts = text_columns(spec.section);
        std::map<int, std::vector<RowEdit>> rows;
        for (const zgc::CellEdit &e : found->second) {
            const std::string where = std::string(spec.file) + " row " + e.id + " column " + e.column;
            const int record = record_of(e.id, spec.first_id, t.count);
            if (record < 0) {
                report(e.index, std::string(spec.file) + " has no row " + e.id + " (rows " +
                                    std::to_string(spec.first_id) + " to " +
                                    std::to_string(spec.first_id + t.count - 1) + ")");
                continue;
            }
            bool done = false;
            for (size_t k = 0; k < texts.size() && !done; k++) {
                if (texts[k] != e.column)
                    continue;
                done = true;
                std::string bytes, why;
                const size_t room = texts[k] == kDescriptionColumn ? kDescriptionRoom : kNameRoom;
                if (!zgc::encode_game_text(font, e.value, bytes, why)) {
                    report(e.index, where + ": " + why);
                } else if (bytes.find('\0') != std::string::npos) {
                    report(e.index, where + ": a text cannot hold a zero byte");
                } else if (bytes.size() > room) {
                    report(e.index, where + ": the text is " + std::to_string(bytes.size()) +
                                        " bytes, the game has room for " + std::to_string(room));
                } else if (t.texts[static_cast<size_t>(record)][k] != bytes) {
                    t.texts[static_cast<size_t>(record)][k] = bytes;
                    bat_changed = true;
                }
            }
            for (const Column &c : spec.columns)
                if (!done && e.column == c.field.name) {
                    rows[record].push_back({e.index, &c, false, e.value});
                    done = true;
                }
            for (const Column &c : spec.joined_columns)
                if (!done && e.column == c.field.name) {
                    rows[record].push_back({e.index, &c, true, e.value});
                    done = true;
                }
            if (!done)
                report(e.index, std::string(spec.file) + " has no column " + e.column);
        }
        for (auto &row : rows) {
            uint8_t *record = t.records.data() + row.first * rs;
            uint8_t *joined = nullptr;
            uint32_t joined_size = 0;
            if (spec.joined >= 0) {
                BatTable &j = bat.tables[spec.joined];
                if (row.first < j.count) {
                    joined_size = kRecordSize[spec.joined];
                    joined = j.records.data() + row.first * joined_size;
                }
            }
            std::vector<RowEdit> edits;
            for (const RowEdit &e : row.second) {
                if (e.joined && !joined)
                    report(e.cell,
                           std::string(spec.file) + " row " + cells[e.cell].id + " has no " + e.column->field.name);
                else
                    edits.push_back(e);
            }
            if (apply_row(edits, record, rs, joined, joined_size, &bat, spec.file, cells[row.second.front().cell].id,
                          report))
                bat_changed = true;
        }
    }
    if (bat_changed) {
        std::vector<uint8_t> out;
        std::string why;
        if (!build_batdat(bat, out, why)) {
            /* Too large: every cell of the file is refused. */
            for (const BatTableSpec &spec : bat_specs()) {
                auto found = by_table.find(spec.file);
                if (found != by_table.end())
                    for (const zgc::CellEdit &e : found->second)
                        report(e.index, why);
            }
        } else if (file) {
            file(user, bat_path, out.data(), out.size());
        }
    }
    /* The field files. */
    for (const FileTableSpec &spec : file_specs()) {
        auto found = by_table.find(spec.file);
        if (found == by_table.end() || found->second.empty())
            continue;
        if (!read_file(files, spec.source, data)) {
            for (const zgc::CellEdit &e : found->second)
                report(e.index, spec.file + ": the game has no file " + spec.source);
            continue;
        }
        const int records = static_cast<int>(data.size() / spec.record_size);
        std::map<int, std::vector<RowEdit>> rows;
        for (const zgc::CellEdit &e : found->second) {
            const int record = record_of(e.id, spec.first_id, records);
            if (record < 0) {
                report(e.index, spec.file + " has no row " + e.id + " (rows " + std::to_string(spec.first_id) + " to " +
                                    std::to_string(spec.first_id + records - 1) + ")");
                continue;
            }
            bool done = false;
            for (const Column &c : spec.columns)
                if (!done && e.column == c.field.name) {
                    rows[record].push_back({e.index, &c, false, e.value});
                    done = true;
                }
            if (!done)
                report(e.index, spec.file + " has no column " + e.column);
        }
        /* The treasure boxes name records of the battle data file. */
        const BatDat *names = nullptr;
        if (spec.source == kTreasurePath && read_bat() == Z_OK)
            names = &bat;
        bool changed = false;
        for (auto &row : rows)
            if (apply_row(row.second, data.data() + row.first * spec.record_size, spec.record_size, nullptr, 0, names,
                          spec.file, cells[row.second.front().cell].id, report))
                changed = true;
        if (changed && file)
            file(user, spec.source.c_str(), data.data(), data.size());
    }
    /* The K-2 debt quest: the value words of the script image. */
    auto quest = by_table.find(kQuestTable);
    if (quest != by_table.end() && !quest->second.empty()) {
        QuestLists lists;
        std::string why;
        if (!read_file(files, kQuestScriptPath, data) || !find_quest_lists(data, lists, why)) {
            for (const zgc::CellEdit &e : quest->second)
                report(e.index, std::string(kQuestTable) + ": " +
                                    (why.empty() ? std::string("the game has no file ") + kQuestScriptPath : why));
        } else {
            DataField value = num("debt_value", 0, 4, true, 0, 0x7FFFFFFF).field;
            bool changed = false;
            for (const zgc::CellEdit &e : quest->second) {
                const size_t at = quest_place(lists, e.id);
                if (at == 0) {
                    report(e.index, std::string(kQuestTable) + " has no row " + e.id +
                                        " (item:1 to item:40, accessory:1 to accessory:40)");
                    continue;
                }
                if (e.column != "debt_value") {
                    report(e.index, std::string(kQuestTable) + " has no column " + e.column);
                    continue;
                }
                std::string problem_text;
                if (zgc::format_field(value, data.data() + at, nullptr) == zgc::reference_value(e.value))
                    continue;
                if (!zgc::parse_field(value, e.value, data.data() + at, nullptr, problem_text)) {
                    report(e.index, std::string(kQuestTable) + " row " + e.id + " column debt_value: " + problem_text);
                    continue;
                }
                changed = true;
            }
            if (changed && file)
                file(user, kQuestScriptPath, data.data(), data.size());
        }
    }
    return Z_OK;
}

} // namespace x2
