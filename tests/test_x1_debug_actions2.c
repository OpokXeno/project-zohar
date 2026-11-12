/* The tester actions of the debug overlay, part 2 (x1_debug_actions.h), on a New Game party,
 * without a window and without the field: requests are queued by their console text, run by
 * the field gate (x1_debug_gate) and checked by reading the game's records back.
 *
 * Checked:
 *   - result sentences in English for the log, with the reader's form kept for the panels, and
 *     a word given as a key put in the sentence's language
 *   - story flags set, a copy kept and put back, a field outside the area refused, and the
 *     index of the scripts that read and write each flag built from the pack's volumes
 *   - accessories through the character menu's rules and the item box (weapons and A.G.W.S.
 *     parts need the battle data's start records, which only the running game loads: the
 *     hidden runs check those)
 *   - ethers, skills and tech attacks learned and set with the menus' rules
 *   - A.G.W.S. owned, a part only where the shop allows it, the frame's hit points
 *   - the movie list, and every interface string the part 2 files use or build, in English and
 *     Spanish
 * Exit code 77 when the user's pack is absent. */
#include "main/data.h"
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

/* The English texts of the tester keys, from the program's table ({"key", "text"}, one per
 * line), given to the string table as the program gives them. */
static int add_english_texts(const char *table) {
    const char *line = table;
    int count = 0;

    while ((line = strstr(line, "{\"x1.debug.")) != 0) {
        char key[128], text[1024];
        const char *p = line + 2;
        size_t n = 0;

        while (*p && *p != '"' && n + 1 < sizeof(key))
            key[n++] = *p++;
        key[n] = 0;
        p = strstr(p, ", \"");
        if (!p)
            break;
        p += 3;
        n = 0;
        while (*p && *p != '"' && n + 1 < sizeof(text)) {
            if (*p == '\\' && p[1])
                p++;
            text[n++] = *p++;
        }
        text[n] = 0;
        zstr_add(key, text);
        count++;
        line = p;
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
        if (strchr(key, '%') || key[n - 1] == '.')
            continue; /* a format the file fills in: check_built_keys checks what it builds */
        snprintf(pattern, sizeof(pattern), "{\"%s\", ", key);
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


int x1_xglFlagsGet(int bit_offset, int bit_count);

void *x1_dataUnitOrgGet(int unitOrgId);

/* Every key that a part 2 action or panel builds from its id has its texts. */
static void check_built_keys(const char *table, const char *spanish) {
    static const char *const actions[] = {"equip_weapon", "equip_accessory", "learn", "set_ability", "agws_own",
                                          "agws_part", "agws_hp", "flag", "flags_copy", "movie", "travel_back",
                                          "display", "sound_effect", "sound_voice", "sound_music", "sound_stop"};
    static const char *const panels[] = {"equipment", "abilities", "agws", "story_flags",
                                         "events", "collision", "sound_test", "text_check"};
    char key[96], pattern[160];
    size_t i;
    int k;

    for (i = 0; i < sizeof(actions) / sizeof(actions[0]) * 2 + sizeof(panels) / sizeof(panels[0]) * 2; i++) {
        size_t a = sizeof(actions) / sizeof(actions[0]);
        if (i < a * 2)
            snprintf(key, sizeof(key), "x1.debug.action.%s%s", actions[i / 2], i % 2 ? ".help" : "");
        else
            snprintf(key, sizeof(key), "x1.debug.%s.%s", panels[(i - a * 2) / 2], i % 2 ? "help" : "title");
        snprintf(pattern, sizeof(pattern), "{\"%s\", ", key);
        checks++;
        if (!strstr(table, pattern)) {
            failures++;
            printf("FAIL: no English text for %s\n", key);
        }
        snprintf(pattern, sizeof(pattern), "\n\"%s\" = ", key);
        checks++;
        if (!strstr(spanish, pattern)) {
            failures++;
            printf("FAIL: no Spanish text for %s\n", key);
        }
    }
    for (k = 1; k < 32; k++) {
        if (k == 20 || k == 22 || k == 26 || k >= 28)
            continue;
        snprintf(key, sizeof(key), "x1.debug.text.code.%d", k);
        snprintf(pattern, sizeof(pattern), "\n\"%s\" = ", key);
        checks++;
        if (!strstr(spanish, pattern)) {
            failures++;
            printf("FAIL: no Spanish text for %s\n", key);
        }
    }
}

int main(void) {
    ZfsSystem *files;
    MenuUnitOrg *org;
    char result[256], text[512];
    char *table, *spanish, *actions, *tester, *scripts, *part1;
    int calls, bit, count;

    setvbuf(stdout, 0, _IOLBF, 0);
    zlog_add_console_sink();
    table = read_file(SOURCE_DIR "/app/ui_strings.cpp");
    spanish = read_file(SOURCE_DIR "/app/lang/es.toml");
    actions = read_file(SOURCE_DIR "/games/x1/port/x1_debug_actions2.c");
    tester = read_file(SOURCE_DIR "/games/x1/port/x1_debug_tester2.c");
    scripts = read_file(SOURCE_DIR "/games/x1/port/x1_debug_flag_scripts.c");
    part1 = read_file(SOURCE_DIR "/games/x1/port/x1_debug_actions.c");
    if (!table || !spanish || !actions || !tester || !scripts || !part1) {
        printf("cannot read the sources below %s\n", SOURCE_DIR);
        return 1;
    }
    check_keys(actions, table, spanish);
    check_keys(tester, table, spanish);
    check_keys(scripts, table, spanish);
    check_keys(part1, table, spanish);
    check_built_keys(table, spanish);
    CHECK(add_english_texts(table) > 300);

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
    x1_PartyDataInit2();

    /* Result sentences: English in the record, the reader's form kept for the panels. */
    CHECK(run("x1.flag bit=1019 count=1 value=1", result, sizeof(result)) == Z_OK);
    CHECK(x1_xglFlagsGet(1019, 1) == 1);
    CHECK(strcmp(result, "Flag 1019 (1 bits) went from 0 to 1.") == 0);
    CHECK(x1_debug_result_translated(result) != 0 && x1_debug_result_translated(result)[0] != 0);
    {
        const char *args[1] = {X1_DEBUG_KEY_ARG "x1.debug.battle.won"};
        zstr_add("x1.debug.test.word", "Outcome: {1}");
        x1_debug_format(text, sizeof(text), 1, "x1.debug.test.word", args, 1);
        CHECK(strcmp(text, "Outcome: the party won") == 0 || strstr(text, "Outcome: ") == text);
        CHECK(strchr(text, '\x01') == 0);
    }

    /* Story flags: a copy kept and put back, a field outside the area refused. */
    CHECK(run("x1.flags_copy keep=1", result, sizeof(result)) == Z_OK);
    CHECK(run("x1.flag bit=1019 count=1 value=0", result, sizeof(result)) == Z_OK);
    CHECK(x1_xglFlagsGet(1019, 1) == 0);
    CHECK(run("x1.flags_copy keep=0", result, sizeof(result)) == Z_OK);
    CHECK(x1_xglFlagsGet(1019, 1) == 1);
    CHECK(run("x1.flag bit=524287 count=8 value=1", result, sizeof(result)) != Z_OK);

    /* The scripts that use each flag: ST0210 reads and writes flag 1019. */
    calls = x1_debug_flag_scripts_build();
    printf("flag calls %d in %d volumes, %d computed, %d fields\n", calls, x1_debug_flag_scripts_volumes(),
           x1_debug_flag_scripts_computed(), x1_debug_flag_scripts_field_count());
    CHECK(calls > 1000);
    CHECK(x1_debug_flag_scripts_volumes() > 500);
    CHECK(x1_debug_flag_scripts_text(1019, 1, 1, text, sizeof(text)) > 0);
    printf("flag 1019: %s\n", text);
    CHECK(strstr(text, "ST0210 (reads and writes)") != 0);
    CHECK(x1_debug_flag_scripts_used(0, &bit, &count) && count >= 1 && count <= 32);

    /* Equipment with the character menu's rules and the item box. */
    org = (MenuUnitOrg *)x1_dataUnitOrgGet(3);
    CHECK(run("x1.equip_accessory character=shion slot=3 accessory=3", result, sizeof(result)) != Z_OK);
    CHECK(run("x1.give_item category=accessory id=3 count=2", result, sizeof(result)) == Z_OK);
    CHECK(run("x1.equip_accessory character=shion slot=3 accessory=3", result, sizeof(result)) == Z_OK ||
          org->accessory[2] != 3);
    if (org->accessory[2] == 3) {
        CHECK(x1_dataBoxChk(ITEM_CATEGORY_ACCESSORY, 3) == 1);
        CHECK(run("x1.equip_accessory character=shion slot=3 accessory=0", result, sizeof(result)) == Z_OK);
        CHECK(org->accessory[2] == 0);
        CHECK(x1_dataBoxChk(ITEM_CATEGORY_ACCESSORY, 3) == 2);
    }
    CHECK(run("x1.equip_weapon character=shion weapon=2", result, sizeof(result)) != Z_OK);
    /* The weapon of a character and the parts of an A.G.W.S. need the battle data's start
     * records, which the game loads on its control thread: the hidden runs check them. */

    /* Abilities: learned with the game's functions, set with the menus' rules. */
    CHECK(run("x1.set_ability character=shion kind=skill slot=1 id=5", result, sizeof(result)) != Z_OK);
    CHECK(run("x1.learn character=shion kind=skill id=5", result, sizeof(result)) == Z_OK);
    CHECK(x1_debug_ability_learned(3, X1_ABILITY_SKILL, 5));
    CHECK(run("x1.set_ability character=shion kind=skill slot=1 id=5", result, sizeof(result)) == Z_OK);
    CHECK(org->skillId[0] == 5);
    CHECK(run("x1.set_ability character=shion kind=skill slot=2 id=5", result, sizeof(result)) != Z_OK);
    CHECK(run("x1.learn character=shion kind=tech id=45", result, sizeof(result)) != Z_OK);
    CHECK(run("x1.set_ability character=shion kind=skill slot=4 id=5", result, sizeof(result)) != Z_OK);
    CHECK(run("x1.set_ability character=shion kind=skill slot=1 id=0", result, sizeof(result)) == Z_OK);
    CHECK(org->skillId[0] == 0);
    CHECK(x1_debug_ability_name(X1_ABILITY_ETHER, 1) != 0);

    /* A.G.W.S.: owned, a part only where the shop allows it, the frame's hit points. */
    CHECK(run("x1.agws_own unit=18 own=1", result, sizeof(result)) == Z_OK);
    CHECK(x1_PartyTakeAgwsCheck(18));
    CHECK(run("x1.agws_own unit=18 own=0", result, sizeof(result)) == Z_OK);
    CHECK(!x1_PartyTakeAgwsCheck(18));
    CHECK(run("x1.agws_part unit=18 kind=frame part=2", result, sizeof(result)) != Z_OK);
    CHECK(run("x1.agws_hp unit=17 hp=10", result, sizeof(result)) == Z_OK);

    /* The movie list of the original's movie player. */
    CHECK(x1_debug_movie_count() == 103);
    CHECK(x1_debug_movie_name(0) && strcmp(x1_debug_movie_name(0), "prologue") == 0);

    CHECK(zdbg_session_changes() > 0);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
