/* The data side of the game's effect library against the converted pack: the effect pool,
 * the name table and the number tables, effect files and packs loaded through the file
 * layer into the pool, the chunk list, and the effect script machine run on the real
 * script tables.
 *
 * The expected values come from a second reading of the same bytes, written here from the
 * layouts in documentation/formats/effects.md, on a copy of each file that the test reads
 * from the pack by itself:
 *   - a file is a list of chunks with a 64-byte header: byteSize u32, storageSize u32,
 *     kind s16, id in the low byte of the u16 at +0x0A, name at +0x14. Kind 1 is stepped
 *     over by 64 bytes, every other kind by byteSize, kind 0 ends the list
 *   - a script table is the data of a chunk of kind 5, or starts 0xC0 bytes into a chunk
 *     of kind 10. It is 16-bit words, every reference is a word index, 0xFFFF is none
 *   - the program starts at word table[table[0]]. EFFECT (60) has one address, EFFECT2
 *     (61) a count and that many addresses, EFFECT3 (62) a number and two addresses,
 *     MISSILE (71) an address, MISSILE3 (72) a number and an address, WAITEFT (52) one
 *     operand, FADEON (15), WAITMISSILE (54) and EXIT (4) none
 *   - a missile block is 12 words and entries of 6 words up to a frame of 1024 or more
 *   - the name table is 3072 entries of 16 bytes
 * Exit code 77 means that the pack is not there and the test was skipped.
 *
 * The engine (sef.c) and the image mapper (sv_get_image_item.c) are not linked. Weak
 * stand-ins record what the data side asks of them. The mapper stand-in fills its lists
 * with the port's chunk functions (x1_effect.h), which the test checks against its own
 * walk first. */
#include "main/sc_get.h"
#include "ov01/m_cam.h"
#include "main/sm_initilize.h"
#include "main/srs.h"
#include "main/xgl_cd.h"
#include "main/xgl_thread.h"
#include "sc_wait_parse_script.h"
#include "x1_effect.h"
#include "x1_files.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

/* Functions of the ported files that no shared header declares. */
short x1_srsEftNo2WeaponID(int effectNo);
short x1_srsGetBossWaitEftNo(int effectNo);
void x1_sresLoadBattleData(SrsBattlePrm *battlePrm);

#define PACK_PATH X1_TEST_MAIN_PACK
#define SECTOR 2048
#define POOL_BYTES 0xD4800 /* the engine's effect buffer */
#define POOL_UNITS (POOL_BYTES / SECTOR)
#define BATTLE_IMAGE_BYTES 0x40000
#define NAME_ENTRIES 3072
#define NAME_BYTES 16
#define MAX_CHUNKS 512
#define MAX_FRAMES 1400

/* ---- Checks ---- */
static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            printf("FAILED line %d: %s\n", __LINE__, #condition);                                                      \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (actual);                                                                             \
        long long expected_value = (expected);                                                                         \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value, expected_value);    \
        }                                                                                                              \
    } while (0)

#define CHECK_STR(actual, expected)                                                                                    \
    do {                                                                                                               \
        const char *actual_text = (actual);                                                                            \
        checks++;                                                                                                      \
        if (actual_text == 0 || strcmp(actual_text, (expected)) != 0) {                                                \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is \"%s\", expected \"%s\"\n", __LINE__, #actual,                               \
                   actual_text ? actual_text : "(null)", (expected));                                                  \
        }                                                                                                              \
    } while (0)

static ZfsSystem *files;
static ZmemScope *scope;
static unsigned char *pool;
static SrsBattlePrm battle;
static int frame_now;

static int inside_pool(const void *p) {
    return (const unsigned char *)p >= pool && (const unsigned char *)p < pool + POOL_BYTES;
}

/* ---- Stand-ins for the engine and the image mapper ---- */
#define STAND_IN __attribute__((weak))

typedef struct TestList {
    void *file;
    int argument;
    int height;
    int count;
    MissileImage entries[256];
} TestList;

static TestList lists[SRS_RES_COUNT];
static int mapper_adds;
static int mapper_deletes;

/* The original registered the chunk list whose first entry is the file. */
STAND_IN void x1_svAddImageMapper(int type, int width, void *chunk, int height) {
    TestList *list = &lists[type];
    void *file = ((void **)chunk)[0];
    const X1EffectChunk *c;

    mapper_adds++;
    memset(list, 0, sizeof(*list));
    list->file = file;
    list->argument = width;
    list->height = height;
    for (c = x1_effect_chunk_first(file, 0); c != 0; c = x1_effect_chunk_next(file, 0, c)) {
        MissileImage *entry;

        if (c->kind == X1_EFFECT_CHUNK_END || c->kind == X1_EFFECT_CHUNK_FILE || list->count >= 256)
            continue;
        entry = &list->entries[list->count++];
        entry->used = 1;
        entry->type_flags = (unsigned short)(c->typeFlags & 0xFF);
        entry->name = c->name;
        if (c->kind == X1_EFFECT_CHUNK_SCRIPT || c->kind == X1_EFFECT_CHUNK_EMBEDDED) {
            entry->resource_kind = X1_EFFECT_CHUNK_SCRIPT;
            entry->data = x1_effect_chunk_script(c);
        } else {
            entry->resource_kind = c->kind;
            entry->data = x1_effect_chunk_data(c);
        }
    }
}

STAND_IN void x1_svDeleteImageMapper(int type) {
    mapper_deletes++;
    memset(&lists[type], 0, sizeof(lists[type]));
}

/* The list that holds the data of an effect number, by the rules of the documentation. */
STAND_IN int x1_sefSearchMapperIndex(int effect_id) {
    int character = 0;
    int type = 0;
    int i;

    x1_srsAnalyzeEftNo(effect_id, &character, &type);
    if (type == SRS_RES_BATTLE_IMAGE || type == SRS_RES_CF_IMAGE)
        return type;
    if (type == SRS_RES_EFFECT) {
        for (i = 0; i < SRS_EFFECT_SLOTS; i++)
            if (x1__srsMemRes.effectData[i] != 0 && x1__srsMemRes.no[SRS_RES_EFFECT + i] == effect_id)
                return SRS_RES_EFFECT + i;
        return 0;
    }
    if (effect_id >= 2800 && effect_id < 3000) {
        int weapon_effect = x1_srsEftNoWeaponEffectID(effect_id);
        for (i = 0; i < 9; i++)
            if (x1__srsMemRes.weaponData[i / 3][i % 3] != 0 && x1__srsMemRes.no[SRS_RES_WEAPON + i] == weapon_effect)
                return SRS_RES_WEAPON + i;
        return 0;
    }
    if (type == SRS_RES_WEAPON || type == SRS_RES_COMBO) {
        for (i = 0; i < 3; i++)
            if (battle.charNo[i] == character)
                return SRS_RES_WEAPON + 3 * i;
        for (i = 0; i < 3; i++)
            if (battle.enemyNo[i] == character)
                return SRS_RES_COMBO + i;
    }
    return 0;
}

/* The first script entry whose name starts with the effect's name. List 14 gives its
 * first entry without a look at the name. */
STAND_IN void **x1_svGetScript(int effectNo) {
    const char *name = x1_srsGetEsdData(effectNo);
    TestList *list;
    int i;

    if (name == 0)
        return 0;
    list = &lists[x1_sefSearchMapperIndex(effectNo)];
    if (list == &lists[SRS_RES_BATTLE_IMAGE]) {
        if (list->entries[0].used != 0 && list->entries[0].resource_kind != 0)
            return (void **)&list->entries[0].data;
    }
    for (i = 0; i < list->count; i++) {
        MissileImage *entry = &list->entries[i];
        if (entry->used != 0 && entry->resource_kind == X1_EFFECT_CHUNK_SCRIPT &&
            strncmp(name, entry->name, strlen(name)) == 0)
            return (void **)&entry->data;
    }
    return 0;
}

STAND_IN void *x1_svGetImageListItem(int type, unsigned int flags) {
    TestList *list;
    int i;

    if (flags & 0x100)
        list = &lists[0];
    else if (flags & 0x200)
        list = &lists[type];
    else if (flags & 0x400)
        list = &lists[type];
    else if (flags & 0x1000)
        list = &lists[type];
    else if (flags & 0x800)
        list = &lists[SRS_RES_CF_IMAGE];
    else
        list = &lists[SRS_RES_BATTLE_IMAGE];
    for (i = 0; i < list->count; i++)
        if (list->entries[i].used != 0 && list->entries[i].type_flags == (flags & 0xFF) &&
            list->entries[i].resource_kind != X1_EFFECT_CHUNK_SCRIPT)
            return &list->entries[i];
    return 0;
}

/* Schedulers: what the script machine asked for. */
typedef struct TestScheduler {
    int record; /* word index of the scheduler record in the table, -1 for none */
    int delay;
    int effect_no;
    int created_frame;
    int with_delay_call;
    void *target;
    const short *table;
} TestScheduler;

static TestScheduler schedulers[64];
static int scheduler_count;
static int scheduler_fail; /* makes the stand-in refuse, as the engine does when it is full */

STAND_IN int x1_sefCreateScheduler2(unsigned short *record, void *parameters, void *position, short *table, int delay,
                                    int index) {
    TestScheduler *s;
    ScriptTaskParameters *request = parameters;

    (void)position;
    (void)index;
    if (scheduler_fail || scheduler_count >= 64)
        return -1;
    s = &schedulers[scheduler_count];
    s->record = record != 0 ? (int)(record - (unsigned short *)table) : -1;
    s->delay = delay;
    s->effect_no = request->effect_no;
    s->created_frame = frame_now;
    s->target = request->target;
    s->table = table;
    s->with_delay_call = 1;
    return scheduler_count++;
}

STAND_IN int x1_sefCreateScheduler(unsigned short *record, void *parameters, void *position, short *table, int index) {
    int result = x1_sefCreateScheduler2(record, parameters, position, table, 0, index);
    if (result >= 0)
        schedulers[result].with_delay_call = 0;
    return result;
}

/* A scheduler lives for two frames. An index that names no scheduler counts as dead. */
STAND_IN int x1_sefIsDeadSchduler(unsigned int scheduler_index) {
    if (scheduler_index >= (unsigned int)scheduler_count)
        return 1;
    return frame_now - schedulers[scheduler_index].created_frame >= 2;
}

static int scheduler_ticks;
static int script_scheduler_destroys;
static int actor_table_builds;
static int ambient_on;
static int ambient_off;
static int ambient_fade_calls;

STAND_IN void x1_sefExecScheduler(void) {
    scheduler_ticks++;
}
STAND_IN void x1_sefDestroyScriptScheduler(int script_index) {
    (void)script_index;
    script_scheduler_destroys++;
}
STAND_IN void x1_sefDestroyScriptScheduler2(int script_index, int task_index) {
    (void)script_index;
    (void)task_index;
    script_scheduler_destroys++;
}
STAND_IN void x1_sefCreateBattleActorTbl(short effect_no) {
    (void)effect_no;
    actor_table_builds++;
}
STAND_IN void x1_sdvSetAmbState(int state, int effect_no) {
    (void)effect_no;
    if (state == 1)
        ambient_on++;
    else
        ambient_off++;
}
STAND_IN void x1_sdvSetAmbState2(int state, int effect_no) {
    (void)effect_no;
    ambient_fade_calls++;
    if (state == 1)
        ambient_on++;
    else
        ambient_off++;
}
STAND_IN void x1_sefCaclAllTarget(Vector4 *target) {
    memset(target, 0, sizeof(*target));
}

/* Missiles: the requests the wait handler made. */
static MissileSpawn spawns[64];
static int spawn_frames[64];
static int spawn_count;

STAND_IN int x1_MEfCreate(MissileSpawn *spawn) {
    if (spawn_count < 64) {
        spawns[spawn_count] = *spawn;
        spawn_frames[spawn_count] = frame_now;
    }
    spawn_count++;
    return 1;
}
STAND_IN int x1_MMvPlay(const char *filename) {
    (void)filename;
    return 0;
}
STAND_IN int x1_MMvIsPlaying(void) {
    return 0;
}
static int camera_sets;
STAND_IN Vector4 *x1_MCamGetCurrentCoord(Vector4 *position, int mode) {
    (void)mode;
    return position;
}
STAND_IN void x1_MCamSet(unsigned int mode, MCamPointParams *position) {
    (void)mode;
    (void)position;
    camera_sets++;
}

/* ---- The second reading of the bytes ---- */
static unsigned int rd16(const unsigned char *p) {
    return (unsigned int)p[0] | (unsigned int)p[1] << 8;
}
static unsigned int rd32(const unsigned char *p) {
    return rd16(p) | rd16(p + 2) << 16;
}
static int word(const unsigned char *table, int index) {
    return (int)rd16(table + 2 * index);
}
static unsigned long long hash_bytes(const unsigned char *p, size_t size) {
    unsigned long long h = 0xcbf29ce484222325ull;
    for (size_t i = 0; i < size; i++)
        h = (h ^ p[i]) * 0x100000001b3ull;
    return h;
}

static unsigned char *ref_load(const char *path, int *size) {
    ZfsFile *file = zfs_open(files, path);
    unsigned char *data;

    *size = 0;
    if (!file)
        return 0;
    *size = (int)zfs_size(file);
    data = malloc((size_t)*size + 1);
    if (zfs_read(file, 0, data, *size) != 0) {
        free(data);
        data = 0;
    }
    zfs_close(file);
    return data;
}

typedef struct RefChunk {
    int offset;
    int kind;
    int id;
    int bytes;
    int table_offset; /* of a script table inside the file, 0 for other kinds */
    int table_words;
    char name[48];
} RefChunk;

typedef struct RefFile {
    char path[96];
    unsigned char *bytes;
    int size;
    RefChunk chunks[MAX_CHUNKS];
    int chunk_count;
    int kinds[16];
    int scripts;
    int ended; /* the walk stopped on an end chunk that closes the file */
} RefFile;

static void ref_walk(RefFile *f) {
    int offset = 0;

    f->chunk_count = 0;
    f->scripts = 0;
    f->ended = 0;
    memset(f->kinds, 0, sizeof(f->kinds));
    while (offset + 0x40 <= f->size && f->chunk_count < MAX_CHUNKS) {
        const unsigned char *c = f->bytes + offset;
        RefChunk *out = &f->chunks[f->chunk_count++];
        int kind = (short)rd16(c + 8);

        memset(out, 0, sizeof(*out));
        out->offset = offset;
        out->kind = kind;
        out->id = (int)(rd16(c + 0x0A) & 0xFF);
        out->bytes = (int)rd32(c);
        memcpy(out->name, c + 0x14, 44);
        if (kind >= 0 && kind < 16)
            f->kinds[kind]++;
        if (kind == 5) {
            out->table_offset = offset + 0x40;
            out->table_words = (out->bytes - 0x40) / 2;
            f->scripts++;
        } else if (kind == 10) {
            out->table_offset = offset + 0xC0;
            out->table_words = ((int)rd32(c + 0x80) - 0x40) / 2;
            f->scripts++;
        }
        if (kind == 0) {
            f->ended = offset + 0x40 == f->size;
            break;
        }
        if (kind == 1)
            offset += 0x40;
        else if (kind == 3 || kind == 4 || kind == 5 || kind == 6 || kind == 7 || kind == 9 || kind == 10)
            offset += out->bytes;
        else
            break;
    }
}

static int ref_open(RefFile *f, const char *path) {
    memset(f, 0, sizeof(*f));
    snprintf(f->path, sizeof(f->path), "%s", path);
    f->bytes = ref_load(path, &f->size);
    if (!f->bytes)
        return 0;
    ref_walk(f);
    return 1;
}

static void ref_close(RefFile *f) {
    free(f->bytes);
    f->bytes = 0;
}

static const RefChunk *ref_chunk_by_id(const RefFile *f, int id) {
    for (int i = 0; i < f->chunk_count; i++)
        if (f->chunks[i].kind != 0 && f->chunks[i].kind != 1 && f->chunks[i].kind != 5 && f->chunks[i].kind != 10 &&
            f->chunks[i].id == id)
            return &f->chunks[i];
    return 0;
}

/* What the program of a table does when it runs from its entry to EXIT. */
typedef struct RefProgram {
    int supported; /* only the nine commands of the shipped scripts */
    int commands;
    int counts[73];
    int scheduler_count;
    int scheduler_record[16]; /* -1 for none */
    int scheduler_delay_number[16];
    int scheduler_from_effect3_first[16];
    int yields;
    int yield_pc[16];
    int missile_count;
    int missile_block[4];
    int missile_entries[4];
    int missile_last_frame;
    int first_record; /* what scAnalyzeScriptCf reports, 0 for none */
    int actor_tables; /* one for each command that starts a scheduler */
    int light_downs;  /* EFFECT and the first half of EFFECT3 dim the map */
} RefProgram;

static int ref_address(int value) {
    return value == 0xFFFF ? 0 : value;
}

static void ref_program(const unsigned char *table, int words, int variant, int single_variant, RefProgram *out) {
    int pc = word(table, word(table, 0));

    memset(out, 0, sizeof(*out));
    out->supported = 1;
    /* The engine's direct reading of the first command. */
    if (word(table, 8) == 60)
        out->first_record = ref_address(word(table, 9));
    else if (word(table, 8) == 61) {
        if (variant < (short)word(table, 9))
            out->first_record = ref_address(word(table, 10 + variant));
    } else if (word(table, 8) == 62)
        out->first_record = ref_address(word(table, 10));

    while (pc > 0 && pc < words && out->commands < 256) {
        int op = word(table, pc++);
        int n;

        out->commands++;
        if (op >= 0 && op < 73)
            out->counts[op]++;
        if (op == 4)
            return;
        switch (op) {
        case 15: break;
        case 52:
            pc++;
            out->yield_pc[out->yields++] = pc;
            break;
        case 54: out->yield_pc[out->yields++] = pc; break;
        case 60:
            n = ref_address(word(table, pc++));
            if (n != 0) {
                out->scheduler_record[out->scheduler_count] = n;
                out->scheduler_delay_number[out->scheduler_count++] = 0;
                out->actor_tables++;
                out->light_downs++;
            }
            break;
        case 61: {
            int count = word(table, pc++);
            int selector = single_variant ? 1 : variant;
            n = selector < count ? ref_address(word(table, pc + selector)) : 0;
            pc += count;
            if (n != 0) {
                out->scheduler_record[out->scheduler_count] = n;
                out->scheduler_delay_number[out->scheduler_count++] = 0;
                out->actor_tables++;
            }
            break;
        }
        case 62: {
            int number = word(table, pc++) & 0x3FFF;
            int first = ref_address(word(table, pc++));
            int second = ref_address(word(table, pc++));
            out->scheduler_record[out->scheduler_count] = first != 0 ? first : -1;
            out->scheduler_from_effect3_first[out->scheduler_count] = 1;
            out->scheduler_delay_number[out->scheduler_count++] = 0;
            out->scheduler_record[out->scheduler_count] = second != 0 ? second : -1;
            out->scheduler_delay_number[out->scheduler_count++] = number;
            out->actor_tables++;
            out->light_downs++;
            break;
        }
        case 72:
            pc++; /* the delay number, then as MISSILE */
        /* fallthrough */
        case 71:
            n = ref_address(word(table, pc++));
            if (n != 0 && out->missile_count < 4) {
                int entry = n + 12;
                int entries = 0;
                while (entry + 6 <= words && (short)word(table, entry) < 1024) {
                    out->missile_last_frame = (short)word(table, entry);
                    entries++;
                    entry += 6;
                }
                out->missile_block[out->missile_count] = n;
                out->missile_entries[out->missile_count++] = entries;
            }
            break;
        default: out->supported = 0; return;
        }
    }
    out->supported = 0;
}

/* ---- Loaded regions: the bytes must stay as they were read ---- */
typedef struct Region {
    const unsigned char *data;
    int size;
    unsigned long long hash;
    char name[64];
} Region;

static Region regions[64];
static int region_count;

static void region_add(const void *data, int size, const char *name) {
    Region *r = &regions[region_count++];
    r->data = data;
    r->size = size;
    r->hash = hash_bytes(data, (size_t)size);
    snprintf(r->name, sizeof(r->name), "%s", name);
}

static void regions_verify(const char *when) {
    int changed = 0;
    for (int i = 0; i < region_count; i++)
        if (hash_bytes(regions[i].data, (size_t)regions[i].size) != regions[i].hash) {
            printf("changed %s: %s\n", when, regions[i].name);
            changed++;
        }
    CHECK_INT(changed, 0);
    printf("%s: %d loaded files hashed again, %d changed\n", when, region_count, changed);
}

static int round_sector(int bytes) {
    return (bytes + SECTOR - 1) & -SECTOR;
}

static int wait_reads(void) {
    int turns = 0;
    while ((x1_srsLeaveCdRead() > 0 || x1_xglCdSync() != 0) && turns < 200000) {
        x1_xglSleep();
        turns++;
    }
    return turns;
}

/* ---- The pool ---- */
static void test_pool(void) {
    X1SmInfo info;
    void *a;
    void *b;
    void *c;
    void *d;
    void *e;
    unsigned int unit;

    x1_smInitilize(pool, POOL_BYTES);
    x1_smGetInfo(&info);
    unit = SECTOR / info.cellBytes;
    CHECK_INT(SECTOR % info.cellBytes, 0);
    CHECK_INT(info.totalCells, POOL_BYTES / info.cellBytes);
    CHECK_INT(info.freeBlocks, 1);
    CHECK_INT(info.usedBlocks, 0);
    CHECK_INT(info.freeCells, info.totalCells - 1);
    CHECK_INT(info.damaged, 0);

    /* A request is rounded up to 2048 bytes and costs one cell for its header. */
    a = x1_smAlloc(1);
    b = x1_smAlloc(SECTOR + 1);
    c = x1_smAlloc(SECTOR);
    d = x1_smAlloc(3 * SECTOR);
    CHECK(a && b && c && d);
    CHECK(inside_pool(a) && inside_pool(b) && inside_pool(c) && inside_pool(d));
    CHECK_INT((size_t)((unsigned char *)a - pool) % 16, 0);
    CHECK_INT((unsigned char *)b - (unsigned char *)a, SECTOR + info.cellBytes);
    CHECK_INT((unsigned char *)c - (unsigned char *)b, 2 * SECTOR + info.cellBytes);
    CHECK_INT((unsigned char *)d - (unsigned char *)c, SECTOR + info.cellBytes);
    memset(a, 0x11, SECTOR);
    memset(b, 0x22, 2 * SECTOR);
    memset(c, 0x33, SECTOR);
    memset(d, 0x44, 3 * SECTOR);
    x1_smGetInfo(&info);
    CHECK_INT(info.usedBlocks, 4);
    CHECK_INT(info.usedCells, 7 * unit);
    CHECK_INT(info.freeBlocks, 1);
    CHECK_INT(info.freeCells, info.totalCells - 7 * unit - 5);
    CHECK_INT(info.damaged, 0);

    /* Two holes, of two units and of one. The smallest block that fits is taken. */
    x1_smFree(b);
    x1_smFree(0);
    x1_smGetInfo(&info);
    CHECK_INT(info.usedBlocks, 3);
    CHECK_INT(info.freeBlocks, 2);
    e = x1_smAlloc(SECTOR);
    CHECK(e == b); /* the hole of two units is split, the large rest is left alone */
    x1_smGetInfo(&info);
    CHECK_INT(info.freeBlocks, 2);
    x1_smFree(c);
    /* The freed block joins the free rest of the hole in front of it. */
    x1_smGetInfo(&info);
    CHECK_INT(info.freeBlocks, 2);
    CHECK_INT(info.usedBlocks, 3);
    CHECK_INT(info.usedCells, 5 * unit);
    c = x1_smAlloc(2 * SECTOR - 16);
    CHECK_INT((unsigned char *)c - (unsigned char *)e, SECTOR + info.cellBytes);
    x1_smGetInfo(&info);
    /* It fits the joined hole but for the header's cell that the join gave back. */
    CHECK_INT(info.usedBlocks, 4);
    CHECK_INT(info.damaged, 0);

    /* No room: null, and nothing changes. */
    {
        X1SmInfo before;
        X1SmInfo after;
        x1_smGetInfo(&before);
        CHECK(x1_smAlloc(POOL_BYTES) == 0);
        x1_smGetInfo(&after);
        CHECK(memcmp(&before, &after, sizeof(before)) == 0);
    }

    x1_smFree(a);
    x1_smFree(e);
    x1_smFree(d);
    x1_smFree(c);
    x1_smGetInfo(&info);
    CHECK_INT(info.usedBlocks, 0);
    CHECK_INT(info.freeBlocks, 1);
    CHECK_INT(info.freeCells, info.totalCells - 1);
    CHECK_INT(info.largestFreeCells, info.totalCells - 1);

    /* The pool of 425 units holds 424 units of data, as the original's did. */
    CHECK(x1_smAlloc(POOL_UNITS * SECTOR) == 0);
    a = x1_smAlloc((POOL_UNITS - 1) * SECTOR);
    CHECK(a != 0);
    x1_smFree(a);
    /* The engine's largest set: 34 blocks that fill 424 units. */
    {
        void *blocks[34];
        int ok = 1;
        for (int i = 0; i < 33; i++) {
            blocks[i] = x1_smAlloc(12 * SECTOR);
            ok = ok && blocks[i] != 0;
        }
        blocks[33] = x1_smAlloc((POOL_UNITS - 1 - 33 * 12) * SECTOR);
        ok = ok && blocks[33] != 0;
        CHECK(ok);
        CHECK(x1_smAlloc(1) == 0);
        for (int i = 0; i < 34; i += 2)
            x1_smFree(blocks[i]);
        for (int i = 1; i < 34; i += 2)
            x1_smFree(blocks[i]);
    }
    x1_smGetInfo(&info);
    CHECK_INT(info.freeBlocks, 1);
    CHECK_INT(info.freeCells, info.totalCells - 1);
    printf("pool: %u bytes, %u cells of %u bytes, %u cells in a request unit\n", (unsigned)POOL_BYTES, info.totalCells,
           info.cellBytes, unit);
}

/* ---- The number tables, which need no file ---- */
static void test_number_tables(void) {
    int character = -1;
    int type = -1;

    CHECK(x1_srsAnalyzeEftNo(2600, &character, &type) == 0);
    CHECK_INT(type, SRS_RES_IMAGE);
    CHECK(x1_srsAnalyzeEftNo(2801, &character, &type) == 0);
    CHECK_INT(type, SRS_RES_WEAPON);
    CHECK_INT(character, 17);
    CHECK_STR(x1_srsAnalyzeEftNo(600, &character, &type), "cf_def");
    CHECK_INT(type, SRS_RES_CF_IMAGE);
    CHECK(x1_srsAnalyzeEftNo(1000, &character, &type) == 0);
    CHECK_INT(type, SRS_RES_EFFECT);
    CHECK(x1_srsAnalyzeEftNo(2000, &character, &type) == 0);
    CHECK_INT(type, SRS_RES_BATTLE_IMAGE);
    CHECK(x1_srsAnalyzeEftNo(2205, &character, &type) == 0);
    CHECK_INT(character, 2);
    CHECK(x1_srsAnalyzeEftNo(3042, &character, &type) == 0);
    CHECK_INT(type, SRS_RES_BATTLE_IMAGE);
    /* The party's ranges: the combo and alternate ranges name the character's pack. */
    CHECK_STR(x1_srsAnalyzeEftNo(1, &character, &type), "shion");
    CHECK_INT(character, 3);
    CHECK_INT(type, SRS_RES_WEAPON);
    CHECK_STR(x1_srsAnalyzeEftNo(2501, &character, &type), "shion");
    CHECK(x1_srsAnalyzeEftNo(7, &character, &type) == 0);
    CHECK_INT(character, 3);
    CHECK_INT(type, SRS_RES_BATTLE_IMAGE);
    /* Enemy groups and bosses. */
    CHECK_STR(x1_srsAnalyzeEftNo(267, &character, &type), "guno_001");
    CHECK_INT(character, 34);
    CHECK_INT(type, SRS_RES_COMBO);
    CHECK(x1_srsAnalyzeEftNo(2326, &character, &type) == 0);
    CHECK_INT(character, 151);
    CHECK_INT(type, SRS_RES_BATTLE_IMAGE);
    CHECK_STR(x1_srsAnalyzeEftNo(2681, &character, &type), "boss_001");
    CHECK_INT(type, SRS_RES_COMBO);
    /* Numbers that are no effect. */
    CHECK(x1_srsAnalyzeEftNo(0, &character, &type) == 0);
    CHECK_INT(character, 0);
    CHECK_INT(type, SRS_RES_BATTLE_IMAGE);
    CHECK(x1_srsAnalyzeEftNo(-5, &character, &type) == 0);
    CHECK(x1_srsAnalyzeEftNo(0xC00, &character, &type) == 0);
    CHECK_INT(type, SRS_RES_BATTLE_IMAGE);

    CHECK_INT(x1_srsGetEffectType(2600), SRS_RES_IMAGE);
    CHECK_INT(x1_srsGetEffectType(50), SRS_RES_WEAPON);
    CHECK_INT(x1_srsGetEffectType(2100), SRS_RES_BATTLE_IMAGE);
    CHECK_INT(x1_srsGetEffectType(300), SRS_RES_COMBO);
    CHECK_INT(x1_srsGetEffectType(2850), SRS_RES_WEAPON);
    CHECK_INT(x1_srsGetEffectType(700), SRS_RES_CF_IMAGE);
    CHECK_INT(x1_srsGetEffectType(1500), SRS_RES_BATTLE_IMAGE);

    CHECK_INT(x1_srsGetEffect2Idx(601), 0);
    CHECK_INT(x1_srsGetEffect2Idx(602), 1);
    CHECK_INT(x1_srsGetEffect2Idx(2605), 5);
    CHECK_INT(x1_srsGetEffect2Idx(2905), 100);
    CHECK_INT(x1_srsGetEffect2Idx(1500), 0);

    CHECK_INT(x1_srsWeapon2EffectID(70), 2801);
    CHECK_INT(x1_srsWeapon2EffectID(109), 2859);
    CHECK_INT(x1_srsWeapon2EffectID(0), -1);
    CHECK_INT(x1_srsWeapon2EffectID(69), -1);
    CHECK_INT(x1_srsEftNo2WeaponID(2802), 70);
    CHECK_INT(x1_srsEftNo2WeaponID(2902), 70);
    CHECK_INT(x1_srsEftNo2WeaponID(2999), 0);
    CHECK_INT(x1_srsEftNoWeaponEffectID(2807), 2805);
    CHECK_INT(x1_srsEftNoWeaponEffectID(2799), 0);
    CHECK_INT(x1_srsGetWeaponEffectIdx(2860), 44);
    CHECK_INT(x1_srsGetWeaponEffectIdx(2868), -1);
    CHECK_INT(x1_srsGetBossWaitEftNo(151), 2681);
    CHECK_INT(x1_srsGetBossWaitEftNo(186), 2738);
    CHECK_INT(x1_srsGetBossWaitEftNo(150), 0);
    CHECK_INT(x1_srsGetBossWaitEftNo(187), 0);
    CHECK(x1_srsGetComboData(3) != 0 && strcmp(*x1_srsGetComboData(3), "shion") == 0);
    CHECK(x1_srsGetComboData(13) == 0);
    CHECK(x1_srsGetComboData(195) == 0);
}

/* ---- The chunk list of a loaded file against the second reading ---- */
static void check_chunks(const void *loaded, const RefFile *ref) {
    const X1EffectChunk *c;
    int index = 0;
    int same = 1;
    int scripts = 0;

    for (c = x1_effect_chunk_first(loaded, (size_t)ref->size); c != 0;
         c = x1_effect_chunk_next(loaded, (size_t)ref->size, c), index++) {
        const RefChunk *r;
        if (index >= ref->chunk_count) {
            same = 0;
            break;
        }
        r = &ref->chunks[index];
        if ((const unsigned char *)c - (const unsigned char *)loaded != r->offset || c->kind != r->kind ||
            (c->typeFlags & 0xFF) != r->id || (int)c->byteSize != r->bytes || strncmp(c->name, r->name, 44) != 0)
            same = 0;
        if (r->table_offset != 0) {
            scripts++;
            if ((const unsigned char *)x1_effect_chunk_script(c) != (const unsigned char *)loaded + r->table_offset ||
                x1_effect_chunk_script_words(c) != r->table_words)
                same = 0;
        } else if (x1_effect_chunk_script(c) != 0 || x1_effect_chunk_script_words(c) != 0)
            same = 0;
    }
    CHECK(same);
    CHECK_INT(index, ref->chunk_count);
    CHECK_INT(scripts, ref->scripts);
    CHECK(ref->ended);
    /* Without a limit the walk is the same, and a limit that cuts the file stops it. */
    index = 0;
    for (c = x1_effect_chunk_first(loaded, 0); c != 0; c = x1_effect_chunk_next(loaded, 0, c))
        index++;
    CHECK_INT(index, ref->chunk_count);
    if (ref->chunk_count > 2) {
        index = 0;
        for (c = x1_effect_chunk_first(loaded, (size_t)ref->size - 0x40); c != 0;
             c = x1_effect_chunk_next(loaded, (size_t)ref->size - 0x40, c))
            index++;
        CHECK_INT(index, ref->chunk_count - 1);
    }
    CHECK(x1_effect_chunk_first(loaded, 0x3F) == 0);
}

static RefFile common_ref;

/* ---- Running one effect's script ---- */
static struct {
    int effects;
    int commands;
    int schedulers;
    int yields;
    int missile_blocks;
    int missile_spawns;
    int frames;
    int unsupported;
    int unresolved;
} totals;

static char source_object[8];
static char target_object[8];

/* Runs effect number n to its end and compares what the machine did with the second
 * reading of its table. table is where the table is in the loaded file. */
static void run_effect(int n, const RefFile *ref, const RefChunk *chunk, const unsigned char *loaded) {
    const unsigned char *ref_table = ref->bytes + chunk->table_offset;
    const short *expected_table = (const short *)(loaded + chunk->table_offset);
    RefProgram program;
    ScriptTaskParameters request;
    ScriptTask *task;
    short *analysed;
    int offset = -1;
    int handle;
    int script;
    int yields = 0;
    int last_yield_pc = -1;
    int yield_same = 1;
    int frames = 0;
    int ambient_off_before = ambient_off;
    int ambient_on_before = ambient_on;
    int actor_builds_before = actor_table_builds;
    int variant = x1_srsGetEffect2Idx(n);
    int single_variant = n >= 2900 && n < 2999;

    /* The header of every table. */
    CHECK_INT(word(ref_table, 0), 3);
    CHECK_INT(word(ref_table, 3), 8);
    ref_program(ref_table, chunk->table_words, variant, single_variant, &program);
    if (!program.supported) {
        totals.unsupported++;
        printf("effect %d (%s): a command outside the nine shipped ones, not run\n", n, chunk->name);
        return;
    }

    /* The engine's direct reading of the first scheduler record. */
    analysed = x1_scAnalyzeScriptCf(n, &offset);
    if (program.first_record != 0) {
        CHECK(analysed == expected_table);
        CHECK_INT(offset, program.first_record);
    } else {
        CHECK(analysed == 0);
        CHECK_INT(offset, 0);
    }

    scheduler_count = 0;
    spawn_count = 0;
    frame_now = 0;
    memset(&request, 0, sizeof(request));
    request.source = source_object;
    request.target = target_object;
    request.effect_no = (short)n;
    request.scheduler_halfword = 7;
    request.missile_subtype = 2;
    handle = x1_scCreateScript(&request);
    CHECK(handle >= 0);
    if (handle < 0) {
        totals.unresolved++;
        return;
    }
    script = handle >> 8;
    CHECK_INT(handle & 0xFF, 0);
    CHECK(x1__scriptWork[script].dataTable == expected_table);
    CHECK_INT(x1__scriptWork[script].event, n);
    CHECK_INT(x1__scriptWork[script].activeTasks, 1);
    task = x1_scGetTaskAdr(script, 0);
    CHECK_INT(task->script_pc[0], 8);
    CHECK(task->parameters.source == source_object && task->parameters.target == target_object);

    while (frames < MAX_FRAMES) {
        frame_now = frames;
        x1_scExecEffect();
        frames++;
        if (task->flags == 0)
            break;
        if ((task->flags & SCRIPT_TASK_WAITING) && task->script_pc[0] != last_yield_pc) {
            last_yield_pc = task->script_pc[0];
            if (yields >= program.yields || program.yield_pc[yields] != last_yield_pc)
                yield_same = 0;
            yields++;
        }
    }
    CHECK(task->flags == 0);
    CHECK_INT(task->script_pc[0], -1);
    CHECK_INT(yields, program.yields);
    CHECK(yield_same);
    CHECK_INT(x1__scriptWork[script].activeTasks, 0);

    /* The schedulers, in the order of the program. */
    CHECK_INT(scheduler_count, program.scheduler_count);
    {
        int same = scheduler_count == program.scheduler_count;
        for (int i = 0; same && i < scheduler_count; i++) {
            const TestScheduler *s = &schedulers[i];
            if (s->record != program.scheduler_record[i] || s->table != expected_table || s->effect_no != n ||
                s->delay != 0)
                same = 0;
            /* The first scheduler of EFFECT3 is started without the target, which is
             * put back for the second one. */
            if (program.scheduler_from_effect3_first[i] ? s->target != 0 : s->target != target_object)
                same = 0;
            if (s->with_delay_call != (i > 0 && program.scheduler_from_effect3_first[i - 1]))
                same = 0;
        }
        CHECK(same);
    }
    CHECK(task->parameters.target == target_object);
    CHECK_INT(task->parameters.scheduler_halfword, 7);
    CHECK_INT(actor_table_builds - actor_builds_before, program.actor_tables);
    /* The map light goes down for each scheduler of EFFECT and of the first half of
     * EFFECT3, and comes back at the end of each WAITEFT. */
    CHECK_INT(ambient_on - ambient_on_before, program.light_downs);
    CHECK_INT(ambient_off - ambient_off_before, program.counts[52]);

    /* The missiles: one request for each entry of each block, at the entry's frame. */
    {
        int expected_spawns = 0;
        for (int i = 0; i < program.missile_count; i++)
            expected_spawns += program.missile_entries[i];
        CHECK_INT(spawn_count, expected_spawns);
        if (program.missile_count == 1 && spawn_count == expected_spawns && spawn_count <= 64) {
            const unsigned char *block = ref_table + 2 * program.missile_block[0];
            int same = 1;
            int first_frame = spawn_frames[0] - (short)rd16(block + 24);
            for (int i = 0; i < spawn_count; i++) {
                const unsigned char *entry = block + 24 + 12 * i;
                const MissileSpawn *s = &spawns[i];
                int kind = (short)rd16(block + 6);
                int expected_type;
                if (kind == 529)
                    kind = 527; /* the request's subtype is 2 */
                if (kind & 0x200)
                    expected_type = kind - 505;
                else if (kind & 0x100)
                    expected_type = kind - 249;
                else if (kind & 0x400)
                    expected_type = kind - 1024;
                else if (kind == 5)
                    expected_type = 0;
                else
                    expected_type = 22;
                if (s->command_value != (short)rd16(block) || s->command_type != expected_type ||
                    s->spawn_parameter != rd16(entry + 10) || s->spawn_context0 != source_object ||
                    s->spawn_context1 != target_object || spawn_frames[i] - first_frame != (short)rd16(entry) ||
                    s->tail_parameters[0] != rd16(block + 24 + 8) || s->tail_parameters[1] != rd16(block + 24 + 10))
                    same = 0;
                if ((int)(s->position[0] * 100.0f + (s->position[0] < 0 ? -0.5f : 0.5f)) != (short)rd16(entry + 4) ||
                    (int)(s->position[1] * 100.0f + (s->position[1] < 0 ? -0.5f : 0.5f)) != (short)rd16(entry + 6) ||
                    (int)(s->position[2] * 100.0f + (s->position[2] < 0 ? -0.5f : 0.5f)) != (short)rd16(entry + 8) ||
                    s->position[3] != 1.0f)
                    same = 0;
                /* The block's two images: a reference with bit 0x100 names a chunk of
                 * the common pack by its id, and the request carries that chunk's data. */
                for (int k = 0; k < 2; k++) {
                    int reference = (int)rd16(block + 2 + 2 * k);
                    const void *got = k == 0 ? s->primary_image_data : s->secondary_image_data;
                    if ((reference & 0x100) && (short)reference > 0) {
                        const RefChunk *named = ref_chunk_by_id(&common_ref, reference & 0xFF);
                        const void *expected =
                            named ? (const unsigned char *)x1__srsMemRes.x1_image + named->offset + 0x40 : 0;
                        if (got != expected)
                            same = 0;
                        if (i == 0)
                            printf("effect %d: missile image %d is reference 0x%04x, %s of the common pack\n", n, k,
                                   reference, named ? named->name : "nothing");
                    }
                }
            }
            CHECK(same);
        }
        totals.missile_spawns += spawn_count;
    }

    /* One more frame: a script without tasks is destroyed. */
    frame_now = frames;
    x1_scExecEffect();
    CHECK(x1__scriptWork[script].dataTable == 0);
    CHECK_INT(x1__scriptWork[script].dataIndex, -1);

    totals.effects++;
    totals.commands += program.commands;
    totals.schedulers += scheduler_count;
    totals.yields += yields;
    totals.missile_blocks += program.missile_count;
    totals.frames += frames;
}

/* The effect number of a script chunk: the first number whose name is the chunk's name
 * without its extension. 0 when the name table has no such name. */
static int chunk_effect_number(const RefChunk *chunk, const unsigned char *names) {
    char name[48];
    char *dot;

    snprintf(name, sizeof(name), "%s", chunk->name);
    dot = strrchr(name, '.');
    if (dot)
        *dot = 0;
    for (int n = 1; n < NAME_ENTRIES; n++)
        if (strncmp((const char *)names + n * NAME_BYTES, name, NAME_BYTES) == 0)
            return n;
    return 0;
}

static unsigned char *name_table;

/* Runs every script of a loaded file. Returns the number of scripts run. */
static int run_file_scripts(const RefFile *ref, const unsigned char *loaded) {
    int run = 0;

    for (int i = 0; i < ref->chunk_count; i++) {
        const RefChunk *chunk = &ref->chunks[i];
        int n;
        int before = totals.effects;
        if (chunk->table_offset == 0)
            continue;
        n = chunk_effect_number(chunk, name_table);
        CHECK(n != 0);
        if (n == 0)
            continue;
        CHECK_INT(x1_srsEffectNameToID((char *)(name_table + n * NAME_BYTES)), n);
        run_effect(n, ref, chunk, loaded);
        run += totals.effects - before;
    }
    return run;
}

/* ---- The common data and the name table ---- */
static RefFile field_ref;

static void test_common(void) {
    int size = 0;
    int named = 0;
    int same = 1;
    X1SmInfo info;

    x1_sresInitMemoryRes();
    x1_srsInitCdRead();
    x1_scInitScript();
    CHECK(x1__srsMemRes.x1_image == 0);
    x1_sresLoadCommonMemory();
    CHECK_INT(x1_srsLeaveCdRead(), 0);

    /* The name table. */
    name_table = ref_load("data\\simajiri\\seffect.esp", &size);
    CHECK(name_table != 0);
    CHECK_INT(size, NAME_ENTRIES * NAME_BYTES);
    if (!name_table)
        return;
    for (int n = 0; n < NAME_ENTRIES; n++) {
        const char *entry = (const char *)name_table + n * NAME_BYTES;
        if (entry[0] != 0)
            named++;
        if (x1_sefGetEffectName(n) == 0 || memcmp(x1_sefGetEffectName(n), entry, NAME_BYTES) != 0)
            same = 0;
        if (x1_srsGetEsdData2(n) != x1_sefGetEffectName(n))
            same = 0;
        /* The entry a number reads is that of the first number of its group. */
        if (x1_srsGetEsdData(n) != x1_sefGetEffectName(n - x1_srsGetEffect2Idx(n)))
            same = 0;
    }
    CHECK(same);
    CHECK_INT(named, 1631);
    CHECK_STR(x1_srsGetEsdData(2801), "sud00");
    CHECK_STR(x1_srsGetEsdData(2800), "weapontop");
    CHECK_STR(x1_srsGetEffectName(2801), "esd/sud00.esd");
    CHECK_STR(x1_srsGetEffectName2(2801), "esp/sud00.esp");
    CHECK_STR(x1_srsGetEffectName(2901), "esd/sud00.esd");
    CHECK_INT(x1_srsEffectNameToID("sud00"), 2801);
    CHECK_INT(x1_srsEffectNameToID("combotop"), 0); /* number 0 is never searched */
    CHECK_INT(x1_srsEffectNameToID("comboend"), 99);
    /* Names and numbers that do not exist. */
    CHECK_INT(x1_srsEffectNameToID("no_such_effect"), 0);
    CHECK_INT(x1_srsEffectNameToID(0), 0);
    CHECK(x1_srsGetEsdData(-1) == 0);
    CHECK(x1_srsGetEsdData(0xC00) == 0);
    CHECK(x1_srsGetEsdData2(0xC00) == 0);
    CHECK(x1_sefGetEffectName(-1) == 0);
    CHECK(x1_srsGetEffectName(0xC00) == 0);
    CHECK(x1_srsGetEffectName2(0xC00) == 0);
    {
        int unnamed = 0;
        for (int n = 1000; n < 2000 && unnamed == 0; n++)
            if (name_table[n * NAME_BYTES] == 0)
                unnamed = n;
        CHECK(unnamed != 0);
        CHECK(x1_srsGetEffectName(unnamed) == 0);
        CHECK_INT(x1_srsLoadEffectData(pool, unnamed), -1);
        /* A field effect without a name is not loaded. */
        CHECK_INT(x1_srsFileLoadCf(0, unnamed), 0);
        /* A number behind the name table has no script. */
        {
            ScriptTaskParameters request;
            int offset = 5;
            memset(&request, 0, sizeof(request));
            request.effect_no = 0xC00;
            CHECK_INT(x1_scCreateScript(&request), -1);
            CHECK(x1_scAnalyzeScriptCf(0xC00, &offset) == 0);
            CHECK_INT(offset, 0);
            for (int i = 0; i < SCRIPT_COUNT; i++) {
                checks++;
                if (x1__scriptWork[i].dataTable != 0 || x1__scriptWork[i].activeTasks != 0)
                    failures++;
            }
        }
        printf("name table: %d of %d entries named, first unnamed field number %d\n", named, NAME_ENTRIES, unnamed);
    }

    /* The common pack. */
    CHECK(ref_open(&common_ref, "data\\simajiri\\esp\\default.esp"));
    CHECK(x1__srsMemRes.x1_image != 0 && inside_pool(x1__srsMemRes.x1_image));
    if (!common_ref.bytes || !x1__srsMemRes.x1_image)
        return;
    CHECK(memcmp(x1__srsMemRes.x1_image, common_ref.bytes, (size_t)common_ref.size) == 0);
    region_add(x1__srsMemRes.x1_image, common_ref.size, common_ref.path);
    CHECK_INT(mapper_adds, 1);
    CHECK(lists[SRS_RES_IMAGE].file == x1__srsMemRes.x1_image);
    CHECK_INT(lists[SRS_RES_IMAGE].height, 3000);
    x1_smGetInfo(&info);
    CHECK_INT(info.usedBlocks, 1);
    CHECK_INT(info.usedCells * info.cellBytes, 0x25800);
    check_chunks(x1__srsMemRes.x1_image, &common_ref);
    CHECK_INT(common_ref.kinds[7], 32);
    CHECK_INT(common_ref.kinds[3], 27);
    CHECK_INT(common_ref.kinds[6], 10);
    CHECK_INT(common_ref.kinds[9], 10);
    CHECK_INT(common_ref.kinds[10], 10);
    CHECK_INT(lists[SRS_RES_IMAGE].count, common_ref.chunk_count - 2);
    printf("%s: %d bytes, %d chunks (%d images, %d colour tables, %d models, %d texture sets, %d scripts)\n",
           common_ref.path, common_ref.size, common_ref.chunk_count, common_ref.kinds[7], common_ref.kinds[3],
           common_ref.kinds[6], common_ref.kinds[9], common_ref.kinds[10]);

    /* A second call loads nothing. */
    x1_sresLoadCommonMemory();
    CHECK_INT(mapper_adds, 1);
    x1_smGetInfo(&info);
    CHECK_INT(info.usedBlocks, 1);

    printf("%s: %d scripts run\n", common_ref.path, run_file_scripts(&common_ref, x1__srsMemRes.x1_image));
}

/* ---- The field: the common field pack and effects loaded one by one ---- */
static const char *const field_names[] = {"eve003", "eve116", "eve119", "eve172", "ef30205a", "ef30106"};
#define FIELD_COUNT (int)(sizeof(field_names) / sizeof(field_names[0]))

static void test_field(void) {
    X1SmInfo info;
    int used_before;
    int slots = 0;
    int adds_before;

    x1_sresLoadCfMemory();
    CHECK(ref_open(&field_ref, "data\\simajiri\\esp\\cf_def.esp"));
    CHECK(x1__srsMemRes.cfImage != 0 && inside_pool(x1__srsMemRes.cfImage));
    if (!field_ref.bytes || !x1__srsMemRes.cfImage)
        return;
    CHECK(memcmp(x1__srsMemRes.cfImage, field_ref.bytes, (size_t)field_ref.size) == 0);
    region_add(x1__srsMemRes.cfImage, field_ref.size, field_ref.path);
    CHECK(lists[SRS_RES_CF_IMAGE].file == x1__srsMemRes.cfImage);
    CHECK_INT(lists[SRS_RES_CF_IMAGE].height, 3500);
    check_chunks(x1__srsMemRes.cfImage, &field_ref);
    CHECK_INT(field_ref.kinds[7], 14);
    CHECK_INT(field_ref.kinds[3], 14);
    CHECK_INT(field_ref.kinds[6], 20);
    CHECK_INT(field_ref.kinds[10], 37);
    printf("%s: %d bytes, %d chunks (%d images, %d colour tables, %d models, %d scripts)\n", field_ref.path,
           field_ref.size, field_ref.chunk_count, field_ref.kinds[7], field_ref.kinds[3], field_ref.kinds[6],
           field_ref.kinds[10]);
    printf("%s: %d scripts run\n", field_ref.path, run_file_scripts(&field_ref, x1__srsMemRes.cfImage));

    /* Effects of the first scenes' resource scripts, one file each. */
    for (int i = 0; i < FIELD_COUNT; i++) {
        char path[96];
        char name[32];
        RefFile ref;
        int n;
        int character;
        int type;
        int result;

        snprintf(name, sizeof(name), "%s", field_names[i]);
        snprintf(path, sizeof(path), "data\\simajiri\\esd\\%s.esd", name);
        n = x1_srsEffectNameToID(name);
        CHECK(n != 0);
        CHECK(ref_open(&ref, path));
        if (n == 0 || !ref.bytes)
            continue;
        x1_srsAnalyzeEftNo(n, &character, &type);
        x1_smGetInfo(&info);
        used_before = (int)info.usedBlocks;
        adds_before = mapper_adds;
        result = x1_srsFileLoadCf(0, n);
        if (type == SRS_RES_CF_IMAGE) {
            /* A number of the common field pack is not loaded by itself. */
            CHECK_INT(result, SRS_RES_CF_IMAGE);
            x1_smGetInfo(&info);
            CHECK_INT(info.usedBlocks, used_before);
            printf("%s: effect %d, in the common field pack\n", path, n);
        } else {
            void *data = x1__srsMemRes.effectData[slots];
            CHECK_INT(type, SRS_RES_EFFECT);
            CHECK_INT(result, round_sector(ref.size));
            CHECK(data != 0 && inside_pool(data));
            CHECK_INT(x1__srsMemRes.no[SRS_RES_EFFECT + slots], n);
            CHECK_INT(x1__srsMemRes.pending[SRS_RES_EFFECT + slots], 0);
            CHECK_INT(mapper_adds, adds_before + 1);
            CHECK(lists[SRS_RES_EFFECT + slots].file == data);
            CHECK_INT(lists[SRS_RES_EFFECT + slots].height, 3600);
            CHECK_INT(x1_sefSearchMapperIndex(n), SRS_RES_EFFECT + slots);
            x1_smGetInfo(&info);
            CHECK_INT(info.usedBlocks, used_before + 1);
            if (data) {
                CHECK(memcmp(data, ref.bytes, (size_t)ref.size) == 0);
                region_add(data, ref.size, path);
                check_chunks(data, &ref);
                CHECK_INT(ref.scripts, 1);
                CHECK_INT(ref.chunks[1].kind, 5);
                CHECK_INT(run_file_scripts(&ref, data), 1);
                printf("%s: effect %d, %d bytes, %d chunks, script of %d words\n", path, n, ref.size, ref.chunk_count,
                       ref.chunks[1].table_words);
            }
            /* A second load of the same number does nothing. */
            CHECK_INT(x1_srsFileLoadCf(0, n), 0);
            x1_smGetInfo(&info);
            CHECK_INT(info.usedBlocks, used_before + 1);
            slots++;
        }
        ref_close(&ref);
    }

    /* A number of another category is refused, and so is a marker without a file. */
    CHECK_INT(x1_srsFileLoadCf(0, 2000), -1);
    CHECK_INT(x1_srsFileLoadCf(0, 1999), -1);
    CHECK_INT(x1_srsMemoryLoadCf(pool, 2000, 64), -1);
    CHECK_INT(x1_srsMemoryLoadCf(pool, 700, 64), SRS_RES_CF_IMAGE);

    /* Effects that a scene archive already holds in memory are copied into the pool,
     * until the 24 slots are taken. */
    {
        RefFile small;
        int taken = 0;
        CHECK(ref_open(&small, "data\\simajiri\\esd\\ef30205a.esd"));
        for (int i = 0; i < SRS_EFFECT_SLOTS; i++)
            if (x1__srsMemRes.effectData[i] != 0)
                taken++;
        CHECK_INT(taken, slots);
        CHECK_INT(x1_srsMemoryLoadCf(small.bytes, 1900, 0), -1);
        for (int i = 0; taken < SRS_EFFECT_SLOTS; i++, taken++) {
            int slot = taken;
            CHECK_INT(x1_srsMemoryLoadCf(small.bytes, 1900 + i, small.size), small.size);
            CHECK(x1__srsMemRes.effectData[slot] != 0 && inside_pool(x1__srsMemRes.effectData[slot]));
            if (x1__srsMemRes.effectData[slot] == 0)
                break;
            CHECK(memcmp(x1__srsMemRes.effectData[slot], small.bytes, (size_t)small.size) == 0);
            CHECK(x1__srsMemRes.effectData[slot] != (void *)small.bytes);
            CHECK_INT(x1__srsMemRes.no[SRS_RES_EFFECT + slot], 1900 + i);
            CHECK(lists[SRS_RES_EFFECT + slot].file == x1__srsMemRes.effectData[slot]);
            if (i == 0)
                region_add(x1__srsMemRes.effectData[slot], small.size, "copy of ef30205a.esd");
        }
        CHECK_INT(x1_srsMemoryLoadCf(small.bytes, 1900, small.size), 0);  /* already there */
        CHECK_INT(x1_srsMemoryLoadCf(small.bytes, 1990, small.size), -1); /* no slot left */
        CHECK_INT(x1_srsFileLoadCf(0, 1990), x1_srsGetEffectName(1990) ? -1 : 0);
        x1_smGetInfo(&info);
        CHECK_INT(info.usedBlocks, 2 + SRS_EFFECT_SLOTS);
        CHECK_INT(info.damaged, 0);
        printf("field: %d effects from files, %d copies from memory, pool has %u used blocks, %u free cells\n", slots,
               SRS_EFFECT_SLOTS - slots, info.usedBlocks, info.freeCells);
        ref_close(&small);
    }

    regions_verify("after the field scripts");

    /* Leaving the field: the effects go, the common field pack stays, then goes too. */
    {
        int deletes_before = mapper_deletes;
        x1_sresFreeReloaderMemory(0);
        CHECK_INT(mapper_deletes - deletes_before, SRS_EFFECT_SLOTS);
        x1_smGetInfo(&info);
        CHECK_INT(info.usedBlocks, 2);
        CHECK(x1__srsMemRes.cfImage != 0);
        for (int i = 0; i < SRS_EFFECT_SLOTS; i++) {
            if (x1__srsMemRes.effectData[i] != 0 || x1__srsMemRes.no[SRS_RES_EFFECT + i] != -1)
                failures++;
            checks++;
        }
        x1_sresFreeReloaderMemory(1);
        CHECK(x1__srsMemRes.cfImage == 0);
        CHECK_INT(mapper_deletes - deletes_before, SRS_EFFECT_SLOTS + 1);
        x1_smGetInfo(&info);
        CHECK_INT(info.usedBlocks, 1);
        CHECK_INT(info.freeBlocks, 1);
        region_count = 1; /* the common pack is what is left */
    }
}

/* ---- The battle: packs of the party and the enemies, and a battle image ---- */
static int file_exists(const char *path) {
    return x1_xglCdGetFileSize(path) > 0;
}

static void check_pack(void *data, const char *pack_name, int list, int argument, int height) {
    char path[96];
    RefFile ref;

    snprintf(path, sizeof(path), "data\\simajiri\\esp\\%s.esp", pack_name);
    CHECK(ref_open(&ref, path));
    CHECK(data != 0 && inside_pool(data));
    if (!ref.bytes || !data)
        return;
    CHECK(memcmp(data, ref.bytes, (size_t)ref.size) == 0);
    region_add(data, ref.size, path);
    CHECK(lists[list].file == data);
    CHECK_INT(lists[list].argument, argument);
    CHECK_INT(lists[list].height, height);
    CHECK_INT(x1__srsMemRes.pending[list], 0);
    check_chunks(data, &ref);
    printf("%s: %d bytes, %d chunks, %d scripts, %d of them run (list %d)\n", path, ref.size, ref.chunk_count,
           ref.scripts, run_file_scripts(&ref, data), list);
    ref_close(&ref);
}

static void test_battle(void) {
    X1SmInfo info;
    int weapon = 0;
    int weapon_effect = 0;
    char weapon_pack[32] = "";
    int turns;
    int adds_before = mapper_adds;

    /* The weapon whose pack holds a missile: amp02. */
    for (int w = 1; w < 200 && weapon == 0; w++) {
        int effect = x1_srsWeapon2EffectID(w);
        if (effect > 0 && strcmp(x1_srsGetEsdData(effect), "amp02") == 0) {
            weapon = w;
            weapon_effect = effect;
        }
    }
    CHECK(weapon != 0);
    snprintf(weapon_pack, sizeof(weapon_pack), "%s", x1_srsGetEsdData(weapon_effect));

    memset(&battle, 0, sizeof(battle));
    battle.charNo[0] = 17; /* a character with weapon effects */
    battle.weaponEffect[0][0] = (short)weapon;
    battle.weaponEffect[0][2] = 70; /* sud00 */
    battle.charReload[0] = 1;
    battle.charNo[1] = 3; /* character 3: the character's own pack */
    battle.charReload[1] = 1;
    battle.enemyNo[0] = 34; /* guno_001 */
    battle.enemyReload[0] = 1;
    battle.enemyNo[1] = 13; /* a number without a pack */
    battle.enemyReload[1] = 1;
    x1_sresLoadBattleData(&battle);
    CHECK_INT(battle.charReload[0] | battle.charReload[1] | battle.enemyReload[0] | battle.enemyReload[1], 0);
    /* The reads are queued. Nothing is registered before they end. */
    CHECK(x1_srsLeaveCdRead() > 0);
    CHECK_INT(mapper_adds, adds_before);
    CHECK_INT(x1__srsMemRes.pending[SRS_RES_WEAPON], 17);
    CHECK_INT(x1__srsMemRes.pending[SRS_RES_WEAPON + 3], 3);
    CHECK_INT(x1__srsMemRes.pending[SRS_RES_COMBO], 34);
    CHECK_INT(x1__srsMemRes.pending[SRS_RES_COMBO + 1], 0);
    turns = wait_reads();
    CHECK_INT(x1_srsLeaveCdRead(), 0);
    CHECK_INT(mapper_adds, adds_before + 4);
    printf("battle packs: 4 queued reads done after %d turns of the service thread\n", turns);

    CHECK_INT(x1__srsMemRes.no[SRS_RES_WEAPON], weapon_effect);
    CHECK_INT(x1__srsMemRes.no[SRS_RES_WEAPON + 1], -1);
    CHECK_INT(x1__srsMemRes.no[SRS_RES_WEAPON + 2], 2801);
    CHECK_INT((char *)x1__srsMemRes.weaponData[0][1] - (char *)x1__srsMemRes.weaponData[0][0], 0x6000);
    CHECK_INT((char *)x1__srsMemRes.weaponData[0][2] - (char *)x1__srsMemRes.weaponData[0][0], 0xC000);
    CHECK(x1__srsMemRes.weaponData[1][1] == 0);
    CHECK(x1__srsMemRes.comboData[1] != 0); /* the slot's buffer is taken although no file names it */
    x1_smGetInfo(&info);
    CHECK_INT(info.usedBlocks, 1 + 2 + 2);
    CHECK_INT(info.damaged, 0);

    check_pack(x1__srsMemRes.weaponData[0][0], weapon_pack, SRS_RES_WEAPON, 17, 2000);
    check_pack(x1__srsMemRes.weaponData[0][2], "sud00", SRS_RES_WEAPON + 2, 17, 2000);
    check_pack(x1__srsMemRes.weaponData[1][0], "shion", SRS_RES_WEAPON + 3, 3, 2000);
    check_pack(x1__srsMemRes.comboData[0], "guno_001", SRS_RES_COMBO, 34, 2100);

    /* A battle image: one .esd file read into the engine's buffer of 0x40000 bytes. */
    {
        int n = 0;
        char path[96] = "";
        RefFile ref;
        void *image;

        for (int candidate = 2001; candidate <= 2016 && n == 0; candidate++) {
            const char *name = x1_srsGetEsdData(candidate);
            if (name != 0 && name[0] != 0) {
                snprintf(path, sizeof(path), "data\\simajiri\\esd\\%s.esd", name);
                if (file_exists(path))
                    n = candidate;
            }
        }
        CHECK(n != 0);
        image = x1_smAlloc(BATTLE_IMAGE_BYTES);
        CHECK(image != 0);
        if (n != 0 && image != 0 && ref_open(&ref, path)) {
            adds_before = mapper_adds;
            x1__srsMemRes.battleImage = image;
            x1__srsMemRes.no[SRS_RES_BATTLE_IMAGE] = (short)n;
            x1__srsMemRes.pending[SRS_RES_BATTLE_IMAGE] = 1;
            CHECK_INT(x1_srsLoadEffectData(image, n), ref.size);
            CHECK_INT(x1_srsLeaveCdRead(), 1);
            wait_reads();
            CHECK_INT(x1_srsLeaveCdRead(), 0);
            CHECK_INT(mapper_adds, adds_before + 1);
            CHECK(lists[SRS_RES_BATTLE_IMAGE].file == image);
            CHECK_INT(lists[SRS_RES_BATTLE_IMAGE].height, 3400);
            CHECK(memcmp(image, ref.bytes, (size_t)ref.size) == 0);
            region_add(image, ref.size, path);
            check_chunks(image, &ref);
            {
                int before = totals.effects;
                CHECK_INT(ref.chunks[1].kind, 5);
                run_effect(n, &ref, &ref.chunks[1], image);
                CHECK_INT(totals.effects - before, 1);
            }
            printf("%s: effect %d, %d bytes, %d chunks, script of %d words (battle image)\n", path, n, ref.size,
                   ref.chunk_count, ref.chunks[1].table_words);
            ref_close(&ref);
        }
    }

    regions_verify("after the battle scripts");

    /* One slot leaves, then the battle ends. */
    {
        int deletes_before = mapper_deletes;
        x1_sresFreeReloaderMemoryNo(3);
        CHECK(x1__srsMemRes.comboData[0] == 0);
        CHECK_INT(mapper_deletes - deletes_before, 1);
        x1_sresFreeReloaderMemoryNo(3); /* nothing left to free */
        CHECK_INT(mapper_deletes - deletes_before, 1);
        x1_smGetInfo(&info);
        CHECK_INT(info.usedBlocks, 5);
        x1_sresFreeReloaderMemory(1);
        x1_smGetInfo(&info);
        CHECK_INT(info.usedBlocks, 1);
        CHECK(x1__srsMemRes.battleImage == 0 && x1__srsMemRes.weaponData[0][0] == 0 &&
              x1__srsMemRes.weaponData[0][2] == 0 && x1__srsMemRes.weaponData[1][0] == 0 &&
              x1__srsMemRes.comboData[1] == 0);
        region_count = 1;
        regions_verify("after the battle data is freed");
        x1_sresFreeMemoryRes();
        CHECK(x1__srsMemRes.x1_image == 0);
        x1_smGetInfo(&info);
        CHECK_INT(info.usedBlocks, 0);
        CHECK_INT(info.freeBlocks, 1);
        CHECK_INT(info.freeCells, info.totalCells - 1);
        CHECK_INT(info.damaged, 0);
        region_count = 0;
    }
}

/* ---- The missile of amp02 in detail ---- */
static void test_missile_images(void) {
    /* Filled by run_effect of the last missile script. The block of amp02 names the
     * models 0x2142 and 0x214C: list 0, ids 0x42 and 0x4C. */
    const RefChunk *first = ref_chunk_by_id(&common_ref, 0x42);
    const RefChunk *second = ref_chunk_by_id(&common_ref, 0x4C);

    CHECK(first != 0 && second != 0);
    if (!first || !second)
        return;
    CHECK_STR(first->name, "de_mss.lex");
    CHECK_STR(second->name, "de_mss.xtx");
}

/* ---- Commands that no shipped script uses, on a table made here ---- */
static short made_table[64] = {
    3,
    6,
    -1,
    8,
    -1,
    1,
    -1,
    0, /* the header of every table */
    20,
    0,
    (short)0x8005, /* 8: RSET r0, 5 */
    23,
    0,
    (short)0x8003, /* 11: RADD r0, 3 */
    3,
    0,
    0,
    (short)0x8008,
    20, /* 14: BRA r0 EQ 8 -> 20 */
    0,  /* 19: ERROR, stepped over by the branch */
    2,
    28, /* 20: GOSUB 28 */
    50,
    (short)0x8002, /* 22: WAITCNT 2 */
    20,
    1,
    -1, /* 24: RSET r1, -1 */
    4,  /* 27: EXIT */
    21,
    2, /* 28: RINC r2 */
    5, /* 30: RETURN */
};

static void test_made_script(void) {
    ScriptTaskParameters request;
    ScriptTask *task;
    ScriptRecord *record;
    MissileImage *entry = &lists[SRS_RES_BATTLE_IMAGE].entries[0];
    int handle;
    int second;
    int n = 3050; /* a number of the battle image list, which gives its first entry */

    CHECK_STR(x1_srsGetEsdData(n) ? "named" : "none", "named");
    memset(&lists[SRS_RES_BATTLE_IMAGE], 0, sizeof(lists[0]));
    entry->used = 1;
    entry->resource_kind = X1_EFFECT_CHUNK_SCRIPT;
    entry->data = made_table;
    entry->name = "made";
    lists[SRS_RES_BATTLE_IMAGE].count = 1;

    memset(&request, 0, sizeof(request));
    request.effect_no = (short)n;
    handle = x1_scCreateScript(&request);
    CHECK(handle >= 0);
    if (handle < 0)
        return;
    record = &x1__scriptWork[handle >> 8];
    task = &record->tasks[handle & 0xFF];
    memset(record->registers, 0, sizeof(record->registers));

    /* A second request for the same number is a second task of the same script. */
    second = x1_scCreateScript(&request);
    CHECK_INT(second, handle + 1);
    CHECK_INT(record->activeTasks, 2);
    x1_scDestroyScript2(handle >> 8, second & 0xFF);
    CHECK_INT(record->activeTasks, 1);
    CHECK_INT(record->tasks[1].flags, 0);
    /* Task indexes outside the slots change nothing. */
    x1_scDestroyScript2(handle >> 8, SCRIPT_TASK_COUNT);
    x1_scDestroyScript2(handle >> 8, -1);
    x1_scDestroyScript2(SCRIPT_COUNT, 0);
    CHECK(record->dataTable == made_table);
    CHECK_INT(record->activeTasks, 1);
    CHECK_INT(record->registers[1], 0);

    x1_scExecEffect();
    CHECK_INT(record->registers[0], 8);
    CHECK_INT(record->registers[2], 1);
    CHECK_INT(record->registers[1], 0);
    CHECK_INT(task->branch_depth, 0);
    CHECK(task->flags & SCRIPT_TASK_WAITING);
    CHECK_INT(task->wait_mode, SCRIPT_WAIT_FRAMES);
    CHECK_INT(task->script_pc[0], 24);
    x1_scExecEffect();
    CHECK(task->flags & SCRIPT_TASK_WAITING);
    CHECK_INT(record->registers[1], 0);
    x1_scExecEffect();
    CHECK_INT(record->registers[1], -1);
    CHECK_INT(task->flags, 0);
    CHECK_INT(record->activeTasks, 0);
    x1_scExecEffect();
    CHECK(record->dataTable == 0);

    /* Places inside a table: an index becomes a pointer, none becomes null. */
    x1__nowScript = handle >> 8;
    record->dataTable = made_table;
    CHECK(x1_scAdrToImm(0) == 0);
    CHECK(x1_scAdrToImm(20) == (unsigned short *)&made_table[20]);
    CHECK_INT(x1_scGetTableAdrIdx(0, 3), 0);
    CHECK_INT(x1_scGetTableAdrIdx(1, 0), 6);
    CHECK_INT(x1_scGetTableAdrIdx(1, 1), 0); /* 0xFFFF is none */
    CHECK(x1_scGetTableAdrImmIdx(1, 0) == (unsigned short *)&made_table[6]);
    CHECK(x1_scGetTableAdrImmIdx(1, 1) == 0);
    CHECK(x1_scGetImmAdrImmIdx((unsigned short *)made_table, 3) == (unsigned short *)&made_table[8]);
    CHECK(x1_scGetImmAdrImmIdx((unsigned short *)made_table, 2) == 0);
    CHECK(x1_scGetImmPtrImmIdx2(made_table, (unsigned short *)made_table, 3) == (void *)&made_table[8]);
    CHECK(x1_scGetImmPtrImmIdx2(made_table, (unsigned short *)made_table, 4) == 0);
    CHECK(x1_scGetImmPtrImmIdx2(made_table, (unsigned short *)made_table, 7) == 0);
    CHECK_INT(x1_scGetTableNumIdx(8, 2), (short)0x8005);
    CHECK_INT(x1_scGetTableNumIdx(0, 2), 0);
    CHECK_INT(x1_scGetImmNumIdx(made_table, 1), 6);
    CHECK_INT(x1_scOfsToAdr(0xFFFF), 0);
    CHECK_INT(x1_scOfsToAdr(12), 12);
    CHECK(x1_scGetRegAdr(2) == (void *)&record->registers[2]);
    CHECK(x1_scGetRegAdr(16) == 0);
    x1_scSetReg(3, 2);
    x1_scSetReg(0x8003, 77); /* through register 3: register 2 */
    CHECK_INT(x1_scGetReg(2), 77);
    CHECK_INT(x1_scGetReg(16), 0);
    record->dataTable = 0;
    x1_scInitScript();
    memset(&lists[SRS_RES_BATTLE_IMAGE], 0, sizeof(lists[0]));
}

/* ---- The system threads ---- */
void x1_xglRenderEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

void x1_xglStudioEntry(void *argument) {
    (void)argument;
    for (;;)
        x1_xglSleep();
}

void x1_ControlEntry(void *argument) {
    (void)argument;
    x1_overlay_load(1);
    test_pool();
    test_number_tables();
    x1_smInitilize(pool, POOL_BYTES);
    test_common();
    if (name_table && common_ref.bytes) {
        test_field();
        test_missile_images();
        test_battle();
        test_made_script();
    }
    printf("scripts: %d effects run to their end in %d frames, %d commands, %d schedulers, %d waits, %d missile "
           "blocks with %d missiles, %d not run\n",
           totals.effects, totals.frames, totals.commands, totals.schedulers, totals.yields, totals.missile_blocks,
           totals.missile_spawns, totals.unsupported + totals.unresolved);
    printf("stand-ins: %d mapper registrations, %d removals, %d scheduler ticks, %d camera sets\n", mapper_adds,
           mapper_deletes, scheduler_ticks, camera_sets);
    zrt_coop_request_exit(0);
}

int main(void) {
    FILE *probe;

    zrt_float_mode_enter();
    probe = fopen(PACK_PATH, "rb");
    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    if (zmem_reserve(ZMEM_DEFAULT_RANGE) != 0) {
        printf("cannot reserve the game range\n");
        return 1;
    }
    scope = zmem_scope_open(ZMEM_SESSION, "test");
    files = zfs_create(2);
    if (!scope || !files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    pool = zmem_alloc(scope, POOL_BYTES, 64, "effect pool");
    if (!pool)
        return 1;
    x1_files_set_system(files);
    x1_xglCdInitial();
    x1_xglThreadInitial();
    x1_xglThreadRotate();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
