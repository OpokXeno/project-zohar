/* The overlay round trip on the user's converted data, on the
 * game's own threads with the real render step, sound driver and file service thread.
 *
 * A session starts in the field cf0210 (--game-arg scene=cf0210). Once the field is free (no
 * window open, the player controllable), the test enters an overlay the way the game does
 * and leaves it the way a player would, then lets the field run again, and repeats:
 *
 *   ov02  the U.M.N. terminal: the main menu opened by the field (the program's terminal
 *         entry, x1_boot.h, which opens the menu on its U.M.N. level), UmnInterface loads
 *         overlay 2 and runs UmnMain. Cross on the idle top window leaves it, the menu closes
 *   ov02  the mail screen: Runtime.mailExec(0) (UmnMailMain, UmnMain2 on a block of its own),
 *         called during a field frame as a script calls it. Cross leaves the mail folder
 *   ov12  the A.G.W.S. battle: Runtime.minigameExec(12), called on the game thread during a
 *         field frame, as a script calls it. Down to Exit on the title, Circle
 *   ov10  the card game: Runtime.minigameExec(13). Up to Exit on the menu (the cursor
 *         wraps from the first entry to the last), Circle
 *   ov11  the casino: Runtime.minigameExec(14). Down to Exit on the menu, Circle
 *   ov12, ov10, ov11 again through the main menu's item screen, as a passport does: the
 *         field opens the menu with Triangle, Circle on Items, R1 to the event items, the
 *         passport, Circle (MainMenu runs the minigame after its teardown)
 *
 * After each round, when the field has run for a while, the test measures and compares with
 * the measure before the first round and with the one after the first round:
 *   - the overlay's writable data at its entry equals the data its load left (x1_overlay.h)
 *   - the terminal's mark (x1_overlay.h) is set at the terminal's two entries, not at the
 *     minigames' entries, and is off again once the field runs
 *   - the field: the actors in use with their positions and motions, the map units, the
 *     studio camera's view, the save block, the script machine's threads, the resource
 *     table's slots and its free size
 *   - memory: blocks and bytes of the game memory range by scope, and the host heap
 *   - the twin registries: model and texture twins of the model library (x1_nml.c), the
 *     shooting game's containers (x1_xrg_models.c) and picture sets (x1_bxx_pictures.c)
 *   - sound: the voices that sound once the field has run again
 *   - faults: assertion reports, script faults and errors in the log
 * Leaks are printed per round with their numbers.
 *
 * Arguments: [work folder] [rounds per overlay and path, 100 by default] [list of overlays,
 * for example "2,12,10,11"]. Pictures of the field before and after are written to
 * PICTURE_FOLDER. Exit code 77: the packs or a graphics device are missing. */
#include "shared.h"
#include "main/control_entry.h"
#include "main/exm_2.h"
#include "main/game.h"
#include "menu_agws_para_set.h"
#include "main/game_loop_state.h"
#include "main/res_get_path.h"
#include "main/save_block.h"
#include "main/xgl_cd.h"
#include "main/xgl_mc.h"
#include "main/xgl_studio.h"
#include "main/xgl_thread.h"
#include "ov02/title_hdd_install.h"
#include "x1_boot.h"
#include "x1_bxx_pictures.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "x1_overlay.h"
#include "x1_picture.h"
#include "x1_saves.h"
#include "x1_script_mem.h"
#include "x1_sound_hw.h"
#include "x1_text.h"
#include "x1_xrg_models.h"
#include "zohar/za.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <malloc.h>
#include <stdlib.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#define PICTURE_FOLDER X1_TEST_OUTPUT("roundtrip-check")

/* The buttons of a gamepad by position, as the platform layer numbers them. */
enum {
    BUTTON_CROSS = 0,
    BUTTON_CIRCLE = 1,
    BUTTON_TRIANGLE = 3,
    BUTTON_R1 = 10,
    BUTTON_UP = 11,
    BUTTON_DOWN = 12,
    BUTTON_RIGHT = 14,
};
#define GAMEPAD_ID 9
#define BUTTON_KINDS 16

/* Rounds the field runs after a return before it is measured. */
#define SETTLE_ROUNDS 90
/* Rounds an overlay may take before the exit sequence is given up. */
#define INSIDE_LIMIT 3000

/* The game's own declarations, from files whose headers clash with each other. */
extern MapUnitRecord x1_MapUnit[MAP_UNIT_COUNT];
extern Actor x1_actor[ACTOR_COUNT];
extern GameResourceEntry x1_GameResource[GAME_RESOURCE_COUNT];
extern void *x1_jthreadTop;
extern JThread *x1_stageVM;
int x1_WIN_checkActiveWindow(void);
void x1_Java_xeno_util_Runtime_minigameExec__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_Java_xeno_util_Runtime_mailExec__I(JThread *thread, VMSlot *arguments, VMSlot *result);
void x1_dataEvtBoxInc(int item);
int x1_dataEvtBoxChk(int item);
int x1_bxx_pictures_open_count(void);

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];

static int log_errors, log_warnings;
static char last_error[256];
static void count_log(void *user, int channel, int level, const char *text) {
    (void)user;
    (void)channel;
    if (level >= ZLOG_ERROR) {
        log_errors++;
        snprintf(last_error, sizeof(last_error), "%s: %s", zlog_channel_name(channel), text);
    } else if (level == ZLOG_WARN) {
        log_warnings++;
    }
}

static unsigned long asserts;
static bool count_assert(void *user, int kind, const char *file, int line, const char *text) {
    (void)user;
    (void)kind;
    asserts++;
    fprintf(stderr, "assertion report %s:%d: %s\n", file, line, text);
    return true;
}

static void write_picture(const char *name) {
    static unsigned char rgb[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 3];
    char path[256];
    int i;

    if (zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) != 0)
        return;
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++)
        memcpy(&rgb[i * 3], &pixels[i * 4], 3);
    x1_test_make_output(PICTURE_FOLDER);
    snprintf(path, sizeof(path), PICTURE_FOLDER "/%s.png", name);
    if (stbi_write_png(path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 3, rgb, ZR_GAME_WIDTH * 3))
        printf("picture: %s\n", path);
}

/* The field's picture before the first round, and the share of pixels that differ from it. */
static unsigned char field_pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
static int field_pixels_valid;

static void keep_field_picture(void) {
    field_pixels_valid = zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, field_pixels) == 0;
}

static double field_picture_difference(void) {
    int i, c, differ = 0;

    if (!field_pixels_valid || zr_target_read(context, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels) != 0)
        return -1.0;
    for (i = 0; i < ZR_GAME_WIDTH * ZR_GAME_HEIGHT; i++) {
        for (c = 0; c < 3; c++) {
            int d = (int)pixels[i * 4 + c] - (int)field_pixels[i * 4 + c];

            if (d > 24 || d < -24) {
                differ++;
                break;
            }
        }
    }
    return 100.0 * differ / (ZR_GAME_WIDTH * ZR_GAME_HEIGHT);
}

/* ---- Pad ---- */
static void button(int which, int down) {
    ZpEvent e;
    memset(&e, 0, sizeof(e));
    e.type = ZP_EVENT_GAMEPAD_BUTTON;
    e.a = GAMEPAD_ID;
    e.b = which;
    e.c = down;
    zi_handle_event(&e);
}

static int release_round[BUTTON_KINDS];
static int rounds;

static void press(int which) {
    button(which, 1);
    release_round[which] = rounds + 2;
}

static void release_due(void) {
    int which;

    for (which = 0; which < BUTTON_KINDS; which++) {
        if (release_round[which] != 0 && rounds >= release_round[which]) {
            button(which, 0);
            release_round[which] = 0;
        }
    }
}

/* ---- Measures ---- */
#define SCOPE_MAX 64
typedef struct Measure {
    int valid;
    /* field */
    short actor_in_use[ACTOR_COUNT];
    Vector4 actor_position[ACTOR_COUNT];
    unsigned short actor_motion[ACTOR_COUNT];
    short unit_serial[MAP_UNIT_COUNT];
    unsigned int unit_flags[MAP_UNIT_COUNT];
    Matrix4 view;
    unsigned char save[MC_SAVE_DATA_SIZE];
    int threads, threads_done;
    GameResourceEntry resources[GAME_RESOURCE_COUNT];
    int resource_slots;
    int resource_free;
    unsigned int kind;
    /* memory */
    ZmemInfo range;
    int scope_count;
    ZmemScopeInfo scopes[SCOPE_MAX];
    size_t heap_bytes;
    size_t script_heap_mark;
    /* twins */
    int nml_twins, xrg_entries, bxx_sets, picture_sets;
    char twin_paths[256][48];
    /* sound */
    int voices_active;
    uint64_t voice_mask;
    /* faults */
    unsigned long asserts;
    unsigned int script_faults;
    int log_errors;
    int text_faults;
} Measure;

static void measure(Measure *m) {
    JThread *thread;
    ZaBank *bank = x1_sound_hw_bank();
    StudioCamera *camera = x1_xglStudioGetCamera2(0);
    struct mallinfo2 heap = mallinfo2();
    int i;

    memset(m, 0, sizeof(*m));
    m->valid = 1;
    for (i = 0; i < ACTOR_COUNT; i++) {
        m->actor_in_use[i] = x1_actor[i].inUseId;
        if (x1_actor[i].inUseId != 0) {
            m->actor_position[i] = x1_actor[i].position;
            m->actor_motion[i] = x1_actor[i].animation.slot.currentDataId;
        }
    }
    for (i = 0; i < MAP_UNIT_COUNT; i++) {
        m->unit_serial[i] = x1_MapUnit[i].serial;
        m->unit_flags[i] = x1_MapUnit[i].flags;
    }
    if (camera)
        memcpy(m->view, camera->viewMatrix, sizeof(Matrix4));
    memcpy(m->save, x1_SaveData, MC_SAVE_DATA_SIZE);
    for (thread = x1_jthreadTop; thread; thread = thread->next) {
        m->threads++;
        if (thread->flags & JTHREAD_FLAG_DONE)
            m->threads_done++;
    }
    memcpy(m->resources, x1_GameResource, sizeof(m->resources));
    for (i = 0; i < GAME_RESOURCE_COUNT; i++) {
        if (x1_GameResource[i].state != GAME_RESOURCE_FREE)
            m->resource_slots++;
        else if (m->resource_free == 0)
            m->resource_free = x1_GameResource[i].size;
    }
    m->kind = x1_GameLoopState.kind;
    zmem_info(&m->range);
    m->scope_count = zmem_scope_list(m->scopes, SCOPE_MAX);
    m->heap_bytes = heap.uordblks + heap.hblkhd;
    m->script_heap_mark = zmem_linear_mark(x1_script_heap());
    m->nml_twins = x1_nml_twin_file_count();
    for (i = 0; i < m->nml_twins && i < 256; i++) {
        const char *path = x1_nml_twin_file_path(i, 0);
        size_t length = strlen(path);

        /* the end of the path names the file */
        snprintf(m->twin_paths[i], sizeof(m->twin_paths[i]), "%s", length > 47 ? path + length - 47 : path);
    }
    m->xrg_entries = x1_xrg_models_entry_count();
    m->bxx_sets = x1_bxx_pictures_open_count();
    m->picture_sets = x1_picture_set_count();
    if (bank) {
        for (i = 0; i < za_bank_voice_count(bank) && i < 64; i++) {
            ZaVoiceInfo info;

            za_voice_info(bank, i, &info);
            if (info.active && info.phase != ZA_PHASE_OFF) {
                m->voices_active++;
                m->voice_mask |= 1ull << i;
            }
        }
    }
    m->asserts = asserts;
    m->script_faults = x1_script_fault_count();
    m->log_errors = log_errors;
    m->text_faults = x1_text_fault_count();
}

/* Prints what differs between two measures. Returns the number of leaks and differences
 * that count as failures. */
static int compare(const char *label, const Measure *before, const Measure *after, int print_field) {
    int problems = 0;
    int i, j;

    /* The field. */
    {
        int actors = 0, moved = 0, motions = 0, units = 0, save = 0, first_save = -1, last_save = -1;

        for (i = 0; i < ACTOR_COUNT; i++) {
            if (before->actor_in_use[i] != after->actor_in_use[i])
                actors++;
            else if (before->actor_in_use[i] != 0) {
                const Vector4 *a = &before->actor_position[i], *b = &after->actor_position[i];
                float dx = a->x - b->x, dy = a->y - b->y, dz = a->z - b->z;

                if (dx * dx + dy * dy + dz * dz > 1.0f)
                    moved++;
                if (before->actor_motion[i] != after->actor_motion[i])
                    motions++;
            }
        }
        for (i = 0; i < MAP_UNIT_COUNT; i++)
            if (before->unit_serial[i] != after->unit_serial[i])
                units++;
        for (i = 0; i < MC_SAVE_DATA_SIZE; i++) {
            /* The play time runs. */
            if (i >= X1_SAVE_PLAY_TIME && i < X1_SAVE_PLAY_TIME + 8)
                continue;
            if (before->save[i] != after->save[i]) {
                save++;
                if (first_save < 0)
                    first_save = i;
                last_save = i;
            }
        }
        if (actors || units || after->kind != before->kind) {
            printf("  %s: field differs: %d actors in use changed, %d map units changed, mode %u -> %u\n", label,
                   actors, units, before->kind, after->kind);
            problems++;
        }
        if (print_field && (moved || motions || save))
            printf("  %s: field: %d actors moved, %d motions changed, %d save bytes changed (0x%x..0x%x)\n", label,
                   moved, motions, save, first_save, last_save);
        if (print_field && memcmp(&before->view, &after->view, sizeof(Matrix4)) != 0)
            printf("  %s: field: the camera's view changed\n", label);
    }
    /* The script machine. */
    if (after->threads != before->threads || after->script_heap_mark != before->script_heap_mark) {
        printf("  %s: script machine: %d -> %d threads (%d -> %d done), heap %zu -> %zu bytes\n", label,
               before->threads, after->threads, before->threads_done, after->threads_done,
               before->script_heap_mark, after->script_heap_mark);
        problems++;
    }
    /* The resource table. */
    {
        int changed = 0;

        for (i = 0; i < GAME_RESOURCE_COUNT; i++) {
            const GameResourceEntry *a = &before->resources[i], *b = &after->resources[i];

            if (a->state != b->state || a->size != b->size || (a->state != 9 && a->handle != b->handle))
                changed++;
        }
        if (changed || before->resource_slots != after->resource_slots || before->resource_free != after->resource_free) {
            printf("  %s: resource table: %d slots changed, %d -> %d slots in use, free %d -> %d\n", label, changed,
                   before->resource_slots, after->resource_slots, before->resource_free, after->resource_free);
            problems++;
        }
    }
    /* Memory. */
    if (after->range.live_blocks != before->range.live_blocks || after->range.live_bytes != before->range.live_bytes) {
        printf("  %s: game memory: %u -> %u blocks, %zu -> %zu bytes (%+lld)\n", label, before->range.live_blocks,
               after->range.live_blocks, before->range.live_bytes, after->range.live_bytes,
               (long long)after->range.live_bytes - (long long)before->range.live_bytes);
        problems++;
        for (i = 0; i < after->scope_count && i < SCOPE_MAX; i++) {
            const ZmemScopeInfo *s = &after->scopes[i];
            const ZmemScopeInfo *t = 0;

            for (j = 0; j < before->scope_count && j < SCOPE_MAX; j++)
                if (before->scopes[j].name && s->name && strcmp(before->scopes[j].name, s->name) == 0)
                    t = &before->scopes[j];
            if (!t)
                printf("    new scope %s: %u blocks, %zu bytes\n", s->name, s->live_blocks, s->live_bytes);
            else if (t->live_blocks != s->live_blocks || t->live_bytes != s->live_bytes)
                printf("    scope %s: %u -> %u blocks, %zu -> %zu bytes\n", s->name, t->live_blocks, s->live_blocks,
                       t->live_bytes, s->live_bytes);
        }
        for (j = 0; j < before->scope_count && j < SCOPE_MAX; j++) {
            int found = 0;

            for (i = 0; i < after->scope_count && i < SCOPE_MAX; i++)
                if (before->scopes[j].name && after->scopes[i].name &&
                    strcmp(before->scopes[j].name, after->scopes[i].name) == 0)
                    found = 1;
            if (!found)
                printf("    scope %s closed\n", before->scopes[j].name);
        }
    }
    if (after->heap_bytes > before->heap_bytes + 256 * 1024)
        printf("  %s: host heap: %zu -> %zu bytes (%+lld)\n", label, before->heap_bytes, after->heap_bytes,
               (long long)after->heap_bytes - (long long)before->heap_bytes);
    /* Twins. */
    if (after->nml_twins != before->nml_twins || after->xrg_entries != before->xrg_entries ||
        after->bxx_sets != before->bxx_sets || after->picture_sets != before->picture_sets) {
        printf("  %s: twins: model library %d -> %d, shooting game containers %d -> %d, picture sets %d -> %d, "
               "texture sets of buffers %d -> %d\n",
               label, before->nml_twins, after->nml_twins, before->xrg_entries, after->xrg_entries, before->bxx_sets,
               after->bxx_sets, before->picture_sets, after->picture_sets);
        problems++;
        for (i = 0; i < after->nml_twins && i < 256; i++) {
            int found = 0;

            for (j = 0; j < before->nml_twins && j < 256 && !found; j++)
                found = strcmp(after->twin_paths[i], before->twin_paths[j]) == 0;
            if (!found)
                printf("    twin added: %s\n", after->twin_paths[i]);
        }
        for (j = 0; j < before->nml_twins && j < 256; j++) {
            int found = 0;

            for (i = 0; i < after->nml_twins && i < 256 && !found; i++)
                found = strcmp(after->twin_paths[i], before->twin_paths[j]) == 0;
            if (!found)
                printf("    twin gone: %s\n", before->twin_paths[j]);
        }
    }
    /* Sound. */
    if (after->voice_mask & ~before->voice_mask) {
        printf("  %s: sound: %d -> %d voices sound (mask %016llx -> %016llx)\n", label, before->voices_active,
               after->voices_active, (unsigned long long)before->voice_mask, (unsigned long long)after->voice_mask);
        problems++;
    }
    /* Faults. */
    if (after->asserts != before->asserts || after->script_faults != before->script_faults ||
        after->log_errors != before->log_errors || after->text_faults != before->text_faults) {
        printf("  %s: faults: %lu assertion reports, %u script faults, %d errors in the log, %d text faults (last "
               "error: %s; last script fault: %s)\n",
               label, after->asserts - before->asserts, after->script_faults - before->script_faults,
               after->log_errors - before->log_errors, after->text_faults - before->text_faults, last_error,
               x1_script_last_fault());
        problems++;
    }
    return problems;
}

/* ---- Rounds ---- */
enum Path { PATH_TERMINAL, PATH_SCRIPT, PATH_ITEM, PATH_MAIL };
typedef struct Job {
    int overlay;
    int minigame;
    int path;
    const char *name;
} Job;
static const Job all_jobs[] = {
    {2, 0, PATH_TERMINAL, "ov02 terminal through the main menu"},
    {2, 0, PATH_MAIL, "ov02 mail screen through Runtime.mailExec(0)"},
    {12, 12, PATH_SCRIPT, "ov12 A.G.W.S. battle through Runtime.minigameExec(12)"},
    {10, 13, PATH_SCRIPT, "ov10 card game through Runtime.minigameExec(13)"},
    {11, 14, PATH_SCRIPT, "ov11 casino through Runtime.minigameExec(14)"},
    {12, 12, PATH_ITEM, "ov12 A.G.W.S. battle through the item screen"},
    {10, 13, PATH_ITEM, "ov10 card game through the item screen"},
    {11, 14, PATH_ITEM, "ov11 casino through the item screen"},
};
#define JOB_COUNT ((int)(sizeof(all_jobs) / sizeof(all_jobs[0])))

static Job jobs[JOB_COUNT];
static int job_count;
static int rounds_per_job = 100;

enum Step {
    STEP_FIELD,   /* waiting for the field to be free */
    STEP_ENTER,   /* the entry is asked for */
    STEP_INSIDE,  /* the overlay runs: the exit sequence */
    STEP_RETURN,  /* the overlay returned: the field runs again */
    STEP_DONE
};
static int step = STEP_FIELD, since, job_index, job_round, free_rounds;
static int inside_overlay;  /* set by the entry wrappers */
static int returned;        /* set when the field runs its frame again after the overlay */
static int pending_minigame;
static int pending_mail;
static Measure before_all, after_first, now;
static long entry_changed[JOB_COUNT];
static int round_problems[JOB_COUNT];
static int leak_rounds[JOB_COUNT];
static int menu_since;

static void enter_step(int next) {
    step = next;
    since = 0;
}

static int field_free(void) {
    return x1_GameLoopState.kind == GAME_MODE_CF_MAIN && x1_WIN_checkActiveWindow() == 0 &&
           x1_GameLoopState.controlled_actor != 0 && x1_xglCdSync() == 0 && x1_overlay_current() == 1 &&
           !(x1_GameLoopState.flags & GAME_FLAG_ENTERED_SCRIPT);
}

/* The exit sequence of each overlay, on rounds counted from its entry. */
static void exit_sequence(const Job *job) {
    switch (job->overlay) {
    case 2:
        if (job->path == PATH_MAIL) {
            /* The mail folder: Cross leaves it, and the mail screen ends with it. */
            if (since > 60 && since % 30 == 0)
                press(BUTTON_CROSS);
            break;
        }
        /* The top window idle: Cross leaves the terminal. */
        if (x1_UmnWork.mode == UMN_MODE_TOP_MENU && x1_UmnWork.tab_state == 0x21 && x1_UmnWork.wait == 0 &&
            since > 60 && since % 30 == 0)
            press(BUTTON_CROSS);
        break;
    case 12:
        /* The title: Down past the last entry (the cursor stops on Exit), then Circle. */
        if (since >= 200 && (since - 200) % 300 < 60 && (since - 200) % 10 == 0)
            press(BUTTON_DOWN);
        if (since >= 200 && (since - 200) % 300 == 80)
            press(BUTTON_CIRCLE);
        break;
    case 10:
        /* The menu: Up from the first entry wraps to Exit, then Circle. */
        if (since == 240)
            press(BUTTON_UP);
        if (since == 260)
            press(BUTTON_CIRCLE);
        break;
    case 11:
        /* The menu: Down chooses Exit, then Circle. */
        if (since >= 120 && since % 100 == 20)
            press(BUTTON_DOWN);
        if (since >= 120 && since % 100 == 40)
            press(BUTTON_CIRCLE);
        break;
    }
}

/* The menu path to a passport: Triangle in the field, Circle on Items (the first command),
 * R1 to the event items, the cursor to the passport, Circle (MenuItem returns the item and
 * MainMenu runs the minigame). The item screen takes a passport only while the player stands
 * on an event symbol (GAME_FLAG_ON_EVENT_SYMBOL): the test sets the flag a symbol sets. */
#define ITEM_MODE_LIST 0x20
#define ITEM_TAB_EVENT 1
static int item_moves;
static void item_sequence(int item) {
    menu_since++;
    x1_GameLoopState.flags |= GAME_FLAG_ON_EVENT_SYMBOL;
    if (menu_since == 1) {
        item_moves = 0;
        press(BUTTON_TRIANGLE);
        return;
    }
    if (menu_since < 60 || menu_since % 20 != 0)
        return;
    if (x1_MenuWork.item.mode != ITEM_MODE_LIST) {
        press(BUTTON_CIRCLE);
    } else if (x1_MenuWork.item.listTab != ITEM_TAB_EVENT) {
        press(BUTTON_R1);
    } else if (x1_MenuWork.item.selectedItem != item) {
        /* Two columns: Right, and Down after each pair. */
        press(item_moves++ % 2 == 0 ? BUTTON_RIGHT : BUTTON_DOWN);
    } else {
        press(BUTTON_CIRCLE);
    }
}

static void finish_round(void) {
    const Job *job = &jobs[job_index];
    char label[96];
    int problems;

    measure(&now);
    CHECK(!x1_overlay_umn_running());
    snprintf(label, sizeof(label), "%s round %d", job->name, job_round + 1);
    if (job_round == 0) {
        printf("%s, first round against the field before it:\n", job->name);
        compare(label, &before_all, &now, 1);
        after_first = now;
        if (job_index == 0) {
            write_picture("field_after_first");
        }
    } else {
        problems = compare(label, &after_first, &now, job_round == rounds_per_job - 1);
        round_problems[job_index] += problems;
        if (problems)
            leak_rounds[job_index]++;
        if (job_round == rounds_per_job - 1) {
            char name[64];

            snprintf(name, sizeof(name), "field_after_ov%02d_%d", job->overlay, job->path);
            write_picture(name);
            printf("%s: %.2f%% of the pixels of the field differ from the picture before the first round\n",
                   job->name, field_picture_difference());
        }
    }
    job_round++;
    if (job_round == rounds_per_job) {
        printf("%s: %d rounds, %d rounds with differences after the first, data changed at entry in %ld rounds\n",
               job->name, rounds_per_job, leak_rounds[job_index], entry_changed[job_index]);
        job_index++;
        job_round = 0;
        /* The next overlay is measured against the field as this one left it. */
        before_all = now;
    }
}

static void script(void) {
    const Job *job = job_index < job_count ? &jobs[job_index] : 0;
    int i;

    since++;
    switch (step) {
    case STEP_FIELD:
        if (!job) {
            enter_step(STEP_DONE);
            zrt_coop_request_exit(0);
            break;
        }
        /* The opening text of the field holds the player: Circle turns its pages. */
        if (!field_free()) {
            free_rounds = 0;
            if (rounds % 60 == 0)
                press(BUTTON_CIRCLE);
            break;
        }
        if (++free_rounds < 30)
            break;
        if (!before_all.valid) {
            /* The passports of the item path, as the events of the game give them. */
            for (i = 12; i <= 14; i++)
                if (x1_dataEvtBoxChk(i) == 0)
                    x1_dataEvtBoxInc(i);
            measure(&before_all);
            write_picture("field_before");
            keep_field_picture();
        }
        returned = 0;
        menu_since = 0;
        switch (job->path) {
        case PATH_TERMINAL: {
            static const char *const terminal_argument[] = {"x1", "terminal=1"};

            x1_boot_read_arguments(2, terminal_argument);
            break;
        }
        case PATH_SCRIPT: pending_minigame = job->minigame; break;
        case PATH_ITEM: break;
        case PATH_MAIL: pending_mail = 1; break;
        }
        enter_step(STEP_ENTER);
        break;
    case STEP_ENTER:
        if (job->path == PATH_ITEM)
            item_sequence(job->minigame);
        if (inside_overlay == job->overlay)
            enter_step(STEP_INSIDE);
        else if (since > 2000) {
            fprintf(stderr, "%s round %d: the overlay was not entered\n", job->name, job_round + 1);
            failures++;
            zrt_coop_request_exit(1);
        }
        break;
    case STEP_INSIDE:
        if (inside_overlay == job->overlay) {
            if (job_round == 0 && since == 100) {
                char name[64];

                snprintf(name, sizeof(name), "inside_ov%02d_%d", job->overlay, job->path);
                write_picture(name);
            }
            exit_sequence(job);
            if (since > INSIDE_LIMIT) {
                fprintf(stderr, "%s round %d: the overlay did not end\n", job->name, job_round + 1);
                failures++;
                zrt_coop_request_exit(1);
            }
        } else if (returned) {
            enter_step(STEP_RETURN);
        } else if (job->path == PATH_TERMINAL && x1_GameLoopState.kind != GAME_MODE_CF_MAIN) {
        } else if (since % 30 == 0 && job->path == PATH_TERMINAL && x1_WIN_checkActiveWindow() == 0) {
            /* The main menu after the terminal: Cross closes it. */
            press(BUTTON_CROSS);
        }
        break;
    case STEP_RETURN:
        if (since >= SETTLE_ROUNDS && field_free()) {
            finish_round();
            enter_step(STEP_FIELD);
            free_rounds = 30;
        } else if (since > 3000) {
            fprintf(stderr, "%s round %d: the field did not become free again\n", job->name, job_round + 1);
            failures++;
            zrt_coop_request_exit(1);
        } else if (!field_free() && since % 60 == 0) {
            press(BUTTON_CIRCLE);
        }
        break;
    default: break;
    }
}

void x1_session_main_turn(void *user) {
    (void)user;
    rounds++;
    release_due();
    script();
    zi_frame_advance();
}

/* ---- Wrappers on the game thread ---- */
void __real_x1_SCRIPT_incCfTime(void);
void __wrap_x1_SCRIPT_incCfTime(void) {
    __real_x1_SCRIPT_incCfTime();
    if (step == STEP_INSIDE && inside_overlay == 0)
        returned = 1;
    if (pending_minigame) {
        VMSlot argument, result;

        argument.i = pending_minigame;
        result.i = 0;
        pending_minigame = 0;
        x1_Java_xeno_util_Runtime_minigameExec__I(x1_stageVM, &argument, &result);
    }
    if (pending_mail) {
        VMSlot argument, result;

        argument.i = 0;
        result.i = 0;
        pending_mail = 0;
        x1_Java_xeno_util_Runtime_mailExec__I(x1_stageVM, &argument, &result);
    }
}

static void at_entry(int overlay) {
    unsigned long first = 0;
    long changed = x1_overlay_changed_bytes(overlay, &first);

    CHECK(x1_overlay_current() == overlay);
    /* Overlay 2 is entered here only for the terminal, the others never are. */
    CHECK(x1_overlay_umn_running() == (overlay == 2));
    if (changed != 0) {
        if (changed > 0)
            printf("  ov%02d at entry: %ld bytes differ from the loaded data, the first at offset 0x%lx\n", overlay,
                   changed, first);
        else
            printf("  ov%02d at entry: no tracked load\n", overlay);
        if (job_index < job_count)
            entry_changed[job_index]++;
    }
    inside_overlay = overlay;
}

void __real_x1_RobotGameMain(void);
void __wrap_x1_RobotGameMain(void) {
    at_entry(12);
    __real_x1_RobotGameMain();
    inside_overlay = 0;
}
void __real_x1_CardGameRoot(void);
void __wrap_x1_CardGameRoot(void) {
    at_entry(10);
    __real_x1_CardGameRoot();
    inside_overlay = 0;
}
void __real_x1_TanakaTest(void);
void __wrap_x1_TanakaTest(void) {
    at_entry(11);
    __real_x1_TanakaTest();
    inside_overlay = 0;
}
void __real_x1_UmnMain2(int menuId);
void __wrap_x1_UmnMain2(int menuId) {
    at_entry(2);
    __real_x1_UmnMain2(menuId);
    inside_overlay = 0;
}
void __real_x1_UmnMain(void);
void __wrap_x1_UmnMain(void) {
    at_entry(2);
    __real_x1_UmnMain();
    inside_overlay = 0;
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

int main(int argc, char **argv) {
    static const char *game_arguments[] = {"x1", "scene=cf0210", 0};
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;
    ZsvStore *store;
    ZaBank *bank;
    ZpEvent added;
    char folder[1024];
    int slot, i;

    if (argc > 2)
        rounds_per_job = atoi(argv[2]) > 0 ? atoi(argv[2]) : 1;
    for (i = 0; i < JOB_COUNT; i++) {
        int take = 1;

        if (argc > 3) {
            char list[128];
            char *word;

            take = 0;
            snprintf(list, sizeof(list), "%s", argv[3]);
            for (word = strtok(list, ","); word; word = strtok(0, ","))
                if (atoi(word) == all_jobs[i].overlay || strcmp(word, all_jobs[i].path == PATH_ITEM ? "item" : "-") == 0)
                    take = 1;
        }
        if (take)
            jobs[job_count++] = all_jobs[i];
    }

    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("no graphics device, skipped\n");
        return 77;
    }
    zrt_float_mode_enter();
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != Z_OK) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, RENDER_PACK, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    if (zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot read the game text of %s\n", X1_PROJECT_PACK);
        return 1;
    }
    snprintf(folder, sizeof(folder), "%s/test_x1_overlay_round_trip_saves", argc > 1 ? argv[1] : ".");
    store = zsv_store_open(folder, "x1", "SLUS-20469", MC_SAVE_SLOT_COUNT);
    if (!store) {
        printf("cannot open a save store in %s\n", folder);
        return 1;
    }
    for (slot = 0; slot < zsv_slot_count(store); slot++)
        zsv_slot_delete(store, slot);
    x1_saves_set_store(store);

    bank = za_bank_create(ZA_SOUND_MEMORY_SIZE, X1_SOUND_HW_VOICES);
    if (!bank || x1_sound_hw_start_with_bank(bank) != 0) {
        printf("cannot start the sound hardware layer\n");
        return 1;
    }

    zi_init();
    memset(&added, 0, sizeof(added));
    added.type = ZP_EVENT_GAMEPAD_ADDED;
    added.a = GAMEPAD_ID;
    zi_handle_event(&added);

    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    x1_overlay_init();
    x1_overlay_track_loads(1);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    zlog_add_sink(count_log, 0);
    zdbg_set_assert_handler(count_assert, 0);

    printf("%d rounds for each of %d entries\n", rounds_per_job, job_count);
    x1_boot_read_arguments(2, game_arguments);
    x1_main(2, (char **)game_arguments);

    CHECK(step == STEP_DONE);
    for (i = 0; i < job_count; i++) {
        CHECK(entry_changed[i] == 0);
        CHECK(leak_rounds[i] == 0);
    }
    printf("%d rounds, %u frames, %d errors and %d warnings in the log, %lu assertion reports\n", rounds,
           x1_frame_flips(), log_errors, log_warnings, asserts);
    printf("%d failures\n", failures);
    x1_saves_set_store(0);
    zsv_store_close(store);
    return failures ? 1 : 0;
}
