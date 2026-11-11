/* The formation cube's pointer tasks of the main menu (main/menu_top_command_check.c,
 * tskMenuTaiPointa) and the menu's wait for its reads (main/window_tex_load.c) on the user's
 * data.
 *
 * Checked:
 *   - the party word of each of the four tasks: the attack slot's party id for 0 to 2, and for
 *     3 the halfword behind the three slots, the first two level bytes of the first technique
 *     record of data\endou\tec\tecinit.bin, as on the console
 *   - the decision of each task for parties of one, two and three members with the technique
 *     records of a new game, and for every level the first two techniques can reach (0 to
 *     their level limits): the members' tasks draw, the empty slots' tasks remove themselves,
 *     and the fourth task never draws
 *   - the menu's load count: an asynchronous font read of MenuFontLoad counts as a menu read,
 *     as the original's menuCallback made it count, so MenuLoadSync does not report the reads
 *     queued behind the font as done while they have not started.
 *
 * Exit code 77: the pack is missing. */
#include "shared.h"
#include "main/party.h"
#include "main/menu_top_command_check.h"
#include "main/window_tex_load.h"
#include "main/xgl_cd.h"
#include "x1_files.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK

/* window_tex_load.c: an asynchronous read that counts in the menu's load count. */
void x1_MenuLoadFile(const char *name, void *buffer);

static int failures;

static int file_exists(const char *path) {
    struct stat info;

    return stat(path, &info) == 0;
}

static void check(int condition, const char *what) {
    if (!condition) {
        printf("FAIL: %s\n", what);
        failures++;
    }
}

static const char *outcome_name(MenuPointaOutcome outcome) {
    switch (outcome) {
    case MENU_POINTA_REMOVED: return "removed";
    case MENU_POINTA_IDLE: return "kept, not drawn";
    case MENU_POINTA_DRAWN: return "drawn";
    }
    return "?";
}

/* Reads the technique records of a new game, as PartyDataInit copies them. */
static int read_tech_records(ZfsSystem *files, TecInitEntry *records, int count) {
    ZfsFile *file = zfs_open(files, "data\\endou\\tec\\tecinit.bin");
    int64_t size;
    int result;

    if (!file)
        return -1;
    size = zfs_size(file);
    if (size < (int64_t)(count * sizeof(TecInitEntry))) {
        zfs_close(file);
        return -1;
    }
    result = zfs_read(file, 0, records, count * (int64_t)sizeof(TecInitEntry));
    zfs_close(file);
    return result;
}

static void check_parties(const TecInitEntry *records) {
    /* Members as the opening field has them and the third that joins later. */
    static const unsigned short member_ids[3] = {3, 2, 1};
    static const signed char positions[3] = {2, 1, 5};
    int members;

    for (members = 1; members <= 3; members++) {
        PartyDataPrefix party;
        int index;

        memset(&party, 0, sizeof(party));
        memcpy(party.tech_records, records, sizeof(party.tech_records));
        for (index = 0; index < members; index++) {
            party.attack_slots[index].party_id = member_ids[index];
            party.attack_slots[index].attack_position = positions[index];
        }
        printf("party of %d:", members);
        for (index = 0; index < 4; index++) {
            unsigned short word = x1_MenuPointaGuardWord(&party, index);
            MenuPointaOutcome outcome = x1_MenuPointaOutcome(&party, index);

            printf(" [%d] word %u %s;", index, word, outcome_name(outcome));
            if (index < members)
                check(word == member_ids[index] && outcome == MENU_POINTA_DRAWN, "a member's pointer is drawn");
            else if (index < 3)
                check(word == 0 && outcome == MENU_POINTA_REMOVED, "an empty slot's pointer task removes itself");
            else
                check(word == (unsigned short)(records[0].level[0] | records[0].level[1] << 8) &&
                          outcome != MENU_POINTA_DRAWN,
                      "the fourth pointer reads the first technique levels and draws nothing");
        }
        printf("\n");
    }
}

/* Every level pair the first two techniques of the first record can hold during play. */
static void check_levels(const TecInitEntry *records) {
    PartyDataPrefix party;
    int level0, level1;
    int kept = 0, removed = 0;

    memset(&party, 0, sizeof(party));
    memcpy(party.tech_records, records, sizeof(party.tech_records));
    party.attack_slots[0].party_id = 3;
    party.attack_slots[0].attack_position = 2;
    for (level0 = 0; level0 <= records[0].levelLimit[0]; level0++) {
        for (level1 = 0; level1 <= records[0].levelLimit[1]; level1++) {
            MenuPointaOutcome outcome;

            party.tech_records[0].level[0] = (unsigned char)level0;
            party.tech_records[0].level[1] = (unsigned char)level1;
            outcome = x1_MenuPointaOutcome(&party, 3);
            check(outcome != MENU_POINTA_DRAWN, "the fourth pointer never draws");
            if (outcome == MENU_POINTA_REMOVED)
                removed++;
            else
                kept++;
        }
    }
    printf("fourth task over levels 0..%u x 0..%u: %d kept without a draw, %d removed\n", records[0].levelLimit[0],
           records[0].levelLimit[1], kept, removed);
}

/* The asynchronous font read counts in the menu's load count, and so do the reads queued
 * behind it before they start. */
static void check_load_count(void) {
    static unsigned char buffer[0x10000];

    x1_MenuLoadInit();
    x1_MenuFontLoad(1, 1);
    check(x1_xglCdSync() != 0, "the font read is active");
    check(x1_MenuLoadSync() == 1, "the font read counts as a menu read");
    x1_MenuLoadFile("data\\endou\\poly\\tai01.lex", buffer);
    check(x1_MenuLoadSync() == 1, "the menu waits while a formation file is queued behind the font");
    printf("load count with the font read active and a formation file queued: %d\n", x1_MenuLoadSync());
    x1_MenuLoadCancel();
    check(x1_MenuLoadSync() == 0 && x1_xglCdSync() == 0, "the cancel ends the reads");
}

int main(void) {
    ZfsSystem *files;
    TecInitEntry records[8];

    zrt_float_mode_enter();
    zlog_add_console_sink();
    setvbuf(stdout, 0, _IONBF, 0);
    if (!file_exists(MAIN_PACK)) {
        printf("skipped: %s does not exist\n", MAIN_PACK);
        return X1_TEST_SKIP;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0) {
        printf("cannot mount %s\n", MAIN_PACK);
        return 1;
    }
    if (file_exists(RENDER_PACK))
        zfs_mount_pack(files, RENDER_PACK, 0, 0);
    x1_files_set_system(files);
    if (read_tech_records(files, records, 8) != 0) {
        printf("cannot read the technique records\n");
        return 1;
    }
    printf("first technique record: levels %u %u, limits %u %u\n", records[0].level[0], records[0].level[1],
           records[0].levelLimit[0], records[0].levelLimit[1]);

    check_parties(records);
    check_levels(records);
    check_load_count();

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all checks passed\n");
    return 0;
}
