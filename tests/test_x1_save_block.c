/* The save block of Episode I and the party and inventory modules that keep state in it
 * (main/party.c, main/data.c), against the converted pack.
 *
 * What is checked:
 *   - the layout: the offsets and sizes that docs/x1/save-block.md lists, the width of the
 *     fields the block holds (no field is the size of a pointer), the alignment of its 64-bit fields
 *   - a new game: PartyDataInit on a block full of a marker byte. Every documented value is there,
 *     the two data files it reads (tecinit.bin and skilldat.bin) are copied as the original
 *     copied them, and no byte outside the regions that the function owns changed
 *   - the party: friends, locks, out and AGWS masks with their id ranges, the attack slots, the
 *     leader, the reserve line and the lists of the party, each read back from the block's bytes
 *   - the inventory: five boxes of 99 at most, the limits of ids, the money with its limit
 *   - a save through the game's memory card module (main/xgl_mc.c on the save store of the port)
 *     and a load into a cleared block: the bytes are the same, and the party and the inventory
 *     read the same values from the loaded block
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "data.h"
#include "main/data.h"
#include "main/party.h"
#include "main/save_block.h"
#include "main/xgl_cd.h"
#include "main/xgl_mc.h"
#include "main/xgl_thread.h"
#include "party.h"
#include "shared.h"
#include "x1_files.h"
#include "x1_saves.h"
#include "xgl_mc.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"
#include "zohar/zsv.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#ifdef _WIN32
int _rmdir(const char *path);
#define remove_folder _rmdir
#else
int rmdir(const char *path);
#define remove_folder rmdir
#endif

#define PACK_PATH X1_TEST_MAIN_PACK
#define MARKER 0xA5

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (long long)(actual);                                                                  \
        long long expected_value = (long long)(expected);                                                              \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

/* ---- The layout, as compile-time checks of this test (the header has its own) ---- */
_Static_assert(sizeof(XglClock) == 8, "the clock records of the block are eight bytes");
_Static_assert(sizeof(PartySkillPoints) == 8, "the skill points of the party state are 64-bit");
_Static_assert(sizeof(PartyDataPrefix) == 0x188, "party state");
_Static_assert(offsetof(PartyDataPrefix, tech_records) + sizeof(((PartyDataPrefix *)0)->tech_records) == 0x13C,
               "eight technique records of 32 bytes");
_Static_assert(X1_SAVE_PARTY_STATE + offsetof(PartyDataPrefix, leader_battle_id) == 0x100A4, "leader's battle id");
_Static_assert(X1_SAVE_PARTY_STATE + offsetof(PartyDataPrefix, radar_disp) == 0x100A6, "radar flag");
_Static_assert(X1_SAVE_BOXES + 5 * 256 * 2 == 0x15084, "the boxes end four bytes before the money");
_Static_assert(X1_SAVE_UNIT_RECORDS + 33 * 0x180 == 0x13584, "the unit records end where the character records begin");
_Static_assert(X1_SAVE_CHARACTER_RECORDS + 16 * 0xA8 == 0x14004, "the character records end at 0x14004");
_Static_assert(X1_SAVE_THUMBNAIL + 0x1000 == 0x16390, "the thumbnail ends where the user word begins");
_Static_assert(sizeof(((struct {
                  unsigned char b[MC_SAVE_DATA_SIZE];
              } *)0)->b) == 0x163B0,
               "the block");

/* ---- Stand-ins for the functions of files this test does not link that the modules call ---- */
/* The live copies of the inventory (main/sdv.c). */
unsigned short x1_itmBox[255];
unsigned short x1_wpnBox[255];
unsigned short x1_bltBox[255];
unsigned short x1_accBox[255];
unsigned short x1_evtBox[255];
unsigned long long x1_moneyBox;
/* main/window_tex_load.c and main/menu_system.c. */
int x1_UmnSimulationNo;
XglClock x1__CountTime;
static _Alignas(4096) unsigned char menu_work[8 * 1024 * 1024];
void *x1_MenuWorkEndGet(void) {
    return menu_work;
}
/* The first free slot of the mail box list takes the mail (a slot of -1 is free). */
void x1_UmnMailBoxSet(int mail_id) {
    for (int index = 0; index < X1_SAVE_UMN_BOX_SLOTS; index++) {
        if ((signed char)x1_SaveData[X1_SAVE_UMN_WORK + index] == -1) {
            x1_SaveData[X1_SAVE_UMN_WORK + index] = (unsigned char)mail_id;
            return;
        }
    }
}
unsigned char *x1_UmnMailDataGet(int box_id) {
    return &x1_SaveData[X1_SAVE_UMN_MAIL + box_id * 2];
}
/* main/menu_1.c and the battle data: a party id is its own menu id and battle id. */
int x1_MenuMaryIdChange(int character_id) {
    return character_id;
}
short x1_dataCidGet(unsigned int party_id) {
    return party_id;
}
/* The sound output and the hard disk: recorded. */
static int sound_output = -1;
void x1_SsdSetOutputMode(int mode) {
    sound_output = mode;
}
static int hdd_mounted;
static int hdd_activated = -1;
int x1_xglHddMount(void) {
    return hdd_mounted;
}
int x1_xglHddActivate(int on) {
    hdd_activated = on;
    return 0;
}
/* The xgl clock functions of the random number and the clock record that main/xgl_mc.c asks for. */
float x1_xglFRand(void) {
    return 1.5f;
}

/* ---- Helpers ---- */
static PartyDataPrefix *party(void) {
    return x1_PartyDataGet();
}

static unsigned short block_u16(int offset) {
    unsigned short value;

    memcpy(&value, x1_SaveData + offset, sizeof(value));
    return value;
}

static unsigned long long block_u64(int offset) {
    unsigned long long value;

    memcpy(&value, x1_SaveData + offset, sizeof(value));
    return value;
}

/* The regions of the block that PartyDataInit owns: it may change these and nothing else. */
static const struct {
    int offset;
    int size;
    const char *name;
} init_regions[] = {
    {X1_SAVE_OPTION_SOUND, 1, "sound output option"},
    {X1_SAVE_OPTION_HDD, 1, "hard disk option"},
    /* The options of the options screen, from the program's settings (x1_MenuSystemOptionsApply). */
    {X1_SAVE_DISPLAY_X, 4, "screen position"},
    {X1_SAVE_OPTION_VIBRATION, 1, "vibration option"},
    {X1_SAVE_OPTION_CURSOR, 1, "cursor memory option"},
    {X1_SAVE_PLAY_TIME, 8, "play time"},
    {X1_SAVE_PARTY_STATE, X1_SAVE_PARTY_STATE_SIZE, "party state"},
    {X1_SAVE_MENU_SORT, 8, "menu sorting"},
    {X1_SAVE_UMN_WORK, X1_SAVE_UMN_WORK_SIZE, "mail work"},
    {X1_SAVE_UMN_MAIL, X1_SAVE_UMN_MAIL_COUNT * 2, "mail data"},
    {X1_SAVE_MINIGAME_0, 3 * X1_SAVE_MINIGAME_SIZE, "minigame blocks"},
};

static int in_init_region(int offset) {
    for (unsigned int i = 0; i < sizeof(init_regions) / sizeof(init_regions[0]); i++) {
        if (offset >= init_regions[i].offset && offset < init_regions[i].offset + init_regions[i].size)
            return 1;
    }
    return 0;
}

static void clear_inventory(void) {
    memset(x1_itmBox, 0, sizeof(x1_itmBox));
    memset(x1_wpnBox, 0, sizeof(x1_wpnBox));
    memset(x1_bltBox, 0, sizeof(x1_bltBox));
    memset(x1_accBox, 0, sizeof(x1_accBox));
    memset(x1_evtBox, 0, sizeof(x1_evtBox));
    x1_moneyBox = 0xFFFFFFFFu;
}

/* ---- The layout of the block in memory ---- */
static void test_layout(void) {
    CHECK_INT(MC_SAVE_DATA_SIZE, 0x163B0);
    /* The 64-bit fields are read through the block's address, so the block starts at a multiple of 8. */
    CHECK(((uintptr_t)x1_SaveData & 7) == 0);
    /* The offsets of the fields of the document, by their first byte. */
    CHECK_INT(X1_SAVE_FLAGS + X1_SAVE_FLAGS_SIZE, 0x10074);
    CHECK_INT(X1_SAVE_PARTY_STATE, 0x10078);
    CHECK_INT(X1_SAVE_PARTY_STATE + X1_SAVE_PARTY_STATE_SIZE, 0x10200);
    CHECK_INT(X1_SAVE_UMN_WORK + X1_SAVE_UMN_WORK_SIZE, 0x10304);
    CHECK_INT(X1_SAVE_UMN_FLAGS, 0x102E2);
    CHECK_INT(X1_SAVE_DISCOUNT, 0x102DC);
    /* PartyDataGet returns the bytes of the block, not a copy. */
    CHECK((unsigned char *)x1_PartyDataGet() == x1_SaveData + X1_SAVE_PARTY_STATE);
    CHECK((unsigned char *)&x1_PartyDataGet()->leader_battle_id == x1_SaveData + X1_SAVE_LEADER_BATTLE_ID);
    CHECK((unsigned char *)&x1_PartyDataGet()->radar_disp == x1_SaveData + X1_SAVE_RADAR);
}

/* ---- A new game ---- */
static void test_new_game(void) {
    static unsigned char tec[512 * 1024];
    static unsigned char skill[2 * 1024 * 1024];
    PartyDataPrefix *state;
    unsigned char before[MC_SAVE_DATA_SIZE];
    int first_slots[3];
    int changed = 0;

    /* The two data files of the pack, read here with the same call as the module. */
    CHECK(x1_xglCdReadFile("data\\endou\\tec\\tecinit.bin", tec, 0, 1) >= 0);
    CHECK(x1_xglCdReadFile("data\\endou\\skill\\skilldat.bin", skill, 0, 1) >= 0);

    memset(x1_SaveData, MARKER, MC_SAVE_DATA_SIZE);
    clear_inventory();
    x1_UmnSimulationNo = 77;
    hdd_mounted = 0;
    memcpy(before, x1_SaveData, sizeof(before));
    /* A block that the game has not started: the flags area is cleared by the title screen first. */
    x1_PartyDataInit();

    for (int offset = 0; offset < MC_SAVE_DATA_SIZE; offset++) {
        if (x1_SaveData[offset] != before[offset] && !in_init_region(offset))
            changed++;
    }
    CHECK_INT(changed, 0);
    /* The hard disk option byte is only written when a disk is found: it keeps its value without one. */
    CHECK_INT(x1_SaveData[X1_SAVE_OPTION_HDD], MARKER);
    CHECK_INT(hdd_activated, -1);

    state = party();
    CHECK_INT(sound_output, 1);
    CHECK_INT(x1_SaveData[X1_SAVE_OPTION_SOUND], 1);
    CHECK_INT(state->leader_battle_id, 1);
    CHECK_INT(state->radar_disp, 1);
    CHECK_INT(state->lock_party_mask, 0);
    CHECK_INT(state->out_friend_mask, 0);
    CHECK_INT(state->friend_mask, 0);
    CHECK_INT(state->take_agws_mask, 0);
    for (int slot = 0; slot < 3; slot++) {
        CHECK_INT(state->attack_slots[slot].party_id, 0);
        CHECK_INT(state->attack_slots[slot].attack_position, 0);
    }
    /* The technique records are those of tecinit.bin. */
    CHECK(memcmp(state->tech_records, tec, 8 * sizeof(TecInitEntry)) == 0);
    /* Skill level 1 for each of the eight, with the level 1 entry of the table of the next levels. */
    for (int index = 0; index < 8; index++) {
        unsigned short entry;

        memcpy(&entry, skill + SKILL_NEXT_LEVEL_TABLE + 2, sizeof(entry));
        CHECK_INT(state->skill_levels.level_by_character[index], 1);
        CHECK_INT(state->next_level_points[index], entry);
    }
    /* The bytes between the masks and the technique records that no accessor names are cleared too. */
    for (int offset = 0; offset < 0x24; offset++)
        CHECK_INT(x1_SaveData[X1_SAVE_PARTY_STATE + offset], 0);

    /* The mail: the three boxes of mails 78 to 80 and no mail data, the work flag set. */
    first_slots[0] = x1_SaveData[X1_SAVE_UMN_WORK];
    first_slots[1] = x1_SaveData[X1_SAVE_UMN_WORK + 1];
    first_slots[2] = x1_SaveData[X1_SAVE_UMN_WORK + 2];
    CHECK_INT(first_slots[0], 78);
    CHECK_INT(first_slots[1], 79);
    CHECK_INT(first_slots[2], 80);
    for (int slot = 3; slot < X1_SAVE_UMN_BOX_SLOTS; slot++)
        CHECK_INT(x1_SaveData[X1_SAVE_UMN_WORK + slot], 0xFF);
    CHECK_INT(block_u16(X1_SAVE_UMN_FLAGS), 1);
    for (int offset = 0; offset < X1_SAVE_UMN_MAIL_COUNT * 2; offset++)
        CHECK_INT(x1_SaveData[X1_SAVE_UMN_MAIL + offset], 0);
    for (int offset = 0; offset < 8; offset++)
        CHECK_INT(x1_SaveData[X1_SAVE_MENU_SORT + offset], 0);
    for (int offset = 0; offset < 3 * X1_SAVE_MINIGAME_SIZE; offset++)
        CHECK_INT(x1_SaveData[X1_SAVE_MINIGAME_0 + offset], 0);
    CHECK_INT(x1_UmnSimulationNo, 0);

    /* The inventory: empty, the money and the first weapon (item 19). */
    CHECK_INT(x1_moneyBox, 1000);
    for (int id = 1; id <= DATA_BOX_SLOTS; id++) {
        CHECK_INT(x1_dataItmBoxChk(id), 0);
        CHECK_INT(x1_dataBltBoxChk(id), 0);
        CHECK_INT(x1_dataAccBoxChk(id), 0);
        CHECK_INT(x1_dataEvtBoxChk(id), 0);
        CHECK_INT(x1_dataWpnBoxChk(id), id == 19 ? 1 : 0);
    }
    /* The play time starts at zero and the reference reading is taken. */
    CHECK_INT(x1_xglClockDayTime2UInt((XglClock *)(x1_SaveData + X1_SAVE_PLAY_TIME)), 0);

    /* With a hard disk the module turns it on and writes 0 to the option. */
    hdd_mounted = 1;
    x1_SaveData[X1_SAVE_OPTION_HDD] = 7;
    x1_PartyDataInit();
    CHECK_INT(hdd_activated, 1);
    CHECK_INT(x1_SaveData[X1_SAVE_OPTION_HDD], 0);
    hdd_mounted = 0;
}

/* ---- Party ---- */
static int bit(unsigned int mask, int index) {
    return (mask >> index) & 1;
}

static void test_party(void) {
    PartyDataPrefix *state = party();
    int ids[16];
    int count;

    x1_PartyDataInit();

    /* Friends are the ids 1 to 7 except 4: the id of the mask bit is the id minus one. */
    for (int id = -2; id <= 40; id++) {
        int valid = id >= 1 && id <= 7 && id != 4;

        state->friend_mask = 0;
        x1_PartyFriendOn(id);
        CHECK_INT(state->friend_mask, valid ? 1 << (id - 1) : 0);
        CHECK_INT(x1_PartyFriendCheck(id), valid);
        x1_PartyFriendOff(id);
        CHECK_INT(state->friend_mask, 0);
        CHECK_INT(x1_PartyFriendCheck(id), 0);
    }
    /* The lock and out masks cover 1 to 12 except 4. */
    for (int id = -2; id <= 40; id++) {
        int valid = id >= 1 && id <= 12 && id != 4;

        state->lock_party_mask = state->out_friend_mask = 0;
        x1_PartyLockPartyOn(id);
        x1_PartyOutFriendOn(id);
        CHECK_INT(state->lock_party_mask, valid ? 1 << (id - 1) : 0);
        CHECK_INT(state->out_friend_mask, valid ? 1 << (id - 1) : 0);
        CHECK_INT(x1_PartyLockPartyCheck(id), valid);
        CHECK_INT(x1_PartyOutFriendCheck(id), valid);
        x1_PartyLockPartyOff(id);
        x1_PartyOutFriendOff(id);
        CHECK_INT(state->lock_party_mask | state->out_friend_mask, 0);
    }
    /* The AGWS units are the ids 17 to 32. */
    for (int id = 10; id <= 40; id++) {
        int valid = id >= 17 && id <= 32;

        state->take_agws_mask = 0;
        x1_PartyTakeAgwsOn(id);
        CHECK_INT(state->take_agws_mask, valid ? 1 << (id - 17) : 0);
        CHECK_INT(x1_PartyTakeAgwsCheck(id), valid);
        x1_PartyTakeAgwsOff(id);
        CHECK_INT(state->take_agws_mask, 0);
    }
    /* The masks are the block's own bytes. */
    state->friend_mask = 0x0045;
    CHECK_INT(block_u16(X1_SAVE_PARTY_STATE + 0x28), 0x0045);
    state->lock_party_mask = 0x0102;
    state->out_friend_mask = 0x0304;
    state->take_agws_mask = 0x8001;
    CHECK_INT(block_u16(X1_SAVE_PARTY_STATE + 0x24), 0x0102);
    CHECK_INT(block_u16(X1_SAVE_PARTY_STATE + 0x26), 0x0304);
    CHECK_INT(block_u16(X1_SAVE_PARTY_STATE + 0x2A), 0x8001);

    /* PartyDataInit2: friends 3, 1 and 2 recruited, attack slots filled, the leader 0. */
    x1_PartyDataInit();
    x1_PartyDataInit2();
    CHECK_INT(state->friend_mask, 0x7);
    CHECK_INT(state->attack_slots[0].party_id, 3);
    CHECK_INT(state->attack_slots[1].party_id, 1);
    CHECK_INT(state->attack_slots[2].party_id, 2);
    CHECK_INT(state->attack_slots[0].attack_position, 1);
    CHECK_INT(state->attack_slots[1].attack_position, 2);
    CHECK_INT(state->attack_slots[2].attack_position, 3);
    CHECK_INT(state->leader_battle_id, 0);
    CHECK_INT(x1_PartyAttackerGet(ids), 3);
    CHECK(ids[0] == 3 && ids[1] == 1 && ids[2] == 2);
    CHECK_INT(x1_PartyAttackerCheck(3), 1);
    CHECK_INT(x1_PartyAttackerCheck(5), 0);
    CHECK_INT(x1_PartyAttackerCheck(0), 0);
    CHECK_INT(x1_PartyAttackerCheck(17), 0);
    CHECK_INT(x1_PartyAttackPosGet(1), 2);
    CHECK_INT(x1_PartyAttackPosCheck(3), 2);
    x1_PartyAttackPosChange(3, 2);
    CHECK_INT(x1_PartyAttackPosGet(3), 3);
    CHECK_INT(x1_PartyAttackPosGet(2), 1);

    /* The attack slots take recruited friends only, and a slot that does not exist is refused. */
    CHECK_INT(x1_PartyAttackerSet(0, 5, 2), -1);
    CHECK_INT(x1_PartyAttackerSet(3, 1, 1), -1);
    CHECK_INT(x1_PartyAttackerSet(-1, 1, 1), -1);
    CHECK_INT(state->attack_slots[0].party_id, 3);
    x1_PartyFriendOn(5);
    CHECK_INT(x1_PartyAttackerSet(0, 5, 0), 0);
    CHECK_INT(state->attack_slots[0].party_id, 5);
    CHECK_INT(state->attack_slots[0].attack_position, 3);
    CHECK_INT(x1_PartyAttackerSet(0, 0, 0), 0);
    CHECK_INT(state->attack_slots[0].party_id, 0);
    CHECK_INT(state->attack_slots[0].attack_position, 0);
    /* The attack line ends at the first empty slot. */
    CHECK_INT(x1_PartyAttackerGet(ids), 0);

    /* The leader: only an attacker can lead, and the costume numbers 1 and 2 pick their battle ids. */
    x1_PartyDataInit();
    x1_PartyDataInit2();
    CHECK_INT(x1_PartyLeaderSet(5), 0);
    CHECK_INT(x1_PartyLeaderSet(2), 1);
    CHECK_INT(state->leader_battle_id, 2);
    CHECK_INT(x1_PartyLeaderCheck(2), 1);
    CHECK_INT(x1_PartyLeaderCheck(1), 0);
    CHECK_INT(x1_PartyLeaderSet(1 | (1 << 16)), 1);
    CHECK_INT(state->leader_battle_id, 11);
    CHECK_INT(x1_PartyLeaderSet(1 | (2 << 16)), 1);
    CHECK_INT(state->leader_battle_id, 9);
    CHECK_INT(x1_PartyLeaderSet(2 | (1 << 16)), 1);
    CHECK_INT(state->leader_battle_id, 2);
    /* A costume number that the table does not have keeps the battle id, where the original read past the table. */
    CHECK_INT(x1_PartyLeaderSet(1 | (3 << 16)), 1);
    CHECK_INT(state->leader_battle_id, 1);
    CHECK_INT(x1_PartyLeaderSet(1 | (0x7FFF << 16)), 1);
    CHECK_INT(state->leader_battle_id, 1);
    CHECK_INT(block_u16(X1_SAVE_LEADER_BATTLE_ID), 1);

    /* The lists. Friends 1, 2, 3 and 5 joined, 3 is out, 2 is locked. */
    x1_PartyDataInit();
    x1_PartyFriendOn(1);
    x1_PartyFriendOn(2);
    x1_PartyFriendOn(3);
    x1_PartyFriendOn(5);
    x1_PartyOutFriendOn(3);
    x1_PartyLockPartyOn(2);
    CHECK_INT(x1_PartyFriendLockCheck(3, PARTY_CHECK_OUT_FRIEND), 0);
    CHECK_INT(x1_PartyFriendLockCheck(3, PARTY_CHECK_LOCK_PARTY), 1);
    CHECK_INT(x1_PartyFriendLockCheck(2, PARTY_CHECK_LOCK_PARTY), 0);
    CHECK_INT(x1_PartyFriendLockCheck(2, PARTY_CHECK_OUT_FRIEND), 1);
    CHECK_INT(x1_PartyFriendLockCheck(2, PARTY_CHECK_OUT_FRIEND | PARTY_CHECK_LOCK_PARTY), 0);
    CHECK_INT(x1_PartyFriendLockCheck(4, 0), 0);
    CHECK_INT(x1_PartyFriendLockCheck(13, 0), 0);
    count = x1_PartyAllPartyGet(ids, 2);
    CHECK(count == 4 && ids[0] == 1 && ids[1] == 2 && ids[2] == 3 && ids[3] == 5);
    count = x1_PartyAllPartyGet(ids, 1);
    CHECK(count == 3 && ids[0] == 1 && ids[1] == 2 && ids[2] == 5);
    x1_PartyAttackerSet(0, 1, 1);
    count = x1_PartyAllPartyGet(ids, 0);
    /* The attack line, then the friends that are not out and not in it. */
    CHECK(count == 3 && ids[0] == 1 && ids[1] == 2 && ids[2] == 5);
    CHECK_INT(x1_PartyReserveGet(ids), 2);
    /* A party has six places at most. */
    for (int id = 1; id <= 7; id++)
        x1_PartyFriendOn(id);
    state->out_friend_mask = 0;
    CHECK_INT(x1_PartyAllPartyGet(ids, 2), 6);
    CHECK_INT(x1_PartyAllPartyGet(ids, 1), 6);
    CHECK_INT(x1_PartyAllPartyGet(ids, 0), 1 + (6 - 1));
    state->take_agws_mask = 0xFFFF;
    CHECK_INT(x1_PartyAgwsGet(ids), 6);
    CHECK(ids[0] == 17 && ids[5] == 22);

    /* The change of an attacker for the first one of the reserve, the leader following. */
    x1_PartyDataInit();
    x1_PartyDataInit2();
    x1_PartyFriendOn(5);
    x1_PartyLeaderSet(3);
    x1_PartyBattleChange(3);
    CHECK_INT(state->attack_slots[0].party_id, 5);
    CHECK_INT(state->leader_battle_id, 5);
    x1_PartyBattleChange(0);
    x1_PartyBattleChange(6);
    CHECK_INT(state->attack_slots[0].party_id, 5);
}

/* ---- Inventory ---- */
static void test_inventory(void) {
    static const int categories[5] = {ITEM_CATEGORY_ITEM, ITEM_CATEGORY_WEAPON, ITEM_CATEGORY_BULLET,
                                      ITEM_CATEGORY_ACCESSORY, ITEM_CATEGORY_EVENT};
    unsigned short *boxes[5] = {x1_itmBox, x1_wpnBox, x1_bltBox, x1_accBox, x1_evtBox};

    x1_PartyDataInit();
    CHECK_INT(DATA_BOX_SLOTS, 255);
    CHECK_INT(DATA_BOX_QUANTITY_MAX, 99);
    for (int box = 0; box < 5; box++) {
        CHECK(x1_dataBoxPtrGet(categories[box]) == boxes[box]);
        for (int id = 1; id <= DATA_BOX_SLOTS; id++) {
            int expected = box == 1 && id == 19 ? 1 : 0;

            CHECK_INT(x1_dataBoxChk(categories[box], id), expected);
        }
        /* The first item, the last one, and the quantity that stops. */
        for (int count = 1; count <= 99; count++) {
            CHECK_INT(x1_dataBoxInc(categories[box], 1), 1);
        }
        CHECK_INT(x1_dataBoxChk(categories[box], 1), 99);
        CHECK_INT(x1_dataBoxInc(categories[box], 1), 0);
        CHECK_INT(x1_dataBoxChk(categories[box], 1), 99);
        CHECK_INT(x1_dataBoxInc(categories[box], DATA_BOX_SLOTS), 1);
        CHECK_INT(boxes[box][254], 1);
        CHECK_INT(x1_dataBoxDec(categories[box], DATA_BOX_SLOTS), 1);
        CHECK_INT(x1_dataBoxDec(categories[box], DATA_BOX_SLOTS), 0);
        CHECK_INT(x1_dataBoxChk(categories[box], DATA_BOX_SLOTS), 0);
        CHECK_INT(x1_dataBoxDec(categories[box], 1), 1);
        CHECK_INT(x1_dataBoxChk(categories[box], 1), 98);
        /* Ids outside 1 to 255 do nothing, where the original used the neighbouring cells. */
        for (int id = -1; id <= 0; id++) {
            CHECK_INT(x1_dataBoxInc(categories[box], id), 0);
            CHECK_INT(x1_dataBoxDec(categories[box], id), 0);
            CHECK_INT(x1_dataBoxChk(categories[box], id), 0);
        }
        CHECK_INT(x1_dataBoxInc(categories[box], 256), 0);
        CHECK_INT(x1_dataBoxDec(categories[box], 256), 0);
        CHECK_INT(x1_dataBoxChk(categories[box], 256), 0);
        CHECK_INT(x1_dataBoxInc(categories[box], 0x7FFFFFFF), 0);
    }
    /* The named accessors are the same cells. */
    x1_dataItmBoxInc(5);
    x1_dataWpnBoxInc(6);
    x1_dataBltBoxInc(7);
    x1_dataAccBoxInc(8);
    x1_dataEvtBoxInc(9);
    CHECK_INT(x1_itmBox[4], 1);
    CHECK_INT(x1_wpnBox[5], 1);
    CHECK_INT(x1_bltBox[6], 1);
    CHECK_INT(x1_accBox[7], 1);
    CHECK_INT(x1_evtBox[8], 1);
    x1_dataItmBoxDec(5);
    CHECK_INT(x1_dataItmBoxChk(5), 0);
    /* Categories that do not exist. */
    for (int category = -1; category <= 12; category++) {
        int exists = category == 0 || category == 1 || category == 2 || category == 3 || category == 10;

        if (!exists) {
            CHECK(x1_dataBoxPtrGet(category) == 0);
            CHECK_INT(x1_dataBoxInc(category, 1), 0);
            CHECK_INT(x1_dataBoxDec(category, 1), 0);
            CHECK_INT(x1_dataBoxChk(category, 1), 0);
        }
    }

    /* Money: 1000 at the start of a game, at most 999,999,999. */
    x1_PartyDataInit();
    CHECK_INT(x1_dataMoneyBoxChk(), 1000);
    CHECK_INT(x1_dataMoneyBoxInc(500), 1);
    CHECK_INT(x1_dataMoneyBoxChk(), 1500);
    CHECK_INT(x1_dataMoneyBoxDec(1501), 0);
    CHECK_INT(x1_dataMoneyBoxChk(), 1500);
    CHECK_INT(x1_dataMoneyBoxDec(1500), 1);
    CHECK_INT(x1_dataMoneyBoxChk(), 0);
    CHECK_INT(x1_dataMoneyBoxDec(1), 0);
    CHECK_INT(x1_dataMoneyBoxInc(999999998), 1);
    CHECK_INT(x1_dataMoneyBoxInc(1), 1);
    CHECK_INT(x1_dataMoneyBoxChk(), 999999999);
    CHECK_INT(x1_dataMoneyBoxInc(1), 0);
    CHECK_INT(x1_dataMoneyBoxChk(), 999999999);
    CHECK_INT(x1_dataMoneyBoxInc(2000000000), 0);
    CHECK_INT(x1_dataMoneyBoxChk(), 999999999);
    CHECK_INT(MONEY_BOX_MAX, 999999999);
    CHECK_INT(x1_dataMoneyBoxDec(999999999), 1);
    CHECK_INT(x1_dataMoneyBoxChk(), 0);
}

/* ---- The block through the memory card ---- */
static int port_status[2];
static void frame(void) {
    unsigned int word = (unsigned int)x1_xglMcMain();

    port_status[0] = word & 0xFFFF;
    port_status[1] = word >> 16;
}

static int busy(void) {
    return port_status[0] == MC_STATUS_BUSY || port_status[0] == MC_STATUS_ERROR || port_status[1] == MC_STATUS_BUSY ||
           port_status[1] == MC_STATUS_ERROR;
}

static int wait_ready(void) {
    int frames = 0;

    do {
        frame();
        frames++;
    } while (busy() && frames < 1000);
    CHECK(frames < 1000);
    return frames;
}

/* The copy of the live state into the block that GamePushSaveDataUser makes for the boxes and the money. */
static void push_inventory(void) {
    unsigned short *boxes[5] = {x1_itmBox, x1_wpnBox, x1_bltBox, x1_accBox, x1_evtBox};

    for (int box = 0; box < 5; box++) {
        unsigned char *destination = x1_SaveData + X1_SAVE_BOXES + box * X1_SAVE_BOX_ENTRIES * 2;

        for (int id = 0; id < DATA_BOX_SLOTS; id++)
            memcpy(destination + id * 2, &boxes[box][id], 2);
    }
    memcpy(x1_SaveData + X1_SAVE_MONEY, &x1_moneyBox, 8);
}

static void pop_inventory(void) {
    unsigned short *boxes[5] = {x1_itmBox, x1_wpnBox, x1_bltBox, x1_accBox, x1_evtBox};

    for (int box = 0; box < 5; box++) {
        unsigned char *source = x1_SaveData + X1_SAVE_BOXES + box * X1_SAVE_BOX_ENTRIES * 2;

        for (int id = 0; id < DATA_BOX_SLOTS; id++)
            memcpy(&boxes[box][id], source + id * 2, 2);
    }
    memcpy(&x1_moneyBox, x1_SaveData + X1_SAVE_MONEY, 8);
}

static void test_card(const char *folder_base) {
    static unsigned char saved[MC_SAVE_DATA_SIZE];
    static unsigned char thumbnail[X1_SAVE_THUMBNAIL_SIZE];
    char folder[1024], file[1100];
    McRequestArguments request = {0};
    PartyDataPrefix *state = party();
    ZsvSlotInfo info;
    int create_result = -99, save_result = -99, load_result = -99, free_space = -99;
    unsigned int seed = 12345;

    snprintf(folder, sizeof(folder), "%s/test_x1_save_block_saves", folder_base);
    ZsvStore *store = zsv_store_open(folder, "x1", "SLUS-20469", MC_SAVE_SLOT_COUNT);

    CHECK(store != 0);
    if (!store)
        return;
    x1_saves_set_store(store);
    x1_xglMcInitial();
    for (int i = 0; i < 8; i++)
        frame();
    CHECK(port_status[0] == MC_STATUS_READY);

    /* A game in progress: a new game, a party, items, money, story flags, the other regions with data. */
    x1_PartyDataInit();
    x1_PartyDataInit2();
    x1_PartyFriendOn(5);
    x1_PartyOutFriendOn(5);
    x1_PartyTakeAgwsOn(18);
    x1_PartyLeaderSet(2);
    x1_dataItmBoxInc(3);
    x1_dataItmBoxInc(3);
    x1_dataAccBoxInc(255);
    x1_dataEvtBoxInc(1);
    x1_dataMoneyBoxInc(123456);
    x1_dataBltBoxInc(40);
    push_inventory();
    for (int i = 0; i < X1_SAVE_FLAGS_SIZE; i++) {
        seed = seed * 1103515245u + 12345u;
        x1_SaveData[X1_SAVE_FLAGS + i] = (unsigned char)(seed >> 16);
    }
    for (int i = 0; i < X1_SAVE_THUMBNAIL_SIZE; i++) {
        seed = seed * 1103515245u + 12345u;
        thumbnail[i] = (unsigned char)(seed >> 16);
    }
    memcpy(x1_SaveData + X1_SAVE_THUMBNAIL, thumbnail, sizeof(thumbnail));
    for (int i = 0; i < 3 * X1_SAVE_MINIGAME_SIZE; i++)
        x1_SaveData[X1_SAVE_MINIGAME_0 + i] = (unsigned char)(i * 3 + 1);
    for (int i = 0; i < X1_SAVE_UNIT_RECORD_COUNT * X1_SAVE_UNIT_RECORD_SIZE; i++)
        x1_SaveData[X1_SAVE_UNIT_RECORDS + i] = (unsigned char)(i ^ (i >> 8));
    for (int i = 0; i < X1_SAVE_CHARACTER_RECORD_COUNT * X1_SAVE_CHARACTER_RECORD_SIZE; i++)
        x1_SaveData[X1_SAVE_CHARACTER_RECORDS + i] = (unsigned char)(i * 5 + 2);
    {
        unsigned long long header[2] = {3, 0x0123456789ABCDEFull};
        unsigned long long tail[2] = {0xFEDCBA9876543210ull, 42};
        unsigned int word = 0xCAFEF00D;

        memcpy(x1_SaveData + X1_SAVE_VERSION, header, 16);
        memcpy(x1_SaveData + X1_SAVE_USER_LONGS, tail, 16);
        memcpy(x1_SaveData + X1_SAVE_USER_WORD, &word, 4);
    }
    memcpy(saved, x1_SaveData, sizeof(saved));
    CHECK_INT(block_u64(X1_SAVE_VERSION), 3);
    CHECK_INT(block_u64(X1_SAVE_MONEY), 1000 + 123456);

    /* The save screen's steps: create the folder of slot 4, write the block. */
    request.slot = 4;
    x1_xglMcRequest(0, MC_REQUEST_CREATE, &request, &create_result);
    wait_ready();
    CHECK_INT(create_result, 6);
    request.buffer = x1_SaveData;
    request.size = MC_SAVE_DATA_SIZE;
    x1_xglMcRequest(0, MC_REQUEST_SAVE, &request, &save_result);
    x1_xglMcRequest(0, MC_REQUEST_FREE_SPACE, 0, &free_space);
    wait_ready();
    CHECK_INT(save_result, 0);
    CHECK(zsv_slot_info(store, 4, &info) == Z_OK && info.state == ZSV_SLOT_VALID && info.size == MC_SAVE_DATA_SIZE);

    /* The block is cleared and the live state is wiped, as after the boot of a fresh process. */
    memset(x1_SaveData, 0, MC_SAVE_DATA_SIZE);
    clear_inventory();
    CHECK_INT(x1_PartyDataGet()->friend_mask, 0);
    request.slot = 4;
    request.buffer = x1_SaveData;
    request.size = MC_SAVE_DATA_SIZE;
    x1_xglMcRequest(0, MC_REQUEST_LOAD, &request, &load_result);
    wait_ready();
    CHECK_INT(load_result, 0);
    CHECK(memcmp(x1_SaveData, saved, MC_SAVE_DATA_SIZE) == 0);
    CHECK(memcmp(x1_SaveData + X1_SAVE_THUMBNAIL, thumbnail, sizeof(thumbnail)) == 0);

    /* The loaded block is the whole state: party and inventory read from it after the pop. */
    pop_inventory();
    state = party();
    CHECK_INT(state->friend_mask, 0x17);
    CHECK_INT(state->out_friend_mask, 0x10);
    CHECK_INT(state->take_agws_mask, 2);
    CHECK_INT(state->leader_battle_id, 2);
    CHECK_INT(state->radar_disp, 1);
    CHECK_INT(state->attack_slots[0].party_id, 3);
    CHECK_INT(x1_PartyFriendCheck(5), 1);
    CHECK_INT(x1_PartyTakeAgwsCheck(18), 1);
    CHECK_INT(x1_dataItmBoxChk(3), 2);
    CHECK_INT(x1_dataAccBoxChk(255), 1);
    CHECK_INT(x1_dataEvtBoxChk(1), 1);
    CHECK_INT(x1_dataBltBoxChk(40), 1);
    CHECK_INT(x1_dataWpnBoxChk(19), 1);
    CHECK_INT(x1_dataMoneyBoxChk(), 124456);
    printf("save and load of %d bytes: identical, %d checks so far\n", MC_SAVE_DATA_SIZE, checks);

    x1_saves_set_store(0);
    zsv_store_close(store);
    for (int i = 0; i < MC_SAVE_SLOT_COUNT; i++) {
        snprintf(file, sizeof(file), "%s/slot%03d.zsav", folder, i);
        remove(file);
        snprintf(file, sizeof(file), "%s/slot%03d.zsav.bak", folder, i);
        remove(file);
    }
    CHECK(remove_folder(folder) == 0);
}

static ZpkPack *pack;
static ZfsSystem *files;
static const char *scratch_folder = ".";

void x1_ControlEntry(void *argument) {
    (void)argument;
    test_layout();
    test_new_game();
    test_party();
    test_inventory();
    test_card(scratch_folder);
    zrt_coop_request_exit(0);
}

int main(int argc, char **argv) {
    FILE *probe = fopen(PACK_PATH, "rb");

    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    if (argc > 1)
        scratch_folder = argv[1];
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game range\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, PACK_PATH, 0, &pack) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    x1_files_set_system(files);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
