/* The program's battle entry (--game-arg battle=THINK.SET) against the user's converted data, on
 * the game's own threads with the real render step and file service thread.
 *
 * It checks the reading of the argument and its keys, reads the battle definition 68.0 from its
 * think file (data\yamamoto\think\think068.bin: monster set 0 is three enemies of unit 75 on
 * stage 26), then runs that battle the way the program does: a New Game state in the town
 * cf2130, the battle started from the field, the party at level 30 (level=30) played by the
 * battle pilot (pilot=1, x1_battle_pilot.h; the pad of the battle sweep's first policy, from
 * round 60 a button every 20 rounds: Circle, Square, Circle, Triangle, only moves the rest on),
 * and the end of the program when the battle is over (quit=1). The run report's battle section
 * must name the definition, the stage of the set, the three party members and the three
 * enemies, turns of both sides, attacks, effects, the pilot's plans, a won battle and the
 * settlement's experience and money of the enemies' gain records.
 *
 * The last picture is written to PICTURE_FOLDER for looking at. Exit code 77 means that the
 * packs or a graphics device are not there and the test was skipped. */
#include "shared.h"
#include "main/control_entry.h"
#include "main/xgl_thread.h"
#include "ov01/data_unit_org_get.h"
#include "x1_boot.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_overlay.h"
#include "x1_run_report.h"
#include "x1_sound_hw.h"
#include "x1_text.h"
#include "zohar/zfs.h"
#include "zohar/zi.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STB_IMAGE_WRITE_STATIC
#include "stb_image_write.h"

#include <stdlib.h>
#include <sys/stat.h>
#include "x1_test_data.h"

#undef printf

#define MAIN_PACK X1_TEST_MAIN_PACK
#define RENDER_PACK X1_TEST_RENDER_PACK
#define PICTURE_FOLDER X1_TEST_OUTPUT("battle-entry-check")

/* The buttons of a gamepad by position, as the platform layer numbers them. */
enum { BUTTON_SOUTH = 0, BUTTON_EAST = 1, BUTTON_WEST = 2, BUTTON_NORTH = 3 };
#define BUTTON_CIRCLE BUTTON_EAST
#define BUTTON_SQUARE BUTTON_WEST
#define BUTTON_TRIANGLE BUTTON_NORTH
#define GAMEPAD_ID 9

#define ROUND_LIMIT 6000
#define POLICY_START 60
#define POLICY_STEP 20
#define POLICY_PRESS 5

static int failures;
#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            fprintf(stderr, "%s:%d: check failed: %s\n", __FILE__, __LINE__, #condition);                              \
        }                                                                                                              \
    } while (0)

static ZrContext *context;
static int rounds;

static void write_picture(const char *name) {
    static unsigned char pixels[ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4];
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

static void button(int which, int down) {
    ZpEvent e;

    memset(&e, 0, sizeof(e));
    e.type = ZP_EVENT_GAMEPAD_BUTTON;
    e.a = GAMEPAD_ID;
    e.b = which;
    e.c = down;
    zi_handle_event(&e);
}

/* The battle sweep's policy, by rounds of the game's threads: from round 60, one button every 20
 * rounds, held for 5: Circle, Square, Circle, Triangle, then again. */
void x1_session_main_turn(void *user) {
    static const int policy[4] = {BUTTON_CIRCLE, BUTTON_SQUARE, BUTTON_CIRCLE, BUTTON_TRIANGLE};
    int step, phase;

    (void)user;
    rounds++;
    x1_run_report_frame();
    zreport_frame(); /* the program's turn counts the report's frames */
    if (rounds >= POLICY_START) {
        step = (rounds - POLICY_START) / POLICY_STEP;
        phase = (rounds - POLICY_START) % POLICY_STEP;
        if (phase == 0)
            button(policy[step % 4], 1);
        else if (phase == POLICY_PRESS)
            button(policy[step % 4], 0);
    }
    if (rounds % 300 == 0)
        write_picture("battle");
    zi_frame_advance();
    if (rounds >= ROUND_LIMIT) {
        fprintf(stderr, "the battle did not end in %d rounds\n", ROUND_LIMIT);
        failures++;
        zrt_coop_request_exit(1);
    }
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");
    if (probe)
        fclose(probe);
    return probe != 0;
}

/* ---- The battle's file areas ---- */

extern void *x1_motAdrTbl[7];

/* The original read a battle's models and motions to fixed addresses, seven model areas from
 * 0x1000000 and seven motion areas right after them (mdlAdrTbl and motAdrTbl of
 * data_unit_org_get.c). A motion pack larger than its area runs on into the next area there:
 * boss_012's pack of 0x4A000 bytes in an enemy area of 0x32000 bytes, with the pack of the next
 * enemy loaded over its last motions (battle 0.92). The areas must be one block with the
 * original's offsets, so that such a pack lands where it landed on the console and stays
 * inside game memory that belongs to the battle. */
static void check_file_areas(void) {
    static const unsigned int model_address[7] = {0x1000000, 0x1180000, 0x1300000, 0x1480000,
                                                  0x1580000, 0x1680000, 0x1780000};
    static const unsigned int motion_address[7] = {0x179E000, 0x17DE000, 0x181E000, 0x185E000,
                                                   0x1890000, 0x18C2000, 0x18F4000};
    unsigned char *first;
    int i;

    x1_dataFileInfoInit();
    first = x1_dataBattleModelArea(0);
    CHECK(first != 0);
    if (first == 0)
        return;
    CHECK(zmem_block_base(first) == first);
    CHECK(zmem_block_size(first) >= 0x1904000u - 0x1000000u);
    for (i = 0; i < 7; i++) {
        unsigned char *model = x1_dataBattleModelArea(i);
        unsigned char *motion = x1_motAdrTbl[i];

        CHECK(model == first + (model_address[i] - 0x1000000u));
        CHECK(motion == first + (motion_address[i] - 0x1000000u));
        CHECK(zmem_block_base(motion) == first);
    }
}

/* ---- The argument ---- */

static void check_arguments(void) {
    static const char *const full[] = {"x1",
                                       "battle=12.3,map=4,encount=1,event=0x40,party=1.2.3,turns=5,quit=1,level=30,pilot=1",
                                       0};
    static const char *const partial[] = {"x1", "battle=0.99,party=4", 0};
    static const char *const bad[] = {"x1", "battle=100.0", "battle=3", "battle=3.1,size=2", "battle=3.1,party=1.2.3.4",
                                      "battle=3.1,level=0", "battle=3.1,level=100", "battle=3.1,pilot=2", 0};
    X1BootBattle battle;
    int think = -1, set = -1, event_id, entrance;

    CHECK(x1_boot_battle_id("68.0", &think, &set) && think == 68 && set == 0);
    CHECK(!x1_boot_battle_id("68", &think, &set));
    CHECK(!x1_boot_battle_id("68.", &think, &set));
    CHECK(!x1_boot_battle_id("100.1", &think, &set));
    CHECK(!x1_boot_battle_id("-1.1", &think, &set));

    x1_boot_read_arguments(2, full);
    CHECK(x1_boot_battle_pending());
    CHECK(x1_boot_take_battle(&battle));
    CHECK(!x1_boot_battle_pending());
    CHECK(battle.think == 12 && battle.set == 3 && battle.map == 4 && battle.encount == 1 && battle.event == 0x40);
    CHECK(battle.party[0] == 1 && battle.party[1] == 2 && battle.party[2] == 3 && battle.turns == 5 && battle.quit == 1);
    CHECK(battle.level == 30 && battle.pilot == 1);
    /* Without a scene the battle starts from the town cf2130. */
    CHECK(x1_boot_take_start_scene(&event_id, &entrance) && event_id == 2130 && entrance == 0);

    x1_boot_read_arguments(2, partial);
    CHECK(x1_boot_take_battle(&battle));
    CHECK(battle.think == 0 && battle.set == 99 && battle.map == 1 && battle.encount == 0 && battle.event == 0);
    CHECK(battle.party[0] == 4 && battle.party[1] == -1 && battle.party[2] == -1 && battle.turns == 0 &&
          battle.quit == 0 && battle.level == 0 && battle.pilot == 0);
    CHECK(x1_boot_take_start_scene(&event_id, &entrance));

    x1_boot_read_arguments(8, bad);
    CHECK(!x1_boot_battle_pending());
    CHECK(!x1_boot_take_start_scene(&event_id, &entrance));
}

/* ---- The definition 68.0 in its think file ---- */

static int s16_at(const unsigned char *data, int64_t size, int offset) {
    offset &= ~1;
    if (offset < 0 || offset + 2 > size)
        return 0;
    return (short)(data[offset] | data[offset + 1] << 8);
}

static void check_definition(ZfsSystem *files) {
    static unsigned char data[0x4000];
    ZfsFile *file = zfs_open(files, "data\\yamamoto\\think\\think068.bin");
    int64_t size;
    int top, spawn, slot;

    CHECK(file != 0);
    if (!file)
        return;
    size = zfs_size(file);
    CHECK(size > 0 && size <= (int64_t)sizeof(data) && zfs_read(file, 0, data, size) == Z_OK);
    zfs_close(file);
    top = s16_at(data, size, 0);
    spawn = s16_at(data, size, top);
    CHECK(top == 2 && s16_at(data, size, top + 2) == 26);
    for (slot = 0; slot < 3; slot++)
        CHECK(s16_at(data, size, spawn + slot * 8) == 75);
    CHECK(s16_at(data, size, spawn + 3 * 8) == 0);
}

/* ---- The report ---- */

static char report[1 << 20];

static int read_report(const char *path) {
    FILE *file = fopen(path, "rb");
    size_t length;

    if (!file)
        return 0;
    length = fread(report, 1, sizeof(report) - 1, file);
    fclose(file);
    report[length] = 0;
    return length > 0;
}

/* The number after "key": inside the battle section, -1 when it is not there. */
static long battle_number(const char *key) {
    const char *section = strstr(report, "\"battle\": {");
    char pattern[64];
    const char *at;

    if (!section)
        return -1;
    snprintf(pattern, sizeof(pattern), "\"%s\": ", key);
    at = strstr(section, pattern);
    return at ? strtol(at + strlen(pattern), 0, 10) : -1;
}

static int count_text(const char *text) {
    const char *at = report;
    int count = 0;

    while ((at = strstr(at, text)) != 0) {
        count++;
        at += strlen(text);
    }
    return count;
}

int main(int argc, char **argv) {
    /* The battle pilot plays the party, raised to level 30 by the settlement screen's level-up. */
    static const char *const game_arguments[] = {"x1", "battle=68.0,quit=1,kit=1,level=30,pilot=1", 0};
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZfsSystem *files;
    ZaBank *bank;
    ZpEvent added;
    char report_path[1024];

    zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(RENDER_PACK)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, RENDER_PACK);
        return 77;
    }
    check_arguments();
    if (failures) {
        printf("%d failures\n", failures);
        return 1;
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
    check_definition(files);
    check_file_areas();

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
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    snprintf(report_path, sizeof(report_path), "%s/test_x1_battle_entry.json", argc > 1 ? argv[1] : ".");
    x1_run_report_start(report_path);

    x1_boot_read_arguments(2, game_arguments);
    x1_main(2, (char **)game_arguments);
    write_picture("battle_end");
    x1_run_report_write(x1_xglThreadExitReason());

    CHECK(read_report(report_path));
    printf("battle: think %ld set %ld stage %ld, turns %ld / %ld, frames %ld to %ld, result %ld, effects %ld, "
           "%d rounds\n",
           battle_number("think"), battle_number("set"), battle_number("map"), battle_number("party"),
           battle_number("enemies"), battle_number("begin_frame"), battle_number("end_frame"),
           battle_number("result_code"), battle_number("effects_started"), rounds);
    CHECK(strstr(report, "\"id\": \"68.0\"") != 0);
    CHECK(battle_number("map") == 26);
    CHECK(battle_number("ended") == 1);
    /* The pilot wins, and the settlement has the experience and money of the three enemies of
     * unit 75 in the gain records of batdat.bin: 180 and 200 each. */
    CHECK(battle_number("result_code") == 1);
    CHECK(strstr(report, "\"result\", 0, 540, 600,") != 0);
    CHECK(count_text("\"pilot\", ") >= 3);
    CHECK(battle_number("party") > 0 && battle_number("enemies") > 0);
    CHECK(battle_number("effects_started") > 0);
    CHECK(count_text("{\"side\": 1, \"chara\": 75,") == 3);
    CHECK(count_text("{\"side\": 0, \"chara\": ") == 3);
    CHECK(strstr(report, "\"atk\": ") != 0);
    CHECK(battle_number("invariant") == 0);
    /* The damage number's last step reads a stack word the original never shows (menu.c,
     * objDmgNum): it is not a defect to report. */
    CHECK(strstr(report, "objDmgNum") == 0);
    printf("%d failures\n", failures);
    return failures ? 1 : 0;
}
