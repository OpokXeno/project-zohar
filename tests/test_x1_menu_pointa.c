/* The menu's wait for its reads (main/window_tex_load.c) on the user's data: an asynchronous font
 * read of MenuFontLoad counts as a menu read, as the original's menuCallback made it count, so
 * MenuLoadSync does not report the reads queued behind the font as done while they have not
 * started.
 *
 * Exit code 77: the pack is missing. */
#include "shared.h"
#include "main/window_tex_load.h"
#include "main/xgl_cd.h"
#include "x1_files.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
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

    check_load_count();

    if (failures) {
        printf("%d checks failed\n", failures);
        return 1;
    }
    printf("all checks passed\n");
    return 0;
}
