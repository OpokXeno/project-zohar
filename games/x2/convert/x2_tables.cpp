/* Episode II's data tables for mods: see x2_tables.h. */
#include "x2_tables.h"

#include "x2_text_forms.h"

#include "engine/zgc_data_table.h"
#include "engine/zgc_game_text.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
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
/* TecRecord.flags: the side, self, all, the flagged units and the script event (cmdExecute). */
const FieldBit kTargetBits[] = {{0x01, "allies"}, {0x02, "enemies"}, {0x04, "self"},
                                {0x08, "all"},    {0x10, "flagged"}, {0x20, "script_event"}};
/* TecRecord.techClass values the battle code tells apart (cmd_exec.c). */
const FieldName kTechClasses[] = {{0, "single"},     {1, "pair"},         {2, "slot_mark"},     {3, "combined_ether"},
                                  {4, "show_child"}, {5, "target_model"}, {10, "current_drain"}};
/* TecRecord.type: compared with the physical and ether paths of calcHitDmg. */
const FieldName kTechTypes[] = {{0, "physical"}, {1, "ether"}, {2, "item"}};
/* The data box categories of a drop (dataBoxInc): usable items, accessories, key items, secret keys. */
const FieldName kDropKinds[] = {{0, "none"}, {1, "item"}, {2, "accessory"}, {3, "key_item"}, {4, "secret_key"}};
/* What a treasure box hands out (runtime.c, uwamonoEventTable type). */
const FieldName kTreasureKinds[] = {{0, "none"}, {1, "item"}, {2, "accessory"}, {3, "secret_key"}, {4, "key_item"}};
/* UsableItemRecord.flags: 0x4000 marks an item the battle's item menu offers (choice_menu.c). */
const FieldBit kItemBits[] = {{0x4000, "battle"}};
/* SkillRecord.flags: a stat bonus (calcSkillInitSub), a status protection and a status resistance. */
const FieldBit kSkillBits[] = {{0x2000, "resistance"}, {0x4000, "protection"}, {0x8000, "stat_bonus"}};
/* SkillRecord.code with stat_bonus: the stats the amount (its low 7 bits) is added to. */
const FieldBit kBonusStats[] = {{0x0100, "max_hp_ep_percent"}, {0x0200, "speed"},          {0x0400, "ether_defence"},
                                {0x0800, "ether_attack"},      {0x1000, "evasion"},        {0x2000, "hit_rate"},
                                {0x4000, "physical_defence"},  {0x8000, "physical_attack"}};
/* SkillRecord.slotFlags: 0x2000 an effect of the slot table (calcSkillInit); 0x4000 and 0x8000 are
 * tested by calcCopyParaMake. */
const FieldBit kSlotBits[] = {{0x2000, "slot"}, {0x4000, "copy_4000"}, {0x8000, "copy_8000"}};

#define LIST(a) a, static_cast<int>(sizeof(a) / sizeof(a[0]))

/* What a column refers to: its value must name a record of another table. */
enum Reference { REF_NONE, REF_TECHNIQUE_OR_NONE, REF_SKILL_OR_NONE, REF_DROP, REF_TREASURE };

struct Column {
    DataField field = {};
    Reference reference = REF_NONE;
    /* For REF_DROP and REF_TREASURE: the offset and size of the kind in the record. */
    uint32_t kind_offset = 0;
    int kind_size = 0;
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
        bytes("unknown_19", 0x19, 1),
        num("slide_percent", 0x1A, 2, true),
        flags("unit_flags", 0x1C, 2, nullptr, 0),
        num("sequence", 0x1E, 2, true),
    };
    for (int k = 0; k < 4; k++)
        c.push_back(num(keep("break_zone_" + std::to_string(k + 1)), 0x20 + k, 1, true));
    for (int k = 0; k < 8; k++)
        c.push_back(num(keep(std::string("reaction_") + kAttributeNames[k]), 0x24 + k, 1, true));
    for (int k = 0; k < 8; k++)
        c.push_back(num(keep(std::string("reaction_chance_") + kAttributeNames[k]), 0x2C + k, 1, true, 0, 100));
    for (int k = 0; k < 4; k++)
        c.push_back(num(keep("skill_" + std::to_string(k + 1)), 0x34 + k, 1, true, 0, 104, REF_SKILL_OR_NONE));
    for (int k = 0; k < 32; k++) {
        char name[32];
        std::snprintf(name, sizeof(name), "resist_%s_%02d", k < 16 ? "l" : "h", k % 16 + 1);
        c.push_back(num(keep(name), 0x38 + k, 1, true));
    }
    c.push_back(flags("protect_mask_1", 0x58, 2, nullptr, 0));
    c.push_back(flags("protect_mask_2", 0x5A, 2, nullptr, 0));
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
        bytes("unknown_0e", 0x0E, 2),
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
        flags("hit_flags", 0x08, 2, nullptr, 0),
        num("ep_cost", 0x0A, 1, true),
        num("wait_weight", 0x0B, 1, true),
        flags("attributes", 0x0C, 2, LIST(kAttributeBits)),
        num("power", 0x0E, 1, false),
    };
    for (int k = 0; k < 3; k++)
        c.push_back(num(keep("mode_guard_" + std::to_string(k + 1)), 0x0F + k, 1, true));
    for (int k = 0; k < 4; k++)
        c.push_back(num(keep("strike_zone_" + std::to_string(k + 1)), 0x12 + k, 1, true));
    c.push_back(num("inflict_rate", 0x16, 1, true));
    c.push_back(num("status_row", 0x17, 1, true));
    c.push_back(flags("status_bits", 0x18, 2, nullptr, 0));
    c.push_back(num("effect_record", 0x1A, 2, true));
    c.push_back(choice("class", 0x1C, 1, LIST(kTechClasses), 255));
    c.push_back(num("phase", 0x1D, 1, true));
    c.push_back(num("motion", 0x1E, 2, true));
    return c;
}

std::vector<Column> ether_columns() {
    return {bytes("unknown_04", 0x04, 2), flags("ether_flags", 0x06, 2, nullptr, 0),
            num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE_OR_NONE), num("first_code", 0x0A, 1, false),
            num("second_code", 0x0B, 1, false)};
}

/* The code of a skill shares its halfword: the amount in the low 7 bits, the stats above them. */
std::vector<Column> skill_columns() {
    Column amount = num("amount", 0x0A, 2, false);
    amount.field.mask = 0x7F;
    return {bytes("unknown_04", 0x04, 2), flags("slot_flags", 0x06, 2, LIST(kSlotBits)),
            flags("skill_flags", 0x08, 2, LIST(kSkillBits)), amount,
            flags("stats", 0x0A, 2, LIST(kBonusStats), 0xFF80)};
}

std::vector<Column> accessory_columns() {
    return {bytes("unknown_04", 0x04, 6), num("skill", 0x0A, 2, true, 0, 104, REF_SKILL_OR_NONE),
            num("map_model_1", 0x0C, 1, true), num("map_model_2", 0x0D, 1, true), bytes("unknown_0e", 0x0E, 2)};
}

std::vector<Column> item_columns() {
    return {flags("item_flags", 0x04, 2, LIST(kItemBits)),
            bytes("unknown_06", 0x06, 2),
            num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE_OR_NONE),
            num("map_model_1", 0x0A, 1, true),
            num("map_model_2", 0x0B, 1, true),
            num("amount", 0x0C, 2, true),
            bytes("unknown_0e", 0x0E, 2)};
}

std::vector<Column> key_item_columns() {
    return {num("map_model_1", 0x04, 1, true), num("map_model_2", 0x05, 1, true), bytes("unknown_06", 0x06, 2)};
}

std::vector<Column> double_tech_columns() {
    return {bytes("unknown_04", 0x04, 4), num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE_OR_NONE),
            num("required_stock", 0x0A, 2, true, 0, 3), num("first_character", 0x0C, 2, true, 0, 15),
            num("second_character", 0x0E, 2, true, 0, 15)};
}

std::vector<Column> special_attack_columns() {
    return {bytes("unknown_04", 0x04, 4), num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE_OR_NONE),
            num("required_level", 0x0A, 2, true), flags("characters", 0x0C, 2, nullptr, 0),
            bytes("unknown_0e", 0x0E, 2)};
}

std::vector<Column> es_special_columns() {
    return {bytes("unknown_04", 0x04, 4), num("technique", 0x08, 2, true, 0, 0x7FFF, REF_TECHNIQUE_OR_NONE),
            num("model", 0x0A, 2, true), num("model_joint", 0x0C, 2, false),
            num("required_stock", 0x0E, 2, true, 0, 3)};
}

std::vector<Column> halfword_columns(const char *stem, int count, uint32_t base, bool is_signed) {
    std::vector<Column> c;
    for (int k = 0; k < count; k++)
        c.push_back(num(keep(std::string(stem) + std::to_string(k + 1)), base + 2 * k, 2, is_signed));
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

std::vector<Column> growth_columns() {
    std::vector<Column> c = halfword_columns("start_", 8, 0, false);
    std::vector<Column> t = halfword_columns("target_", 8, 16, false);
    c.insert(c.end(), t.begin(), t.end());
    return c;
}

/* A table of the battle data file: which of its tables, the first record's id, its columns, and
 * the table whose record of the same place adds columns to the row (the enemies' rewards). */
struct BatTableSpec {
    const char *file;
    int section;
    int first_id;
    std::vector<Column> columns;
    int joined = -1;
    std::vector<Column> joined_columns = {};
};

const std::vector<BatTableSpec> &bat_specs() {
    static const std::vector<BatTableSpec> specs = [] {
        std::vector<BatTableSpec> s;
        s.push_back({"battle/characters.csv", S_PARTY, 1, unit_columns()});
        BatTableSpec enemies = {"battle/enemies.csv", S_ENEMY, 16, unit_columns()};
        enemies.joined = S_ENEMY_REWARD;
        enemies.joined_columns = reward_columns();
        s.push_back(enemies);
        s.push_back({"battle/techniques.csv", S_TECHNIQUE, 1, technique_columns()});
        s.push_back({"battle/think_rows.csv", S_THINK_ROWS, 1, halfword_columns("entry_", 10, 0, true)});
        s.push_back({"battle/effect_lists.csv", S_EFFECT_LISTS, 1, halfword_columns("effect_", 3, 0, true)});
        s.push_back({"battle/character_children.csv", S_CHILD_PAIRS, 1, child_pair_columns()});
        s.push_back({"battle/ethers.csv", S_ETHER, 1, ether_columns()});
        s.push_back({"battle/skills.csv", S_SKILL, 1, skill_columns()});
        s.push_back({"items/accessories.csv", S_ACCESSORY, 1, accessory_columns()});
        s.push_back({"items/items.csv", S_ITEM, 1, item_columns()});
        s.push_back({"items/secret_keys.csv", S_SECRET_KEY, 1, {}});
        s.push_back({"items/key_items.csv", S_KEY_ITEM, 1, key_item_columns()});
        s.push_back({"battle/double_techs.csv", S_DOUBLE_TECH, 1, double_tech_columns()});
        s.push_back({"battle/special_attacks.csv", S_SPECIAL_ATTACK, 1, special_attack_columns()});
        s.push_back({"battle/es_special_attacks.csv", S_ES_SPECIAL, 1, es_special_columns()});
        s.push_back({"battle/experience.csv", S_EXPERIENCE, 0, {num("exp", 0, 4, true, 0, 0x7FFFFFFF)}});
        s.push_back({"battle/growth.csv", S_GROWTH, 1, growth_columns()});
        s.push_back({"battle/messages.csv", S_MESSAGES, 1, {}});
        return s;
    }();
    return specs;
}

const char *const kNameColumn = "name";
const char *const kDescriptionColumn = "description";
const char *const kTextColumn = "text";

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

/* A file of records of one size: the treasure boxes, the map object keys, the field enemies'
 * behaviour. */
struct FileTableSpec {
    std::string file;
    std::string source;
    uint32_t record_size;
    int first_id;
    std::vector<Column> columns;
};

/* matumoto\treasurebox.dat: uwamonoEventTable, what each treasure box of the map objects hands out
 * (runtime.c). */
std::vector<Column> treasure_columns() {
    std::vector<Column> c = {bytes("unknown_00", 0, 2), choice("kind", 2, 2, LIST(kTreasureKinds), 4),
                             num("item_id", 4, 2, true, 0, 0x7FFF, REF_TREASURE), num("count", 6, 2, true, 0, 99)};
    c[2].kind_offset = 2;
    c[2].kind_size = 2;
    return c;
}

/* matumoto\enemyorder.dat: uwamonoKeyRowTable, the rows uwamonoCreateRecord finds by key (runtime.c). */
std::vector<Column> map_key_columns() {
    return {num("key", 0, 2, true), num("gate_clear", 2, 1, false), num("gate_set", 3, 1, false),
            num("value", 4, 4, true), bytes("unknown_08", 8, 8)};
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
            bytes("unknown_24", 0x24, 4),
            num("wander_time", 0x28, 2, true),
            num("pick_count_a", 0x2A, 2, true),
            num("wait_time", 0x2C, 2, true),
            num("pick_count_b", 0x2E, 2, true)};
}

const char kTreasurePath[] = "matumoto\\treasurebox.dat";
const char kMapKeyPath[] = "matumoto\\enemyorder.dat";
/* The field enemies' presets on the discs: the files the places' resource scripts name with the
 * command enemy (x2_xglCdLoadEneFile). */
const char *const kBehaviourFiles[] = {"enemy001", "enemy010", "enemy_001", "npc_001"};

std::vector<FileTableSpec> file_specs() {
    std::vector<FileTableSpec> s;
    s.push_back({"field/treasure_boxes.csv", kTreasurePath, 8, 0, treasure_columns()});
    s.push_back({"field/map_object_keys.csv", kMapKeyPath, 16, 0, map_key_columns()});
    for (const char *name : kBehaviourFiles)
        s.push_back({std::string("field/enemy_behaviour/") + name + ".csv", std::string("cf\\") + name + ".ene", 0x30,
                     0, behaviour_columns()});
    return s;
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

void record_cells(const std::vector<Column> &columns, const uint8_t *record, std::vector<std::string> &cells) {
    for (const Column &c : columns)
        cells.push_back(zgc::format_field(c.field, record, nullptr));
}

void export_bat(const zgc::GameTextFont &font, const BatDat &bat, const BatTableSpec &spec,
                void (*table)(void *user, const ZGameTable *table), void *user) {
    zgc::DataTable out;
    out.name = spec.file;
    out.source = kBatDatPath;
    out.columns = {"id"};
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
        std::vector<std::string> cells = {std::to_string(spec.first_id + r)};
        for (size_t k = 0; k < texts.size(); k++)
            cells.push_back(zgc::decode_game_text(font, t.texts[static_cast<size_t>(r)][k]));
        record_cells(spec.columns, t.records.data() + r * rs, cells);
        if (spec.joined >= 0) {
            const BatTable &j = bat.tables[spec.joined];
            const uint32_t js = kRecordSize[spec.joined];
            std::vector<uint8_t> zero(js, 0);
            record_cells(spec.joined_columns, r < j.count ? j.records.data() + r * js : zero.data(), cells);
        }
        out.rows.push_back(std::move(cells));
    }
    zgc::give_table(out, table, user);
}

void export_file(const FileTableSpec &spec, const std::vector<uint8_t> &data,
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
        record_cells(spec.columns, data.data() + r * spec.record_size, cells);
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

/* Whether a value of a reference column names a record: techniques, skills, the item of a kind. */
bool reference_ok(const Column &c, const uint8_t *record, const BatDat *bat, std::string &why) {
    if (c.reference == REF_NONE || !bat)
        return true;
    const long value = std::strtol(zgc::format_field(c.field, record, nullptr).c_str(), nullptr, 10);
    auto count = [&](int section) { return bat->tables[section].count; };
    switch (c.reference) {
    case REF_TECHNIQUE_OR_NONE:
        if (value >= 0 && value <= count(S_TECHNIQUE))
            return true;
        why = "the technique " + std::to_string(value) + " does not exist (techniques.csv has 1 to " +
              std::to_string(count(S_TECHNIQUE)) + ", 0 for none)";
        return false;
    case REF_SKILL_OR_NONE:
        if (value >= 0 && value <= count(S_SKILL))
            return true;
        why = "the skill " + std::to_string(value) + " does not exist (skills.csv has 1 to " +
              std::to_string(count(S_SKILL)) + ", 0 for none)";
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

/* Applies the edits of one row to copies of its record (and the joined record), checks the
 * references after all of them, and takes into the records the fields of the edits not refused.
 * Returns whether a value changed. */
bool apply_row(const std::vector<RowEdit> &edits, uint8_t *record, uint32_t size, uint8_t *joined, uint32_t joined_size,
               const BatDat *bat, const std::string &table, const std::string &id, const Problem &problem) {
    std::vector<uint8_t> copy(record, record + size), joined_copy;
    if (joined)
        joined_copy.assign(joined, joined + joined_size);
    std::set<int> refused;
    auto where = [&](const RowEdit &e) { return table + " row " + id + " column " + e.column->field.name + ": "; };
    for (const RowEdit &e : edits) {
        uint8_t *target = e.joined ? joined_copy.data() : copy.data();
        std::string why;
        if (zgc::format_field(e.column->field, target, nullptr) == e.value)
            continue;
        if (!zgc::parse_field(e.column->field, e.value, target, nullptr, why)) {
            problem(e.cell, where(e) + why);
            refused.insert(e.cell);
        }
    }
    for (const RowEdit &e : edits) {
        std::string why;
        if (!refused.count(e.cell) && !reference_ok(*e.column, e.joined ? joined_copy.data() : copy.data(), bat, why)) {
            problem(e.cell, where(e) + why);
            refused.insert(e.cell);
        }
    }
    bool changed = false;
    for (const RowEdit &e : edits) {
        if (refused.count(e.cell))
            continue;
        uint8_t *to = e.joined ? joined : record;
        const std::string value =
            zgc::format_field(e.column->field, e.joined ? joined_copy.data() : copy.data(), nullptr);
        std::string why;
        if (zgc::format_field(e.column->field, to, nullptr) != value &&
            zgc::parse_field(e.column->field, value, to, nullptr, why))
            changed = true;
    }
    return changed;
}

} // namespace

int table_export(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user, char *error,
                 size_t error_size) {
    if (!files || !table)
        return Z_ERROR_INVALID_ARGUMENT;
    int tables = 0;
    std::vector<uint8_t> data;
    if (read_file(files, kBatDatPath, data)) {
        BatDat bat;
        std::string why;
        if (!parse_batdat(data, bat, why)) {
            copy_error(error, error_size, why);
            return Z_ERROR_FORMAT;
        }
        const zgc::GameTextFont &font = text_font(files);
        for (const BatTableSpec &spec : bat_specs()) {
            export_bat(font, bat, spec, table, user);
            tables++;
        }
    }
    for (const FileTableSpec &spec : file_specs()) {
        if (!read_file(files, spec.source, data))
            continue;
        export_file(spec, data, table, user);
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
    const std::map<std::string, std::vector<zgc::CellEdit>> by_table = zgc::cells_by_table(cells, count);
    {
        std::set<std::string> known;
        for (const BatTableSpec &spec : bat_specs())
            known.insert(spec.file);
        for (const FileTableSpec &spec : file_specs())
            known.insert(spec.file);
        for (const auto &t : by_table)
            if (!known.count(t.first))
                for (const zgc::CellEdit &e : t.second)
                    report(e.index, "the game has no table " + t.first);
    }
    std::vector<uint8_t> data;
    /* The battle data file. */
    BatDat bat;
    bool bat_read = false, bat_changed = false;
    const zgc::GameTextFont &font = text_font(files);
    auto read_bat = [&]() -> int {
        if (bat_read)
            return Z_OK;
        std::vector<uint8_t> bytes;
        std::string why;
        if (!read_file(files, kBatDatPath, bytes)) {
            copy_error(error, error_size, std::string("cannot read ") + kBatDatPath);
            return Z_ERROR_IO;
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
        if (found == by_table.end())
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
            file(user, kBatDatPath, out.data(), out.size());
        }
    }
    /* The field files. */
    for (const FileTableSpec &spec : file_specs()) {
        auto found = by_table.find(spec.file);
        if (found == by_table.end())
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
    return Z_OK;
}

} // namespace x2
