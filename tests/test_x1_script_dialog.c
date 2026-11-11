/* The ScriptExec file dialog and the light editor's save dialog of the script debug menu
 * (script.c, DB_scriptFileSelect and DB_lightSave), run as tasks of a test scheduler with the
 * pad record written by the test.
 *
 * The original never set the dialogs' browser pointer, so the first frame of ScriptExec wrote
 * through address 0. The dialogs now own a browser that lists the script folder of the
 * development host (host0:/home/xeno/script/). Without the folder the list is empty: Circle
 * chooses nothing and Cross closes. With a pack that holds the folder's .filelist and one .rc
 * file, Circle runs that file and closes. The light editor's save dialog opens on the same
 * browser and closes on Cross. The debug font's print is replaced by a recorder
 * (the test object first, multiple definitions allowed). No game data is needed. */
#include "shared.h"
#include "main/game_loop_state.h"
#include "main/rsrc.h"
#include "main/twsys_init.h"
#include "main/xgl_pad.h"
#include "main/xgl_studio.h"
#include "main/xgl_task.h"
#include "script.h"
#include "x1_files.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zrt.h"

#include <stdarg.h>
#include <stdlib.h>

#undef printf

extern XglPadRecord x1_PadData[2];
extern RsrcManager *x1_rcFile;
void x1_SCRIPT_debugMenu(ScriptMenuTask *task);
void x1_xglLightInit(StudioLight *light);

/* The items of the script debug menu (SCRIPT_debugMenu). */
enum { ITEM_SCRIPT_EXEC = 0, ITEM_LIGHT = 4 };

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

/* ---- The debug font's print, recorded ---- */

static char printed[64][128];
static int printed_count;

void x1_xglFontDebugPrintf(int x, int y, const char *format, ...) {
    va_list args;

    (void)x;
    (void)y;
    if (printed_count >= (int)(sizeof(printed) / sizeof(printed[0])))
        return;
    va_start(args, format);
    vsnprintf(printed[printed_count], sizeof(printed[0]), format, args);
    va_end(args);
    printed_count++;
}

static int printed_text(const char *text) {
    for (int i = 0; i < printed_count; i++)
        if (strstr(printed[i], text) != 0)
            return 1;
    return 0;
}

/* ---- The scheduler ---- */

static _Alignas(16) unsigned char task_pool[0x80 * 17 + 0x40];
static TMenu menu;

static int tasks_active(void) {
    int count = 0;

    for (XglTaskPrefix *task = x1_GameLoopState.scheduler->active_head; task != 0; task = task->next)
        count++;
    return count;
}

static int menu_task(XglTaskPrefix *task) {
    x1_SCRIPT_debugMenu((ScriptMenuTask *)task);
    return 0;
}

/* Queues the script debug menu with its menu already answered: the item `item` chosen. The
 * next frame creates the item's task, as the menu does after a choice. */
static void choose(int item) {
    ScriptMenuTask *task;

    memset(&menu, 0, sizeof(menu));
    menu.state = 0;
    menu.selectedItem = (signed char)item;
    task = (ScriptMenuTask *)x1_xglTaskEntryNext(x1_GameLoopState.scheduler, menu_task,
                                                 x1_GameLoopState.scheduler->active_tail);
    CHECK(task != 0);
    if (task == 0)
        return;
    task->state_flags = 1;
    task->window = &menu;
    task->owner = &x1_GameLoopState;
    x1_GameLoopState.flags |= 1;
}

/* One frame with the given buttons pressed (and repeated) on the first pad. */
static void frame(unsigned short pressed) {
    x1_PadData[0].pressed = pressed;
    x1_PadData[0].repeated = pressed;
    printed_count = 0;
    x1_xglTaskExecute(x1_GameLoopState.scheduler);
    x1_PadData[0].pressed = 0;
    x1_PadData[0].repeated = 0;
}

static void reset_scheduler(void) {
    x1_xglTaskInitial(task_pool, 16, 0);
    x1_GameLoopState.scheduler = (XglTaskScheduler *)task_pool;
}

/* ---- A pack with the developers' script folder ---- */

static const char rc_text[] = "nothing.call(1);\n";
static const char list_text[] = "test.rc\n";

static ZfsSystem *mount_folder_pack(const char *path) {
    static const uint8_t identity[16] = {1};
    ZpkWriter *writer = zpk_writer_create(path, ZPK_KIND_MAIN, identity, 1);
    ZfsSystem *files;

    if (writer == 0)
        return 0;
    if (zpk_writer_add(writer, "host0:\\home\\xeno\\script\\.filelist", list_text, strlen(list_text), 0, 0) != Z_OK ||
        zpk_writer_add(writer, "host0:\\home\\xeno\\script\\test.rc", rc_text, strlen(rc_text), 0, 0) != Z_OK) {
        zpk_writer_abort(writer);
        return 0;
    }
    if (zpk_writer_finish(writer) != Z_OK)
        return 0;
    files = zfs_create(1);
    if (files == 0 || zfs_mount_pack(files, path, 0, 0) != Z_OK)
        return 0;
    return files;
}

/* ---- The cases ---- */

/* ScriptExec with an empty list: the browser opens, shows its path line and no entry. Circle
 * chooses the empty name, which is neither .evt nor .rc, and the dialog closes. Then again
 * with Cross. */
static void script_exec_empty(void) {
    reset_scheduler();
    choose(ITEM_SCRIPT_EXEC);
    frame(0);
    CHECK(tasks_active() == 1);
    for (int i = 0; i < 3; i++)
        frame(0);
    CHECK(tasks_active() == 1);
    CHECK(printed_text("PATH:/"));
    CHECK(printed_count == 1);
    /* Up wraps the cursor to the parent row of an empty list, where Circle steps up and
     * stays. Down brings it back to row 0, where Circle chooses the empty name. */
    frame(PAD_UP);
    frame(PAD_CIRCLE);
    CHECK(tasks_active() == 1);
    frame(PAD_DOWN);
    frame(PAD_CIRCLE);
    CHECK(tasks_active() == 0);
    CHECK((x1_GameLoopState.flags & 1) == 0);

    choose(ITEM_SCRIPT_EXEC);
    frame(0);
    frame(0);
    CHECK(tasks_active() == 1);
    frame(PAD_CROSS);
    CHECK(tasks_active() == 0);
    CHECK((x1_GameLoopState.flags & 1) == 0);
    printf("ScriptExec, empty list: opened, listed nothing, closed on Circle and on Cross\n");
}

/* ScriptExec with one entry: the entry is listed, Circle loads test.rc into the .rc arena,
 * runs it and closes the dialog. */
static void script_exec_one_entry(void) {
    reset_scheduler();
    choose(ITEM_SCRIPT_EXEC);
    frame(0);
    frame(0);
    frame(0);
    CHECK(tasks_active() == 1);
    CHECK(printed_text("test.rc"));
    frame(PAD_CIRCLE);
    CHECK(tasks_active() == 0);
    CHECK(x1_rcFile != 0);
    CHECK(x1_rcFile != 0 && x1_RSRC_searchFile(x1_rcFile, "test.rc") != 0);
    CHECK(x1_rcFile != 0 && memcmp(x1_RSRC_searchFile(x1_rcFile, "test.rc"), rc_text, strlen(rc_text)) == 0);
    printf("ScriptExec, one entry: listed test.rc, ran it, closed\n");
}

/* The light editor's save dialog: Triangle opens it on the same browser, Circle on the empty
 * list chooses the empty name, whose .rc file is not there, so nothing runs and the dialog
 * stays. Cross closes the dialog, a second Cross the editor. */
static void light_save_empty(void) {
    StudioLight *light;

    /* The field's studio and its light, which the editor reads and changes. */
    x1_xglStudioChange(0);
    x1_xglStudioGetLight(&light);
    x1_xglLightInit(light);
    x1_xglStudioMainCameraInit();
    reset_scheduler();
    choose(ITEM_LIGHT);
    frame(0);
    frame(0);
    CHECK(tasks_active() == 1);
    frame(PAD_TRIANGLE);
    frame(0);
    CHECK(printed_text("PATH:/"));
    frame(PAD_CIRCLE);
    frame(0);
    CHECK(tasks_active() == 1);
    CHECK(printed_text("PATH:/"));
    frame(PAD_CROSS);
    frame(0);
    CHECK(tasks_active() == 1);
    CHECK(!printed_text("PATH:/"));
    frame(PAD_CROSS);
    CHECK(tasks_active() == 0);
    CHECK((x1_GameLoopState.flags & 1) == 0);
    printf("light editor, save dialog with an empty list: opened, chose nothing, closed\n");
}

int main(int argc, char **argv) {
    char pack_path[256];
    ZfsSystem *files;

    zlog_add_console_sink();
    zrt_float_mode_enter();

    /* No file system holds the developers' folder: an empty list. */
    files = zfs_create(1);
    CHECK(files != 0);
    x1_files_set_system(files);
    script_exec_empty();
    light_save_empty();
    zfs_destroy(files);

    snprintf(pack_path, sizeof(pack_path), "%s/test_x1_script_dialog.zpk", argc > 1 ? argv[1] : ".");
    files = mount_folder_pack(pack_path);
    CHECK(files != 0);
    if (files != 0) {
        x1_files_set_system(files);
        script_exec_one_entry();
        x1_files_set_system(0);
        zfs_destroy(files);
    }
    remove(pack_path);

    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
