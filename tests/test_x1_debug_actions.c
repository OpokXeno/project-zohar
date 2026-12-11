/* The tester actions of the debug overlay (x1_debug_actions.h) on a New Game party, without a
 * window and without the field: requests are queued by their console text, run by the field
 * gate (x1_debug_gate) and checked by reading the game's records back.
 *
 * Checked:
 *   - a queued request waits for the gate: the per-frame safe point does not run it, the gate
 *     does, and the field is told to reach its gate only while something is queued
 *   - money: set up and down, through dataMoneyBoxInc and Dec
 *   - items: given and taken as the shop does, with the cap of 99, names from the game's
 *     tables, an id without a name refused
 *   - party: a member joins and leaves, the attack line takes a member, keeps no gap, refuses a
 *     member who has not joined, and a member of the line cannot leave
 *   - points with the game's cap, the play time read back without moving the clock
 *   - every interface string the tester files use has its English text and its Spanish one
 *   - the title's overlay is named the title screen, also under the game's flag of an open menu
 *     that the title's load screen sets, and the U.M.N. terminal while the main program marks
 *     the terminal's run (x1_overlay.h), with or without that flag. This part needs no pack
 * The English texts are read from app/lang/en.toml, so the result sentences are checked as
 * a person reads them. Exit code 77 when the user's pack is absent. */
#include "main/data.h"
#include "main/game.h"
#include "main/game_loop_state.h"
#include "main/menu_1.h"
#include "main/party.h"
#include "x1_debug_actions.h"
#include "x1_files.h"
#include "x1_overlay.h"
#include "x1_text.h"

#include "zohar/zdbg_content.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zstr.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "x1_test_data.h"

#undef printf

#ifndef SOURCE_DIR
#define SOURCE_DIR "."
#endif

struct PlCharacter *x1_dataPlChaGet(int cid);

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

/* The English texts, from the program's English language file, given to the string table as
 * the program gives them. Returns the number of tester keys among them. */
static int add_english_texts(const char *table) {
    const char *line = table;
    int count = 0;

    if (zstr_add_text(table, strlen(table), 0, 0) < 0)
        return 0;
    while ((line = strstr(line, "\n\"x1.debug.")) != 0) {
        count++;
        line++;
    }
    return count;
}

/* Every "x1.debug." key that a source file names has an English text and a Spanish line. */
static void check_keys(const char *source, const char *table, const char *spanish) {
    const char *p = source;

    while ((p = strstr(p, "\"x1.debug.")) != 0) {
        char key[128], pattern[160];
        size_t n = 0;

        p++;
        while (*p && *p != '"' && n + 1 < sizeof(key))
            key[n++] = *p++;
        key[n] = 0;
        snprintf(pattern, sizeof(pattern), "\n\"%s\" = ", key);
        if (!strstr(table, pattern)) {
            failures++;
            printf("FAIL: no English text for %s\n", key);
        }
        snprintf(pattern, sizeof(pattern), "\n\"%s\" = ", key);
        if (!strstr(spanish, pattern)) {
            failures++;
            printf("FAIL: no Spanish text for %s\n", key);
        }
        checks += 2;
    }
}

static int pack_exists(const char *path) {
    struct stat info;
    return stat(path, &info) == 0;
}

/* Queues one request as the command line does. */
static void request(const char *line) {
    char error[256] = "";
    int status = zdbg_action_submit(line, ZDBG_FROM_COMMAND_LINE, error, sizeof(error));
    if (status != Z_OK)
        printf("request '%s' refused: %s\n", line, error);
    CHECK(status == Z_OK);
}

/* Runs the gate and gives the status and sentence of the newest record. */
static int gate(char *result, size_t size) {
    ZdbgActionRecord record;
    int count;

    x1_debug_gate();
    count = zdbg_action_record_count();
    if (count == 0 || !zdbg_action_record(count - 1, &record)) {
        result[0] = 0;
        return Z_ERROR_NOT_FOUND;
    }
    snprintf(result, size, "%s", record.result);
    printf("  %s -> %s\n", record.line, record.result);
    return record.status;
}

static int run(const char *line, char *result, size_t size) {
    request(line);
    return gate(result, size);
}

int main(void) {
    ZfsSystem *files;
    PartyDataPrefix *party;
    MenuPlayerRecord *player;
    char result[256];
    char *table, *spanish, *actions, *tester;
    const char *name;
    unsigned int seconds;

    setvbuf(stdout, 0, _IOLBF, 0);
    zlog_add_console_sink();
    table = read_file(SOURCE_DIR "/app/lang/en.toml");
    spanish = read_file(SOURCE_DIR "/app/lang/es.toml");
    actions = read_file(SOURCE_DIR "/games/x1/port/x1_debug_actions.c");
    tester = read_file(SOURCE_DIR "/games/x1/port/x1_debug_tester.c");
    if (!table || !spanish || !actions || !tester) {
        printf("cannot read the sources below %s\n", SOURCE_DIR);
        return 1;
    }
    check_keys(actions, table, spanish);
    check_keys(tester, table, spanish);
    CHECK(add_english_texts(table) > 100);

    /* The title and the U.M.N. terminal share overlay 2, which is current at start. The title's
     * load screen sets the game's flag of an open menu (main/file.c) as the terminal does, so
     * only the main program's mark names the terminal, with or without the flag. */
    CHECK(x1_overlay_current() == 2);
    x1_debug_state_text(result, (int)sizeof(result), 0);
    CHECK(strcmp(result, "title screen") == 0);
    x1_GameLoopState.flags |= GAME_FLAG_UMN;
    x1_debug_state_text(result, (int)sizeof(result), 0);
    CHECK(strcmp(result, "title screen") == 0);
    x1_overlay_umn_set_running(1);
    x1_debug_state_text(result, (int)sizeof(result), 0);
    CHECK(strcmp(result, "U.M.N. terminal") == 0);
    /* The report's state line asks with detail, in the reader's language: English here. */
    x1_debug_state_text(result, (int)sizeof(result), 1);
    CHECK(strcmp(result, "U.M.N. terminal") == 0);
    x1_debug_where_text(result, (int)sizeof(result));
    CHECK(strcmp(result, "The game is at the U.M.N. terminal.") == 0);
    x1_GameLoopState.flags &= ~GAME_FLAG_UMN;
    x1_debug_state_text(result, (int)sizeof(result), 0);
    CHECK(strcmp(result, "U.M.N. terminal") == 0);
    x1_overlay_umn_set_running(0);
    x1_debug_where_text(result, (int)sizeof(result));
    CHECK(strcmp(result, "The game is at the title screen.") == 0);

    if (!pack_exists(X1_TEST_MAIN_PACK)) {
        printf("skipped: %s does not exist (%d checks, %d failures)\n", X1_TEST_MAIN_PACK, checks, failures);
        return failures ? 1 : X1_TEST_SKIP;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(1);
    if (!files || zfs_mount_pack(files, X1_TEST_MAIN_PACK, 0, 0) != 0 ||
        zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot mount the packs and the game text\n");
        return 1;
    }
    x1_files_set_system(files);
    x1_overlay_init();
    x1_overlay_load(1);
    zdbg_content_clear();
    x1_debug_actions_register();
    /* The party of the original's battle tests: Shion, chaos and KOS-MOS in the attack line. */
    x1_PartyDataInit2();
    party = x1_PartyDataGet();

    /* A request waits for the gate. */
    CHECK(!x1_debug_gate_pending());
    request("x1.money amount=777");
    CHECK(x1_debug_gate_pending());
    zdbg_actions_run_pending(ZDBG_AT_ANY_FRAME);
    CHECK(x1_dataMoneyBoxChk() == 0);
    CHECK(gate(result, sizeof(result)) == Z_OK);
    CHECK(x1_dataMoneyBoxChk() == 777);
    CHECK(strcmp(result, "The money went from 0 G to 777 G.") == 0);
    CHECK(!x1_debug_gate_pending());
    CHECK(run("x1.money 120", result, sizeof(result)) == Z_OK);
    CHECK(x1_dataMoneyBoxChk() == 120);

    /* Items, with the names of the game's tables: the ids of each category that have one. */
    {
        static const int categories[] = {ITEM_CATEGORY_ITEM, ITEM_CATEGORY_WEAPON, ITEM_CATEGORY_BULLET,
                                         ITEM_CATEGORY_ACCESSORY, ITEM_CATEGORY_EVENT};
        int c, id;
        for (c = 0; c < 5; c++) {
            int named = 0, first = 0, last = 0;
            for (id = 1; id <= x1_debug_item_last_id(categories[c]); id++) {
                if (!x1_debug_item_name(categories[c], id))
                    continue;
                named++;
                if (!first)
                    first = id;
                last = id;
            }
            printf("category %d: %d ids with a name, %d to %d (table of %d)\n", categories[c], named, first, last,
                   x1_debug_item_last_id(categories[c]));
            if (categories[c] != ITEM_CATEGORY_EVENT)
                CHECK(named > 0);
        }
    }
    name = x1_debug_item_name(ITEM_CATEGORY_ITEM, 12);
    CHECK(name != 0 && name[0] != 0);
    CHECK(x1_debug_item_name(ITEM_CATEGORY_WEAPON, 200) == 0);
    CHECK(run("x1.give_item category=item id=12 count=3", result, sizeof(result)) == Z_OK);
    CHECK(x1_dataBoxChk(ITEM_CATEGORY_ITEM, 12) == 3);
    CHECK(name && strstr(result, name) == result);
    CHECK(run("x1.give_item category=item id=12 count=-5", result, sizeof(result)) == Z_OK);
    CHECK(x1_dataBoxChk(ITEM_CATEGORY_ITEM, 12) == 0);
    CHECK(run("x1.give_item category=accessory id=3 count=99", result, sizeof(result)) == Z_OK);
    CHECK(run("x1.give_item category=accessory id=3 count=5", result, sizeof(result)) == Z_OK);
    CHECK(x1_dataBoxChk(ITEM_CATEGORY_ACCESSORY, 3) == 99);
    CHECK(run("x1.give_item category=weapon id=200 count=1", result, sizeof(result)) != Z_OK);
    CHECK(x1_dataBoxChk(ITEM_CATEGORY_WEAPON, 200) == 0);

    /* Party: members in and out, the attack line without gaps. */
    CHECK(x1_debug_member_name(7) != 0);
    CHECK(run("x1.party_member member=jr join=1", result, sizeof(result)) == Z_OK);
    CHECK(x1_PartyFriendCheck(7));
    CHECK(run("x1.party_attack slot=3 member=jr", result, sizeof(result)) == Z_OK);
    CHECK(party->attack_slots[2].party_id == 7);
    CHECK(run("x1.party_member member=kos_mos join=0", result, sizeof(result)) == Z_OK);
    CHECK(!x1_PartyFriendCheck(2));
    CHECK(run("x1.party_member member=jr join=0", result, sizeof(result)) != Z_OK);
    CHECK(x1_PartyFriendCheck(7));
    CHECK(run("x1.party_attack slot=1 member=keep", result, sizeof(result)) != Z_OK);
    CHECK(party->attack_slots[0].party_id == 3);
    CHECK(run("x1.party_attack slot=3 member=keep", result, sizeof(result)) == Z_OK);
    CHECK(party->attack_slots[2].party_id == 0);
    CHECK(run("x1.party_attack slot=3 member=kos_mos", result, sizeof(result)) != Z_OK);
    CHECK(party->attack_slots[2].party_id == 0);
    CHECK(run("x1.party_member member=nobody", result, sizeof(result)) != Z_OK);

    /* Points with the cap, refused out of range at once. */
    CHECK(run("x1.points character=chaos tech=500 ether=9999 skill=-1", result, sizeof(result)) == Z_OK);
    player = (MenuPlayerRecord *)(void *)x1_dataPlChaGet(1);
    CHECK(player->points == 500 && player->etherPoints == 9999 && player->skillPoints == 0);
    {
        char error[256];
        CHECK(zdbg_action_submit("x1.points character=chaos tech=10000", ZDBG_FROM_COMMAND_LINE, error,
                                 sizeof(error)) != Z_OK);
    }

    /* The play time, read back without the game's clock. */
    CHECK(run("x1.play_time hours=12 minutes=34 seconds=56", result, sizeof(result)) == Z_OK);
    seconds = x1_debug_play_seconds();
    CHECK(seconds >= 12 * 3600 + 34 * 60 + 56 && seconds <= 12 * 3600 + 35 * 60);
    CHECK(strcmp(result, "The play time is 12:34:56 now.") == 0);
    CHECK(run("x1.play_time hours=99 minutes=59 seconds=59", result, sizeof(result)) == Z_OK);
    CHECK(x1_debug_play_seconds() <= 99 * 3600 + 59 * 60 + 59);

    /* Minigame action: an unknown choice is refused at the gate. */
    CHECK(run("x1.minigame game=bogus", result, sizeof(result)) != Z_OK);

    CHECK(zdbg_session_changes() > 0);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
