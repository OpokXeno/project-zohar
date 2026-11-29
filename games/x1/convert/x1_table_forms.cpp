/* Episode I's data tables for mods: see x1_table_forms.h. */
#include "x1_table_forms.h"

#include "x1_terminal_tables.h"
#include "x1_text_forms.h"

#include "engine/zgc_data_table.h"
#include "engine/zgc_text_table.h"

#include "zohar/zmod.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace x1 {

namespace {

using zgc::DataField;
using zgc::FieldBit;
using zgc::FieldName;
using zgc::FieldType;

void copy_error(char *out, size_t size, const std::string &text) {
    if (out && size)
        std::snprintf(out, size, "%s", text.c_str());
}

bool read_game_file(ZfsSystem *files, const std::string &path, std::vector<uint8_t> &data) {
    ZfsFile *f = zfs_open(files, path.c_str());
    if (!f)
        return false;
    data.resize(static_cast<size_t>(zfs_size(f)));
    const bool ok = zfs_read(f, 0, data.data(), static_cast<int64_t>(data.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

/* ---- Field helpers ---- */

DataField num(const char *name, uint32_t offset, FieldType type, int64_t min = 1, int64_t max = 0) {
    DataField f = {};
    f.name = name;
    f.offset = offset;
    f.type = type;
    f.min = min;
    f.max = max;
    return f;
}

DataField flags(const char *name, uint32_t offset, FieldType type, const FieldBit *bits, int count) {
    DataField f = num(name, offset, type);
    f.bits = bits;
    f.bit_count = count;
    return f;
}

/* A field whose values have names; closed when the code takes no other value. */
DataField named(const char *name, uint32_t offset, FieldType type, const FieldName *names, int count,
                bool closed = true) {
    DataField f = num(name, offset, type, 0, 0);
    f.min = 1, f.max = 0;
    f.names = names;
    f.name_count = count;
    int64_t low = names[0].value, high = names[0].value;
    for (int i = 1; i < count; i++) {
        low = std::min(low, names[i].value);
        high = std::max(high, names[i].value);
    }
    if (closed) {
        f.min = low;
        f.max = high;
    }
    return f;
}

DataField text(const char *name, uint32_t offset, uint32_t size) {
    DataField f = num(name, offset, FieldType::Text);
    f.size = size;
    return f;
}

/* The names of the columns of the bytes whose meaning the code does not name, kept for every
 * layout the program makes. */
std::vector<std::string> &filler_names() {
    static std::vector<std::string> names;
    return names;
}

const char *filler_name(const char *kind, uint32_t offset) {
    char name[32];
    std::snprintf(name, sizeof(name), "%s_%02x", kind, offset);
    std::vector<std::string> &names = filler_names();
    for (const std::string &n : names)
        if (n == name)
            return n.c_str();
    names.reserve(4096); /* the strings stay where they are */
    names.push_back(name);
    return names.back().c_str();
}

/* The layout with a column for every byte the named fields leave, which no code of the game
 * reads: a 16-bit word where two bytes at an even offset are free, a byte elsewhere, named by their
 * offset (unused_0a). */
std::vector<DataField> complete(std::vector<DataField> fields, uint32_t size) {
    std::vector<bool> used(size, false);
    for (const DataField &f : fields)
        for (uint32_t b = 0; b < zgc::field_size(f); b++)
            used[f.offset + b] = true;
    for (uint32_t at = 0; at < size;) {
        if (used[at]) {
            at++;
            continue;
        }
        if (at % 2 == 0 && at + 1 < size && !used[at + 1]) {
            fields.push_back(num(filler_name("unused", at), at, FieldType::U16));
            at += 2;
        } else {
            fields.push_back(num(filler_name("unused", at), at, FieldType::U8));
            at++;
        }
    }
    std::sort(fields.begin(), fields.end(), [](const DataField &a, const DataField &b) { return a.offset < b.offset; });
    return fields;
}

/* ---- The names of bits and values ---- */

/* The characters that may equip a weapon or an accessory: bit 0x8000 >> (character - 1). */
const FieldBit kCharacterBits[] = {
    {0x8000, "character_1"},  {0x4000, "character_2"},  {0x2000, "character_3"},  {0x1000, "character_4"},
    {0x0800, "character_5"},  {0x0400, "character_6"},  {0x0200, "character_7"},  {0x0100, "character_8"},
    {0x0080, "character_9"},  {0x0040, "character_10"}, {0x0020, "character_11"}, {0x0010, "character_12"},
    {0x0008, "character_13"}, {0x0004, "character_14"}, {0x0002, "character_15"}, {0x0001, "character_16"}};
/* Weapons: MenuBulletCheck and the shop's ammunition panel test 0x100; the shop's sale test 0x1000. */
const FieldBit kWeaponFlags[] = {{0x0100, "takes_ammo"}, {0x1000, "cannot_sell"}};
/* The equipment class the menus test (MENU_EQUIP_CLASS_). */
const FieldBit kEquipClass[] = {{0x4000, "character"}, {0x2000, "agws"}};
/* Techniques: calcCounter's 0x800; scenarioSrcEndChk's TEC_PROC_FLOW_SPEC 0x20. */
const FieldBit kTechniqueFlags[] = {{0x0020, "special_flow"}, {0x0800, "no_counter"}};
/* The target byte of techniques and items (enum CalcTrgFlag): the low two bits are the range the
 * key guide names, 0x40 and 0x80 the side calcTrg2PE chooses. */
const FieldBit kTargetBits[] = {{0x01, "range_line"}, {0x02, "range_air"}, {0x04, "not_agws"}, {0x08, "self"},
                                {0x10, "whole_side"}, {0x20, "fallen"},    {0x40, "own_side"}, {0x80, "other_side"}};
/* The attribute the key guide names and the battle's damage reads: a kind of hit and an element. */
const FieldBit kAttributeBits[] = {{0x80, "strike"}, {0x40, "slash"},     {0x20, "pierce"}, {0x10, "ice"},
                                   {0x08, "fire"},   {0x04, "lightning"}, {0x02, "spirit"}, {0x01, "beam"}};
/* Ethers: unitCmdEther's 0x2000 disables the ether after it is used; the ether menu's 0x4000. */
const FieldBit kEtherFlags[] = {{0x2000, "once_per_battle"}, {0x4000, "no_transfer"}};
/* Items: the item menu's 0x8000 (MENU_ITEM_USE_ALLOWED) and the shop's 0x1000. */
const FieldBit kItemFlags[] = {{0x8000, "usable_in_menu"}, {0x1000, "cannot_sell"}};
const FieldBit kSaleFlags[] = {{0x1000, "cannot_sell"}};
/* The use byte of items: calcDItemChk's 0x1 (a double action may use the item twice). */
const FieldBit kItemUseBits[] = {{0x01, "double_use"}};
/* The effects of an item, in the order calcUseItem applies them (ITEM_EFFECT_). */
const FieldBit kItemEffects[] = {{0x0001, "recover_hp"},      {0x0002, "recover_ep"},    {0x0004, "clear_status"},
                                 {0x0008, "recover_hp_rate"}, {0x0010, "set_status"},    {0x0020, "protect_status"},
                                 {0x0040, "wait_offset"},     {0x0080, "growth"},        {0x0100, "power_switch"},
                                 {0x0200, "skill_points"},    {0x0400, "ether_points"},  {0x0800, "tech_points"},
                                 {0x1000, "party_byte"},      {0x2000, "damage_hp_rate"}};
/* The statuses an item's clear_status removes (calcUseItem). */
const FieldName kClearGroups[] = {{0, "all"}, {1, "group_0"}, {2, "group_1"}};
/* The kinds of things an enemy drops (itemGrpChk). */
const FieldName kDropKinds[] = {{0, "item"}, {1, "weapon"}, {2, "ammo"}, {3, "accessory"}};
/* The kinds of things a box or a symbol of the field gives (GetItemName). */
const FieldName kBoxKinds[] = {{0, "item"}, {1, "weapon"}, {2, "ammo"}, {3, "accessory"}, {10, "event_item"}};
/* The unit flags the battle tests (enum CalcUnitFlag). */
const FieldBit kUnitFlags[] = {
    {0x0001, "no_hit_result_2"}, {0x0002, "no_hit_result_1"},   {0x0040, "agws"},
    {0x0100, "no_near_attack"},  {0x0200, "reversed_recovery"}, {0x0800, "blocks_back_line"}};
/* Technique kinds the battle compares (TEC_KIND_FIXED_AP). */
const FieldName kTechniqueKinds[] = {{6, "fixed_ap"}};

/* ---- The tables ---- */

const char kBattleData[] = "data\\yamamoto\\batdat.bin";
const char kShopData[] = "data\\endou\\shop\\shopdata.bin";
const char kSkillData[] = "data\\endou\\skill\\skilldat.bin";
const char kTecData[] = "data\\endou\\tec\\tecdata.bin";
const char kTecInit[] = "data\\endou\\tec\\tecinit.bin";
const char kParaUp[] = "data\\endou\\para\\paraup.bin";
const char kEtherTree[] = "data\\endou\\ether\\etree.bin";
const char kMapEx[] = "data\\endou\\mapex.bin";
const char kSaveMap[] = "data\\endou\\savemap.bin";
const char kItemBox[] = "data\\karakama\\itembox.dat";
const char kEventItems[] = "data\\karakama\\evtitem.dat";

/* ---- The names of the records ----
 *
 * The game names its records from the text tables of its program (text\ov01.en.txt), by tables of
 * keys in the order of the record numbers (x1_table_names.inc, made from the game's name tables).
 * The names fill the information column [name] of a table and stand beside a number that refers to
 * a record: "12 (Med Kit)". A table read without the program's text tables has neither. */

#include "x1_table_names.inc"

struct Names {
    std::map<std::string, std::string> text; /* key of text\ov01.en.txt: readable text */
    std::map<int, std::string> event_items;
    std::map<int, std::string> techniques; /* by the weapons and ethers that use them */

    template <size_t N> std::string of(const char *const (&keys)[N], long id) const {
        if (id < 1 || static_cast<size_t>(id) > N || !keys[id - 1][0])
            return "";
        auto found = text.find(keys[id - 1]);
        return found == text.end() ? std::string() : found->second;
    }
    std::string item(long id) const { return of(kItemNames, id); }
    std::string weapon(long id) const { return of(kWeaponNames, id); }
    std::string ammo(long id) const { return of(kAmmoNames, id); }
    std::string accessory(long id) const { return of(kAccessoryNames, id); }
    std::string ether(long id) const { return of(kEtherNames, id); }
    std::string skill(long id) const { return of(kSkillNames, id); }
    std::string frame(long id) const { return of(kFrameNames, id); }
    std::string engine(long id) const { return of(kEngineNames, id); }
    /* A character by its id: the party (1 to 16), the A.G.W.S. (17 to 32), the enemies (33 on). */
    std::string character(long id) const { return id <= 32 ? of(kPlayerNames, id) : of(kEnemyNames, id - 32); }
    /* A technique: the normal (1 to 44) and the special techniques (45 on) have names of their own,
     * the others the weapon or the ether that uses them. */
    std::string technique(long id) const {
        if (id >= 1 && id <= 44)
            return of(kNormalTechniqueNames, id);
        if (id >= 45 && id < 45 + static_cast<long>(std::size(kSpecialTechniqueNames)))
            return of(kSpecialTechniqueNames, id - 44);
        auto found = techniques.find(static_cast<int>(id));
        return found == techniques.end() ? std::string() : found->second;
    }
    /* A thing of a kind of kDropKinds or kBoxKinds. */
    std::string thing(long kind, long id) const {
        switch (kind) {
        case 0: return item(id);
        case 1: return weapon(id);
        case 2: return ammo(id);
        case 3: return accessory(id);
        case 10: {
            auto found = event_items.find(static_cast<int>(id));
            return found == event_items.end() ? std::string() : found->second;
        }
        default: return "";
        }
    }
};

/* A table of records: count rows, row r's id, and where a field of row r lies in the file (the
 * byte its offset counts from). */
struct RecordTable {
    std::string name;
    std::string path;
    std::vector<DataField> fields;
    int count = 0;
    std::function<std::string(int row)> id;
    std::function<size_t(int row, const DataField &field)> place;
    /* The information column [name]: the record's name. Null for a table without one. */
    std::function<std::string(const Names &names, int row)> label;
    /* The fields that refer to other records: the name of the record a value names. */
    std::map<std::string, std::function<std::string(const Names &names, int row, long value)>> refs;
};

using Ref = std::function<std::string(const Names &names, int row, long value)>;

/* A reference to a record of a kind, by its value alone. */
Ref ref(std::string (Names::*of)(long) const) {
    return [of](const Names &n, int, long value) { return (n.*of)(value); };
}

std::function<std::string(int)> numbered(int first) {
    return [first](int row) { return std::to_string(row + first); };
}

std::function<size_t(int, const DataField &)> records_at(size_t offset, uint32_t size) {
    return [offset, size](int row, const DataField &) { return offset + static_cast<size_t>(row) * size; };
}

/* The sections of the battle data: the header's byte offsets, a section from its offset to the next. */
struct BattleSection {
    const char *table;
    int header_field; /* the index of the offset among the header's 32-bit words */
    uint32_t record_size;
    int first_id;
    std::vector<DataField> (*layout)();
};

/* The record of a unit is the start of the battle's parameter block of a unit (CalcUnitParam). */
std::vector<DataField> unit_layout() {
    std::vector<DataField> f = {num("max_hp", 0x00, FieldType::U16),
                                num("max_ep", 0x02, FieldType::U16),
                                num("attack", 0x04, FieldType::U16),
                                num("physical_defense", 0x06, FieldType::U16),
                                num("ether_attack", 0x08, FieldType::U16),
                                num("ether_defense", 0x0A, FieldType::U16),
                                num("accuracy", 0x0C, FieldType::S8),
                                num("evasion", 0x0D, FieldType::S8),
                                num("agility", 0x0E, FieldType::S8),
                                num("move_kind", 0x0F, FieldType::S8),
                                num("attack_range", 0x10, FieldType::S16),
                                num("defense_range", 0x12, FieldType::S16),
                                num("level", 0x14, FieldType::S8, 1, 99),
                                num("size_class", 0x15, FieldType::S8),
                                num("counter_rate", 0x16, FieldType::S8),
                                num("script_value_17", 0x17, FieldType::U8),
                                flags("conditions", 0x18, FieldType::U16, nullptr, 0),
                                flags("special_defense", 0x1A, FieldType::U16, nullptr, 0),
                                flags("flags", 0x1C, FieldType::U16, kUnitFlags, 6),
                                num("script_value_1e", 0x1E, FieldType::U16),
                                num("boost_chance", 0x20, FieldType::S8, 0, 100),
                                num("start_boost", 0x21, FieldType::U8)};
    static const char *const kProtect[8] = {"status_protect_1", "status_protect_2", "status_protect_3",
                                            "status_protect_4", "status_protect_5", "status_protect_6",
                                            "status_protect_7", "status_protect_8"};
    for (int i = 0; i < 8; i++)
        f.push_back(flags(kProtect[i], static_cast<uint32_t>(0x24 + i * 2), FieldType::U16, nullptr, 0));
    return complete(f, 0x34);
}

std::vector<DataField> technique_layout() {
    return complete({flags("target", 0x00, FieldType::U8, kTargetBits, 8), num("ep_cost", 0x01, FieldType::S8),
                     flags("flags", 0x02, FieldType::U16, kTechniqueFlags, 2), num("job_type", 0x04, FieldType::S8),
                     num("extra_row", 0x05, FieldType::S8), num("power_level", 0x06, FieldType::U8),
                     num("agility", 0x07, FieldType::S8), num("status_kind_1", 0x08, FieldType::U8),
                     num("status_kind_2", 0x09, FieldType::U8), num("status_kind_3", 0x0A, FieldType::U8),
                     num("act_motion", 0x0B, FieldType::S8), num("status_category", 0x0C, FieldType::S8),
                     num("status_rate", 0x0D, FieldType::S8), flags("status_mask", 0x0E, FieldType::U16, nullptr, 0),
                     num("hit_count", 0x10, FieldType::S8),
                     named("kind", 0x11, FieldType::S8, kTechniqueKinds, 1, false),
                     flags("attribute", 0x12, FieldType::U16, kAttributeBits, 8), num("motion", 0x14, FieldType::S16),
                     num("effect", 0x16, FieldType::S16)},
                    0x18);
}

std::vector<DataField> enemy_reward_layout() {
    return complete({num("experience", 0x00, FieldType::S32, 0, 0x7FFFFFFF), num("money", 0x04, FieldType::U16),
                     num("tech_points", 0x06, FieldType::U8), num("ether_points", 0x07, FieldType::U8),
                     num("skill_points", 0x08, FieldType::U8), num("normal_drop_rate", 0x0A, FieldType::U8, 0, 100),
                     num("rare_drop_rate", 0x0B, FieldType::U8, 0, 100), num("change_rate", 0x0C, FieldType::U8),
                     named("normal_drop_kind", 0x0D, FieldType::U8, kDropKinds, 4),
                     named("rare_drop_kind", 0x0E, FieldType::U8, kDropKinds, 4),
                     named("change_kind", 0x0F, FieldType::U8, kDropKinds, 4), num("normal_drop", 0x10, FieldType::U8),
                     num("rare_drop", 0x11, FieldType::U8), num("change_item", 0x12, FieldType::U8)},
                    0x14);
}

std::vector<DataField> weapon_layout() {
    return complete({num("attack", 0x00, FieldType::S16), num("price", 0x02, FieldType::S32, 0, 0x7FFFFFFF),
                     flags("flags", 0x06, FieldType::U16, kWeaponFlags, 2),
                     flags("characters", 0x08, FieldType::U16, kCharacterBits, 16),
                     num("motion_type", 0x0A, FieldType::S16), flags("class", 0x0C, FieldType::U16, kEquipClass, 2),
                     flags("mounts", 0x0E, FieldType::U8, nullptr, 0), num("ap_cost", 0x0F, FieldType::S8),
                     num("ammo_attack", 0x10, FieldType::U8), num("weight", 0x11, FieldType::U8),
                     num("wagl", 0x12, FieldType::S16), num("technique", 0x14, FieldType::S16, 0, 871),
                     num("double_action", 0x18, FieldType::S16), num("ammo", 0x1A, FieldType::S16, 0, 178),
                     num("physical_defense", 0x1C, FieldType::S16), num("physical_armor", 0x1E, FieldType::U16)},
                    0x20);
}

std::vector<DataField> ether_layout() {
    return complete({flags("flags", 0x02, FieldType::U16, kEtherFlags, 2), num("weight", 0x04, FieldType::S16),
                     num("technique", 0x06, FieldType::S16, 0, 871),
                     num("point_cost", 0x08, FieldType::S16, 0, 0x7FFF)},
                    0x0C);
}

std::vector<DataField> item_layout() {
    return complete(
        {num("price", 0x00, FieldType::S32, 0, 0x7FFFFFFF), flags("flags", 0x04, FieldType::U16, kItemFlags, 2),
         flags("target", 0x08, FieldType::U8, kTargetBits, 8), flags("use", 0x09, FieldType::U8, kItemUseBits, 1),
         num("power", 0x0A, FieldType::U8), named("clear_group", 0x0B, FieldType::U8, kClearGroups, 3),
         flags("effects", 0x0C, FieldType::U16, kItemEffects, 14), num("value", 0x0E, FieldType::U16),
         num("sound", 0x10, FieldType::S16)},
        0x14);
}

std::vector<DataField> ammo_layout() {
    return complete({num("attack", 0x00, FieldType::S16), num("status_category", 0x02, FieldType::S8),
                     num("status_rate", 0x03, FieldType::S8), flags("status_mask", 0x04, FieldType::U16, nullptr, 0),
                     num("price", 0x06, FieldType::S32, 0, 0x7FFFFFFF),
                     flags("flags", 0x0A, FieldType::U16, kSaleFlags, 1), num("weapon", 0x0C, FieldType::S16, 0, 115)},
                    0x0E);
}

std::vector<DataField> accessory_layout() {
    return complete({num("price", 0x00, FieldType::S32, 0, 0x7FFFFFFF),
                     flags("flags", 0x04, FieldType::U16, kSaleFlags, 1),
                     flags("characters", 0x06, FieldType::U16, kCharacterBits, 16),
                     num("category", 0x0A, FieldType::U16), num("physical_defense", 0x0C, FieldType::U8),
                     num("ether_defense", 0x0D, FieldType::U8), num("skill", 0x0E, FieldType::U16)},
                    0x10);
}

std::vector<DataField> skill_layout() {
    return complete(
        {flags("type_flags", 0x00, FieldType::U16, nullptr, 0), flags("level_flags", 0x02, FieldType::U16, nullptr, 0)},
        0x08);
}

std::vector<DataField> experience_layout() {
    return {num("to_next_level", 0x00, FieldType::S32, 0, 0x7FFFFFFF)};
}

/* The parameters of a character: the eight values a new game starts the level curve at, then the
 * eight the curve moves toward by level 100 (calcLvUp), in this order. */
const char *const kParameters[8] = {"attack",   "physical_defense", "ether_attack", "ether_defense",
                                    "accuracy", "evasion",          "max_hp",       "max_ep"};

std::vector<DataField> parameter_layout() {
    static std::vector<std::string> names;
    names.reserve(16); /* the strings stay where they are */
    if (names.empty())
        for (const char *p : kParameters)
            names.push_back(std::string("start_") + p);
    if (names.size() == 8)
        for (const char *p : kParameters)
            names.push_back(std::string("level_100_") + p);
    std::vector<DataField> f;
    for (int i = 0; i < 16; i++)
        f.push_back(num(names[static_cast<size_t>(i)].c_str(), static_cast<uint32_t>(i * 2), FieldType::U16));
    return f;
}

std::vector<DataField> frame_layout() {
    return complete({num("price", 0x00, FieldType::S32, 0, 0x7FFFFFFF), flags("agws", 0x06, FieldType::U16, nullptr, 0),
                     num("frame_hp", 0x08, FieldType::S16), num("physical_armor", 0x0A, FieldType::S16),
                     num("ether_armor", 0x0C, FieldType::S16), num("agility", 0x0E, FieldType::S16)},
                    0x10);
}

std::vector<DataField> engine_layout() {
    return complete({num("price", 0x00, FieldType::S32, 0, 0x7FFFFFFF), flags("agws", 0x06, FieldType::U16, nullptr, 0),
                     num("drive_power", 0x08, FieldType::S16)},
                    0x0C);
}

/* A list of numbers of one kind: name_1 to name_count, 16-bit, from 0. */
std::vector<DataField> numbers(const char *name, int count, uint32_t size) {
    static std::vector<std::string> names;
    names.reserve(64);
    std::vector<DataField> f;
    for (int i = 0; i < count; i++) {
        const std::string n = std::string(name) + "_" + std::to_string(i + 1);
        auto at = std::find(names.begin(), names.end(), n);
        if (at == names.end()) {
            names.push_back(n);
            at = names.end() - 1;
        }
        f.push_back(num(at->c_str(), static_cast<uint32_t>(i * 2), FieldType::S16));
    }
    return complete(f, size);
}

std::vector<DataField> normal_init_layout() {
    return numbers("technique", 6, 0x0C);
}
std::vector<DataField> special_init_layout() {
    return numbers("special", 6, 0x0C);
}
std::vector<DataField> ether_init_layout() {
    return numbers("ether", 12, 0x18);
}

/* Eight pairs: a special technique and the level a character learns it at (calcLvUp). */
std::vector<DataField> special_table_layout() {
    static const char *const kNames[16] = {"special_1", "level_1", "special_2", "level_2", "special_3", "level_3",
                                           "special_4", "level_4", "special_5", "level_5", "special_6", "level_6",
                                           "special_7", "level_7", "special_8", "level_8"};
    std::vector<DataField> f;
    for (int i = 0; i < 16; i++)
        f.push_back(num(kNames[i], static_cast<uint32_t>(i * 2), FieldType::U16));
    return f;
}

/* What a character starts with (dataPlUnitInit): three weapon slots of a weapon, its hand and its
 * ammunition, three accessories, an A.G.W.S. with its frame and generator. */
std::vector<DataField> default_equipment_layout() {
    return complete(
        {num("weapon_1", 0x00, FieldType::S16), num("hand_1", 0x02, FieldType::S8), num("ammo_1", 0x04, FieldType::S16),
         num("weapon_2", 0x06, FieldType::S16), num("hand_2", 0x08, FieldType::S8), num("ammo_2", 0x0A, FieldType::S16),
         num("weapon_3", 0x0C, FieldType::S16), num("hand_3", 0x0E, FieldType::S8), num("ammo_3", 0x10, FieldType::S16),
         num("accessory_1", 0x12, FieldType::S16), num("accessory_2", 0x14, FieldType::S16),
         num("accessory_3", 0x16, FieldType::S16), num("agws", 0x18, FieldType::S16),
         num("frame", 0x1A, FieldType::S16), num("engine", 0x1C, FieldType::S16)},
        0x20);
}

/* The header's words: 0 the count of sections, 1 the size, then the offsets in this order. */
const BattleSection kBattleSections[] = {
    {"battle/units.csv", 2, 0x34, 1, unit_layout},
    {"battle/techniques.csv", 3, 0x18, 1, technique_layout},
    {"battle/normal-init.csv", 4, 0x0C, 1, normal_init_layout},
    {"battle/special-init.csv", 5, 0x0C, 1, special_init_layout},
    {"battle/ether-init.csv", 6, 0x18, 1, ether_init_layout},
    {"battle/weapons.csv", 7, 0x20, 1, weapon_layout},
    {"battle/ethers.csv", 8, 0x0C, 1, ether_layout},
    {"battle/items.csv", 9, 0x14, 1, item_layout},
    {"battle/ammo.csv", 10, 0x0E, 1, ammo_layout},
    {"battle/accessories.csv", 11, 0x10, 1, accessory_layout},
    {"battle/skills.csv", 12, 0x08, 1, skill_layout},
    {"battle/enemy-rewards.csv", 13, 0x14, 33, enemy_reward_layout},
    {"battle/experience.csv", 14, 0x04, 0, experience_layout},
    {"battle/parameters.csv", 15, 0x20, 1, parameter_layout},
    {"battle/special-table.csv", 16, 0x20, 1, special_table_layout},
    {"battle/default-equipment.csv", 17, 0x20, 1, default_equipment_layout},
    {"battle/frames.csv", 18, 0x10, 1, frame_layout},
    {"battle/engines.csv", 19, 0x0C, 1, engine_layout},
};
const int kBattleHeaderWords = 20;

/* The value of a field of a row of a table. */
long field_value(const RecordTable &t, const std::vector<uint8_t> &data, int row, const char *name) {
    for (const DataField &f : t.fields)
        if (std::strcmp(f.name, name) == 0) {
            const std::string cell = zgc::format_field(f, data.data() + t.place(row, f), nullptr);
            long value = std::strtol(cell.c_str(), nullptr, 10);
            for (int n = 0; n < f.name_count; n++)
                if (cell == f.names[n].name)
                    value = static_cast<long>(f.names[n].value);
            return value;
        }
    return 0;
}

/* The names and references of the tables of the battle data. */
void name_battle_table(RecordTable &t, const std::vector<uint8_t> &data) {
    const std::string &n = t.name;
    const auto character = [](const Names &names, int row) { return names.character(row + 1); };
    if (n == "battle/units.csv" || n == "battle/normal-init.csv" || n == "battle/special-init.csv" ||
        n == "battle/ether-init.csv" || n == "battle/parameters.csv" || n == "battle/special-table.csv" ||
        n == "battle/default-equipment.csv")
        t.label = character;
    if (n == "battle/enemy-rewards.csv") {
        t.label = [](const Names &names, int row) { return names.character(row + 33); };
        for (const char *kind : {"normal_drop", "rare_drop", "change_item"}) {
            const std::string kind_field = std::string(kind) == "normal_drop" ? "normal_drop_kind"
                                           : std::string(kind) == "rare_drop" ? "rare_drop_kind"
                                                                              : "change_kind";
            const RecordTable copy = t;
            t.refs[kind] = [copy, kind_field, &data](const Names &names, int row, long value) {
                return names.thing(field_value(copy, data, row, kind_field.c_str()), value);
            };
        }
    }
    if (n == "battle/techniques.csv")
        t.label = [](const Names &names, int row) { return names.technique(row + 1); };
    if (n == "battle/weapons.csv") {
        t.label = [](const Names &names, int row) { return names.weapon(row + 1); };
        t.refs["technique"] = [](const Names &names, int, long v) { return names.technique(v); };
        t.refs["ammo"] = ref(&Names::ammo);
    }
    if (n == "battle/ethers.csv") {
        t.label = [](const Names &names, int row) { return names.ether(row + 1); };
        t.refs["technique"] = [](const Names &names, int, long v) { return names.technique(v); };
    }
    if (n == "battle/items.csv")
        t.label = [](const Names &names, int row) { return names.item(row + 1); };
    if (n == "battle/ammo.csv") {
        t.label = [](const Names &names, int row) { return names.ammo(row + 1); };
        t.refs["weapon"] = ref(&Names::weapon);
    }
    if (n == "battle/accessories.csv") {
        t.label = [](const Names &names, int row) { return names.accessory(row + 1); };
        t.refs["skill"] = ref(&Names::skill);
    }
    if (n == "battle/skills.csv")
        t.label = [](const Names &names, int row) { return names.skill(row + 1); };
    if (n == "battle/frames.csv")
        t.label = [](const Names &names, int row) { return names.frame(row + 1); };
    if (n == "battle/engines.csv")
        t.label = [](const Names &names, int row) { return names.engine(row + 1); };
    const auto technique = [](const Names &names, int, long v) { return names.technique(v); };
    for (int i = 1; i <= 12; i++) {
        t.refs["technique_" + std::to_string(i)] = technique;
        t.refs["special_" + std::to_string(i)] = technique;
        t.refs["ether_" + std::to_string(i)] = ref(&Names::ether);
    }
    if (n == "battle/default-equipment.csv")
        for (int i = 1; i <= 3; i++) {
            t.refs["weapon_" + std::to_string(i)] = ref(&Names::weapon);
            t.refs["ammo_" + std::to_string(i)] = ref(&Names::ammo);
            t.refs["accessory_" + std::to_string(i)] = ref(&Names::accessory);
        }
    if (n == "battle/default-equipment.csv") {
        t.refs["agws"] = ref(&Names::character);
        t.refs["frame"] = ref(&Names::frame);
        t.refs["engine"] = ref(&Names::engine);
    }
}

/* The record tables of the battle data, from its header. */
bool battle_tables(const std::vector<uint8_t> &data, std::vector<RecordTable> &tables, std::string &error) {
    if (data.size() < kBattleHeaderWords * 4u) {
        error = std::string(kBattleData) + " is shorter than its header";
        return false;
    }
    uint32_t offsets[kBattleHeaderWords];
    for (int i = 0; i < kBattleHeaderWords; i++)
        offsets[i] = zgc::read_le(data.data() + i * 4, 4);
    const uint32_t end = std::min<uint32_t>(offsets[1], static_cast<uint32_t>(data.size()));
    const int sections = static_cast<int>(sizeof(kBattleSections) / sizeof(kBattleSections[0]));
    for (int s = 0; s < sections; s++) {
        const BattleSection &section = kBattleSections[s];
        const uint32_t start = offsets[section.header_field];
        uint32_t next = end;
        for (int other = 2; other < kBattleHeaderWords; other++)
            if (offsets[other] > start && offsets[other] < next)
                next = offsets[other];
        if (start > end || next > end) {
            error = std::string(kBattleData) + ": the section of " + section.table + " lies outside the file";
            return false;
        }
        RecordTable t;
        t.name = section.table;
        t.path = kBattleData;
        t.fields = section.layout();
        t.count = static_cast<int>((next - start) / section.record_size);
        t.id = numbered(section.first_id);
        t.place = records_at(start, section.record_size);
        name_battle_table(t, data);
        tables.push_back(std::move(t));
    }
    return true;
}

/* The shops: 20 records of 0x170 bytes, each nine lists of 20 ids and four A.G.W.S. ids. */
const char *const kShopLists[9] = {"items",     "weapons", "accessories", "ammo", "agws-weapons", "agws-accessories",
                                   "agws-ammo", "frames",  "engines"};
const char *const kSlotNames[20] = {"slot_01", "slot_02", "slot_03", "slot_04", "slot_05", "slot_06", "slot_07",
                                    "slot_08", "slot_09", "slot_10", "slot_11", "slot_12", "slot_13", "slot_14",
                                    "slot_15", "slot_16", "slot_17", "slot_18", "slot_19", "slot_20"};

void shop_tables(const std::vector<uint8_t> &data, std::vector<RecordTable> &tables) {
    constexpr uint32_t shop_size = 0x170;
    const int shops = static_cast<int>(data.size() / shop_size);
    RecordTable goods;
    goods.name = "shops/goods.csv";
    goods.path = kShopData;
    for (int s = 0; s < 20; s++)
        goods.fields.push_back(num(kSlotNames[s], static_cast<uint32_t>(s * 2), FieldType::U16));
    goods.count = shops * 9;
    goods.id = [](int row) { return std::to_string(row / 9 + 1) + ":" + kShopLists[row % 9]; };
    goods.place = [](int row, const DataField &) {
        return static_cast<size_t>(row / 9) * shop_size + static_cast<size_t>(row % 9) * 40;
    };
    /* The numbers of a list name records of its kind. */
    for (int s = 0; s < 20; s++)
        goods.refs[kSlotNames[s]] = [](const Names &names, int row, long value) {
            switch (row % 9) {
            case 0: return names.item(value);
            case 1:
            case 4: return names.weapon(value);
            case 2:
            case 5: return names.accessory(value);
            case 3:
            case 6: return names.ammo(value);
            case 7: return names.frame(value);
            default: return names.engine(value);
            }
        };
    tables.push_back(std::move(goods));
    RecordTable agws;
    agws.name = "shops/agws.csv";
    agws.path = kShopData;
    for (int s = 0; s < 4; s++)
        agws.fields.push_back(num(kSlotNames[s], static_cast<uint32_t>(s * 2), FieldType::U16));
    agws.count = shops;
    agws.id = numbered(1);
    agws.place = [](int row, const DataField &) { return static_cast<size_t>(row) * shop_size + 9 * 40; };
    for (int s = 0; s < 4; s++)
        agws.refs[kSlotNames[s]] = ref(&Names::character);
    tables.push_back(std::move(agws));
}

/* The menus' tables of data\endou. */
void menu_tables(const std::string &path, const std::vector<uint8_t> &data, std::vector<RecordTable> &tables) {
    if (path == kSkillData && data.size() >= 0x188) {
        /* Arrays by skill id: the level cap (0x7e bytes), the point cost (0x80 halfwords), then the
         * points of the next level by skill level. */
        RecordTable skills;
        skills.name = "menus/skills.csv";
        skills.path = path;
        skills.fields = {num("level_cap", 0, FieldType::U8), num("point_cost", 0, FieldType::U16)};
        skills.count = 0x7E;
        skills.id = numbered(0);
        skills.label = [](const Names &names, int row) { return names.skill(row); };
        skills.place = [](int row, const DataField &f) {
            return f.type == FieldType::U8 ? static_cast<size_t>(row) : 0x7E + static_cast<size_t>(row) * 2;
        };
        tables.push_back(std::move(skills));
        RecordTable levels;
        levels.name = "menus/skill-levels.csv";
        levels.path = path;
        levels.fields = {num("next_level_points", 0, FieldType::U16)};
        levels.count = 5;
        levels.id = numbered(0);
        levels.place = [](int row, const DataField &) { return 0x17E + static_cast<size_t>(row) * 2; };
        tables.push_back(std::move(levels));
    } else if (path == kTecData && data.size() >= 8 * 0x40) {
        /* A record of 0x40 bytes per character: arrays of its eight techniques. */
        RecordTable growth;
        growth.name = "menus/technique-growth.csv";
        growth.path = path;
        growth.fields = {num("base_power", 0x00, FieldType::U8), num("level_point_increment", 0x08, FieldType::U8),
                         num("level_point_base", 0x10, FieldType::U16), num("speed_point_cost", 0x20, FieldType::U16),
                         num("wait_point_cost", 0x30, FieldType::U16)};
        growth.count = 64;
        growth.id = [](int row) { return std::to_string(row / 8 + 1) + ":" + std::to_string(row % 8 + 1); };
        growth.label = [](const Names &names, int row) { return names.character(row / 8 + 1); };
        growth.place = [](int row, const DataField &f) {
            const size_t step = f.type == FieldType::U8 ? 1 : 2;
            return static_cast<size_t>(row / 8) * 0x40 + static_cast<size_t>(row % 8) * step;
        };
        tables.push_back(std::move(growth));
    } else if (path == kTecInit && data.size() >= 8 * 32) {
        /* A record of 32 bytes per character: the start level, speed, wait and level limit of each
         * of its eight techniques. */
        RecordTable start;
        start.name = "menus/technique-start.csv";
        start.path = path;
        start.fields = {num("level", 0, FieldType::U8), num("speed", 8, FieldType::U8), num("wait", 16, FieldType::U8),
                        num("level_limit", 24, FieldType::U8)};
        start.count = 64;
        start.id = [](int row) { return std::to_string(row / 8 + 1) + ":" + std::to_string(row % 8 + 1); };
        start.place = [](int row, const DataField &) {
            return static_cast<size_t>(row / 8) * 32 + static_cast<size_t>(row % 8);
        };
        start.label = [](const Names &names, int row) { return names.character(row / 8 + 1); };
        tables.push_back(std::move(start));
    } else if (path == kParaUp && data.size() >= 120 * 2) {
        /* Halfwords: the rate of each stat of characters 1 to 7 from 0, the base from 64, eight a
         * character in the order of the slots below. */
        static const DataField kFields[] = {
            num("rate_attack", 0, FieldType::U16),         num("rate_physical_defense", 2, FieldType::U16),
            num("rate_ether_attack", 4, FieldType::U16),   num("rate_ether_defense", 6, FieldType::U16),
            num("rate_accuracy", 8, FieldType::U16),       num("rate_evasion", 10, FieldType::U16),
            num("rate_max_hp", 12, FieldType::U16),        num("rate_max_ep", 14, FieldType::U16),
            num("base_attack", 128, FieldType::U16),       num("base_physical_defense", 130, FieldType::U16),
            num("base_ether_attack", 132, FieldType::U16), num("base_ether_defense", 134, FieldType::U16),
            num("base_accuracy", 136, FieldType::U16),     num("base_evasion", 138, FieldType::U16),
            num("base_max_hp", 140, FieldType::U16),       num("base_max_ep", 142, FieldType::U16)};
        RecordTable para;
        para.name = "menus/parameter-growth.csv";
        para.path = path;
        para.fields.assign(std::begin(kFields), std::end(kFields));
        para.count = 7;
        para.id = numbered(1);
        para.place = [](int row, const DataField &) { return static_cast<size_t>(row) * 16; };
        para.label = [](const Names &names, int row) { return names.character(row + 1); };
        tables.push_back(std::move(para));
    } else if (path == kEtherTree && data.size() >= 80 * 4) {
        RecordTable tree;
        tree.name = "menus/ether-tree.csv";
        tree.path = path;
        tree.fields = {num("evolution_1", 0, FieldType::U8, 0, 80), num("evolution_2", 1, FieldType::U8, 0, 80),
                       num("evolution_3", 2, FieldType::U8, 0, 80), num("unused_03", 3, FieldType::U8)};
        tree.count = 80;
        tree.id = numbered(1);
        tree.place = records_at(0, 4);
        tree.label = [](const Names &names, int row) { return names.ether(row + 1); };
        for (const char *e : {"evolution_1", "evolution_2", "evolution_3"})
            tree.refs[e] = ref(&Names::ether);
        tables.push_back(std::move(tree));
    } else if (path == kItemBox) {
        /* 601 records of 8 bytes, by the item number a box or a symbol of the field names. */
        RecordTable boxes;
        boxes.name = "field/item-boxes.csv";
        boxes.path = path;
        boxes.fields = {named("kind", 0, FieldType::S8, kBoxKinds, 5), num("item", 1, FieldType::U8),
                        num("count", 2, FieldType::S8), num("chance", 3, FieldType::S8),
                        num("money", 4, FieldType::S32, 0, 0x7FFFFFFF)};
        boxes.count = static_cast<int>(data.size() / 8);
        boxes.id = numbered(0);
        boxes.place = records_at(0, 8);
        {
            const RecordTable copy = boxes;
            boxes.refs["item"] = [copy, &data](const Names &names, int row, long value) {
                return names.thing(field_value(copy, data, row, "kind"), value);
            };
        }
        tables.push_back(std::move(boxes));
    } else if (path == kSaveMap) {
        RecordTable places;
        places.name = "menus/save-places.csv";
        places.path = path;
        places.fields = {text("area", 0, 0x21), text("place", 0x21, 0x21), num("map", 0x42, FieldType::S16),
                         num("unused_44", 0x44, FieldType::U16)};
        places.count = static_cast<int>(data.size() / 0x46);
        places.id = numbered(1);
        places.place = records_at(0, 0x46);
        tables.push_back(std::move(places));
    }
}

/* ---- The texts of the segment addresses (mapex.bin) ----
 *
 * Three blocks of texts, each ended by a zero byte, one after another: the descriptions from 0,
 * the item names from 0x3c0, the place names from 0x540 to the end; segment s shows text s - 1 of
 * each block (segments 0 and 1 the first). The menu reads the file into 0x2000 bytes. */
const uint32_t kMapExBlocks[3] = {0, 0x3C0, 0x540};
const uint32_t kMapExRoom = 0x2000;
const char *const kMapExNames[3] = {"description", "item", "place"};

std::vector<std::string> mapex_texts(const std::vector<uint8_t> &data, int block) {
    const size_t start = kMapExBlocks[block];
    const size_t end = block < 2 ? kMapExBlocks[block + 1] : data.size();
    std::vector<std::string> texts;
    size_t last = 0; /* the number of texts up to the last one that is not empty */
    for (size_t at = start; at < std::min(end, data.size());) {
        size_t zero = at;
        while (zero < end && zero < data.size() && data[zero])
            zero++;
        texts.emplace_back(reinterpret_cast<const char *>(data.data() + at), zero - at);
        if (zero > at)
            last = texts.size();
        at = zero + 1;
    }
    texts.resize(last);
    return texts;
}

void mapex_table(const std::vector<uint8_t> &data, zgc::DataTable &table) {
    table.name = "menus/segment-texts.csv";
    table.source = kMapEx;
    table.columns = {"id", "text"};
    for (int b = 0; b < 3; b++) {
        const std::vector<std::string> texts = mapex_texts(data, b);
        for (size_t i = 0; i < texts.size(); i++)
            table.rows.push_back({std::string(kMapExNames[b]) + ":" + std::to_string(i + 1),
                                  zgc::decode_game_text(game_text_font(), texts[i])});
    }
}

/* Writes the texts of mapex.bin with the cells' texts. */
void mapex_apply(std::vector<uint8_t> &data, const std::vector<zgc::CellEdit> &cells,
                 const std::function<void(int, const std::string &)> &problem, bool &changed) {
    std::vector<std::string> texts[3];
    for (int b = 0; b < 3; b++)
        texts[b] = mapex_texts(data, b);
    bool any = false;
    for (const zgc::CellEdit &c : cells) {
        const size_t colon = c.id.find(':');
        int block = -1;
        for (int b = 0; b < 3 && colon != std::string::npos; b++)
            if (c.id.compare(0, colon, kMapExNames[b]) == 0)
                block = b;
        const long index = block < 0 ? 0 : std::strtol(c.id.c_str() + colon + 1, nullptr, 10);
        if (block < 0 || index < 1 || static_cast<size_t>(index) > texts[block].size()) {
            problem(c.index, "the table has no row " + c.id);
            continue;
        }
        if (c.column != "text") {
            problem(c.index, "the table has no column " + c.column);
            continue;
        }
        std::string bytes, why;
        if (!zgc::encode_game_text(game_text_font(), c.value, bytes, why)) {
            problem(c.index, why);
            continue;
        }
        if (bytes.find('\0') != std::string::npos) {
            problem(c.index, "a text cannot hold a zero byte");
            continue;
        }
        if (texts[block][static_cast<size_t>(index - 1)] == bytes)
            continue;
        texts[block][static_cast<size_t>(index - 1)] = bytes;
        any = true;
    }
    if (!any)
        return;
    /* The blocks again, each padded with zero bytes to the start of the next. */
    std::vector<uint8_t> out;
    for (int b = 0; b < 3; b++) {
        std::string block;
        for (const std::string &t : texts[b])
            block += t + '\0';
        const size_t room = b < 2 ? kMapExBlocks[b + 1] - kMapExBlocks[b] : kMapExRoom - kMapExBlocks[2];
        if (block.size() > room) {
            for (const zgc::CellEdit &c : cells)
                if (c.id.rfind(kMapExNames[b], 0) == 0)
                    problem(c.index, std::string("the ") + kMapExNames[b] + " texts take " +
                                         std::to_string(block.size()) + " bytes, the game has room for " +
                                         std::to_string(room));
            return;
        }
        out.insert(out.end(), block.begin(), block.end());
        const size_t end = b < 2 ? kMapExBlocks[b + 1] : std::max(data.size(), kMapExBlocks[2] + block.size());
        out.resize(end, 0);
    }
    data = std::move(out);
    changed = true;
}

/* ---- The event items (evtitem.dat) ----
 *
 * 255 records of 0x80 bytes, item 1 first: the item's name and its description, each ended by a
 * zero byte, sharing the record's room. */
const size_t kEventItemSize = 0x80;

bool event_item_texts(const std::vector<uint8_t> &data, size_t record, std::string &name, std::string &description) {
    const size_t at = record * kEventItemSize, end = at + kEventItemSize;
    if (end > data.size())
        return false;
    size_t zero = at;
    while (zero < end && data[zero])
        zero++;
    name.assign(reinterpret_cast<const char *>(data.data() + at), zero - at);
    size_t second = std::min(zero + 1, end), stop = second;
    while (stop < end && data[stop])
        stop++;
    description.assign(reinterpret_cast<const char *>(data.data() + second), stop - second);
    return true;
}

void event_items_table(const std::vector<uint8_t> &data, zgc::DataTable &table) {
    table.name = "field/event-items.csv";
    table.source = kEventItems;
    table.columns = {"id", "name", "description"};
    std::string name, description;
    for (size_t r = 0; event_item_texts(data, r, name, description); r++)
        table.rows.push_back({std::to_string(r + 1), zgc::decode_game_text(game_text_font(), name),
                              zgc::decode_game_text(game_text_font(), description)});
}

void event_items_apply(std::vector<uint8_t> &data, const std::vector<zgc::CellEdit> &cells,
                       const std::function<void(int, const std::string &)> &problem, bool &changed) {
    for (const zgc::CellEdit &c : cells) {
        const long id = c.id.find_first_not_of("0123456789") == std::string::npos && !c.id.empty()
                            ? std::strtol(c.id.c_str(), nullptr, 10)
                            : 0;
        std::string name, description;
        if (id < 1 || !event_item_texts(data, static_cast<size_t>(id - 1), name, description)) {
            problem(c.index, "the table has no row " + c.id);
            continue;
        }
        if (c.column != "name" && c.column != "description") {
            problem(c.index, "the table has no column " + c.column);
            continue;
        }
        std::string &target = c.column == "name" ? name : description;
        if (zgc::decode_game_text(game_text_font(), target) == c.value)
            continue;
        std::string bytes, why;
        if (!zgc::encode_game_text(game_text_font(), c.value, bytes, why)) {
            problem(c.index, why);
            continue;
        }
        if (bytes.find('\0') != std::string::npos) {
            problem(c.index, "a text cannot hold a zero byte");
            continue;
        }
        target = bytes;
        if (name.size() + description.size() + 2 > kEventItemSize) {
            problem(c.index, "the name and the description take " +
                                 std::to_string(name.size() + description.size() + 2) +
                                 " bytes with their zero bytes, the record holds " + std::to_string(kEventItemSize));
            continue;
        }
        uint8_t *record = data.data() + static_cast<size_t>(id - 1) * kEventItemSize;
        std::memset(record, 0, kEventItemSize);
        std::memcpy(record, name.data(), name.size());
        std::memcpy(record + name.size() + 1, description.data(), description.size());
        changed = true;
    }
}

/* ---- All tables ---- */

const char *const kTableFiles[] = {kBattleData, kShopData,  kSkillData, kTecData, kTecInit,
                                   kParaUp,     kEtherTree, kSaveMap,   kItemBox};

bool record_tables(const std::string &path, const std::vector<uint8_t> &data, std::vector<RecordTable> &tables,
                   std::string &error) {
    if (path == kBattleData)
        return battle_tables(data, tables, error);
    if (path == kShopData)
        shop_tables(data, tables);
    else
        menu_tables(path, data, tables);
    return true;
}

/* The bytes of a field of a row, checked to lie in the file. */
bool field_inside(const RecordTable &t, int row, const DataField &f, size_t size) {
    return t.place(row, f) + f.offset + zgc::field_size(f) <= size;
}

} // namespace

namespace {

/* The names of the game's records, from the program's text tables and the event items' file. */
Names read_names(ZfsSystem *files) {
    Names names;
    std::vector<uint8_t> data;
    if (read_game_file(files, "text\\ov01.en.txt", data))
        for (const zgc::TableEntry &e : zgc::parse_text_table(std::string(data.begin(), data.end())))
            names.text[e.key] = zgc::decode_game_text(game_text_font(), e.bytes);
    if (read_game_file(files, kEventItems, data)) {
        std::string name, description;
        for (size_t r = 0; event_item_texts(data, r, name, description); r++)
            names.event_items[static_cast<int>(r + 1)] = zgc::decode_game_text(game_text_font(), name);
    }
    return names;
}

/* A table's rows with its information column and the names beside its references. */
zgc::DataTable named_rows(const RecordTable &t, const std::vector<uint8_t> &data, const Names &names) {
    zgc::DataTable out;
    out.name = t.name;
    out.source = t.path;
    zgc::layout_rows(
        out, t.fields, t.count, t.id, [&](int row, const DataField &f) { return data.data() + t.place(row, f); },
        &game_text_font());
    for (size_t c = 1; c < out.columns.size(); c++) {
        auto r = t.refs.find(out.columns[c]);
        if (r == t.refs.end())
            continue;
        for (int row = 0; row < t.count; row++) {
            std::string &cell = out.rows[static_cast<size_t>(row)][c];
            char *end = nullptr;
            const long value = std::strtol(cell.c_str(), &end, 10);
            if (cell.empty() || *end || value == 0)
                continue;
            const std::string name = r->second(names, row, value);
            if (!name.empty())
                cell += " (" + name + ")";
        }
    }
    if (t.label) {
        out.columns.insert(out.columns.begin() + 1, "[name]");
        for (int row = 0; row < t.count; row++)
            out.rows[static_cast<size_t>(row)].insert(out.rows[static_cast<size_t>(row)].begin() + 1,
                                                      t.label(names, row));
    }
    return out;
}

} // namespace

int table_export(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user, char *error,
                 size_t error_size) {
    int count = 0;
    Names names = read_names(files);
    /* Every file's tables first: the techniques take the names of the weapons and ethers that use them. */
    std::map<std::string, std::vector<uint8_t>> datas;
    std::vector<std::pair<std::string, RecordTable>> all;
    for (const char *path : kTableFiles) {
        std::vector<uint8_t> &data = datas[path];
        if (!read_game_file(files, path, data))
            continue;
        std::vector<RecordTable> tables;
        std::string why;
        if (!record_tables(path, data, tables, why)) {
            copy_error(error, error_size, why);
            return Z_ERROR_FORMAT;
        }
        for (RecordTable &t : tables) {
            /* Rows whose fields lie past the end of a short file are left out. */
            while (t.count > 0) {
                bool inside = true;
                for (const DataField &f : t.fields)
                    inside = inside && field_inside(t, t.count - 1, f, data.size());
                if (inside)
                    break;
                t.count--;
            }
            all.push_back({path, std::move(t)});
        }
    }
    for (const auto &entry : all) {
        const RecordTable &t = entry.second;
        const std::vector<uint8_t> &data = datas[entry.first];
        const bool weapons = t.name == "battle/weapons.csv", ethers = t.name == "battle/ethers.csv";
        if (!weapons && !ethers)
            continue;
        for (int row = 0; row < t.count; row++) {
            const long technique = field_value(t, data, row, "technique");
            const std::string name = weapons ? names.weapon(row + 1) : names.ether(row + 1);
            if (technique > 0 && !name.empty())
                names.techniques.emplace(static_cast<int>(technique), name);
        }
    }
    for (const auto &entry : all) {
        zgc::give_table(named_rows(entry.second, datas[entry.first], names), table, user);
        count++;
    }
    std::vector<uint8_t> mapex;
    if (read_game_file(files, kMapEx, mapex)) {
        zgc::DataTable out;
        mapex_table(mapex, out);
        zgc::give_table(out, table, user);
        count++;
    }
    std::vector<uint8_t> event_items;
    if (read_game_file(files, kEventItems, event_items)) {
        zgc::DataTable out;
        event_items_table(event_items, out);
        zgc::give_table(out, table, user);
        count++;
    }
    std::vector<zgc::DataTable> terminal;
    terminal_tables(files, terminal);
    for (const zgc::DataTable &t : terminal) {
        zgc::give_table(t, table, user);
        count++;
    }
    return count;
}

int table_import(ZfsSystem *files, const ZGameTableCell *cells, int count,
                 void (*file)(void *user, const char *key, const void *data, size_t size),
                 void (*problem)(void *user, int cell, const char *text), void *user, char *error, size_t error_size) {
    std::map<std::string, std::vector<zgc::CellEdit>> by_table = zgc::cells_by_table(cells, count);
    /* The information columns are no field: a cell of one changes nothing. */
    for (auto &t : by_table)
        t.second.erase(
            std::remove_if(t.second.begin(), t.second.end(),
                           [](const zgc::CellEdit &c) { return zmod_table_column_is_info(c.column.c_str()); }),
            t.second.end());
    auto refuse = [&](int index, const std::string &text) {
        if (problem)
            problem(user, index, text.c_str());
    };
    std::map<std::string, bool> known;
    for (const char *path : kTableFiles) {
        std::vector<uint8_t> data;
        if (!read_game_file(files, path, data))
            continue;
        std::vector<RecordTable> tables;
        std::string why;
        if (!record_tables(path, data, tables, why)) {
            copy_error(error, error_size, why);
            return Z_ERROR_FORMAT;
        }
        bool changed = false;
        for (const RecordTable &t : tables) {
            known[t.name] = true;
            auto found = by_table.find(t.name);
            if (found == by_table.end())
                continue;
            std::map<std::string, int> rows;
            for (int r = 0; r < t.count; r++)
                rows[t.id(r)] = r;
            const int n = zgc::apply_layout_cells(
                t.fields, found->second,
                [&](const std::string &id) {
                    auto r = rows.find(id);
                    if (r == rows.end())
                        return -1;
                    for (const DataField &f : t.fields)
                        if (!field_inside(t, r->second, f, data.size()))
                            return -1;
                    return r->second;
                },
                [&](int row, const DataField &f) { return data.data() + t.place(row, f); }, &game_text_font(), refuse);
            changed = changed || n > 0;
        }
        if (changed && file)
            file(user, path, data.data(), data.size());
    }
    auto segments = by_table.find("menus/segment-texts.csv");
    if (segments != by_table.end()) {
        std::vector<uint8_t> data;
        if (read_game_file(files, kMapEx, data)) {
            known[segments->first] = true;
            bool changed = false;
            mapex_apply(data, segments->second, refuse, changed);
            if (changed && file)
                file(user, kMapEx, data.data(), data.size());
        }
    }
    auto items = by_table.find("field/event-items.csv");
    if (items != by_table.end()) {
        std::vector<uint8_t> data;
        if (read_game_file(files, kEventItems, data)) {
            known[items->first] = true;
            bool changed = false;
            event_items_apply(data, items->second, refuse, changed);
            if (changed && file)
                file(user, kEventItems, data.data(), data.size());
        }
    }
    terminal_import(
        files, by_table,
        [&](const std::string &key, const std::vector<uint8_t> &data) {
            if (file)
                file(user, key.c_str(), data.data(), data.size());
        },
        refuse);
    for (const auto &t : by_table)
        if (!known.count(t.first))
            for (const zgc::CellEdit &c : t.second)
                refuse(c.index, "the game has no table " + t.first);
    return Z_OK;
}

} // namespace x1
