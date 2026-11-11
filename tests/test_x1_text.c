/* The game text tables (games/x1/port/x1_text.c): the project data pack that the build writes,
 * the table format, a table that a folder mounted above the pack overrides entry by entry, the conversion
 * check, missing identifiers and table cells. Needs no game data.
 *
 *   test_x1_text <x1.project.zpk> <scratch folder> */
#include "x1_text.h"

#include "zohar/zfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static int failures;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
            failures++;                                                                                                \
        }                                                                                                              \
    } while (0)

/* Cells of this file, as the pass writes them for a table of the game. */
static const char *test_names[2] = {X1_TEXT_CELL(X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT),
                                    X1_TEXT_CELL(X1_TEXT_OV01_MENU_TEXT)};
static char test_short[6] = X1_TEXT_ARRAY(X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT);
static char test_pause[16] = X1_TEXT_ARRAY(X1_TEXT_MAIN_GAME_PAUSE_DISP_PAUSE_0);
/* An array that its text fills to the last byte, without a terminator, as the original has. */
static char test_exact[11] = X1_TEXT_ARRAY(X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT);
static const X1TextCell x1_text_cells[] = {
    X1_TEXT_POINTER_CELL(test_names[0], X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT),
    X1_TEXT_POINTER_CELL(test_names[1], X1_TEXT_OV01_MENU_TEXT),
    X1_TEXT_ARRAY_CELL(test_short, X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT),
    X1_TEXT_ARRAY_CELL(test_exact, X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT),
    X1_TEXT_ARRAY_CELL(test_pause, X1_TEXT_MAIN_GAME_PAUSE_DISP_PAUSE_0),
};
X1_TEXT_CELLS(x1_text_cells)

static void write_file(const char *path, const char *text) {
    FILE *f = fopen(path, "wb");
    if (!f) {
        fprintf(stderr, "cannot write %s\n", path);
        exit(1);
    }
    fputs(text, f);
    fclose(f);
}

int main(int argc, char **argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: test_x1_text <x1.project.zpk> <scratch folder>\n");
        return 2;
    }

    /* Before the tables are mounted, a pointer cell holds the empty string, never null. */
    CHECK(test_names[0] != 0 && test_names[0][0] == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV01_MENU_TEXT), "") == 0);
    int faults = x1_text_fault_count();
    CHECK(faults == 1);

    /* The project pack the build wrote: every identifier has its string. */
    ZfsSystem *fs = zfs_create(1);
    CHECK(zfs_mount_pack(fs, argv[1], -1, 0) == Z_OK);
    CHECK(x1_text_mount(fs, "en") == 0);
    CHECK(x1_text_fault_count() == faults + 1); /* test_short cannot hold "Speed Boost" */
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT), "Speed Boost") == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_SELF_INCREASE_SPEED50_FORMAT), "Self\nIncrease Speed 50%") == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV12_DISP_WPN_DAT_REST_NUM_PERCENT_FORMAT), "%d%%") == 0);
    /* Font control codes and the game's own encoding, byte for byte, also after a zero byte. */
    CHECK(strcmp(x1_text(X1_TEXT_MAIN_GAME_PAUSE_DISP_PAUSE_0), "\013\015\003\031\003PAUSE\031\002") == 0);
    const char *cards = x1_text(X1_TEXT_OV10_CARD_VIEW_PROC_FINISHED_OPENING_CARDS);
    CHECK(memcmp(cards, "\x19\x03\r\0Finished opening cards?\0", 29) == 0);
    /* The cells. */
    CHECK(test_names[0] == x1_text(X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT));
    CHECK(strcmp(test_names[1], "Menu") == 0);
    CHECK(strcmp(test_short, "Speed") == 0);
    CHECK(memcmp(test_exact, "Speed Boost", 11) == 0); /* exactly its size: whole, and no fault for it */
    CHECK(strcmp(test_pause, "\013\015\003\031\003PAUSE\031\002") == 0);
    /* An overlay load resets its data and fills its cells again. */
    test_names[1] = 0;
    memset(test_pause, 0x55, sizeof(test_pause));
    x1_text_fill_range(test_names, test_names + 2);
    x1_text_fill_range(test_pause, test_pause + sizeof(test_pause));
    CHECK(test_names[1] != 0 && strcmp(test_names[1], "Menu") == 0);
    CHECK(strcmp(test_pause, "\013\015\003\031\003PAUSE\031\002") == 0);
    /* An identifier out of range gives the empty string. */
    CHECK(strcmp(x1_text((X1TextId)(X1_TEXT_COUNT + 5)), "") == 0);

    /* A folder mounted above the pack overrides a table entry by entry. */
    char folder[1024], text_folder[1100], table[1200];
    snprintf(folder, sizeof(folder), "%s/text_override", argv[2]);
    snprintf(text_folder, sizeof(text_folder), "%s/text", folder);
    snprintf(table, sizeof(table), "%s/ov01.en.txt", text_folder);
    mkdir(argv[2], 0755);
    mkdir(folder, 0755);
    mkdir(text_folder, 0755);
    write_file(table, "# A replaced table.\n"
                      "\n"
                      "eth_name_speed_boost_text \"Fast \" \"Boost\\x21\"\r\n"
                      "menu_text \"Men\\303\\274 \\\"\\\\\\t\"\n"
                      "eth_name_self_increase_speed50_format \"Speed %d\"\n"
                      "this line is not an entry\n"
                      "an_entry_the_program_does_not_know \"x\"\n");
    CHECK(zfs_mount_folder(fs, folder, 1, ZFS_FOLDER_SLASHES) == Z_OK);
    faults = x1_text_fault_count();
    int missing = x1_text_mount(fs, "en");
    /* Two faults: the line that is no entry and the format whose conversions differ. */
    CHECK(x1_text_fault_count() == faults + 2 + 1); /* and test_short again */
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT), "Fast Boost!") == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV01_MENU_TEXT), "Men\303\274 \"\\\t") == 0);
    CHECK(strcmp(test_names[0], "Fast Boost!") == 0);
    CHECK(strcmp(test_short, "Fast ") == 0);
    /* The refused format and the entries the override lacks keep the strings of the pack. */
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_SELF_INCREASE_SPEED50_FORMAT), "Self\nIncrease Speed 50%") == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_KNUCKLE_TEXT), "Knuckle") == 0);
    CHECK(missing == 0);
    /* The other units still come from the pack. */
    CHECK(strcmp(x1_text(X1_TEXT_MAIN_GAME_PAUSE_DISP_PAUSE_0), "\013\015\003\031\003PAUSE\031\002") == 0);

    /* A second override above the first wins where both have an entry. A key repeated inside one
     * file is a fault, the same key in two files is not. */
    char folder2[1100], text_folder2[1200], table2[1300];
    snprintf(folder2, sizeof(folder2), "%s/text_override2", argv[2]);
    snprintf(text_folder2, sizeof(text_folder2), "%s/text", folder2);
    snprintf(table2, sizeof(table2), "%s/ov01.en.txt", text_folder2);
    mkdir(folder2, 0755);
    mkdir(text_folder2, 0755);
    write_file(table2, "menu_text \"Second\"\n"
                       "eth_name_knuckle_text \"Fist\"\n"
                       "eth_name_knuckle_text \"Fist again\"\n");
    CHECK(zfs_mount_folder(fs, folder2, 2, ZFS_FOLDER_SLASHES) == Z_OK);
    faults = x1_text_fault_count();
    CHECK(x1_text_mount(fs, "en") == 0);
    CHECK(x1_text_fault_count() == faults + 2 + 1 + 1); /* the first override's two, test_short, the repeat */
    CHECK(strcmp(x1_text(X1_TEXT_OV01_MENU_TEXT), "Second") == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_KNUCKLE_TEXT), "Fist again") == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_SPEED_BOOST_TEXT), "Fast Boost!") == 0);
    CHECK(strcmp(x1_text(X1_TEXT_OV01_ETH_NAME_FIRECRACKER_TEXT), "Firecracker") == 0);

    remove(table2);
    remove(text_folder2);
    remove(folder2);
    remove(table);
    remove(text_folder);
    remove(folder);
    zfs_destroy(fs);
    if (failures) {
        fprintf(stderr, "%d check(s) failed\n", failures);
        return 1;
    }
    fprintf(stdout, "text tables: %d identifiers, all checks passed\n", (int)X1_TEXT_COUNT);
    return 0;
}
