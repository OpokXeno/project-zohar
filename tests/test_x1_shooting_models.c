/* The models of the shooting game (overlay 12) and their twins, on the user's packs.
 *
 * Every model file the shooting game draws is read through the game's own file system, the
 * way its code reads it, and the twin the model library will draw is looked up for the bytes:
 *   - the eight background containers data\nisimori\*.rbg (RgFileSysRead, as rg_bg_builder.c,
 *     rg_select_robot.c and rg_effect_env.c read them), every .lex and .xtx entry of them
 *   - the six robots of s_aDatTbl_1 (xrg_actor.c): the .xtx read, the .lex duplicated
 *     (RgFileSysDup), as _LoadXenoActorMdl does
 *   - every weapon model named by the weapon database (rg_weapon.info, "model" and
 *     "modelall" lines, under data\weapon\robo\ as rg_weapon_db.c builds the name)
 *   - the floor of the selection screen through x1_CreateXrgDispModelImpl, which pairs the
 *     model with its set by name
 *
 * For each model the counts of the twin are compared with what the file itself says, read
 * here independently of the converter: the parts (+0x40 of the LEX header), the blocks
 * (+0x44), the joints (+0x48), and the strips and their vertices, counted by walking the
 * command stream of every block (count_block_strips). The triangle count of the header
 * (+0x4C) is not used: most files of the shooting game leave it 0. Every textured material must find its image in the
 * set the game draws the model with (zr_model_bind returns 0), and that set must have images. For the containers the
 * entries are found by walking the container's own tables here, and the model is paired with "NAME.xtx" or the first
 * .xtx entry, as xrg_dispmodel_impl.c does. Freeing a file takes its twins back.
 *
 * The pack of the twins is the render pack beside the main pack, or the one named by the
 * environment variable X1_RENDER_PACK. Exit code 77: the packs or a graphics device are
 * missing, or the render pack predates the twins of the background containers. */
#include "shared.h"
#include "main/game_loop_state.h"
#include "main/nml_model_set.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "ov12/rg_dispmodel.h"
#include "ov12/rg_filesys.h"
#include "ov12/xrg_filesys_mode.h"
#include "ov12/xrg_sysinit.h"
#include "x1_files.h"
#include "x1_frame.h"
#include "x1_nml.h"
#include "x1_overlay.h"
#include "x1_xrg_models.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmem.h"
#include "zohar/zr.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#undef printf

#define MAIN_PACK "/home/pc/project-zohar/out/x1/main.zpk"
#define DEFAULT_RENDER_PACK "/home/pc/project-zohar/out/x1/render.zpk"
#define WORK_AREA_SIZE 0x1000000

extern void x1_ACT_init(void);

static int failures;
static int checks;
static ZrContext *context;
static ZfsSystem *files;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED %s:%d: %s\n", __FILE__, __LINE__, #condition);                                              \
        }                                                                                                              \
    } while (0)
#define CHECK_INT(value, expected)                                                                                     \
    do {                                                                                                               \
        long long check_value = (long long)(value), check_expected = (long long)(expected);                            \
        checks++;                                                                                                      \
        if (check_value != check_expected) {                                                                           \
            failures++;                                                                                                \
            printf("FAILED %s:%d: %s is %lld, expected %lld\n", __FILE__, __LINE__, #value, check_value,               \
                   check_expected);                                                                                    \
        }                                                                                                              \
    } while (0)

static unsigned u32_at(const unsigned char *p) {
    return (unsigned)p[0] | (unsigned)p[1] << 8 | (unsigned)p[2] << 16 | (unsigned)p[3] << 24;
}

/* The strips of a block, read from its command stream for the console's vertex interface
 * (the 0x190-byte block header gives the stream's offset at +0x24 and its size at +0x28).
 * The stream is walked command by command. Every strip starts with an unpack of 32-bit
 * four-lane elements whose first quadword is the strip header: the vertex count n with bit
 * 15 set, then n / 4 + 1 and 0. Adds the strips and their vertices. False when a command is
 * not one the model files use. */
static int count_block_strips(const unsigned char *block, long long *strips, long long *vertices) {
    const unsigned char *stream = block + u32_at(block + 0x24);
    unsigned size = u32_at(block + 0x28);
    unsigned at = 0;

    while (at + 4 <= size) {
        unsigned code = u32_at(stream + at);
        unsigned command = (code >> 24) & 0x7f;
        unsigned number = (code >> 16) & 0xff;

        at += 4;
        if ((command & 0x60) == 0x60) {
            /* An unpack: number elements of vn + 1 lanes of 32 >> vl bits, padded to words. */
            unsigned vn = (command >> 2) & 3, vl = command & 3;
            unsigned elements = number ? number : 256;
            unsigned bits = vl == 3 ? 16 : (32u >> vl) * (vn + 1);
            unsigned bytes = (elements * bits / 8 + 3) & ~3u;

            if (vn == 3 && vl == 0 && at + 16 <= size) {
                unsigned first = u32_at(stream + at);
                unsigned n = first & 0x7fff;

                if ((first & 0xffff8000u) == 0x8000u && u32_at(stream + at + 4) == n / 4 + 1 &&
                    u32_at(stream + at + 8) == 0) {
                    (*strips)++;
                    *vertices += n;
                }
            }
            at += bytes;
        } else if (command == 0x20) {
            at += 4; /* STMASK */
        } else if (command == 0x30 || command == 0x31) {
            at += 16; /* STROW, STCOL */
        } else if (command == 0x4a) {
            at += (number ? number : 256) * 8; /* MPG */
        } else if (command == 0x50 || command == 0x51) {
            at += ((code & 0xffff) ? (code & 0xffff) : 0x10000) * 16; /* DIRECT */
        } else if (command > 0x17) {
            return 0;
        }
    }
    return at == size;
}

/* Totals over all models. */
static int models_checked, sets_checked, entries_checked;
static long long parts_total, blocks_total, triangles_total, vertices_total;

/* Compares the twin registered for a LEX image with the file's header, and resolves its
 * materials against the set registered for set. name is for the messages. */
static void check_model(const char *name, const unsigned char *lex, const unsigned char *set) {
    ZrModel *model = x1_nml_twin_get(lex);
    ZrTextureSet *textures = set ? x1_nml_twin_get(set) : 0;
    ZrModelInfo info;
    long long strips = 0, vertices = 0;
    unsigned b;
    int unresolved;

    CHECK(memcmp(lex, "lex", 4) == 0);
    if (!model) {
        failures++;
        printf("FAILED: no model twin registered for %s\n", name);
        return;
    }
    zr_model_info(model, &info);
    CHECK_INT(info.part_count, u32_at(lex + 0x40));
    CHECK_INT(info.block_count, u32_at(lex + 0x44));
    CHECK_INT(info.joint_count, u32_at(lex + 0x48));
    for (b = 0; b < info.block_count; b++) {
        ZrModelBlockInfo block;

        if (zr_model_block(model, b, &block) != 0) {
            failures++;
            printf("FAILED: %s block %u cannot be read\n", name, b);
            continue;
        }
        strips += block.run_count;
        vertices += block.vertex_count;
    }
    CHECK_INT(vertices, info.vertex_count);
    {
        long long file_strips = 0, file_vertices = 0;
        int readable = 1;

        for (b = 0; b < u32_at(lex + 0x44); b++)
            readable &= count_block_strips(lex + u32_at(lex + 0xB0 + 4 * b), &file_strips, &file_vertices);
        CHECK(readable);
        if (file_vertices != vertices || file_strips != strips)
            printf("  %s: the file has %lld strips with %lld vertices, the twin %lld with %lld\n", name, file_strips,
                   file_vertices, strips, vertices);
        CHECK_INT(vertices, file_vertices);
        CHECK_INT(strips, file_strips);
    }
    if (set) {
        CHECK(memcmp(set, "XTX", 4) == 0);
        if (!textures) {
            failures++;
            printf("FAILED: no texture set twin registered for the set of %s\n", name);
        } else {
            CHECK(zr_texture_set_image_count(textures) > 0);
            unresolved = zr_model_bind(model, textures);
            if (unresolved != 0)
                printf("  %s: %d material windows without an image\n", name, unresolved);
            CHECK_INT(unresolved, 0);
            sets_checked++;
        }
    }
    models_checked++;
    parts_total += info.part_count;
    blocks_total += info.block_count;
    vertices_total += info.vertex_count;
    triangles_total += vertices - 2 * strips;
}

/* ---- The background containers ---- */

static const char *const kContainers[] = {"aircarrier.rbg", "col.rbg",   "sel_yuka.rbg", "ship.rbg",
                                          "shot.rbg",       "souko.rbg", "town.rbg",     "vs1.rbg"};
/* Entries of each container, as documentation/formats/minigame-data.md counts them. */
static const int kContainerEntries[] = {10, 8, 2, 12, 8, 18, 12, 2};

static int ends_with(const char *text, const char *suffix) {
    size_t length = strlen(text), suffix_length = strlen(suffix);

    return length >= suffix_length && strcmp(text + length - suffix_length, suffix) == 0;
}

static void check_container(const char *file, int expected_entries) {
    RgFileSysData *data = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), file, "data\\nisimori\\");
    const unsigned char *bytes;
    unsigned names, offsets, count, i;
    char path[96];

    if (!data) {
        failures++;
        printf("FAILED: %s cannot be read\n", file);
        return;
    }
    bytes = data->data;
    CHECK(memcmp(bytes, "NBGL", 4) == 0);
    names = u32_at(bytes + 4);
    offsets = u32_at(bytes + 8);
    count = u32_at(bytes + 0x14);
    CHECK_INT(count, expected_entries);
    for (i = 0; i < count; i++) {
        char name[33];
        char stem[33];
        const unsigned char *entry = bytes + u32_at(bytes + offsets + 4 * i);
        const unsigned char *set = 0;
        unsigned k;

        memcpy(name, bytes + names + 0x20 * i, 0x20);
        name[32] = 0;
        entries_checked++;
        snprintf(path, sizeof(path), "%s#%u %s", file, i, name);
        if (ends_with(name, ".xtx")) {
            CHECK(x1_nml_twin_get(entry) != 0);
            continue;
        }
        CHECK(ends_with(name, ".lex"));
        /* The set the game draws the model with: "NAME.xtx", else the first .xtx entry. */
        snprintf(stem, sizeof(stem), "%.*s.xtx", (int)(strlen(name) - 4), name);
        for (k = 0; k < count && !set; k++)
            if (strncmp((const char *)bytes + names + 0x20 * k, stem, 0x20) == 0)
                set = bytes + u32_at(bytes + offsets + 4 * k);
        for (k = 0; k < count && !set; k++) {
            char other[33];

            memcpy(other, bytes + names + 0x20 * k, 0x20);
            other[32] = 0;
            if (ends_with(other, ".xtx"))
                set = bytes + u32_at(bytes + offsets + 4 * k);
        }
        check_model(path, entry, set);
    }
    x1_DisposeRgFileSysData_sub(data, "test", __LINE__);
    /* The bytes are freed with the file: so are their twins. */
    for (i = 0; i < count; i++)
        CHECK(x1_nml_twin_get(bytes + u32_at(bytes + offsets + 4 * i)) == 0);
}

/* ---- The robots and weapons ---- */

static void check_actor_model(const char *base) {
    char xtx_name[96], lex_name[96];
    RgFileSysData *set, *model;
    const void *set_bytes, *model_bytes;

    snprintf(xtx_name, sizeof(xtx_name), "%s.xtx", base);
    snprintf(lex_name, sizeof(lex_name), "%s.lex", base);
    set = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), xtx_name, 0);
    model = x1_RgFileSysDup(x1_InstanceOfRgFileSys(), lex_name, 0);
    if (!set || !model) {
        failures++;
        printf("FAILED: %s cannot be read\n", base);
        return;
    }
    set_bytes = set->data;
    model_bytes = model->data;
    check_model(base, model_bytes, set_bytes);
    x1_DisposeRgFileSysData_sub(model, "test", __LINE__);
    x1_DisposeRgFileSysData_sub(set, "test", __LINE__);
    CHECK(x1_nml_twin_get(model_bytes) == 0);
    CHECK(x1_nml_twin_get(set_bytes) == 0);
}

static const char *const kRobots[] = {"data\\robo\\vx\\vx_01", "data\\robo\\ag\\ag_05", "data\\robo\\vx\\vx_02",
                                      "data\\robo\\ag\\ag_04", "data\\robo\\vx\\vx_06", "data\\robo\\ag\\ag_02"};

static int weapons_checked;

/* The weapon models the weapon database names. */
static void check_weapons(void) {
    RgFileSysData *info = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), "rg_weapon.info", "data\\nisimori\\");
    char *text, *line, *save = 0;
    char seen[64][16];
    int seen_count = 0;

    if (!info) {
        failures++;
        printf("FAILED: rg_weapon.info cannot be read\n");
        return;
    }
    text = malloc(info->size + 1);
    memcpy(text, info->data, info->size);
    text[info->size] = 0;
    for (line = strtok_r(text, "\r\n", &save); line; line = strtok_r(0, "\r\n", &save)) {
        char keyword[16], names[3][16];
        int fields = sscanf(line, " %15s %15s %15s %15s", keyword, names[0], names[1], names[2]);
        int n, k, known;

        if (fields < 2 || (strcmp(keyword, "model") != 0 && strcmp(keyword, "modelall") != 0))
            continue;
        for (n = 0; n < fields - 1; n++) {
            char base[64];

            known = 0;
            for (k = 0; k < seen_count; k++)
                known |= strcmp(seen[k], names[n]) == 0;
            if (known || seen_count >= 64)
                continue;
            snprintf(seen[seen_count++], sizeof(seen[0]), "%s", names[n]);
            snprintf(base, sizeof(base), "data\\weapon\\robo\\%s", names[n]);
            check_actor_model(base);
            weapons_checked++;
        }
    }
    free(text);
    x1_DisposeRgFileSysData_sub(info, "test", __LINE__);
}

/* The floor of the selection screen, through the dispmodel the game makes of it. */
static void check_dispmodel(void) {
    RgFileSysData *data = x1_RgFileSysRead(x1_InstanceOfRgFileSys(), "sel_yuka.rbg", "data\\nisimori\\");
    RgDispModel *floor;

    if (!data) {
        failures++;
        printf("FAILED: sel_yuka.rbg cannot be read\n");
        return;
    }
    CHECK_INT(x1_xrg_models_entry_count(), 2);
    floor = x1_CreateXrgDispModelImpl(data->data, "SA_yuka");
    CHECK(floor != 0);
    /* Entry 0 is SA_yuka.lex at 0x70, entry 1 SA_yuka.xtx at 0x870. */
    CHECK(x1_nml_twin_get((const unsigned char *)data->data + 0x70) != 0);
    CHECK(x1_nml_twin_get((const unsigned char *)data->data + 0x870) != 0);
    if (floor)
        x1_DisposeRgDispModel(floor);
    x1_DisposeRgFileSysData_sub(data, "test", __LINE__);
    CHECK_INT(x1_xrg_models_entry_count(), 0);
}

void x1_ControlEntry(void *argument) {
    unsigned i;

    (void)argument;
    memset(&x1_GameLoopState, 0, sizeof(x1_GameLoopState));
    x1_nmlModelConstruct();
    x1_ACT_init();
    x1_overlay_load(12);
    x1_XrgSystemInit();

    check_dispmodel();
    for (i = 0; i < sizeof(kContainers) / sizeof(kContainers[0]); i++)
        check_container(kContainers[i], kContainerEntries[i]);
    for (i = 0; i < sizeof(kRobots) / sizeof(kRobots[0]); i++)
        check_actor_model(kRobots[i]);
    check_weapons();

    x1_XrgSystemDispose();
    zrt_coop_request_exit(0);
}

/* No picture is drawn. */
void __real_x1_xglRenderEntry(void *argument);
void __wrap_x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

static int file_exists(const char *path) {
    FILE *probe = fopen(path, "rb");

    if (probe)
        fclose(probe);
    return probe != 0;
}

/* True when the render pack has the twins of the background containers. */
static int render_pack_has_backgrounds(const char *path) {
    int error = 0;
    ZpkPack *pack = zpk_open(path, &error);
    int found;

    if (!pack)
        return 0;
    found = zpk_find(pack, "twin:data\\nisimori\\town.rbg#1", 0) >= 0;
    zpk_close(pack);
    return found;
}

int main(void) {
    ZrContextDesc desc;
    ZGameRunArgs args;
    ZmemScope *scope;
    const char *render_pack = getenv("X1_RENDER_PACK") ? getenv("X1_RENDER_PACK") : DEFAULT_RENDER_PACK;

    setvbuf(stdout, 0, _IONBF, 0);
    zrt_float_mode_enter();
    if (getenv("SHOOTING_LOG"))
        zlog_add_console_sink();
    if (!file_exists(MAIN_PACK) || !file_exists(render_pack)) {
        printf("skipped: %s or %s does not exist\n", MAIN_PACK, render_pack);
        return 77;
    }
    if (!render_pack_has_backgrounds(render_pack)) {
        printf("skipped: %s has no twins of the shooting game's backgrounds (rebuild it with zconv twins)\n",
               render_pack);
        return 77;
    }
    memset(&desc, 0, sizeof(desc));
    context = zr_context_create(&desc);
    if (!context) {
        printf("skipped: no graphics device\n");
        return 77;
    }
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, MAIN_PACK, 0, 0) != 0 || zfs_mount_pack(files, render_pack, 0, 0) != 0) {
        printf("cannot mount the packs\n");
        return 1;
    }
    memset(&args, 0, sizeof(args));
    args.render = context;
    args.files = files;
    x1_frame_session_set(&args);
    x1_files_set_system(files);
    zrt_clock_set_mode(ZRT_CLOCK_STEP);
    scope = zmem_scope_open(ZMEM_SESSION, "test work area");
    x1_WorkEnd = zmem_alloc(scope, WORK_AREA_SIZE, 64, "work area");
    x1_overlay_init();
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();

    printf("containers: %d entries; models: %d (%d weapons), %d with a set; parts %lld, blocks %lld, vertices %lld, "
           "triangles %lld\n",
           entries_checked, models_checked, weapons_checked, sets_checked, parts_total, blocks_total, vertices_total,
           triangles_total);
    CHECK_INT(entries_checked, 72);
    CHECK(weapons_checked >= 20);
    CHECK(models_checked == 57 + 6 + weapons_checked);
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
