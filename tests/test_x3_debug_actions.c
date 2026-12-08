/* The tester actions of Episode III's debug overlay (x3_debug_actions.h and x3_debug_tester.h), without a window and
 * without the game's data. The game's code is linked in as it is in the program, and the field is stood in for:
 * the program says a play session runs, and the field's conditions say the player is in control.
 *
 * Checked:
 *   - every action is declared, a request with fitting values is taken and one with a value out of range or a word
 *     that is not a choice is refused
 *   - an action that needs the field's gate waits while the field does not take requests, and runs once it does
 *   - the actions that touch plain records run at the gate and are read back through the game's own calls: the
 *     five kinds of flags, the scenario number, the copy of the flags kept and put back, the money, the items, the
 *     roster, the play time, the battle request, the debug text switch
 *   - a travel asks the game's place change for the place and the entry, and the way back returns to the place left
 *   - the places list reads the scene resource lists of the data, with their kind and their map or event
 *   - without the battle data every name call gives an empty text
 *   - every interface sentence the files name has its English and its Spanish text
 * The actions that read the battle data (the level, the experience and the HP against the maxima) and the screens
 * (save and load) need the game's data and a window: the hidden runs check those. */
#include "x3_debug_actions.h"
#include "x3_debug_data.h"
#include "x3_debug_panels.h"
#include "x3_debug_places.h"
#include "x3_debug_tester.h"
#include "x3_debug_tools.h"
#include "x3_files.h"
#include "x3_overlay.h"
#include "main/battle_shared.h"
#include "main/gameLoop.h"
#include "main/gameLoopRuntime.h"
#include "main/partyRoster.h"
#include "main/xgl_cd.h"

#include "zohar/zdbg.h"
#include "zohar/zdbg_content.h"
#include "zohar/zfs.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#undef printf

#ifndef SOURCE_DIR
#define SOURCE_DIR "."
#endif

/* The tests link the game with the first definition winning: these stand in for the program and the field. */
int x3_boot_in_game(void) {
    return 1;
}

/* The field's conditions (x3_autosave.c): in control unless a test says otherwise. */
static const char *sFieldWait;
const char *x3_autosave_wait_reason(void) {
    return sFieldWait;
}

/* The game's place change, recorded: the change itself replaces the game's steps, which no field runs here. */
static int sPlaceAsked = -1, sEntryAsked = -1, sPositionAsked;
void x3_placeChangeRequest(s16 place, s16 entry) {
    sPlaceAsked = place;
    sEntryAsked = (unsigned short)entry;
    sPositionAsked = 0;
}

void x3_placeChangeToPosition(s16 place, DoublewordVector4 *position) {
    (void)position;
    sPlaceAsked = place;
    sEntryAsked = 0xFFFF;
    sPositionAsked = 1;
}

/* The models of the party load with the field: counted. */
static int sPartyUpdates;
void x3_partyResourcesUpdate(void) {
    sPartyUpdates++;
}

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAIL line %d: %s\n", __LINE__, #condition);                                                        \
        }                                                                                                              \
    } while (0)

static char *read_file(const char *path) {
    FILE *file = fopen(path, "rb");
    char *data;
    long size;

    if (!file)
        return 0;
    fseek(file, 0, SEEK_END);
    size = ftell(file);
    fseek(file, 0, SEEK_SET);
    data = malloc((size_t)size + 1);
    if (data && fread(data, 1, (size_t)size, file) != (size_t)size) {
        free(data);
        data = 0;
    }
    if (data)
        data[size] = 0;
    fclose(file);
    return data;
}

static int submit(const char *line) {
    char error[256] = "";

    return zdbg_action_submit(line, ZDBG_FROM_COMMAND_LINE, error, sizeof(error));
}

/* Queues a request, runs the safe point and gives the newest record. Returns the record's status. */
static int run_at(ZdbgSafePoint point, const char *line, char *result, size_t size) {
    ZdbgActionRecord record;
    int count;

    if (submit(line) != Z_OK) {
        printf("request '%s' refused\n", line);
        failures++;
        return Z_ERROR_INVALID_ARGUMENT;
    }
    if (point == ZDBG_AT_GAME_GATE)
        x3_debug_gate();
    else
        zdbg_actions_run_pending(point);
    count = zdbg_action_record_count();
    if (count == 0 || !zdbg_action_record(count - 1, &record)) {
        result[0] = 0;
        return Z_ERROR_NOT_FOUND;
    }
    snprintf(result, size, "%s", record.result);
    return record.status;
}

static void gate_reset(void) {
    zdbg_actions_cancel_pending();
    sFieldWait = 0;
}

static void test_requests(void) {
    static const char *const good[] = {"x3.travel place=1010 entry=-1",
                                       "x3.travel_back",
                                       "x3.minigame",
                                       "x3.flag kind=bit index=1023 value=1",
                                       "x3.flag kind=byte index=31 value=255",
                                       "x3.flag kind=enemy2 index=2047 value=0",
                                       "x3.story value=100",
                                       "x3.flags_copy keep=0",
                                       "x3.money amount=99999999",
                                       "x3.item category=key id=59 count=99",
                                       "x3.recover",
                                       "x3.debug_text on=0",
                                       "x3.party_add id=16",
                                       "x3.party_remove id=1",
                                       "x3.leader id=13",
                                       "x3.level id=1 level=99",
                                       "x3.experience id=2 amount=99999",
                                       "x3.skill_points id=3 points=0",
                                       "x3.hp id=4 hp=-1 ep=10",
                                       "x3.play_time h=99 m=59 s=59",
                                       "x3.save",
                                       "x3.load",
                                       "x3.battle enemy1=186 enemy2=0 enemy3=0 game_over=0"};
    static const char *const bad[] = {
        "x3.travel place=10000",   "x3.travel entry=-2",          "x3.flag index=2048",
        "x3.flag value=256",       "x3.money amount=100000000",   "x3.item id=0",
        "x3.item count=100",       "x3.party_add id=0",           "x3.party_add id=18",
        "x3.level id=1 level=100", "x3.experience id=1 amount=0", "x3.skill_points id=1 points=100000",
        "x3.hp id=1 hp=-2",        "x3.play_time h=100",          "x3.play_time m=60",
        "x3.battle enemy1=17",     "x3.battle enemy1=187",        "x3.battle enemy2=-1"};
    size_t i;

    for (i = 0; i < sizeof(good) / sizeof(good[0]); i++) {
        if (submit(good[i]) != Z_OK)
            printf("refused: %s\n", good[i]);
        CHECK(submit(good[i]) == Z_OK);
        zdbg_actions_cancel_pending();
    }
    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        if (submit(bad[i]) == Z_OK)
            printf("accepted: %s\n", bad[i]);
        CHECK(submit(bad[i]) != Z_OK);
        zdbg_actions_cancel_pending();
    }
}

/* A word that is not one of the choices is refused when the action runs. */
static void test_bad_choices(void) {
    static const char *const bad[] = {"x3.flag kind=coin index=0 value=1", "x3.item category=food id=1 count=1"};
    char result[256];
    size_t i;

    for (i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
        gate_reset();
        CHECK(run_at(ZDBG_AT_GAME_GATE, bad[i], result, sizeof(result)) != Z_OK);
        CHECK(strstr(result, "choices") != 0);
    }
    gate_reset();
}

static void test_gate_waits(void) {
    char result[256];

    gate_reset();
    sFieldWait = "x3.autosave.wait.leaving";
    CHECK(x3_debug_gate_wait_reason() != 0 && strcmp(x3_debug_gate_wait_reason(), "x3.debug.wait.leaving") == 0);
    sFieldWait = "x3.autosave.wait.minigame";
    CHECK(x3_debug_gate_wait_reason() != 0 && strcmp(x3_debug_gate_wait_reason(), "x3.debug.wait.minigame") == 0);
    sFieldWait = "x3.autosave.wait.leaving";
    /* Without @ready a request that cannot run now is refused with the reason, with it the request waits. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.story value=7", result, sizeof(result)) != Z_OK);
    CHECK(strstr(result, "leaving") != 0);
    CHECK(submit("@ready x3.story value=7") == Z_OK);
    x3_debug_gate();
    CHECK(zdbg_actions_pending_count() == 1);
    sFieldWait = 0;
    x3_debug_gate();
    CHECK(zdbg_actions_pending_count() == 0);
    CHECK(x3_storyProgressGet() == 7);
    /* A request of the gate does not run between two frames. */
    CHECK(submit("@ready x3.story value=8") == Z_OK);
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    CHECK(zdbg_actions_pending_count() == 1);
    gate_reset();
}

static void test_flags(void) {
    char result[256];

    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flag kind=bit index=5 value=1", result, sizeof(result)) == Z_OK);
    CHECK(x3_bitmapTestBit(5) == 1 && x3_debug_flag_get(X3_DEBUG_FLAG_BIT, 5) == 1);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flag kind=byte index=3 value=200", result, sizeof(result)) == Z_OK);
    CHECK(x3_saveFlagByteGet(3) == 200);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flag kind=enemy2 index=2000 value=1", result, sizeof(result)) == Z_OK);
    CHECK(x3_saveWordTestBit(2000, 1) == 1 && x3_saveWordTestBit(2000, 0) == 0);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flag kind=treasure index=1000 value=1", result, sizeof(result)) == Z_OK);
    CHECK(x3_bitmapSecondTestBit(1000) == 1);
    /* The bit kinds take 0 or 1, and the areas of 1024 bits stop there. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flag kind=bit index=5 value=2", result, sizeof(result)) != Z_OK);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flag kind=bit index=1024 value=1", result, sizeof(result)) != Z_OK);
    CHECK(strstr(result, "1023") != 0);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flag kind=byte index=32 value=1", result, sizeof(result)) != Z_OK);

    /* The copy: kept, changed, put back. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flags_copy keep=0", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    x3_storyProgressSet(40);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flags_copy keep=1", result, sizeof(result)) == Z_OK);
    CHECK(x3_debug_flags_copy_kept());
    x3_bitmapSetBit(5, 0);
    x3_saveFlagByteSet(3, 1);
    x3_saveWordSetBit(2000, 1, 0);
    x3_bitmapSecondSetBit(1000, 0);
    x3_storyProgressSet(41);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.flags_copy keep=0", result, sizeof(result)) == Z_OK);
    CHECK(x3_bitmapTestBit(5) == 1 && x3_saveFlagByteGet(3) == 200 && x3_saveWordTestBit(2000, 1) == 1);
    CHECK(x3_bitmapSecondTestBit(1000) == 1 && x3_storyProgressGet() == 40);

    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.story value=123", result, sizeof(result)) == Z_OK);
    CHECK(x3_storyProgressGet() == 123 && strstr(result, "123") != 0);
    gate_reset();
}

static void test_money_and_items(void) {
    char result[256];

    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.money amount=123456", result, sizeof(result)) == Z_OK);
    CHECK(x3_itemCountGet(INVENTORY_KIND_MONEY, 0) == 123456);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.item category=weapon id=3 count=5", result, sizeof(result)) == Z_OK);
    CHECK(x3_itemCountGet(1, 3) == 5);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.item category=7 id=2 count=0", result, sizeof(result)) == Z_OK);
    CHECK(x3_itemCountGet(7, 2) == 0);
    gate_reset();
}

static void test_travel(void) {
    char result[256];
    int place, entry;

    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.travel_back", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    GAME_LOOP_BLOCK->placeNumber = 1010;
    GAME_LOOP_BLOCK->entryMarker = 4;
    GAME_LOOP_BLOCK->scaleObject = 0;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.travel place=1020 entry=2", result, sizeof(result)) == Z_OK);
    CHECK(sPlaceAsked == 1020 && sEntryAsked == 2);
    CHECK(x3_debug_travel_origin(&place, &entry) && place == 1010 && entry == 4);
    /* A travel claims the field's frame: the next request waits for the next frame. */
    CHECK(submit("x3.travel place=1030 entry=-1") == Z_OK && submit("@ready x3.story value=1") == Z_OK);
    x3_debug_gate();
    CHECK(sPlaceAsked == 1030 && sEntryAsked == 0xFFFF);
    CHECK(zdbg_actions_pending_count() == 1);
    x3_debug_gate();
    CHECK(zdbg_actions_pending_count() == 0);
    /* Without a player unit the way back takes the entry marker the place was entered by. */
    gate_reset();
    GAME_LOOP_BLOCK->placeNumber = 1020;
    GAME_LOOP_BLOCK->entryMarker = 2;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.travel place=1040 entry=1", result, sizeof(result)) == Z_OK);
    gate_reset();
    CHECK(x3_debug_travel_origin(&place, &entry) && place == 1020 && entry == 2);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.travel_back", result, sizeof(result)) == Z_OK);
    CHECK(sPlaceAsked == 1020 && sEntryAsked == 2 && !sPositionAsked);
    gate_reset();
}

static void test_minigame(void) {
    char result[256], text[512];
    int place, entry;

    gate_reset();
    CHECK(x3_debug_minigame_return() == 0);
    GAME_LOOP_BLOCK->placeNumber = 1010;
    GAME_LOOP_BLOCK->entryMarker = 4;
    GAME_LOOP_BLOCK->loopFlags = 0;
    GAME_LOOP_BLOCK->scaleObject = 0;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.minigame", result, sizeof(result)) == Z_OK);
    CHECK(sPlaceAsked == 5010 && sEntryAsked == 0xFFFF && !sPositionAsked);
    CHECK(x3_debug_travel_origin(&place, &entry) && place == 1010 && entry == 4);
    /* Returning from HaKox restores the saved place and entry marker once. */
    CHECK(x3_debug_minigame_return() == 1);
    CHECK(sPlaceAsked == 1010 && sEntryAsked == 4 && !sPositionAsked);
    CHECK(x3_debug_minigame_return() == 0);
    /* Under a soft-reset abort, x3_debug_minigame_return sets SLOT_CHANGE_PENDING without requesting a place change. */
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.minigame", result, sizeof(result)) == Z_OK);
    CHECK(sPlaceAsked == 5010);
    GAME_LOOP_BLOCK->loopFlags = LOOP_FLAG_ABORT;
    CHECK(x3_debug_minigame_return() == 1);
    CHECK((GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_SLOT_CHANGE_PENDING) != 0);
    CHECK(sPlaceAsked == 5010);
    GAME_LOOP_BLOCK->loopFlags = 0;
    /* While overlay 4 (HaKox) is loaded, game_time_runs and script_holds_place return 0 so detectors stay quiet. */
    x3_overlay_load(OVERLAY_MINIGAME);
    CHECK(x3_debug_detector_game_view()->game_time_runs() == 0);
    CHECK(x3_debug_detector_game_view()->script_holds_place() == 0);
    GAME_LOOP_BLOCK->placeNumber = 5010;
    x3_debug_state_text(text, sizeof(text), 0);
    CHECK(strstr(text, "minigame 5010") != 0);
    x3_debug_where_text(text, sizeof(text));
    CHECK(strstr(text, "minigame") != 0);
    x3_overlay_load(OVERLAY_BATTLE);
    CHECK(x3_debug_detector_game_view()->game_time_runs() == 1);
    gate_reset();
}

/* The places of the data: a folder with the scene resource lists of three places. */
static void test_places(void) {
    static const struct {
        int place;
        const char *text;
        const char *label;
    } kPlaces[] = {
        {1010, "\r\nmap\tD E3_UMD01\r\n\r\nene\tNULL\r\n$\r\n", "D E3_UMD01"},
        {6055, "\r\nmap\tB NULL\r\n\r\nene\tsol030\r\n$\r\n", "B sol030"},
        {7000, "\r\nmap\tR NULL\r\n\r\nevent\ts000100\r\n$\r\n", "R s000100"},
        {8175, "\r\nmap\t3 E3_ZCF16\r\n$\r\n", "E E3_ZCF16"},
    };
    char folder[] = "/tmp/zohar_x3_places_XXXXXX";
    char path[96], result[256];
    ZdbgChoice choices[16];
    ZfsSystem *fs;
    size_t i;
    int count;

    CHECK(mkdtemp(folder) != 0);
    snprintf(path, sizeof(path), "%s/cf", folder);
    CHECK(mkdir(path, 0700) == 0);
    for (i = 0; i < sizeof(kPlaces) / sizeof(kPlaces[0]); i++) {
        FILE *file;

        snprintf(path, sizeof(path), "%s/cf/%04d.t", folder, kPlaces[i].place);
        file = fopen(path, "wb");
        CHECK(file != 0);
        if (file) {
            fputs(kPlaces[i].text, file);
            fclose(file);
        }
    }
    fs = zfs_create(0);
    CHECK(fs != 0 && zfs_mount_folder(fs, folder, 0, ZFS_FOLDER_SLASHES) == Z_OK);
    x3_files_set_system(fs);
    CHECK(x3_debug_place_exists(1010) && x3_debug_place_exists(7000));
    CHECK(!x3_debug_place_exists(1020) && !x3_debug_place_exists(-1) && !x3_debug_place_exists(10000));
    count = x3_debug_place_choices(choices, 16);
    CHECK(count == 4);
    for (i = 0; (int)i < count && i < sizeof(kPlaces) / sizeof(kPlaces[0]); i++) {
        CHECK(choices[i].value == kPlaces[i].place);
        CHECK(choices[i].label != 0 && strcmp(choices[i].label, kPlaces[i].label) == 0);
        if (choices[i].label != 0 && strcmp(choices[i].label, kPlaces[i].label) != 0)
            printf("place %d: label '%s'\n", kPlaces[i].place, choices[i].label);
    }
    CHECK(strcmp(x3_debug_place_label(7000), "R s000100") == 0);
    gate_reset();
    sPlaceAsked = -1;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.travel place=1020 entry=-1", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    CHECK(strstr(result, "1020") != 0 && sPlaceAsked == -1);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.minigame", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.travel place=7000 entry=-1", result, sizeof(result)) == Z_OK);
    CHECK(sPlaceAsked == 7000);
    gate_reset();
    x3_files_set_system(0);
    zfs_destroy(fs);
    snprintf(path, sizeof(path), "rm -r %s", folder);
    CHECK(system(path) == 0);
}

static void test_party(void) {
    char result[256];
    const int updates = sPartyUpdates;

    gate_reset();
    x3_battleRosterPairReset();
    x3_battleCurrentRosterIndexSet(0);
    x3_battleRosterEntryIdAdd(1);
    x3_battleRosterCursorSet(0, 0);
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.party_add id=7", result, sizeof(result)) == Z_OK);
    CHECK(x3_battleRosterHasEntryId(7) && sPartyUpdates == updates + 1);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.leader id=7", result, sizeof(result)) == Z_OK);
    CHECK(x3_battleCurrentRosterCursorEntryIdGet() == 7);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.party_remove id=1", result, sizeof(result)) == Z_OK);
    CHECK(!x3_battleRosterHasEntryId(1));
    gate_reset();
    /* The leader of the shown roster, alone in it, stays. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.party_remove id=7", result, sizeof(result)) != Z_OK);
    CHECK(x3_battleRosterHasEntryId(7));
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.party_add id=11", result, sizeof(result)) != Z_OK);
    CHECK(!x3_debug_member_valid(11) && !x3_debug_member_valid(17) && x3_debug_member_valid(13));
    gate_reset();
    /* A guest joins and never leads: the game's cursor takes no entry from 8 on. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.party_add id=8", result, sizeof(result)) == Z_OK);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.leader id=8", result, sizeof(result)) == Z_ERROR_INVALID_ARGUMENT);
    CHECK(x3_battleCurrentRosterCursorEntryIdGet() == 7);
    gate_reset();
}

static void test_time_and_battle(void) {
    char result[256], shown[32];

    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.play_time h=1 m=2 s=3", result, sizeof(result)) == Z_OK);
    x3_debug_play_time_text(shown, sizeof(shown));
    /* The clock may turn a second between the two reads. */
    CHECK(strncmp(shown, "1:02:0", 6) == 0);
    gate_reset();
    GAME_LOOP_BLOCK->loopFlags = 0;
    /* A place without a battle map has no battle script: the request is refused. */
    GAME_LOOP_BLOCK->pendingHandle = 0;
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.battle enemy1=20", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    CHECK(!(GAME_LOOP_BLOCK->loopFlags & 0x10000));
    gate_reset();
    /* Formation 1 of a battle data file made here: enemies 20 and 21 of battle map 1. */
    {
        const int formations_at = 0x1000;
        const unsigned char formation[8] = {20, 21, 0, 0, 0, 0, 1, 0};

        memcpy(x3_battleDataSectionTable + 0x70, &formations_at, sizeof(formations_at));
        memcpy(x3_battleDataSectionTable + formations_at, formation, sizeof(formation));
    }
    GAME_LOOP_BLOCK->pendingHandle = 0x06010002;
    GAME_LOOP_BLOCK->activeHandle = 0x01010002;
    /* The formation is of another battle map than the place's: its enemies have no models there. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.battle enemy1=20 enemy2=21", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    CHECK(!(GAME_LOOP_BLOCK->loopFlags & 0x10000));
    gate_reset();
    GAME_LOOP_BLOCK->pendingHandle = 0x06010001;
    GAME_LOOP_BLOCK->activeHandle = 0x01010001;
    /* The request has to name every enemy of the formation. */
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.battle enemy1=20", result, sizeof(result)) == Z_ERROR_NOT_FOUND);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.battle enemy1=20 enemy2=21 enemy3=0 game_over=0", result, sizeof(result)) ==
          Z_OK);
    CHECK((GAME_LOOP_BLOCK->loopFlags & 0x10000) && (GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_BATTLE_GROUP));
    CHECK(GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_BATTLE_NO_GAME_OVER);
    CHECK(GAME_LOOP_BLOCK->effectMode == 2 && GAME_LOOP_BLOCK->param160 == 20 && GAME_LOOP_BLOCK->param164 == 21);
    gate_reset();
    CHECK(run_at(ZDBG_AT_GAME_GATE, "x3.battle enemy1=20 enemy2=5", result, sizeof(result)) != Z_OK);
    GAME_LOOP_BLOCK->loopFlags = 0;
    gate_reset();
}

static void test_debug_text(void) {
    char result[256];

    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x3.debug_text on=1", result, sizeof(result)) == Z_OK);
    CHECK(x3_debug_tools_enabled());
    CHECK(run_at(ZDBG_AT_ANY_FRAME, "x3.debug_text on=0", result, sizeof(result)) == Z_OK);
    CHECK(!x3_debug_tools_enabled());
}

/* Without the battle data every name call gives an empty text and none reads past a table. */
static void test_names(void) {
    char name[64] = "x";
    int category;

    CHECK(!x3_debug_data_ready());
    CHECK(x3_debug_member_name(1, name, sizeof(name))[0] == 0);
    strcpy(name, "x");
    CHECK(x3_debug_enemy_name(20, name, sizeof(name))[0] == 0);
    for (category = 0; category < X3_DEBUG_ITEM_CATEGORIES; category++) {
        strcpy(name, "x");
        CHECK(x3_debug_item_name(category, 1, name, sizeof(name))[0] == 0);
        CHECK(x3_debug_item_last(category) == 0);
    }
    strcpy(name, "x");
    CHECK(x3_debug_name(X3_DEBUG_NAMES_SKILL, 1, name, sizeof(name))[0] == 0);
    CHECK(x3_debug_member_name(1, name, 0) == name);
}

/* The where text and the state line, in English. */
static void test_where(void) {
    char text[512];

    GAME_LOOP_BLOCK->placeNumber = 1010;
    x3_debug_where_text(text, sizeof(text));
    CHECK(strstr(text, "1010") != 0);
    x3_debug_state_text(text, sizeof(text), 0);
    CHECK(strstr(text, "1010") != 0);
}

static void check_pattern(const char *english, const char *spanish, const char *key) {
    char pattern[160];

    snprintf(pattern, sizeof(pattern), "\n\"%s\" = ", key);
    if (!strstr(english, pattern))
        printf("no English text for %s\n", key);
    if (!strstr(spanish, pattern))
        printf("no Spanish text for %s\n", key);
    CHECK(strstr(english, pattern) != 0 && strstr(spanish, pattern) != 0);
}

/* Every "x3.debug." or "x3.watch." key that a source file names has its English text and its Spanish line. */
static void check_keys(const char *path, const char *english, const char *spanish) {
    static const char *const kPrefixes[] = {"\"x3.debug.", "\"x3.watch."};
    char *source = read_file(path);
    size_t k;

    CHECK(source != 0);
    for (k = 0; source && k < sizeof(kPrefixes) / sizeof(kPrefixes[0]); k++) {
        const char *p = source;

        while ((p = strstr(p, kPrefixes[k])) != 0) {
            char key[128];
            size_t n = 0;

            p++;
            while (*p && *p != '"' && n + 1 < sizeof(key))
                key[n++] = *p++;
            key[n] = 0;
            if (n == 0 || key[n - 1] == '.' || strchr(key, '%'))
                continue;
            check_pattern(english, spanish, key);
        }
    }
    free(source);
}

/* The keys the files build: the help of every action, the kinds of flags and the item categories. */
static void check_built_keys(const char *english, const char *spanish) {
    static const char *const actions[] = {
        "travel",     "travel_back",  "map",        "minigame",  "flag",         "story",      "flags_copy", "money",
        "item",       "recover",      "debug_text", "party_add", "party_remove", "leader",     "level",
        "experience", "skill_points", "hp",         "play_time", "save",         "load",       "battle"};
    static const char *const categories[] = {"consumable", "weapon", "armor", "accessory", "frame",
                                             "generator",  "cpu",    "disk",  "key"};
    char key[96];
    size_t i;
    int kind;

    for (i = 0; i < sizeof(actions) / sizeof(actions[0]); i++) {
        snprintf(key, sizeof(key), "x3.debug.action.%s", actions[i]);
        check_pattern(english, spanish, key);
        snprintf(key, sizeof(key), "x3.debug.action.%s.help", actions[i]);
        check_pattern(english, spanish, key);
    }
    for (kind = 0; kind < X3_DEBUG_FLAG_KINDS; kind++) {
        snprintf(key, sizeof(key), "x3.debug.flag.kind.%s", x3_debug_flag_kind_name(kind));
        check_pattern(english, spanish, key);
    }
    for (i = 0; i < sizeof(categories) / sizeof(categories[0]); i++) {
        snprintf(key, sizeof(key), "x3.debug.items.category.%s", categories[i]);
        check_pattern(english, spanish, key);
    }
}

int main(void) {
    char *english = read_file(SOURCE_DIR "/app/lang/en.toml");
    char *spanish = read_file(SOURCE_DIR "/app/lang/es.toml");

    CHECK(english != 0 && spanish != 0);
    if (!english || !spanish)
        return 1;
    zstr_add_text(english, strlen(english), 0, 0);
    zdbg_set_game_changes_allowed(true);
    zdbg_content_clear();
    x3_debug_actions_register();
    x3_debug_tester_register();
    gate_reset();
    test_requests();
    test_bad_choices();
    test_gate_waits();
    test_flags();
    test_money_and_items();
    test_travel();
    test_minigame();
    test_places();
    test_party();
    test_time_and_battle();
    test_debug_text();
    test_names();
    test_where();
    check_built_keys(english, spanish);
    check_keys(SOURCE_DIR "/games/x3/port/x3_debug_tools.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x3/port/x3_debug_actions.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x3/port/x3_debug_places.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x3/port/x3_debug_tester.c", english, spanish);
    check_keys(SOURCE_DIR "/games/x3/port/x3_debug_panels.c", english, spanish);
    free(english);
    free(spanish);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
