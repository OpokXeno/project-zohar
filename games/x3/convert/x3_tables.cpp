/* Episode III's data tables for mods: see x3_tables.h. */
#include "x3_tables.h"

#include "engine/zgc_data_table.h"
#include "engine/zgc_game_text.h"
#include "zohar/zmod.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <vector>

namespace x3 {

namespace {

using zgc::DataField;
using zgc::FieldBit;
using zgc::FieldName;
using zgc::FieldType;

/* ---- The text of the data ----
 *
 * The font module (main/xgl_font.c) reads a byte below 0x20 as a control code with the operand count
 * of its table spcode_0, ASCII as itself, and a byte from 0x80 as the first of a two-byte EUC-JP
 * character only when the pair is on the font's short accept list (the symbols, the full-width digits,
 * the first hiragana and the Greek row). Any other byte from 0x80 is a single character of the
 * Windows-1252 block of the font. The data's texts are ASCII with a few Greek letters (Σ, Ω, α, β), and
 * one enemy attack holds the single byte 0xC9. A single byte decodes to a tag ({c9}) and encodes back
 * to the same byte. */

/* The operand bytes of the control codes 0 to 31 (spcode_0): 255 for the two whose length depends on
 * their operands, 8 (a position) and 21 (a configuration). */
const uint8_t kControlSizes[32] = {0, 1, 1, 1, 1, 1,   3, 0, 255, 0, 0, 0, 3, 1, 5, 3,
                                   5, 6, 2, 2, 0, 255, 4, 7, 1,   1, 0, 1, 0, 0, 0, 0};
/* The parts of the position code by the bits of its flag byte. */
const uint8_t kPositionSizes[8] = {2, 2, 3, 2, 2, 0, 0, 0};

/* The pairs the font's accept list lets through, as the table of the font module lists them. */
bool font_draws(uint8_t high, uint8_t low) {
    switch (high) {
    case 0xA1:
        return low == 0xBD || low == 0xDA || low == 0xDB || low == 0xDF || low == 0xEE || (low >= 0xF9 && low <= 0xFC);
    case 0xA2: return (low >= 0xA2 && low <= 0xA6) || (low >= 0xAA && low <= 0xAD) || low == 0xF6;
    case 0xA3: return low >= 0xB0 && low <= 0xB9;
    case 0xA4: return low >= 0xA1 && low <= 0xA5;
    case 0xA6: return low >= 0xA1 && low <= 0xD8;
    case 0xAD: return low >= 0xB5 && low <= 0xB7;
    default: return false;
    }
}

const zgc::GameTextFont &text_font() {
    static const zgc::GameTextFont font = {kControlSizes, kPositionSizes, font_draws, nullptr, nullptr};
    return font;
}

const zgc::GameTextFont &jis_text_font() {
    static const zgc::GameTextFont font = {kControlSizes, kPositionSizes, nullptr, nullptr, nullptr};
    return font;
}

const zgc::GameTextFont &font_for_bat_path(const std::string &bat_path) {
    return bat_path.find("\\jp\\") != std::string::npos ? jis_text_font() : text_font();
}

/* ---- The battle data file ----
 *
 * bat\us\batdat.bin, which the battle overlay reads into battleDataSectionTable, a buffer of
 * BATTLE_DATA_BYTES (0x20000) bytes it keeps while the game runs. It starts with the number of its
 * sections (28) and its size, then the offset of each section from the start of the file.
 * battleDataSectionGet(id) reads the word at byte id of the header (ids 0x08 to 0x74). A section is
 * records of one size. In a section with texts the records name them by signed halfword offsets from
 * the start of the section, and the texts follow the records in the order the records name them, each
 * ended by a zero byte, the section padded to four bytes. */

const char *const kLanguages[] = {"us", "jp", "en", "de", "fr", "it", "es", "zh", "ko"};
const size_t kBatDatRoom = 0x20000; /* BATTLE_DATA_BYTES */
const int kSections = 28;

std::string detect_batdat_path(ZfsSystem *files) {
    if (files) {
        for (const char *code : kLanguages) {
            const std::string path = std::string("bat\\") + code + "\\batdat.bin";
            if (ZfsFile *f = zfs_open(files, path.c_str())) {
                zfs_close(f);
                return path;
            }
        }
    }
    return "bat\\us\\batdat.bin";
}

enum Section {
    S_PARTY = 0,     /* 0x08: units 1 to 17 */
    S_ENEMY,         /* 0x0C: units from 18 */
    S_START_EQUIP,   /* 0x10 */
    S_COMMAND_LISTS, /* 0x14 */
    S_COMMAND_LOW,   /* 0x18: commands 1 to 98 */
    S_COMMAND_HIGH,  /* 0x1C: commands from 99 */
    S_ETHER,         /* 0x20 */
    S_TECH,          /* 0x24 */
    S_SPECIAL,       /* 0x28 */
    S_ITEM,          /* 0x2C */
    S_BAD_STATUS,    /* 0x30 */
    S_GOOD_STATUS,   /* 0x34 */
    S_SKILL,         /* 0x38 */
    S_ACCESSORY,     /* 0x3C */
    S_WEAPON,        /* 0x40 */
    S_ARMOUR,        /* 0x44 */
    S_FRAME,         /* 0x48 */
    S_GENERATOR,     /* 0x4C */
    S_CPU,           /* 0x50 */
    S_DISK,          /* 0x54 */
    S_REWARD,        /* 0x58 */
    S_GROWTH,        /* 0x5C */
    S_EXPERIENCE,    /* 0x60 */
    S_MESSAGES,      /* 0x64 */
    S_LEARNING,      /* 0x68 */
    S_THINK,         /* 0x6C */
    S_FORMATION,     /* 0x70 */
    S_KEY_ITEM       /* 0x74 */
};

/* The size of each section's records (the strides of battle_data_records.c and battle_text.c). */
const uint32_t kRecordSize[kSections] = {0x38, 0x38, 0x14, 0x0E, 0x20, 0x20, 0x20, 0x28, 0x28, 0x28,
                                         8,    8,    0x14, 0x14, 0x1C, 0x18, 0x14, 0x14, 0x14, 0x18,
                                         0x14, 0x2C, 4,    2,    0x14, 2,    8,    8};

/* Where a section's records keep the offsets of their texts: the name of a unit at +0x16
 * (batUnitNameGet), the name and the help of the other text records at +0 and +2
 * (battleNameOrHelpGet). The commands' help offset is 0 in every record, which names no text, so it
 * stays a part of the record. The messages are an array of offsets (stringTableGet). */
std::vector<uint32_t> text_slots(int section) {
    switch (section) {
    case S_PARTY:
    case S_ENEMY: return {0x16};
    case S_COMMAND_LOW:
    case S_COMMAND_HIGH:
    case S_MESSAGES: return {0};
    case S_ETHER:
    case S_TECH:
    case S_SPECIAL:
    case S_ITEM:
    case S_BAD_STATUS:
    case S_GOOD_STATUS:
    case S_SKILL:
    case S_ACCESSORY:
    case S_WEAPON:
    case S_ARMOUR:
    case S_FRAME:
    case S_GENERATOR:
    case S_CPU:
    case S_DISK:
    case S_KEY_ITEM: return {0, 2};
    default: return {};
    }
}

/* A text of a record: its bytes, or for an offset that points into the records (no text) the offset,
 * kept as it is. */
struct Text {
    bool kept = false;
    int16_t offset = 0;
    std::string bytes;
};

struct BatSection {
    std::vector<uint8_t> records;         /* count * record size */
    std::vector<std::vector<Text>> texts; /* per record, per slot */
    std::vector<uint8_t> tail;            /* a section without texts: the bytes after its records */
    int count = 0;
};

struct BatDat {
    uint8_t header[8 + 4 * kSections] = {};
    BatSection sections[kSections];
};

int16_t s16(const uint8_t *p) {
    return static_cast<int16_t>(zgc::read_le(p, 2));
}

std::string bat_error(const std::string &path, const std::string &text) {
    return path + ": " + text;
}

bool parse_batdat(const std::string &path, const std::vector<uint8_t> &d, BatDat &bat, std::string &error) {
    const size_t header = sizeof(bat.header);
    if (d.size() < header || zgc::read_le(d.data(), 4) != kSections) {
        error = bat_error(path, "not the battle data file: it does not start with 28 sections");
        return false;
    }
    std::memcpy(bat.header, d.data(), header);
    uint32_t offsets[kSections + 1];
    for (int t = 0; t < kSections; t++)
        offsets[t] = zgc::read_le(d.data() + 8 + 4 * t, 4);
    offsets[kSections] = static_cast<uint32_t>(d.size());
    for (int t = 0; t < kSections; t++) {
        if (offsets[t] < header || offsets[t] > offsets[t + 1] || offsets[t + 1] > d.size()) {
            error = bat_error(path, "section " + std::to_string(t) + " lies outside the file");
            return false;
        }
        BatSection &s = bat.sections[t];
        const size_t start = offsets[t], size = offsets[t + 1] - offsets[t], rs = kRecordSize[t];
        const std::vector<uint32_t> slots = text_slots(t);
        if (slots.empty()) {
            s.count = static_cast<int>(size / rs);
            s.records.assign(d.begin() + static_cast<long>(start), d.begin() + static_cast<long>(start + s.count * rs));
            s.tail.assign(d.begin() + static_cast<long>(start + s.count * rs),
                          d.begin() + static_cast<long>(start + size));
            continue;
        }
        if (size < rs) {
            error = bat_error(path, "section " + std::to_string(t) + " has no records");
            return false;
        }
        /* The first text follows the last record. */
        const int16_t first = s16(d.data() + start + slots[0]);
        s.count =
            first > 0 && static_cast<size_t>(first) % rs == 0 ? static_cast<int>(static_cast<size_t>(first) / rs) : 0;
        if (s.count <= 0 || s.count * rs > size) {
            error = bat_error(path, "section " + std::to_string(t) + " does not start with its records");
            return false;
        }
        s.records.assign(d.begin() + static_cast<long>(start), d.begin() + static_cast<long>(start + s.count * rs));
        s.texts.assign(static_cast<size_t>(s.count), std::vector<Text>(slots.size()));
        for (int r = 0; r < s.count; r++)
            for (size_t k = 0; k < slots.size(); k++) {
                Text &text = s.texts[static_cast<size_t>(r)][k];
                const int16_t at = s16(s.records.data() + r * rs + slots[k]);
                if (at >= 0 && static_cast<size_t>(at) < s.count * rs) {
                    text.kept = true;
                    text.offset = at;
                    continue;
                }
                const uint8_t *p = d.data() + start + static_cast<size_t>(at);
                const void *zero = at < 0 ? nullptr : std::memchr(p, 0, size - static_cast<size_t>(at));
                if (!zero) {
                    error = bat_error(path, "a text of section " + std::to_string(t) + " lies outside it");
                    return false;
                }
                text.bytes.assign(reinterpret_cast<const char *>(p), static_cast<const uint8_t *>(zero) - p);
            }
    }
    return true;
}

/* The file again: the header, then each section, its texts after its records in the order of the
 * records. The game's file comes back byte for byte when nothing changed. */
bool build_batdat(const std::string &path, const BatDat &bat, std::vector<uint8_t> &out, std::string &error) {
    out.assign(bat.header, bat.header + sizeof(bat.header));
    for (int t = 0; t < kSections; t++) {
        const BatSection &s = bat.sections[t];
        zgc::write_le(out.data() + 8 + 4 * t, 4, static_cast<uint32_t>(out.size()));
        const std::vector<uint32_t> slots = text_slots(t);
        if (slots.empty()) {
            out.insert(out.end(), s.records.begin(), s.records.end());
            out.insert(out.end(), s.tail.begin(), s.tail.end());
            continue;
        }
        const size_t rs = kRecordSize[t];
        std::vector<uint8_t> records = s.records, texts;
        for (int r = 0; r < s.count; r++)
            for (size_t k = 0; k < slots.size(); k++) {
                const Text &text = s.texts[static_cast<size_t>(r)][k];
                if (text.kept)
                    continue;
                const size_t at = records.size() + texts.size();
                if (at > 0x7FFF) {
                    error = bat_error(path, "the texts of section " + std::to_string(t) +
                                                " outgrow the 32,767 bytes their offsets reach");
                    return false;
                }
                zgc::write_le(records.data() + r * rs + slots[k], 2, static_cast<uint32_t>(at));
                texts.insert(texts.end(), text.bytes.begin(), text.bytes.end());
                texts.push_back(0);
            }
        out.insert(out.end(), records.begin(), records.end());
        out.insert(out.end(), texts.begin(), texts.end());
        while (out.size() % 4)
            out.push_back(0);
    }
    zgc::write_le(out.data() + 4, 4, static_cast<uint32_t>(out.size()));
    if (out.size() > kBatDatRoom) {
        error = bat_error(path, "the file would be " + std::to_string(out.size()) +
                                    " bytes, more than the game's buffer of " + std::to_string(kBatDatRoom) +
                                    " bytes for it");
        return false;
    }
    return true;
}

/* ---- Names of values ---- */

/* The statuses by bit: bit n of a status mask is record n of the bad (row 0) or the good (row 1) status
 * table (battlePairEntryGet, calcStatSet), named here after those records' names in the data. Records
 * 24 to 31 of the good table are empty ("-"), their bits keep no name. */
const FieldBit kBadStatuses[] = {
    {1u << 0, "break"},        {1u << 1, "heat"},      {1u << 2, "poison"},      {1u << 3, "fist_down"},
    {1u << 4, "soul_down"},    {1u << 5, "skin_down"}, {1u << 6, "mind_down"},   {1u << 7, "balance_down"},
    {1u << 8, "slow"},         {1u << 9, "seal_tech"}, {1u << 10, "seal_ether"}, {1u << 11, "seal_boost"},
    {1u << 12, "crystallize"}, {1u << 13, "hilbert"},  {1u << 14, "f_mine"},     {1u << 15, "reflect_damage"}};
const FieldBit kGoodStatuses[] = {{1u << 0, "safety"},
                                  {1u << 1, "best_ally"},
                                  {1u << 2, "hp_recover"},
                                  {1u << 3, "ep_recover"},
                                  {1u << 4, "break_recover"},
                                  {1u << 5, "quick"},
                                  {1u << 6, "offensive"},
                                  {1u << 7, "defensive"},
                                  {1u << 8, "balance_up"},
                                  {1u << 9, "boost_up"},
                                  {1u << 10, "break_up"},
                                  {1u << 11, "absolute_critical"},
                                  {1u << 12, "null_physical"},
                                  {1u << 13, "null_break"},
                                  {1u << 14, "attack_up"},
                                  {1u << 15, "defense_up"},
                                  {1u << 16, "absolute_evasion"},
                                  {1u << 17, "absolute_defense"},
                                  {1u << 18, "absolute_revenge"},
                                  {1u << 19, "absolute_counter"},
                                  {1u << 20, "omega_fist"},
                                  {1u << 21, "omega_soul"},
                                  {1u << 22, "omega_skin"},
                                  {1u << 23, "omega_mind"}};
const FieldName kStatusRows[] = {{0, "bad"}, {1, "good"}};

/* The element bits of a command (CombatCommand.element): BattleStats.resist is indexed by the first set
 * bit, and the skills that add an element name the bits (Add Fire 2, Add Lightning 4, Add Ice 8, Add
 * Beam 16, 1/2 Physical 1). */
const char *const kElementNames[5] = {"physical", "fire", "lightning", "ice", "beam"};
const FieldBit kElementBits[] = {
    {0x01, "physical"}, {0x02, "fire"}, {0x04, "lightning"}, {0x08, "ice"}, {0x10, "beam"}};

/* Bit key - 1 of a character mask is the unit of that key (itemCharacterCanEquip, techAttackLearn,
 * specialAttackIsLearned), named after the unit records 1 to 16. Keys 11, 12 and 17 are empty records. */
const FieldBit kCharacterBits[] = {
    {0x0001, "shion"},    {0x0002, "jin"},        {0x0004, "momo"},     {0x0008, "ziggy"},    {0x0010, "kos_mos"},
    {0x0020, "chaos"},    {0x0040, "jr"},         {0x0080, "miyuki"},   {0x0100, "canaan"},   {0x0200, "allen"},
    {0x1000, "es_asher"}, {0x2000, "es_zebulun"}, {0x4000, "es_dinah"}, {0x8000, "es_reuben"}};
const char *const kLearners[10] = {"shion", "jin", "momo",   "ziggy",  "kos_mos",
                                   "chaos", "jr",  "miyuki", "canaan", "allen"};

/* The stat of an equipment's stat pair (StatDelta.kind, battleUnitApplyStatDeltas). */
const FieldName kStatKinds[] = {
    {0, "none"},        {1, "physical_attack"}, {2, "physical_defence"}, {3, "ether_attack"}, {4, "ether_defence"},
    {5, "break_limit"}, {6, "dexterity"},       {7, "evasion"},          {8, "agility"},      {9, "luck"}};
/* The stats a consumable item raises (CombatCommand.actionMask, ITEM_RAISES_*). */
const FieldBit kItemRaises[] = {
    {0x0010, "physical_attack"}, {0x0020, "physical_defence"}, {0x0040, "dexterity"}, {0x0080, "evasion"},
    {0x0100, "ether_attack"},    {0x0200, "ether_defence"},    {0x0400, "agility"},   {0x0800, "luck"},
    {0x1000, "max_hp"},          {0x2000, "max_ep"},           {0x4000, "gauge"}};
/* What a consumable item restores (CombatCommand.classFlags, ITEM_RESTORES_*, ITEM_ALWAYS_USABLE). */
const FieldBit kItemRestores[] = {
    {0x01, "hp"}, {0x02, "ep"}, {0x10, "stats"}, {0x20, "experience"}, {0x80, "always_usable"}};
/* The stats of a skill of the effect kind 1 (ItemPoolEntry.flags, POOL_STAT_*). */
const FieldBit kSkillStats[] = {
    {0x001, "physical_attack"}, {0x002, "physical_defence"}, {0x004, "dexterity"},   {0x008, "evasion"},
    {0x010, "ether_attack"},    {0x020, "ether_defence"},    {0x040, "agility"},     {0x080, "luck"},
    {0x100, "max_hp"},          {0x200, "max_ep"},           {0x400, "break_limit"}, {0x800, "gauge"}};
/* CombatCommand.readyFlags and EquipRecord.flags: 0x20 keeps an item out of the shop's sell list. */
const FieldBit kItemFlags[] = {{0x20, "not_sellable"}};
/* CombatCommand.flags: the bits whose effect the battle code shows (BATTLE_SLOT_*, ITEM_TARGETS_PARTY). */
const FieldBit kCommandFlags[] = {{0x01, "owner_voice"}, {0x08, "whole_party"}, {0x40, "single_reaction"}};
/* CombatCommand.moveFlags: 0x80 the command neither sets up nor runs its short move. */
const FieldBit kMoveFlags[] = {{0x80, "no_short_step"}};
/* CombatCommand.kind, the same in every record of a section. */
const FieldName kRecordKinds[] = {{0, "command"}, {1, "tech_attack"}, {2, "ether"}, {3, "item"}, {4, "special_attack"}};
/* BattleStats.motionFlags & 3: the unit's type, which the target panel names by the messages 66 to 68
 * (battleHudWidgets.c) and which picks a command's damage type and the type bonuses (calcTypeFlags). */
const FieldName kUnitTypes[] = {{0, "bio"}, {1, "gnosis"}, {2, "machine"}};
/* BattleStats.motionFlags above the type: 0x10 makes the target panel show "HUMAN" (message 102). */
const FieldBit kUnitFlags[] = {{0x0010, "human"}};
/* What a drop, a steal or a reward names (DropRecord.category* and firstCategory): the record kind of
 * battleRecordNameByKind and battleInventoryAddOne, 0 for none. */
const FieldName kItemKinds[] = {{0, "none"},     {1, "item"},         {2, "weapon"}, {3, "armour"},  {4, "accessory"},
                                {5, "es_frame"}, {6, "es_generator"}, {7, "es_cpu"}, {8, "es_disk"}, {9, "key_item"}};
/* LearnGroupEntry.kind (groupEntryApply). */
const FieldName kLearnKinds[] = {{0, "none"}, {1, "ether"}, {2, "tech_attack"}, {3, "special_attack"}, {4, "skill"}};

#define LIST(a) a, static_cast<int>(sizeof(a) / sizeof(a[0]))

/* What a column refers to: its value names a record of a table, whose name the cell shows beside it. */
enum Reference {
    REF_NONE,
    REF_SKILL,     /* a row of battle/skills.csv, 0 for none */
    REF_ETHER,     /* a row of battle/ethers.csv */
    REF_SPECIAL,   /* a row of battle/special_attacks.csv */
    REF_COMMAND,   /* a command: 1 to 98 battle/commands.csv, from 99 battle/enemy_commands.csv */
    REF_UNIT,      /* a unit key: 1 to 17 units/characters.csv, from 18 units/enemies.csv */
    REF_ENEMY,     /* a unit key of an enemy, 0 for none */
    REF_WEAPON,    /* items/weapons.csv */
    REF_ARMOUR,    /* items/armour.csv */
    REF_ACCESSORY, /* items/accessories.csv */
    REF_FRAME,     /* items/es_frames.csv */
    REF_GENERATOR, /* items/es_generators.csv */
    REF_CPU,       /* items/es_cpus.csv */
    REF_KIND_ITEM, /* the record of the item kind (kItemKinds) in the byte at kind_offset */
    REF_KIND_LEARN /* the record of the learn kind (kLearnKinds) in the byte at kind_offset */
};

struct Column {
    DataField field = {};
    Reference reference = REF_NONE;
    uint32_t kind_offset = 0; /* REF_KIND_*: the byte of the kind in the record */
    /* A field whose names or bits depend on other fields of the record: gives the field for a record. */
    DataField (*resolve)(const DataField &field, const uint8_t *record) = nullptr;
};

FieldType integer_type(uint32_t size, bool is_signed) {
    if (size == 1)
        return is_signed ? FieldType::S8 : FieldType::U8;
    if (size == 2)
        return is_signed ? FieldType::S16 : FieldType::U16;
    return is_signed ? FieldType::S32 : FieldType::U32;
}

/* A number. A range with min above max takes every value of its type. */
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

Column choice(const char *name, uint32_t offset, uint32_t size, const FieldName *names, int count, int64_t max,
              uint32_t mask = 0) {
    Column c = num(name, offset, size, false, 0, max);
    c.field.names = names;
    c.field.name_count = count;
    c.field.mask = mask;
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

Column kind_reference(const char *name, uint32_t offset, Reference reference, uint32_t kind_offset) {
    Column c = num(name, offset, 1, false, 0, 255, reference);
    c.kind_offset = kind_offset;
    return c;
}

/* Names that live as long as the program: the columns made from lists. */
const char *keep(const std::string &text) {
    static std::set<std::string> names;
    return names.insert(text).first->c_str();
}

/* The statuses of a command, named by its status row (+0x15). */
DataField command_statuses(const DataField &field, const uint8_t *record) {
    DataField f = field;
    if (record[0x15] == 1) {
        f.bits = kGoodStatuses;
        f.bit_count = static_cast<int>(sizeof(kGoodStatuses) / sizeof(kGoodStatuses[0]));
    }
    return f;
}

/* The bits of a skill, named by its effect kind (+0x08): kind 1 (POOL_KIND_STAT) raises the stats of its
 * bits (unitApplyPoolItem). The bits of the other kinds are what unitPoolBonusGet's callers ask for,
 * left as numbers. */
DataField skill_bits(const DataField &field, const uint8_t *record) {
    DataField f = field;
    if (zgc::read_le(record + 0x08, 2) == 1) {
        f.bits = kSkillStats;
        f.bit_count = static_cast<int>(sizeof(kSkillStats) / sizeof(kSkillStats[0]));
    }
    return f;
}

/* ---- The columns of the records ---- */

/* A unit record (the first 0x38 bytes of a BattleStats), after its name at +0x16. */
std::vector<Column> unit_columns() {
    std::vector<Column> c = {
        num("max_hp", 0x00, 4, true, 0, 0x7FFFFFFF),
        num("max_ep", 0x04, 2, true, 0, 0x7FFF),
        num("physical_attack", 0x06, 2, true, 0, 0x7FFF),
        num("physical_defence", 0x08, 2, true, 0, 0x7FFF),
        num("ether_attack", 0x0A, 2, true, 0, 0x7FFF),
        num("ether_defence", 0x0C, 2, true, 0, 0x7FFF),
        /* the cap of the Break gauge (calcBreak) */
        num("break_limit", 0x0E, 2, true, 0, 0x7FFF),
        num("dexterity", 0x10, 1, true),
        num("evasion", 0x11, 1, true),
        /* the turn order takes 100 minus it (battle_turn_order.c) */
        num("agility", 0x12, 1, true),
        /* calcCritRoll adds it to its roll */
        num("luck", 0x13, 1, true),
        /* the entry of the experience table (calc.c), 1 to 99 */
        num("level", 0x14, 1, true, 1, 99),
        /* subtracted from the chance of the status heat (calcStatAtk in battle_scene.c) */
        num("heat_resistance", 0x15, 1, true),
        /* the unit's place in hundredths (combatSessionPlaceAndStart, robo_pos.c) */
        num("placement_percent", 0x18, 2, true),
        choice("unit_type", 0x1A, 2, LIST(kUnitTypes), 3, 0x0003),
        flags("unit_flags", 0x1A, 2, LIST(kUnitFlags), 0xFFFC),
        /* the effect key of the unit's effects (unitSpawnSef, battle_sef.c) */
        num("effect_key", 0x1C, 2, true),
    };
    /* the resistance to each element (BattleStats.resist, read by the think code and the analysis) */
    for (int k = 0; k < 5; k++)
        c.push_back(num(keep(std::string("resist_") + kElementNames[k]), 0x1E + k, 1, true));
    c.push_back(bytes("unknown_23", 0x23, 1));
    /* the bad statuses that do not take hold, and those whose chance is halved (calcStatAtk) */
    c.push_back(flags("immune_statuses", 0x24, 4, LIST(kBadStatuses)));
    c.push_back(flags("resisted_statuses", 0x28, 4, LIST(kBadStatuses)));
    /* an enemy's skills (unitPoolBonusGet) */
    for (int k = 0; k < 3; k++)
        c.push_back(num(keep("skill_" + std::to_string(k + 1)), 0x2C + k, 1, false, 0, 255, REF_SKILL));
    /* the ethers a character knows at the start (expRecordsInit) and an enemy uses (etherIsLearned) */
    for (int k = 0; k < 5; k++)
        c.push_back(num(keep("ether_" + std::to_string(k + 1)), 0x2F + k, 1, false, 0, 255, REF_ETHER));
    /* the special attack learned at the start or an enemy's (specialAttackIsLearned) */
    c.push_back(num("special_attack", 0x34, 1, false, 0, 255, REF_SPECIAL));
    c.push_back(bytes("unknown_35", 0x35, 3));
    return c;
}

/* The reward record of an enemy (DropRecord, unitRollDrops and battleUnitTrySteal). */
std::vector<Column> reward_columns() {
    return {num("exp", 0x00, 4, true, 0, 0x7FFFFFFF),
            num("skill_points", 0x04, 2, true, 0, 0x7FFF),
            num("money", 0x06, 2, true, 0, 0x7FFF),
            num("drop_chance", 0x09, 1, false, 0, 100),
            choice("drop_kind", 0x0C, 1, LIST(kItemKinds), 9),
            kind_reference("drop_id", 0x0F, REF_KIND_ITEM, 0x0C),
            num("second_drop_chance", 0x08, 1, false, 0, 100),
            choice("second_drop_kind", 0x0B, 1, LIST(kItemKinds), 9),
            kind_reference("second_drop_id", 0x0E, REF_KIND_ITEM, 0x0B),
            choice("steal_kind", 0x0D, 1, LIST(kItemKinds), 9),
            kind_reference("steal_id", 0x10, REF_KIND_ITEM, 0x0D),
            bytes("unknown_0a", 0x0A, 1),
            bytes("unknown_11", 0x11, 3)};
}

/* The think flags of an enemy (battleEnemyFlagsGet): unitThinkEnemy takes the low four bits as the order
 * of its actions and the next four as its rule for the target, and rolls a Boost of 10, 20 or 30 percent
 * for the values 1 to 3 of the bits 0x0F00. unitRollBoostByEntry rolls 20 percent for 4 and 50 for 5. */
std::vector<Column> think_columns() {
    return {masked("action_order", 0, 2, 0x000F), masked("target_rule", 0, 2, 0x00F0), masked("boost", 0, 2, 0x0F00),
            masked("unknown_think_f000", 0, 2, 0xF000)};
}

/* The first 0x20 bytes of every command record (CombatCommand), after the offsets of the name at +0 and
 * of the help at +2. The commands of sections 0x18 and 0x1C have no help: their help offset is 0 in
 * every record and stays as it is. */
std::vector<Column> command_columns() {
    std::vector<Column> c = {
        flags("ready_flags", 0x04, 2, LIST(kItemFlags)),
        flags("command_flags", 0x06, 1, LIST(kCommandFlags)),
        choice("record_kind", 0x07, 1, LIST(kRecordKinds), 4),
        /* 0 and 1 take the attack paths of calc_hit.c, 2 is an item or slot action */
        num("handler_kind", 0x08, 1, true),
        num("action_kind", 0x09, 1, false),
        flags("move_flags", 0x0A, 2, LIST(kMoveFlags)),
        flags("element", 0x0C, 1, LIST(kElementBits)),
        num("power", 0x0D, 1, false),
        /* the low four bits add to the user's wait (battle_action_state.c, roboParamAddDelay), and the result
         * is divided by the high four bits plus one (calc_hit.c) */
        masked("wait_weight", 0x0E, 1, 0x0F),
        masked("extra_hits", 0x0E, 1, 0xF0),
        /* a hit roll above it misses (calc_hit.c) */
        num("accuracy", 0x0F, 1, true),
        /* what a hit adds to the target's Break gauge (calcHitDmg), and an E.S. team value */
        num("break_power", 0x10, 2, true),
        /* the EP, tech points or boost the command takes */
        num("cost", 0x12, 1, true),
        bytes("unknown_13", 0x13, 1),
        num("status_chance", 0x14, 1, true),
        choice("status_row", 0x15, 1, LIST(kStatusRows), 1),
    };
    Column statuses = flags("statuses", 0x16, 4, LIST(kBadStatuses));
    statuses.resolve = command_statuses;
    c.push_back(statuses);
    /* the effect the command shows (battle_sef.c) */
    c.push_back(num("effect", 0x1A, 2, true));
    /* the voice of the unit sound slot (battleActorHandleCommand, unitSoundSlotStart) */
    c.push_back(num("sound", 0x1C, 1, true));
    /* the motion phase (unitSetMotionPhase) */
    c.push_back(num("motion_code", 0x1D, 1, true));
    /* the entry of the user's command list a chain goes on with (combatSessionCanChain), and the layout
     * of the units (combatSessionPlaceAndStart) */
    c.push_back(masked("chain_entry", 0x1E, 1, 0x0F));
    c.push_back(masked("placement", 0x1E, 1, 0xF0));
    /* the slot mode of the motion (unitSetModeMotion) */
    c.push_back(num("motion_slot", 0x1F, 1, true));
    return c;
}

/* The damage types of a tech or special attack against a target of each unit type (calcTypeFlags).
 * the fourth byte is also the voice unitSoundPlayNamed plays. */
std::vector<Column> attack_tail(bool special) {
    std::vector<Column> c = {num("damage_type_bio", 0x20, 1, false), num("damage_type_gnosis", 0x21, 1, false),
                             num("damage_type_machine", 0x22, 1, false), num("damage_type_3_voice", 0x23, 1, false),
                             /* the characters who learn it (techAttackLearn, specialAttackIsLearned) */
                             flags("characters", 0x24, 2, LIST(kCharacterBits))};
    if (special)
        /* the weapon model it shows (battle_model_load.c, robo_attackseq_state.c) */
        c.push_back(num("weapon_model", 0x26, 2, true));
    else
        c.push_back(bytes("unknown_26", 0x26, 2));
    return c;
}

std::vector<Column> item_columns() {
    std::vector<Column> c = command_columns();
    for (Column &k : c)
        if (std::strcmp(k.field.name, "action_kind") == 0)
            k = flags("restores", 0x09, 1, LIST(kItemRestores));
    /* the price (itemPriceGet), the stats it raises (exp_record.c) and the model of the item lying on
     * the field, a byte read signed (pickupModelClassGet) */
    c.push_back(num("price", 0x20, 4, true, 0, 0x7FFFFFFF));
    c.push_back(flags("raises", 0x24, 2, LIST(kItemRaises)));
    c.push_back(num("pickup_model", 0x26, 2, true, -128, 127));
    return c;
}

/* The head of an equipment record (EquipRecord) after its name and help. */
std::vector<Column> equipment_head(bool accessory) {
    return {flags("item_flags", 0x04, 2, LIST(kItemFlags)),
            /* an accessory slot takes the type 4, 2 or 1 (gEquipSlotKindTypes) */
            accessory ? num("accessory_type", 0x06, 2, false) : bytes("unknown_06", 0x06, 2),
            num("price", 0x08, 4, true, 0, 0x7FFFFFFF), flags("characters", 0x0C, 2, LIST(kCharacterBits)),
            num("pickup_model", 0x0E, 1, true), bytes("unknown_0f", 0x0F, 1)};
}

std::vector<Column> stat_pairs() {
    std::vector<Column> c;
    for (int k = 0; k < 4; k++) {
        c.push_back(choice(keep("stat_" + std::to_string(k + 1)), 0x10 + 2 * k, 1, LIST(kStatKinds), 9));
        c.push_back(num(keep("amount_" + std::to_string(k + 1)), 0x11 + 2 * k, 1, true));
    }
    return c;
}

std::vector<Column> weapon_columns() {
    std::vector<Column> c = equipment_head(false), pairs = stat_pairs();
    c.insert(c.end(), pairs.begin(), pairs.end());
    c.push_back(bytes("unknown_18", 0x18, 2));
    /* the joint the weapon hangs at, and the entry of the E.S.'s command list its tech is */
    c.push_back(num("joint", 0x1A, 1, true));
    c.push_back(num("tech_number", 0x1B, 1, true, 0, 7));
    return c;
}

std::vector<Column> armour_columns() {
    std::vector<Column> c = equipment_head(false), pairs = stat_pairs();
    c.insert(c.end(), pairs.begin(), pairs.end());
    return c;
}

/* An accessory's or a disk's skills (unitPoolBonusGet reads four). */
std::vector<Column> skill_slots(std::vector<Column> c) {
    for (int k = 0; k < 4; k++)
        c.push_back(num(keep("skill_" + std::to_string(k + 1)), 0x10 + k, 1, false, 0, 255, REF_SKILL));
    return c;
}

std::vector<Column> frame_columns() {
    std::vector<Column> c = equipment_head(false);
    c.push_back(num("max_hp", 0x10, 4, true, 0, 0x7FFFFFFF)); /* battleUnitApplyEquipment */
    return c;
}

std::vector<Column> generator_columns() {
    std::vector<Column> c = equipment_head(false);
    c.push_back(num("max_ep", 0x10, 2, false, 0, 0x7FFF)); /* battleUnitApplyEquipment */
    c.push_back(bytes("unknown_12", 0x12, 2));
    return c;
}

std::vector<Column> cpu_columns() {
    std::vector<Column> c = equipment_head(false);
    c.push_back(num("slot_capacity", 0x10, 2, true, 0, 0x7FFF)); /* equipSkill.c */
    c.push_back(bytes("unknown_12", 0x12, 2));
    return c;
}

std::vector<Column> disk_columns() {
    std::vector<Column> c = skill_slots(equipment_head(false));
    c.push_back(num("slot_cost", 0x14, 2, true, 0, 0x7FFF)); /* equipSkill.c */
    c.push_back(bytes("unknown_16", 0x16, 2));
    return c;
}

/* A skill (ItemPoolEntry): poolItemMatch takes it when its kind is the kind asked for and its bits share
 * one with the bits asked for, and hands its value on. */
std::vector<Column> skill_columns() {
    Column numeric = num("effect_bits", 0x0A, 2, false);
    numeric.resolve = skill_bits;
    return {bytes("unknown_04", 0x04, 2), bytes("unknown_06", 0x06, 2), num("effect_kind", 0x08, 2, false), numeric,
            num("value", 0x0C, 4, true),  bytes("unknown_10", 0x10, 4)};
}

std::vector<Column> status_columns() {
    /* the turns the status lasts (calcStatSetBit) */
    return {num("turns", 0x04, 2, true), bytes("unknown_06", 0x06, 2)};
}

std::vector<Column> start_equipment_columns() {
    std::vector<Column> c;
    for (int k = 0; k < 3; k++)
        c.push_back(num(keep("weapon_" + std::to_string(k + 1)), 2 * k, 2, false, 0, 0x7FFF, REF_WEAPON));
    c.push_back(num("armour", 0x06, 2, false, 0, 0x7FFF, REF_ARMOUR));
    for (int k = 0; k < 3; k++)
        c.push_back(num(keep("accessory_" + std::to_string(k + 1)), 0x08 + 2 * k, 2, false, 0, 0x7FFF, REF_ACCESSORY));
    c.push_back(num("es_frame", 0x0E, 2, false, 0, 0x7FFF, REF_FRAME));
    c.push_back(num("es_generator", 0x10, 2, false, 0, 0x7FFF, REF_GENERATOR));
    c.push_back(num("es_cpu", 0x12, 2, false, 0, 0x7FFF, REF_CPU));
    return c;
}

std::vector<Column> command_list_columns() {
    std::vector<Column> c;
    for (int k = 0; k < 7; k++)
        c.push_back(num(keep("command_" + std::to_string(k + 1)), 2 * k, 2, true, 0, 0x7FFF, REF_COMMAND));
    return c;
}

/* The eleven growth values (enum GrowthStat of exp_record.c), from the start and toward the totals of
 * level 100. */
std::vector<Column> growth_columns() {
    static const char *const kStats[11] = {"physical_attack", "physical_defence", "ether_attack", "ether_defence",
                                           "dexterity",       "evasion",          "agility",      "luck",
                                           "break_limit",     "max_hp",           "max_ep"};
    std::vector<Column> c;
    for (int k = 0; k < 11; k++)
        c.push_back(num(keep(std::string("start_") + kStats[k]), 2 * k, 2, false));
    for (int k = 0; k < 11; k++)
        c.push_back(num(keep(std::string("target_") + kStats[k]), 0x16 + 2 * k, 2, false));
    return c;
}

/* What each character of keys 1 to 10 learns at a level (groupEntryApply). */
std::vector<Column> learning_columns() {
    std::vector<Column> c;
    for (int k = 0; k < 10; k++) {
        c.push_back(choice(keep(std::string(kLearners[k]) + "_kind"), 2 * k, 1, LIST(kLearnKinds), 4));
        c.push_back(kind_reference(keep(std::string(kLearners[k]) + "_id"), 2 * k + 1, REF_KIND_LEARN, 2 * k));
    }
    return c;
}

/* A formation (BlockEntry, formationPickEntry): its enemies, the reinforcements the E.S. battle adds
 * (roboEnemyListBuild) and the rank it needs, 0 for any. */
std::vector<Column> formation_columns() {
    std::vector<Column> c;
    for (int k = 0; k < 5; k++)
        c.push_back(num(keep("enemy_" + std::to_string(k + 1)), k, 1, false, 0, 255, REF_ENEMY));
    c.push_back(num("reinforcements", 0x05, 1, true));
    c.push_back(num("rank", 0x06, 1, false));
    c.push_back(bytes("unknown_07", 0x07, 1));
    return c;
}

std::vector<Column> key_item_columns() {
    return {num("pickup_model", 0x04, 1, true), bytes("unknown_05", 0x05, 3)};
}

/* ---- The tables of the battle data file ---- */

/* What the information column [name] of a table shows for a row: the unit of its id. */
enum RowName { NAME_NONE, NAME_UNIT };

/* A section whose record of the same place adds columns to a row: the enemies' rewards and think flags,
 * which count the enemy keys 18 to 186 (169 records, and the think flags hold one more halfword as padding). */
struct Join {
    int section;
    std::vector<Column> columns;
    int rows;
};

struct BatTableSpec {
    const char *file;
    int section;
    int first_id;
    std::vector<Column> columns;
    std::vector<Join> joins = {};
    RowName row_name = NAME_NONE;
};

/* The enemies the battle reads: keys 18 to 186 (UNIT_RECORD_END is 0xBB). */
const int kFirstEnemy = 18;
const int kUnitRecordEnd = 0xBB;

const std::vector<BatTableSpec> &bat_specs() {
    static const std::vector<BatTableSpec> specs = [] {
        std::vector<BatTableSpec> s;
        const int enemies = kUnitRecordEnd - kFirstEnemy;
        s.push_back({"units/characters.csv", S_PARTY, 1, unit_columns()});
        s.push_back({"units/enemies.csv",
                     S_ENEMY,
                     kFirstEnemy,
                     unit_columns(),
                     {{S_REWARD, reward_columns(), enemies}, {S_THINK, think_columns(), enemies}}});
        s.push_back({"units/start_equipment.csv", S_START_EQUIP, 1, start_equipment_columns(), {}, NAME_UNIT});
        s.push_back({"units/command_lists.csv", S_COMMAND_LISTS, 1, command_list_columns(), {}, NAME_UNIT});
        s.push_back({"units/growth.csv", S_GROWTH, 1, growth_columns(), {}, NAME_UNIT});
        s.push_back({"units/experience.csv", S_EXPERIENCE, 1, {num("exp", 0, 4, true, 0, 0x7FFFFFFF)}});
        s.push_back({"units/learning.csv", S_LEARNING, 1, learning_columns()});
        s.push_back({"battle/commands.csv", S_COMMAND_LOW, 1, command_columns()});
        s.push_back({"battle/enemy_commands.csv", S_COMMAND_HIGH, 99, command_columns()});
        s.push_back({"battle/ethers.csv", S_ETHER, 1, command_columns()});
        std::vector<Column> tech = command_columns(), tail = attack_tail(false);
        tech.insert(tech.end(), tail.begin(), tail.end());
        s.push_back({"battle/tech_attacks.csv", S_TECH, 1, tech});
        std::vector<Column> special = command_columns();
        tail = attack_tail(true);
        special.insert(special.end(), tail.begin(), tail.end());
        s.push_back({"battle/special_attacks.csv", S_SPECIAL, 1, special});
        s.push_back({"battle/skills.csv", S_SKILL, 1, skill_columns()});
        s.push_back({"battle/bad_statuses.csv", S_BAD_STATUS, 0, status_columns()});
        s.push_back({"battle/good_statuses.csv", S_GOOD_STATUS, 0, status_columns()});
        s.push_back({"battle/formations.csv", S_FORMATION, 1, formation_columns()});
        s.push_back({"battle/messages.csv", S_MESSAGES, 1, {}});
        s.push_back({"items/items.csv", S_ITEM, 1, item_columns()});
        s.push_back({"items/weapons.csv", S_WEAPON, 1, weapon_columns()});
        s.push_back({"items/armour.csv", S_ARMOUR, 1, armour_columns()});
        s.push_back({"items/accessories.csv", S_ACCESSORY, 1, skill_slots(equipment_head(true))});
        s.push_back({"items/es_frames.csv", S_FRAME, 1, frame_columns()});
        s.push_back({"items/es_generators.csv", S_GENERATOR, 1, generator_columns()});
        s.push_back({"items/es_cpus.csv", S_CPU, 1, cpu_columns()});
        s.push_back({"items/es_disks.csv", S_DISK, 1, disk_columns()});
        s.push_back({"items/key_items.csv", S_KEY_ITEM, 1, key_item_columns()});
        return s;
    }();
    return specs;
}

const char *const kNameColumn = "name";
const char *const kDescriptionColumn = "description";
const char *const kTextColumn = "text";
const char *const kInfoNameColumn = "[name]";

/* The longest name: the steal message is composed of message 36, the name and message 37 in a buffer of
 * 128 bytes (battleUnitTrySteal), and the menus measure a text behind a style code of two bytes in
 * gFontEscapeBuffer, which holds 255 bytes and a zero (menuBackground.c, fontWidth.c). */
const size_t kNameRoom = 100;
const size_t kTextRoom = 253;
/* Messages 36 and 37 frame the longest name in the steal message. */
const int kStealMessage = 36;
const size_t kStealFrameRoom = 127 - kNameRoom;

/* The names of a section's text columns. */
std::vector<std::string> text_columns(int section) {
    const size_t slots = text_slots(section).size();
    if (section == S_MESSAGES)
        return {kTextColumn};
    if (slots == 1)
        return {kNameColumn};
    if (slots == 2)
        return {kNameColumn, kDescriptionColumn};
    return {};
}

/* ---- Names of records ---- */

struct Names {
    std::vector<std::string> section[kSections]; /* the first text of each record */
    std::vector<std::string> units;              /* by unit key */
};

void fill_names(const BatDat &bat, const zgc::GameTextFont &font, Names &names) {
    for (int t = 0; t < kSections; t++) {
        const BatSection &s = bat.sections[t];
        if (s.texts.empty())
            continue;
        names.section[t].assign(static_cast<size_t>(s.count), std::string());
        for (int r = 0; r < s.count; r++)
            names.section[t][static_cast<size_t>(r)] =
                zgc::decode_game_text(font, s.texts[static_cast<size_t>(r)][0].bytes);
    }
    names.units.assign(1, std::string());
    names.units.insert(names.units.end(), names.section[S_PARTY].begin(), names.section[S_PARTY].end());
    names.units.resize(kFirstEnemy, std::string());
    names.units.insert(names.units.end(), names.section[S_ENEMY].begin(), names.section[S_ENEMY].end());
}

std::string name_at(const std::vector<std::string> &list, long index) {
    return index >= 0 && index < static_cast<long>(list.size()) ? list[static_cast<size_t>(index)] : std::string();
}

/* The section an item kind names (kItemKinds), -1 for none. */
int item_kind_section(uint32_t kind) {
    static const int kSectionOf[10] = {-1,      S_ITEM,      S_WEAPON, S_ARMOUR, S_ACCESSORY,
                                       S_FRAME, S_GENERATOR, S_CPU,    S_DISK,   S_KEY_ITEM};
    return kind < 10 ? kSectionOf[kind] : -1;
}

/* The section a learn kind names (kLearnKinds), -1 for none. */
int learn_kind_section(uint32_t kind) {
    static const int kSectionOf[5] = {-1, S_ETHER, S_TECH, S_SPECIAL, S_SKILL};
    return kind < 5 ? kSectionOf[kind] : -1;
}

/* The section a reference names directly, -1 for the others. */
int reference_section(Reference reference) {
    switch (reference) {
    case REF_SKILL: return S_SKILL;
    case REF_ETHER: return S_ETHER;
    case REF_SPECIAL: return S_SPECIAL;
    case REF_WEAPON: return S_WEAPON;
    case REF_ARMOUR: return S_ARMOUR;
    case REF_ACCESSORY: return S_ACCESSORY;
    case REF_FRAME: return S_FRAME;
    case REF_GENERATOR: return S_GENERATOR;
    case REF_CPU: return S_CPU;
    default: return -1;
    }
}

/* The section of the record a reference column names in a record, -1 for none. */
int named_section(const Column &c, const uint8_t *record) {
    if (c.reference == REF_KIND_ITEM)
        return item_kind_section(record[c.kind_offset]);
    if (c.reference == REF_KIND_LEARN)
        return learn_kind_section(record[c.kind_offset]);
    return reference_section(c.reference);
}

std::string reference_name(const Column &c, long value, const uint8_t *record, const Names *names) {
    if (!names || c.reference == REF_NONE || value == 0)
        return std::string();
    if (c.reference == REF_UNIT || c.reference == REF_ENEMY)
        return name_at(names->units, value);
    if (c.reference == REF_COMMAND)
        return value < 99 ? name_at(names->section[S_COMMAND_LOW], value - 1)
                          : name_at(names->section[S_COMMAND_HIGH], value - 99);
    const int section = named_section(c, record);
    return section < 0 ? std::string() : name_at(names->section[section], value - 1);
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

/* Whether the value of a reference column names a record. */
bool reference_ok(const Column &c, const uint8_t *record, const BatDat *bat, std::string &why) {
    if (c.reference == REF_NONE || !bat)
        return true;
    const long value = std::strtol(zgc::format_field(field_of(c, record), record, nullptr).c_str(), nullptr, 10);
    auto count = [&](int section) { return bat->sections[section].count; };
    if (value == 0)
        return true;
    switch (c.reference) {
    case REF_COMMAND: {
        const long last = count(S_COMMAND_LOW) + count(S_COMMAND_HIGH);
        if (value >= 1 && value <= last)
            return true;
        why = "the command " + std::to_string(value) + " does not exist (1 to " + std::to_string(last) + ")";
        return false;
    }
    case REF_UNIT:
    case REF_ENEMY: {
        const long first = c.reference == REF_ENEMY ? kFirstEnemy : 1;
        const long last = std::min<long>(kUnitRecordEnd - 1, kFirstEnemy - 1 + count(S_ENEMY));
        if (value >= first && value <= last)
            return true;
        why = "the unit " + std::to_string(value) + " is none the battle reads (" + std::to_string(first) + " to " +
              std::to_string(last) + ", 0 for none)";
        return false;
    }
    default: break;
    }
    const int section = named_section(c, record);
    if (section < 0)
        return true; /* the kind none names no record */
    /* battleKeyItemEntryGet takes the key items below SMALL_BLOCK_ENTRY_COUNT + 1. */
    const long last = section == S_KEY_ITEM ? std::min(0x40, count(section)) : count(section);
    if (value >= 1 && value <= last)
        return true;
    why = "the id " + std::to_string(value) + " is no record (1 to " + std::to_string(last) + ", 0 for none)";
    return false;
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

void export_bat(const std::string &bat_path, const BatDat &bat, const zgc::GameTextFont &font, const Names &names,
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
    for (const Join &j : spec.joins)
        for (const Column &c : j.columns)
            out.columns.push_back(c.field.name);
    const BatSection &s = bat.sections[spec.section];
    const uint32_t rs = kRecordSize[spec.section];
    for (int r = 0; r < s.count; r++) {
        const int id = spec.first_id + r;
        std::vector<std::string> cells = {std::to_string(id)};
        if (spec.row_name == NAME_UNIT)
            cells.push_back(name_at(names.units, id));
        for (size_t k = 0; k < texts.size(); k++) {
            const Text &text = s.texts[static_cast<size_t>(r)][k];
            cells.push_back(text.kept ? std::string() : zgc::decode_game_text(font, text.bytes));
        }
        for (const Column &c : spec.columns)
            cells.push_back(cell_of(c, s.records.data() + r * rs, &names));
        for (const Join &j : spec.joins) {
            const BatSection &js = bat.sections[j.section];
            const uint32_t jrs = kRecordSize[j.section];
            const bool has = r < std::min(j.rows, js.count);
            for (const Column &c : j.columns)
                cells.push_back(has ? cell_of(c, js.records.data() + r * jrs, &names) : std::string());
        }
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

/* An edit of a field of a row: target 0 is the row's record, n the record of join n - 1. */
struct RowEdit {
    int cell;
    const Column *column;
    int target;
    std::string value;
};

using Problem = std::function<void(int cell, const std::string &text)>;

/* Applies the edits of one row to copies of its records: first the fields other fields depend on, then
 * those whose names depend on them. Checks the references after all of them, and takes into the
 * records the fields of the edits not refused. A name written beside a reference is no part of its
 * value. Returns whether a value changed. */
bool apply_row(const std::vector<RowEdit> &edits, const std::vector<std::pair<uint8_t *, uint32_t>> &records,
               const BatDat *bat, const std::string &table, const std::string &id, const Problem &problem) {
    std::vector<std::vector<uint8_t>> copies;
    for (const auto &r : records)
        copies.emplace_back(r.first, r.first + r.second);
    std::set<int> refused;
    auto where = [&](const RowEdit &e) { return table + " row " + id + " column " + e.column->field.name + ": "; };
    for (int pass = 0; pass < 2; pass++)
        for (const RowEdit &e : edits) {
            if ((e.column->resolve != nullptr) != (pass == 1))
                continue;
            uint8_t *target = copies[static_cast<size_t>(e.target)].data();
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
        if (!refused.count(e.cell) &&
            !reference_ok(*e.column, copies[static_cast<size_t>(e.target)].data(), bat, why)) {
            problem(e.cell, where(e) + why);
            refused.insert(e.cell);
        }
    }
    bool changed = false;
    for (int pass = 0; pass < 2; pass++)
        for (const RowEdit &e : edits) {
            if (refused.count(e.cell) || (e.column->resolve != nullptr) != (pass == 1))
                continue;
            uint8_t *to = records[static_cast<size_t>(e.target)].first;
            const uint8_t *from = copies[static_cast<size_t>(e.target)].data();
            const DataField field = field_of(*e.column, from);
            const std::string value = zgc::format_field(field, from, nullptr);
            std::string why;
            if (zgc::format_field(field, to, nullptr) != value && zgc::parse_field(field, value, to, nullptr, why))
                changed = true;
        }
    return changed;
}

/* ---- The shops ----
 *
 * mnu\shop\NN.shp, 25 files of 0x214 bytes that the shop screen reads whole into gShopTable
 * (shopScreen.c, ShopTable): the item numbers of eight lists one after the other (0x200 bytes), the
 * number of items of each list (category 0 to 7) and the place its list starts, 0 for an empty list,
 * then two bytes that offer the equipment (categories 1 to 3) and the E.S. parts, and the total of the
 * counts. The screen reads the counts, the starts and the two offers, and the total is kept as the data has
 * it. An import packs the lists again in that order, which gives every file of the discs byte for byte. */

const int kShopCount = 25;
const size_t kShopSize = 0x214;
const char kShopTable[] = "shops/shops.csv";
const int kShopLists = 8;
/* The lists by category, the item tables they name. */
const char *const kShopListNames[kShopLists] = {"items",     "weapons",       "armour",  "accessories",
                                                "es_frames", "es_generators", "es_cpus", "es_disks"};
const int kShopListSection[kShopLists] = {S_ITEM, S_WEAPON, S_ARMOUR, S_ACCESSORY, S_FRAME, S_GENERATOR, S_CPU, S_DISK};

std::string shop_path(int shop) {
    char path[32];
    std::snprintf(path, sizeof(path), "mnu\\shop\\%02d.shp", shop);
    return path;
}

struct Shop {
    std::vector<uint8_t> lists[kShopLists];
    uint8_t offers_equipment = 0, offers_es_parts = 0;
};

bool parse_shop(const std::vector<uint8_t> &d, Shop &shop) {
    if (d.size() != kShopSize)
        return false;
    for (int c = 0; c < kShopLists; c++) {
        const size_t count = d[0x200 + c], start = d[0x208 + c];
        if (start + count > 0x200)
            return false;
        shop.lists[c].assign(d.begin() + static_cast<long>(start), d.begin() + static_cast<long>(start + count));
    }
    shop.offers_equipment = d[0x210];
    shop.offers_es_parts = d[0x211];
    return true;
}

bool build_shop(const Shop &shop, std::vector<uint8_t> &out, std::string &why) {
    out.assign(kShopSize, 0);
    size_t at = 0;
    for (int c = 0; c < kShopLists; c++) {
        const std::vector<uint8_t> &list = shop.lists[c];
        if (list.empty())
            continue;
        /* The count and the start are bytes. */
        if (list.size() > 0xFF || at > 0xFF || at + list.size() > 0x200) {
            why = "the lists hold more items than the shop table has room for (each list 255 items at most, and "
                  "every list but the last starting within the first 255)";
            return false;
        }
        out[0x200 + static_cast<size_t>(c)] = static_cast<uint8_t>(list.size());
        out[0x208 + static_cast<size_t>(c)] = static_cast<uint8_t>(at);
        std::copy(list.begin(), list.end(), out.begin() + static_cast<long>(at));
        at += list.size();
    }
    out[0x210] = shop.offers_equipment;
    out[0x211] = shop.offers_es_parts;
    zgc::write_le(out.data() + 0x212, 2, static_cast<uint32_t>(at));
    return true;
}

std::string format_list(const std::vector<uint8_t> &list) {
    std::string text;
    for (uint8_t n : list)
        text += (text.empty() ? "" : " ") + std::to_string(n);
    return text;
}

/* A list cell: item numbers separated by spaces or commas. */
bool parse_list(const std::string &text, std::vector<long> &out, std::string &why) {
    out.clear();
    std::string token;
    auto flush = [&]() -> bool {
        if (token.empty())
            return true;
        char *end = nullptr;
        const long value = std::strtol(token.c_str(), &end, 10);
        if (!end || *end) {
            why = "'" + token + "' is no item number (a list is item numbers separated by spaces)";
            return false;
        }
        out.push_back(value);
        token.clear();
        return true;
    };
    for (char c : text) {
        if (c == ' ' || c == ',' || c == '\t') {
            if (!flush())
                return false;
        } else {
            token += c;
        }
    }
    return flush();
}

const char *const kOffersEquipment = "offers_equipment";
const char *const kOffersEsParts = "offers_es_parts";

void export_shops(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user) {
    zgc::DataTable out;
    out.name = kShopTable;
    out.columns = {"id", kOffersEquipment, kOffersEsParts};
    for (const char *name : kShopListNames)
        out.columns.push_back(name);
    std::vector<uint8_t> data;
    for (int n = 1; n <= kShopCount; n++) {
        const std::string path = shop_path(n);
        Shop shop;
        if (!read_file(files, path, data) || !parse_shop(data, shop))
            continue;
        out.source += (out.source.empty() ? "" : ";") + path;
        std::vector<std::string> cells = {std::to_string(n), std::to_string(shop.offers_equipment),
                                          std::to_string(shop.offers_es_parts)};
        for (const std::vector<uint8_t> &list : shop.lists)
            cells.push_back(format_list(list));
        out.rows.push_back(std::move(cells));
    }
    if (!out.rows.empty())
        zgc::give_table(out, table, user);
}

/* Applies the cells of the shop table. bat names the item tables the lists are checked against, null
 * when the game has no battle data file. */
void import_shops(ZfsSystem *files, const std::vector<zgc::CellEdit> &cells, const BatDat *bat,
                  void (*file)(void *user, const char *key, const void *data, size_t size), void *user,
                  const Problem &report) {
    std::map<int, std::vector<const zgc::CellEdit *>> by_shop;
    for (const zgc::CellEdit &e : cells) {
        const int n = record_of(e.id, 1, kShopCount);
        if (n < 0)
            report(e.index, std::string(kShopTable) + " has no row " + e.id + " (rows 1 to 25)");
        else
            by_shop[n + 1].push_back(&e);
    }
    std::vector<uint8_t> data;
    for (const auto &entry : by_shop) {
        const std::string path = shop_path(entry.first);
        Shop shop, original;
        if (!read_file(files, path, data) || !parse_shop(data, shop)) {
            for (const zgc::CellEdit *e : entry.second)
                report(e->index, std::string(kShopTable) + ": the game has no shop table " + path);
            continue;
        }
        original = shop;
        for (const zgc::CellEdit *e : entry.second) {
            const std::string where = std::string(kShopTable) + " row " + e->id + " column " + e->column + ": ";
            if (e->column == kOffersEquipment || e->column == kOffersEsParts) {
                uint8_t &value = e->column == kOffersEquipment ? shop.offers_equipment : shop.offers_es_parts;
                char *end = nullptr;
                const long v = std::strtol(e->value.c_str(), &end, 10);
                if (e->value.empty() || !end || *end || v < 0 || v > 1)
                    report(e->index, where + "the value is 0 or 1");
                else
                    value = static_cast<uint8_t>(v);
                continue;
            }
            int list = -1;
            for (int c = 0; c < kShopLists; c++)
                if (e->column == kShopListNames[c])
                    list = c;
            if (list < 0) {
                report(e->index, std::string(kShopTable) + " has no column " + e->column);
                continue;
            }
            std::vector<long> numbers;
            std::string why;
            if (!parse_list(e->value, numbers, why)) {
                report(e->index, where + why);
                continue;
            }
            /* An item number names a record of the list's table. A number the game's own list holds stays
             * allowed: shops 23 to 25 list E.S. disks past the end of their table. */
            const std::vector<uint8_t> &game = original.lists[list];
            const int last = bat ? bat->sections[kShopListSection[list]].count : 255;
            std::vector<uint8_t> items;
            for (long n : numbers) {
                const bool own =
                    n >= 1 && n <= 255 && std::find(game.begin(), game.end(), static_cast<uint8_t>(n)) != game.end();
                if (!own && (n < 1 || n > std::min(last, 255))) {
                    why = "the item " + std::to_string(n) + " is no record of its table (1 to " +
                          std::to_string(std::min(last, 255)) + ")";
                    break;
                }
                items.push_back(static_cast<uint8_t>(n));
            }
            if (!why.empty()) {
                report(e->index, where + why);
                continue;
            }
            shop.lists[list] = items;
        }
        std::vector<uint8_t> out;
        std::string why;
        if (!build_shop(shop, out, why)) {
            for (const zgc::CellEdit *e : entry.second)
                report(e->index, std::string(kShopTable) + " row " + e->id + ": " + why);
            continue;
        }
        if (out != data && file)
            file(user, path.c_str(), out.data(), out.size());
    }
}

} // namespace

int table_export(ZfsSystem *files, void (*table)(void *user, const ZGameTable *table), void *user, char *error,
                 size_t error_size) {
    if (!files || !table)
        return Z_ERROR_INVALID_ARGUMENT;
    int tables = 0;
    const std::string bat_path = detect_batdat_path(files);
    std::vector<uint8_t> data;
    if (read_file(files, bat_path, data)) {
        BatDat bat;
        std::string why;
        if (!parse_batdat(bat_path, data, bat, why)) {
            copy_error(error, error_size, why);
            return Z_ERROR_FORMAT;
        }
        const zgc::GameTextFont &font = font_for_bat_path(bat_path);
        Names names;
        fill_names(bat, font, names);
        for (const BatTableSpec &spec : bat_specs()) {
            export_bat(bat_path, bat, font, names, spec, table, user);
            tables++;
        }
    }
    struct Counter {
        void (*table)(void *user, const ZGameTable *table);
        void *user;
        int count;
    } counter = {table, user, 0};
    export_shops(
        files,
        [](void *u, const ZGameTable *t) {
            Counter *c = static_cast<Counter *>(u);
            c->table(c->user, t);
            c->count++;
        },
        &counter);
    return tables + counter.count;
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
        std::set<std::string> known = {kShopTable};
        for (const BatTableSpec &spec : bat_specs())
            known.insert(spec.file);
        for (const auto &t : by_table)
            if (!known.count(t.first))
                for (const zgc::CellEdit &e : t.second)
                    report(e.index, "the game has no table " + t.first);
    }
    const std::string bat_path = detect_batdat_path(files);
    const zgc::GameTextFont &font = font_for_bat_path(bat_path);
    BatDat bat;
    bool bat_read = false, bat_changed = false;
    std::vector<uint8_t> bat_bytes;
    auto read_bat = [&]() -> int {
        if (bat_read)
            return Z_OK;
        std::string why;
        if (!read_file(files, bat_path, bat_bytes)) {
            copy_error(error, error_size, "cannot read " + bat_path);
            return Z_ERROR_IO;
        }
        if (!parse_batdat(bat_path, bat_bytes, bat, why)) {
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
        BatSection &s = bat.sections[spec.section];
        const uint32_t rs = kRecordSize[spec.section];
        const std::vector<std::string> texts = text_columns(spec.section);
        std::map<int, std::vector<RowEdit>> rows;
        for (const zgc::CellEdit &e : found->second) {
            const std::string where = std::string(spec.file) + " row " + e.id + " column " + e.column;
            const int record = record_of(e.id, spec.first_id, s.count);
            if (record < 0) {
                report(e.index, std::string(spec.file) + " has no row " + e.id + " (rows " +
                                    std::to_string(spec.first_id) + " to " +
                                    std::to_string(spec.first_id + s.count - 1) + ")");
                continue;
            }
            bool done = false;
            for (size_t k = 0; k < texts.size() && !done; k++) {
                if (texts[k] != e.column)
                    continue;
                done = true;
                Text &text = s.texts[static_cast<size_t>(record)][k];
                const std::string current = text.kept ? std::string() : zgc::decode_game_text(font, text.bytes);
                if (e.value == current)
                    continue;
                std::string bytes, why;
                const size_t room = texts[k] == kNameColumn ? kNameRoom : kTextRoom;
                if (!zgc::encode_game_text(font, e.value, bytes, why)) {
                    report(e.index, where + ": " + why);
                } else if (bytes.find('\0') != std::string::npos) {
                    report(e.index, where + ": a text cannot hold a zero byte");
                } else if (bytes.size() > room) {
                    report(e.index, where + ": the text is " + std::to_string(bytes.size()) +
                                        " bytes, the game has room for " + std::to_string(room));
                } else if (spec.section == S_MESSAGES && (record == kStealMessage - 1 || record == kStealMessage) &&
                           bytes.size() + s.texts[static_cast<size_t>(
                                              record == kStealMessage - 1 ? kStealMessage : kStealMessage - 1)][0]
                                              .bytes.size() >
                               kStealFrameRoom) {
                    report(e.index, where +
                                        ": messages 36 and 37 frame an item's name in the steal message and "
                                        "together have room for " +
                                        std::to_string(kStealFrameRoom) + " bytes");
                } else if (text.kept || text.bytes != bytes) {
                    text.kept = false;
                    text.bytes = bytes;
                    bat_changed = true;
                }
            }
            for (const Column &c : spec.columns)
                if (!done && e.column == c.field.name) {
                    rows[record].push_back({e.index, &c, 0, e.value});
                    done = true;
                }
            for (size_t j = 0; j < spec.joins.size() && !done; j++)
                for (const Column &c : spec.joins[j].columns)
                    if (!done && e.column == c.field.name) {
                        rows[record].push_back({e.index, &c, static_cast<int>(j + 1), e.value});
                        done = true;
                    }
            if (!done)
                report(e.index, std::string(spec.file) + " has no column " + e.column);
        }
        for (auto &row : rows) {
            std::vector<std::pair<uint8_t *, uint32_t>> records = {{s.records.data() + row.first * rs, rs}};
            for (const Join &j : spec.joins) {
                BatSection &js = bat.sections[j.section];
                const uint32_t jrs = kRecordSize[j.section];
                records.push_back(
                    {row.first < std::min(j.rows, js.count) ? js.records.data() + row.first * jrs : nullptr, jrs});
            }
            std::vector<RowEdit> edits;
            for (const RowEdit &e : row.second) {
                /* A row without a joined record exports its columns empty, and an empty cell there
                 * changes nothing. */
                if (!records[static_cast<size_t>(e.target)].first && e.value.empty())
                    continue;
                if (!records[static_cast<size_t>(e.target)].first)
                    report(e.cell, std::string(spec.file) + " row " + cells[e.cell].id + " has no " +
                                       e.column->field.name + " (only the enemies 18 to 186 have one)");
                else
                    edits.push_back(e);
            }
            /* Rows without a joined record give it an empty copy that no edit touches. */
            std::vector<std::vector<uint8_t>> spare;
            spare.reserve(records.size());
            for (auto &r : records)
                if (!r.first) {
                    spare.emplace_back(r.second, 0);
                    r.first = spare.back().data();
                }
            if (apply_row(edits, records, &bat, spec.file, cells[row.second.front().cell].id, report))
                bat_changed = true;
        }
    }
    if (bat_changed) {
        std::vector<uint8_t> out;
        std::string why;
        if (!build_batdat(bat_path, bat, out, why)) {
            /* Too large: every cell of the file is refused. */
            for (const BatTableSpec &spec : bat_specs()) {
                auto found = by_table.find(spec.file);
                if (found != by_table.end())
                    for (const zgc::CellEdit &e : found->second)
                        report(e.index, why);
            }
        } else if (file && out != bat_bytes) {
            file(user, bat_path.c_str(), out.data(), out.size());
        }
    }
    auto shops = by_table.find(kShopTable);
    if (shops != by_table.end() && !shops->second.empty()) {
        /* The item tables the lists are checked against, when the game has the battle data file. */
        std::string why;
        if (!bat_read && read_file(files, bat_path, bat_bytes) && parse_batdat(bat_path, bat_bytes, bat, why))
            bat_read = true;
        import_shops(files, shops->second, bat_read ? &bat : nullptr, file, user, report);
    }
    return Z_OK;
}

} // namespace x3
