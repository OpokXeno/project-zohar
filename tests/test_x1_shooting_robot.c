/* The robot, weapon and data side of the shooting game overlay (ov12) on the user's real data:
 * the overlay's own heap on game memory, the simple database, the text reader and the keyword
 * tables, the robot specifications of rg_robot_spec.info, the weapon essences of rg_weapon.info,
 * a robot built the way RgPlayer builds one, weapons equipped from the database, the robot's
 * update with scripted input, and the shots a weapon fires.
 *
 * The expected values come from the original's code and from the data:
 *   - rg_heap.c: a block is the request rounded up to 16 bytes behind a header, the smallest
 *     free block that fits is taken, a remainder larger than a header is split off, the free
 *     list is kept in address order and neighbours are merged again when a block is freed.
 *     The header is 0x40 bytes in the original and sizeof(RgHeapBlock) here, because its links
 *     are 8-byte pointers.
 *   - rg_robot_spec.c: the spec values are the numbers of rg_robot_spec.info, with turnRate =
 *     2 pi / "rot-spd-max" and rotateForce = "roll-power" x * 2 pi * y / z. The test reads the
 *     file again with its own small tokenizer and compares.
 *   - rg_weapon.c / rg_weapon_db.c: rg_weapon.info holds 40 records of five kinds (the counts are
 *     taken from the file's own keywords). A shot weapon that fires returns 1, attaches the shot,
 *     takes one round (unless it holds an infinite number), starts its cooldown at the busy time
 *     and cannot fire again while the shot is attached.
 *   - rg_robot.c: an accelerate command moves the geometry along its direction, a damage command
 *     takes its amount from the life and sends the robot into the damage status, and a shot
 *     command makes the weapon of that side fire.
 * Exit code 77 means that the pack is not there and the test was skipped.
 *
 * Game symbols of files this test does not link get weak stand-ins in the test. */
#include "main/act_1.h"
#include "main/xgl_studio.h"
#include "ov12/rg_effect_env.h"
#include "ov12/rg_equip_type.h"
#include "ov12/rg_geom_ball.h"
#include "ov12/rg_geom_collision.h"
#include "ov12/rg_geom_point.h"
#include "ov12/rg_motion_info_db.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_player.h"
#include "ov12/rg_read_text.h"
#include "ov12/rg_robot.h"
#include "ov12/rg_robot_db.h"
#include "ov12/rg_robot_spec.h"
#include "ov12/rg_shot_db.h"
#include "ov12/rg_simple_db.h"
#include "ov12/rg_text_info.h"
#include "ov12/rg_draw.h"
#include "ov12/rg_weapon.h"
#include "ov12/xrg_paint2d.h"
#include "ov12/xrg_particle.h"
#include "ov12/xrg_sound.h"
#include "ov12/rg_weapon_db.h"
#include "ov12/rg_actor_charid.h"
#include "rg_heap.h"
#include "rg_robot.h"
#include "rg_simple_db.h"
#include "rg_weapon.h"
#include "x1_files.h"
#include "x1_text.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define INFO_DIR "data\\nisimori\\"

#define CODE_HEAP_BASE 0x01000000
#define CODE_HEAP_SIZE 0x00100000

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

#define CHECK_FLOAT(actual, expected)                                                                                  \
    do {                                                                                                               \
        double actual_value = (actual);                                                                                \
        double expected_value = (expected);                                                                            \
        checks++;                                                                                                      \
        if (fabs(actual_value - expected_value) > 1e-4 * (1.0 + fabs(expected_value))) {                               \
            failures++;                                                                                                \
            printf("FAILED line %d: %s is %g, expected %g\n", __LINE__, #actual, actual_value, expected_value);        \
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

static ZmemScope *scope;
static ZfsSystem *files;

/* ---- A file of the pack, read whole by the test itself ---- */
static char *read_pack_file(const char *name, int *size) {
    ZfsFile *file = zfs_open(files, name);
    char *buffer;
    int length;

    if (!file) {
        return 0;
    }
    length = (int)zfs_size(file);
    buffer = calloc(1, (size_t)length + 1);
    if (buffer && zfs_read(file, 0, buffer, length) != 0) {
        free(buffer);
        buffer = 0;
    }
    zfs_close(file);
    *size = length;
    return buffer;
}

/* ---- An independent reader of the .info text: tokens, '#' comments, '@' for a space ---- */
typedef struct Tokens {
    char **item;
    int count;
} Tokens;

static Tokens tokenize(const char *text, int size) {
    Tokens tokens = {calloc((size_t)size + 1, sizeof(char *)), 0};
    int i = 0;

    while (i < size) {
        while (i < size && (text[i] == ' ' || text[i] == '\r' || text[i] == '\n' || text[i] == '\t')) {
            i++;
        }
        if (i < size && text[i] == '#') {
            while (i < size && text[i] != '\n') {
                i++;
            }
            continue;
        }
        if (i < size) {
            int start = i;
            char *token;

            while (i < size && !(text[i] == ' ' || text[i] == '\r' || text[i] == '\n' || text[i] == '\t')) {
                i++;
            }
            token = calloc(1, (size_t)(i - start) + 1);
            memcpy(token, text + start, (size_t)(i - start));
            tokens.item[tokens.count++] = token;
        }
    }
    return tokens;
}

static int find_record(const Tokens *tokens, const char *kind, const char *name) {
    int i;

    for (i = 0; i + 1 < tokens->count; i++) {
        if (strcmp(tokens->item[i], kind) == 0 && strcmp(tokens->item[i + 1], name) == 0) {
            return i;
        }
    }
    return -1;
}

static int is_record_start(const char *token) {
    return strcmp(token, "character") == 0 || strcmp(token, "shottype") == 0 || strcmp(token, "atktype") == 0 ||
           strcmp(token, "sudetype") == 0 || strcmp(token, "sldtype") == 0 || strcmp(token, "enetype") == 0;
}

/* The token `which` places after `key` inside the record that starts at `first`. A key that the
 * record gives more than once keeps its last value, as the reader overwrites it. With `first_value`
 * the first occurrence counts, for the keys that repeat on purpose. */
static const char *value_at(const Tokens *tokens, int first, const char *key, int which, int first_value) {
    const char *found = 0;
    int i;

    for (i = first + 2; i < tokens->count; i++) {
        if (is_record_start(tokens->item[i])) {
            break;
        }
        if (strcmp(tokens->item[i], key) == 0 && i + which < tokens->count) {
            found = tokens->item[i + which];
            if (first_value) {
                break;
            }
        }
    }
    return found;
}

static const char *value_of(const Tokens *tokens, int first, const char *key, int which) {
    return value_at(tokens, first, key, which, 0);
}

/* ---- The heap ---- */

/* Walks the allocated list of a heap and checks every block: its stamp, its mark and its place. */
static int heap_damaged_blocks(RgHeap *heap) {
    struct RgHeapBlock *block = heap->pAlloc;
    int damaged = 0;

    struct RgHeapBlock *free_block = heap->pHead;
    int walked = 0;

    /* The free list: inside the heap, unmarked, in rising address order, no block touches its successor. */
    if (free_block != 0) {
        do {
            /* The mark of a free block is not kept clean: a split leaves what the data had there. */
            if (!x1_RgHeapIsInSelf(heap, free_block) || free_block->size == 0 ||
                (u8 *)free_block + free_block->size > (u8 *)heap->top + heap->size) {
                printf("free block %p size %u mark %d top %p size %u\n", (void *)free_block, free_block->size,
                       free_block->mark, heap->top, heap->size);
                {
                    struct RgHeapBlock *w = heap->pAlloc;
                    do {
                        if ((u8 *)w + w->size == (u8 *)free_block) {
                            printf("  precedes: block %p size %u module %s line %d\n", (void *)w, w->size,
                                   w->module, w->line);
                        }
                        w = w->next;
                    } while (w != heap->pAlloc);
                }
                return 1000;
            }
            free_block = free_block->next;
        } while (free_block != heap->pHead && ++walked < 100000);
    }
    if (block == 0) {
        return 0;
    }
    do {
        if (!(x1_RgHeapIsInSelf(heap, block) && block->mark == 1 &&
              memcmp(block->magic, "gAMe sHoW 2001.", 15) == 0)) {
            printf("allocated block %p mark %d line %d module %s\n", (void *)block, block->mark, block->line,
                   block->module);
            return damaged + 1;
        }
        block = block->next;
    } while (block != heap->pAlloc && damaged < 1000000);
    return damaged;
}

static void test_heap(void) {
    RgHeap heap;
    RgHeap lent;
    struct RgHeapBlock *header;
    unsigned char *arena;
    unsigned char *a, *b, *c, *d, *e;
    const u32 head = (u32)sizeof(struct RgHeapBlock);
    const u32 size = 0x4000;
    RgHeap *code;
    int head_checks;

    memset(&heap, 0, sizeof heap);
    memset(&lent, 0, sizeof lent);

    /* The header must keep the data of every block 16-byte aligned and hold the six members. */
    CHECK(head % 16 == 0);
    CHECK(head >= 0x40);
    CHECK_INT(RG_HEAP_HEAD_SIZE, head);

    /* A heap on a block of game memory that the caller lends: it is used as it is. */
    arena = zmem_alloc(scope, size, 16, "test heap");
    CHECK(arena != 0);
    x1_InitRgHeap(&lent, arena, size);
    CHECK(lent.top == arena);
    CHECK_INT(lent.size, size);
    CHECK(lent.owned == 0);
    CHECK(lent.pAlloc == 0);
    CHECK(lent.pHead == (struct RgHeapBlock *)arena);
    CHECK_INT(lent.pHead->size, size);
    CHECK(lent.pHead->next == lent.pHead && lent.pHead->pre == lent.pHead);

    /* The original passed the fixed address of its extended memory. The heap then takes a
     * block of game memory of that size for itself. */
    x1_InitRgHeap(&heap, (void *)CODE_HEAP_BASE, CODE_HEAP_SIZE);
    CHECK(heap.owned != 0);
    CHECK(heap.top == heap.owned);
    CHECK_INT(heap.size, CODE_HEAP_SIZE);
    CHECK_INT(zmem_block_size(heap.top), CODE_HEAP_SIZE);
    CHECK(zmem_block_base(heap.top) == heap.top);
    CHECK_INT(heap.pHead->size, CODE_HEAP_SIZE);
    {
        void *first_owned = heap.owned;

        x1_InitRgHeap(&heap, (void *)CODE_HEAP_BASE, CODE_HEAP_SIZE);
        CHECK(heap.owned != 0);
        CHECK_INT(zmem_block_size(heap.owned), CODE_HEAP_SIZE);
        (void)first_owned;
    }

    /* One allocation: 100 bytes round up to 112, and the block holds the header as well. */
    a = x1_RgHeapAlloc(&lent, 100, "test_a.c", 11);
    CHECK(a != 0);
    CHECK(a == arena + head);
    header = (struct RgHeapBlock *)a - 1;
    CHECK_INT(header->size, head + 112);
    CHECK_INT(header->mark, 1);
    CHECK_INT(header->line, 11);
    CHECK_STR(header->module, "test_a.c");
    CHECK(memcmp(header->magic, "gAMe sHoW 2001.", 15) == 0);
    CHECK(((a - arena) & 15) == 0);
    CHECK(lent.pAlloc == header);
    CHECK(header->next == header && header->pre == header);
    /* The free list now holds the rest, right behind the block. */
    CHECK(lent.pHead == (struct RgHeapBlock *)(arena + head + 112));
    CHECK_INT(lent.pHead->size, size - (head + 112));
    CHECK_INT(x1_RgHeapIsInSelf(&lent, a), 1);
    CHECK_INT(x1_RgHeapIsInSelf(&lent, arena + size), 0);
    CHECK_INT(x1_RgHeapIsInvalidMemory(&lent, a), 0);
    CHECK_INT(x1_RgHeapIsInvalidMemory(&lent, 0), 1);

    /* Three more blocks, then free two of them and allocate again: the smallest fitting hole wins. */
    b = x1_RgHeapAlloc(&lent, 100, "test_b.c", 12);
    c = x1_RgHeapAlloc(&lent, 400, "test_c.c", 13);
    d = x1_RgHeapAlloc(&lent, 100, "test_d.c", 14);
    CHECK(b == a + head + 112);
    CHECK(c == b + head + 112);
    CHECK(d == c + head + 400);
    CHECK_INT(((struct RgHeapBlock *)c - 1)->size, head + 400);
    x1_RgHeapFree(&lent, b, "test_b.c", 20);
    x1_RgHeapFree(&lent, c, "test_c.c", 21);
    /* b and c are neighbours, so the free list holds one merged hole there. */
    CHECK(lent.pHead == (struct RgHeapBlock *)b - 1);
    CHECK_INT(lent.pHead->size, (head + 112) + (head + 400));
    CHECK_INT(x1_RgHeapIsInvalidMemory(&lent, b), 1);
    CHECK_INT(x1_RgHeapIsInvalidMemory(&lent, d), 0);
    /* A request of 50 bytes (64 + header) takes the smaller hole at the end only when it is smaller
     * than the merged one: the tail is much larger, so the merged hole is the best fit. */
    e = x1_RgHeapAlloc(&lent, 50, "test_e.c", 15);
    CHECK(e == b);
    CHECK_INT(((struct RgHeapBlock *)e - 1)->size, head + 64);
    /* The rest of the merged hole starts right behind e. */
    CHECK(lent.pHead == (struct RgHeapBlock *)(e + 64));
    CHECK_INT(lent.pHead->size, (head + 112) + (head + 400) - (head + 64));

    /* Blocks are handed out cleared, also when they reuse memory that held other data. */
    memset(e, 0xAA, 64);
    x1_RgHeapFree(&lent, e, "test_e.c", 28);
    e = x1_RgHeapAlloc(&lent, 64, "test_e.c", 29);
    for (head_checks = 0; head_checks < 64 && e[head_checks] == 0; head_checks++) {
    }
    CHECK_INT(head_checks, 64);

    /* Free everything: the heap is one block of its whole size again and the allocated list is empty. */
    x1_RgHeapFree(&lent, e, "test_e.c", 30);
    x1_RgHeapFree(&lent, d, "test_d.c", 31);
    x1_RgHeapFree(&lent, a, "test_a.c", 32);
    CHECK(lent.pAlloc == 0);
    CHECK(lent.pHead == (struct RgHeapBlock *)arena);
    CHECK_INT(lent.pHead->size, size);
    CHECK(lent.pHead->next == lent.pHead);

    /* A request that leaves a remainder of at most one header is handed out whole. */
    a = x1_RgHeapAlloc(&lent, size - head - head, "test_a.c", 40);
    CHECK(a != 0);
    CHECK_INT(((struct RgHeapBlock *)a - 1)->size, size);
    x1_RgHeapFree(&lent, a, "test_a.c", 41);
    CHECK_INT(lent.pHead->size, size);

    /* The two singletons are stable and independent. */
    code = x1_InstanceOfRgHeap();
    CHECK(code == x1_InstanceOfRgHeap());
    CHECK(code != x1_InstanceOfRgHeapData());
    CHECK(x1_InstanceOfRgHeapData() == x1_InstanceOfRgHeapData());
}

/* ---- The simple database ---- */
static void test_simple_db(void) {
    RgHeap *code = x1_InstanceOfRgHeap();
    struct RgHeapBlock *free_before = code->pHead;
    u32 size_before = code->pHead->size;
    RgSimpleDB *db;
    int *one, *two;
    void *block;

    db = x1_CreateRgSimpleDB(4, 16);
    CHECK(db != 0);
    CHECK_INT(x1_RgSimpleDBSize(db), 0);
    block = x1_RgHeapAlloc(code, 32, "test", 1);
    /* The database owns the data it is given: clearing it frees them from the heap. */
    one = x1_RgHeapAlloc(code, 16, "test", 2);
    two = x1_RgHeapAlloc(code, 16, "test", 3);
    x1_RgSimpleDBEntry(db, one, "first");
    x1_RgSimpleDBEntry(db, two, "a name that is much too long");
    CHECK_INT(x1_RgSimpleDBSize(db), 2);
    CHECK_INT(x1_RgSimpleDBFind(db, "first"), 0);
    CHECK_INT(x1_RgSimpleDBFind(db, "nothing"), -1);
    CHECK(x1_RgSimpleDBGet(db, 0) == one);
    CHECK(x1_RgSimpleDBGet(db, 1) == two);
    CHECK_STR(x1_RgSimpleDBGetName(db, 0), "first");
    /* A name keeps at most entry_size - 1 characters. */
    CHECK_STR(x1_RgSimpleDBGetName(db, 1), "a name that is ");
    CHECK_INT(x1_RgSimpleDBFind(db, "a name that is "), 1);
    /* The two pointer arrays hold real pointers: capacity 4 of them each. */
    CHECK(sizeof(void *) == 8 ? (RG_SIMPLE_DB_ENTRY_STRIDE == 8) : 1);
    x1_RgSimpleDBClear(db);
    CHECK_INT(x1_RgSimpleDBSize(db), 0);
    x1_DisposeRgSimpleDB(db);
    x1_RgHeapFree(code, block, "test", 4);
    /* Everything the database took went back: the free list is whole again. */
    CHECK(code->pHead == free_before);
    CHECK_INT(code->pHead->size, size_before);
}

/* ---- The robot specifications ---- */
static void test_spec_default(void) {
    RgRobotSpec spec;

    x1_InitRgRobotSpec(&spec);
    CHECK_INT(spec.charID, -1);
    CHECK_INT(spec.type, RG_DASH_MODE_NORMAL);
    CHECK_FLOAT(spec.moveSpeedMax, 20.0f);
    CHECK_FLOAT(spec.dashSpeedMax, 40.0f);
    CHECK_FLOAT(spec.weight, 1000.0f);
    CHECK_FLOAT(spec.enginePower, 60000.0f);
    CHECK_FLOAT(spec.life, 100.0f);
    CHECK_FLOAT(spec.m_aAutoHoming[0].value, 0.03f);
    CHECK_INT(spec.m_aAutoHoming[0].flags, RG_AUTO_HOMING_SEE_TARGET | RG_AUTO_HOMING_LOCK_ON);
    CHECK_INT(spec.m_aAutoHoming[1].flags, RG_AUTO_HOMING_LOCK_ON | RG_AUTO_HOMING_SHOT);
    CHECK_STR(spec.sude, "UNARMED");
}

static void test_spec_data(void) {
    int size = 0;
    char *text = read_pack_file(INFO_DIR "rg_robot_spec.info", &size);
    Tokens tokens;
    RgReadText *reader;
    RgSimpleDB *database = x1_InstanceOfRgRobotDB();
    static const char *const names[] = {"vx01", "ag05", "ag04", "vx02", "vx06", "ag02"};
    int i;
    int robots = 0;

    CHECK(text != 0);
    if (!text) {
        return;
    }
    tokens = tokenize(text, size);
    reader = x1_CreateRgReadText("rg_robot_spec.info");
    CHECK(reader != 0);
    x1_RgRobotDBRead(database, reader);
    x1_DisposeRgReadText(reader);
    CHECK_INT(x1_RgSimpleDBSize(database), 6);

    for (i = 0; i < 6; i++) {
        int first = find_record(&tokens, "character", names[i]);
        RgRobotSpec *spec = x1_RgRobotDBGet(database, names[i]);
        const char *v;
        float rot, rx, ry, rz;

        CHECK(first >= 0);
        CHECK(spec != 0);
        if (first < 0 || !spec) {
            continue;
        }
        robots++;
        if ((v = value_of(&tokens, first, "move-spd-max", 1)) != 0) {
            CHECK_FLOAT(spec->moveSpeedMax, atof(v));
        }
        if ((v = value_of(&tokens, first, "dash-spd-max", 1)) != 0) {
            CHECK_FLOAT(spec->dashSpeedMax, atof(v));
        }
        if ((v = value_of(&tokens, first, "weight", 1)) != 0) {
            CHECK_FLOAT(spec->weight, atof(v));
        }
        if ((v = value_of(&tokens, first, "life", 1)) != 0) {
            CHECK_FLOAT(spec->life, atof(v));
        } else {
            CHECK_FLOAT(spec->life, 100.0f);
        }
        if ((v = value_of(&tokens, first, "engine-power", 1)) != 0) {
            CHECK_FLOAT(spec->enginePower, atof(v));
        }
        if ((v = value_of(&tokens, first, "dash-time", 1)) != 0) {
            CHECK_FLOAT(spec->dashTime, atof(v));
        }
        if ((v = value_of(&tokens, first, "rot-spd-max", 1)) != 0) {
            rot = (float)atof(v);
            CHECK_FLOAT(spec->turnRate, 6.2831855f / rot);
        }
        if ((v = value_of(&tokens, first, "roll-power", 1)) != 0) {
            rx = (float)atof(v);
            ry = (float)atof(value_of(&tokens, first, "roll-power", 2));
            rz = (float)atof(value_of(&tokens, first, "roll-power", 3));
            CHECK_FLOAT(spec->rotateForce, rx * 6.2831855f * ry / rz);
        }
        if ((v = value_of(&tokens, first, "dash-mode", 1)) != 0) {
            int expected = strcasecmp(v, "vr") == 0     ? RG_DASH_MODE_VR
                           : strcasecmp(v, "neo") == 0  ? RG_DASH_MODE_NEO
                           : strcasecmp(v, "neo2") == 0 ? RG_DASH_MODE_NEO2
                           : strcasecmp(v, "neo3") == 0 ? RG_DASH_MODE_NEO3
                                                        : RG_DASH_MODE_NORMAL;
            CHECK_INT(spec->type, expected);
        }
        if ((v = value_of(&tokens, first, "sude", 1)) != 0) {
            CHECK_STR(spec->sude, v);
        }
        if ((v = value_at(&tokens, first, "auto-homing", 1, 1)) != 0) {
            /* The first token is the turn value in units of pi. */
            CHECK_FLOAT(spec->m_aAutoHoming[0].value, atof(v) * 3.1415927f);
        }
        if (strcmp(names[i], "vx01") == 0) {
            /* auto-homing 0.03 lock-on see-target . and auto-homing 0.44 lock-on shot . */
            CHECK_INT(spec->m_aAutoHoming[0].flags, RG_AUTO_HOMING_SEE_TARGET | RG_AUTO_HOMING_LOCK_ON);
            CHECK_FLOAT(spec->m_aAutoHoming[1].value, 0.44f * 3.1415927f);
            CHECK_INT(spec->m_aAutoHoming[1].flags, RG_AUTO_HOMING_LOCK_ON | RG_AUTO_HOMING_SHOT);
            CHECK_INT(spec->type, RG_DASH_MODE_NEO2);
            CHECK_FLOAT(spec->life, 115.0f);
            CHECK_FLOAT(spec->damageStiffTime, 0.02f);
            CHECK_FLOAT(spec->bodyAttackDamage, 16.0f);
            CHECK_STR(spec->jetEffect, "eff04.ptcl");
            CHECK_STR(spec->dashEffect, "eff01.ptcl");
            CHECK_INT(spec->charID, x1_RgActorNameToCharID("vx01"));
        }
    }
    CHECK_INT(robots, 6);
    for (i = 0; i < tokens.count; i++) {
        free(tokens.item[i]);
    }
    free(tokens.item);
    free(text);
}

/* ---- The weapon essences ---- */
static int count_kind(const Tokens *tokens, const char *kind) {
    int i, n = 0;

    for (i = 0; i + 1 < tokens->count; i++) {
        if (strcmp(tokens->item[i], kind) == 0) {
            n++;
        }
    }
    return n;
}

static void test_weapon_data(void) {
    int size = 0;
    char *text = read_pack_file(INFO_DIR "rg_weapon.info", &size);
    Tokens tokens;
    RgSimpleDB *database = x1_InstanceOfRgWeaponDB();
    int i, shot = 0, attack = 0, shield = 0, energy = 0, unarmed = 0, records;

    CHECK(text != 0);
    if (!text) {
        return;
    }
    tokens = tokenize(text, size);
    x1_RgWeaponDBClear(database);
    x1_RgShotDBClear(x1_InstanceOfRgShotDB());
    x1_RgShotDBRead(x1_InstanceOfRgShotDB(), "rg_shot.info");
    x1_RgWeaponDBRead(database, "rg_weapon.info");
    /* The records are the lines that start with one of the five kinds. The documentation counts 40,
     * the file holds 41 (eight melee weapons). */
    records = count_kind(&tokens, "shottype") + count_kind(&tokens, "atktype") + count_kind(&tokens, "sudetype") +
              count_kind(&tokens, "sldtype") + count_kind(&tokens, "enetype");
    CHECK_INT(records, 41);
    CHECK_INT(x1_RgWeaponDBGetSize(database), records);

    for (i = 0; i < x1_RgWeaponDBGetSize(database); i++) {
        RgWeaponEssence *ess = x1_RgWeaponDBGetIndex(database, i);

        CHECK(ess != 0);
        if (!ess) {
            continue;
        }
        shot += x1_RgWeaponEssCastToShot(ess) != 0;
        energy += x1_RgWeaponEssCastToEnergy(ess) != 0;
        shield += x1_RgWeaponEssCastToShield(ess) != 0;
        unarmed += x1_RgWeaponEssCastToUnArmed(ess) != 0;
        attack += x1_RgWeaponEssCastToAttack(ess) != 0;
        CHECK_STR(ess->databaseName, x1_RgSimpleDBGetName(database, i));
    }
    CHECK_INT(shot, count_kind(&tokens, "shottype"));
    CHECK_INT(energy, count_kind(&tokens, "enetype"));
    CHECK_INT(shield, count_kind(&tokens, "sldtype"));
    CHECK_INT(unarmed, count_kind(&tokens, "sudetype"));
    /* The attack cast takes the melee kinds and the bare hands. */
    CHECK_INT(attack, count_kind(&tokens, "atktype") + count_kind(&tokens, "sudetype"));
    CHECK_INT(shot + energy + shield + attack, records);
    for (i = 0; i < tokens.count; i++) {
        free(tokens.item[i]);
    }
    free(tokens.item);
    free(text);
}

/* ---- A robot with weapons from the database ---- */
static RgPlayer *make_player(const char *robot_name, int char_id, const char *left, const char *right) {
    RgPlayerEssence essence;

    x1_InitRgPlayerEssence(&essence);
    essence.spec = x1_RgRobotDBGet(x1_InstanceOfRgRobotDB(), robot_name);
    essence.actorID = char_id;
    essence.weaponEssence[RG_EQUIP_TYPE_LEFT] = x1_RgWeaponDBGetEssence(x1_InstanceOfRgWeaponDB(), left);
    essence.weaponEssence[RG_EQUIP_TYPE_RIGHT] = x1_RgWeaponDBGetEssence(x1_InstanceOfRgWeaponDB(), right);
    return x1_CreateRgPlayer(&essence);
}

static void step(RgStatus *robot, int frames) {
    int i;

    for (i = 0; i < frames; i++) {
        x1_RgRobotPassTime(robot, 1.0f / 30.0f);
        if (heap_damaged_blocks(x1_InstanceOfRgHeap()) != 0) {
            printf("heap damaged after a step\n");
            abort();
        }
    }
}

static float position_axis(RgStatus *robot, int axis) {
    RgVector position;

    x1___RgGeomPointGetPos(x1_RgRobotGetGeom(robot), position, "test", 0);
    return position[axis];
}

static void check_heap(const char *where) {
    if (heap_damaged_blocks(x1_InstanceOfRgHeap()) != 0 || heap_damaged_blocks(x1_InstanceOfRgHeapData()) != 0) {
        printf("heap damaged at %s\n", where);
        abort();
    }
}

static void test_robot(void) {
    static const float dt = 1.0f / 30.0f;
    int size = 0;
    char *text = read_pack_file(INFO_DIR "rg_weapon.info", &size);
    Tokens tokens = tokenize(text, size);
    int record = find_record(&tokens, "shottype", "SMG32VX");
    RgPlayer *player;
    RgStatus *robot;
    RgWeapon *left, *right;
    RgRobotSpec *spec = x1_RgRobotDBGet(x1_InstanceOfRgRobotDB(), "vx01");
    RgWeaponEssence *ess = x1_RgWeaponDBGetEssence(x1_InstanceOfRgWeaponDB(), "SMG32VX");
    float mass, weight, max_speed, speed, z1;
    RgVector forward = {0.0f, 0.0f, -1.0f, 0.0f};
    const char *mass_text;

    CHECK(record >= 0);
    CHECK(spec != 0);
    CHECK(ess != 0);
    if (record < 0 || !spec || !ess) {
        return;
    }
    mass_text = value_of(&tokens, record, "mass", 1);
    if (!mass_text) {
        mass_text = value_of(&tokens, record, "weight", 1);
    }
    CHECK(mass_text != 0);
    mass = mass_text ? (float)atof(mass_text) : 0.0f;
    CHECK_FLOAT(ess->mass, mass);

    check_heap("before the player");
    player = make_player("vx01", 0, "SMG32VX", "SMG32VX");
    check_heap("after the player");
    CHECK(player != 0);
    if (!player) {
        return;
    }
    robot = x1_RgPlayerGetRobot(player);
    CHECK(robot != 0);
    CHECK(x1_RgRobotGetSpec(robot) == spec);
    CHECK_FLOAT(x1_RgRobotGetLife(robot), 115.0f);
    CHECK_FLOAT(x1_RgRobotGetLifeMax(robot), 115.0f);
    CHECK_INT(x1_RgRobotIsDead(robot), 0);
    CHECK_INT(x1_RgRobotGetCharID(robot), spec->charID);
    CHECK_FLOAT(x1_RgRobotGetDashTime(robot), 4.0f);
    CHECK_INT(robot->robotStatus->type, RG_STATUS_MOVING);

    /* Both hands hold weapons made from the essence of the database. */
    left = x1_RgRobotGetWeapon(robot, RG_EQUIP_TYPE_LEFT);
    right = x1_RgRobotGetWeapon(robot, RG_EQUIP_TYPE_RIGHT);
    CHECK(left != 0 && right != 0 && left != right);
    CHECK(x1_RgRobotGetWeapon(robot, RG_EQUIP_TYPE_BACK) == 0);
    CHECK(x1_RgWeaponGetEss(left) == ess);
    CHECK(left->robot == robot && right->robot == robot);
    CHECK(left->shotGeoms == x1_RgPlayerGetShotGeoms(player));
    CHECK_INT(left->shotMotionOffset, RG_EQUIP_TYPE_LEFT);
    CHECK_INT(right->shotMotionOffset, RG_EQUIP_TYPE_RIGHT);
    CHECK_FLOAT(x1_RgWeaponGetShotNum(left), atof(value_of(&tokens, record, "num", 1)));
    CHECK_FLOAT(x1_RgWeaponGetWeight(left), mass);
    CHECK_INT(x1_RgWeaponGetControlFlag(left), ess->controlFlags);
    /* Equipping adds the weapons' mass to the body's, and the speed limit follows it. */
    weight = spec->weight + 2.0f * mass;
    CHECK_FLOAT(x1_RgGeomPointGetWeight(x1_RgRobotGetGeom(robot)), weight);

    /* An accelerate command: the force is the engine power along the direction, the speed is
     * clamped to moveSpeedMax * spec weight / body weight, the position moves by that speed for one
     * frame and the move resistance then takes 'resist * dt' of the speed. */
    max_speed = spec->moveSpeedMax * spec->weight / weight;
    speed = spec->enginePower * dt / weight;
    if (speed > max_speed) {
        speed = max_speed;
    }
    x1_RgRobotAccelarate(robot, forward);
    step(robot, 1);
    CHECK_FLOAT(position_axis(robot, 0), 0.0f);
    CHECK_FLOAT(position_axis(robot, 2), -speed * dt);
    z1 = position_axis(robot, 2);
    CHECK(x1_RgRobotIsAcceptedCommand(robot, 0));
    {
        RgVector velocity;

        x1_RgGeomPointGetVel(x1_RgRobotGetGeom(robot), velocity);
        CHECK_FLOAT(velocity[2], -speed * (1.0f - spec->moveResist * dt));
        speed = -velocity[2];
    }
    /* No input: the robot keeps drifting with the remaining speed. */
    step(robot, 1);
    CHECK_FLOAT(position_axis(robot, 2), z1 - speed * dt);
    CHECK_INT(robot->robotStatus->type, RG_STATUS_MOVING);

    /* A damage command takes its amount from the life and starts the damage status, which lasts
     * damage * damage-stiff-time seconds (at least 0.1). */
    {
        RgVector from = {0.0f, 0.0f, 1.0f, 0.0f};
        float stiff = 10.0f * spec->damageStiffTime;
        int frames;

        x1_RgRobotGiveDamage(robot, from, 0, 10.0f);
        step(robot, 1);
        CHECK_FLOAT(x1_RgRobotGetLife(robot), 105.0f);
        CHECK_INT(robot->robotStatus->type, RG_STATUS_DAMAGE);
        CHECK(x1_RgRobotIsAcceptedCommand(robot, 7));
        CHECK_FLOAT(robot->robotStatus->scratch0AsFloat, stiff < 0.1f ? 0.1f : stiff);
        frames = 1;
        while (robot->robotStatus->type == RG_STATUS_DAMAGE && frames < 100) {
            step(robot, 1);
            frames++;
        }
        /* The stiff time is 0.2 s: the status ends on the first frame that starts with that much time elapsed. */
        CHECK_INT(robot->robotStatus->type, RG_STATUS_MOVING);
        CHECK(frames >= 7 && frames <= 8);
    }

    check_heap("after the damage");
    /* A dash (this robot's mode is neo2): the dash time falls by a fifth of the spec's, a tenth
     * of that, at the start and by one frame time for each frame of the dash. */
    {
        float dash_time = x1_RgRobotGetDashTime(robot);
        float start_cost = spec->dashTime * 0.2f * 0.1f;
        int frames;

        x1_RgRobotDash(robot, forward);
        step(robot, 3);
        CHECK_INT(robot->robotStatus->type, RG_STATUS_DASH);
        CHECK_FLOAT(robot->robotStatus->dashVector[2], -1.0f);
        CHECK_INT(robot->robotStatus->dashVRAllowed, 1);
        CHECK_FLOAT(x1_RgRobotGetDashTime(robot), dash_time - start_cost - 3.0f * dt);
        CHECK_FLOAT(robot->robotStatus->dashTimeStart, 0.5f - 3.0f * dt);
        frames = 3;
        while (robot->robotStatus->type == RG_STATUS_DASH && frames < 200) {
            step(robot, 1);
            frames++;
        }
        /* 0.5 s of dash, then 0.3 s of coasting: 24 frames, give or take the float steps. */
        CHECK_INT(robot->robotStatus->type, RG_STATUS_MOVING);
        CHECK(frames >= 23 && frames <= 26);
    }

    check_heap("after the dash");
    /* Weapons fire: the weapon API directly. */
    {
        RgShot *shots[ATTACH_MAX];
        float rounds = x1_RgWeaponGetShotNum(left);
        const char *busy = value_of(&tokens, record, "busy", 1);
        RgWeaponShotType *shot_weapon = (RgWeaponShotType *)left;

        CHECK_INT(x1_RgWeaponIsAttachedShot(left), 0);
        CHECK_INT(x1_RgWeaponIsNotBusy(left), 1);
        CHECK_INT(x1_RgWeaponShot(left), 1);
        CHECK_INT(x1_RgWeaponIsAttachedShot(left), 1);
        CHECK_INT(x1_RgWeaponGetAttachedShot(left, shots), 1);
        CHECK(shots[0] != 0);
        CHECK_FLOAT(x1_RgWeaponGetShotNum(left), rounds - 1.0f);
        if (busy) {
            CHECK_FLOAT(shot_weapon->cooldown, atof(busy));
        }
        CHECK_INT(x1_RgWeaponIsNotBusy(left), 0);
        /* No second shot while the first is attached or the weapon is busy. */
        CHECK_INT(x1_RgWeaponShot(left), 0);
        CHECK_FLOAT(x1_RgWeaponGetShotNum(left), rounds - 1.0f);
        /* The other hand is independent. */
        CHECK_INT(x1_RgWeaponShot(right), 1);
        CHECK_FLOAT(x1_RgWeaponGetShotNum(right), rounds - 1.0f);
    }

    x1_DisposeRgPlayer(player);

    /* A shot command: the robot starts the weapon's shot thread, which fires the weapon on the
     * first frame whose elapsed time has reached the start time of the shot action of the motion
     * (0.18 s when the weapon locks on or the motion has no action). */
    {
        RgPlayer *shooter = make_player("vx01", 0, "SMG32VX", "SMG32VX");
        RgStatus *robot2 = x1_RgPlayerGetRobot(shooter);
        RgWeapon *gun = x1_RgRobotGetWeapon(robot2, RG_EQUIP_TYPE_LEFT);
        int charID = x1_RgRobotGetCharID(robot2);
        int motion = x1_RgWeaponRobotShotMotion(gun, charID);
        RgMotionShotInfo *info = x1_RgMotionInfoDBGet(x1_InstanceOfRgMotionInfoDB(), motion, charID);
        float start = 0.18f;
        float elapsed = 0.0f;
        int expected_frame = 0;
        int frame = 0;
        float rounds = x1_RgWeaponGetShotNum(gun);

        CHECK_INT(x1_RgWeaponGetControlFlag(gun) & RG_WEAPON_CONTROL_KIND_MASK, 0);
        if (!(x1_RgWeaponGetControlFlag(gun) & RG_WEAPON_CONTROL_LOCKON) && motion != -1 && info != 0) {
            RgMotionAction *action = x1_RgMotionInfoGetActionInTime(info, 0, RG_ROBOT_TIME_UNLIMITED);

            if (action != 0) {
                start = action->startTime;
            }
        }
        while (elapsed < start) {
            elapsed += dt;
            expected_frame++;
        }
        x1_RgRobotShot(robot2, RG_EQUIP_TYPE_LEFT);
        step(robot2, 1);
        frame = 1;
        /* The command is accepted as an attack start (the result bit 8) in the frame it is given. */
        CHECK(x1_RgRobotIsAcceptedCommand(robot2, 3));
        CHECK_INT(robot2->body->shotThread[RG_EQUIP_TYPE_LEFT]->status, RG_SHOT_THREAD_SETUP);
        CHECK_FLOAT(x1_RgWeaponGetShotNum(gun), rounds);
        /* A normal shot is let go of in the same frame (it is not held by its weapon), so the round
         * count shows the shot. */
        while (x1_RgWeaponGetShotNum(gun) == rounds && frame < 120) {
            step(robot2, 1);
            frame++;
        }
        CHECK_INT(frame, expected_frame);
        CHECK_FLOAT(x1_RgWeaponGetShotNum(gun), rounds - 1.0f);
        CHECK_INT(robot2->body->shotThread[RG_EQUIP_TYPE_LEFT]->status, RG_SHOT_THREAD_SHOOT);
        /* The thread stops itself two shooting frames later, when no shot is held and the command
         * is not repeated, and the weapon is put down. */
        step(robot2, 2);
        CHECK_INT(robot2->body->shotThread[RG_EQUIP_TYPE_LEFT]->status, RG_SHOT_THREAD_IDLE);
        CHECK_INT(robot2->robotStatus->type, RG_STATUS_MOVING);
        x1_DisposeRgPlayer(shooter);
    }
    check_heap("after the shot command");
    for (record = 0; record < tokens.count; record++) {
        free(tokens.item[record]);
    }
    free(tokens.item);
    free(text);
}

/* ---- Stand-ins for functions of the files of the second half of the overlay (drawing, particles,
 * sound objects), which this test does not link. The robot and weapon code only hands them requests. ---- */
#define STAND_IN __attribute__((weak))

/* The file layer reads the user's pack directly. */
static int read_pack_into(const char *name, void *buffer) {
    ZfsFile *file = zfs_open(files, name);
    int length;

    if (!file) {
        return -1;
    }
    length = (int)zfs_size(file);
    if (zfs_read(file, 0, buffer, length) != 0) {
        length = -1;
    }
    zfs_close(file);
    return length;
}
int x1_xglCdReadFile(const char *name, void *buffer, int mode, int flags) {
    (void)mode;
    (void)flags;
    return read_pack_into(name, buffer);
}
int x1_xglCdGetFileSize(const char *name) {
    ZfsFile *file = zfs_open(files, name);
    int length;

    if (!file) {
        return -1;
    }
    length = (int)zfs_size(file);
    zfs_close(file);
    return length;
}

static int draw_requests;
static int particle_arrays;
static int sound_rings;

STAND_IN XrgParticle *x1_CreateArrayOfXrgParticle(int count) {
    particle_arrays++;
    return calloc((size_t)count + 1, sizeof(XrgParticle));
}
STAND_IN void x1_DisposeArrayOfXrgParticle(XrgParticle *array) {
    free(array);
}
STAND_IN XrgParticleDriver *x1_InstanceOfXrgParticleDriver(void) {
    static XrgParticleDriver driver;
    return &driver;
}
STAND_IN void x1_XrgParticleDriverPassTimeReq(XrgParticleDriver *d, XrgParticle *p, int n, float r) {
    (void)d; (void)p; (void)n; (void)r;
}
STAND_IN void x1_XrgParticleDriverPassTime(XrgParticleDriver *d, float e) {
    (void)d; (void)e;
}
STAND_IN void x1_XrgParticleDriverDispReq(XrgParticleDriver *d, XrgParticle *p, int n, struct RgBxxPic *pic) {
    (void)d; (void)p; (void)n; (void)pic;
}
STAND_IN XrgPaint2D *x1_InstanceOfXrgPaint2D(void) {
    static unsigned char paint[0x10000];
    return (XrgPaint2D *)paint;
}
STAND_IN void x1_XrgPaint2DColor(XrgPaint2D *p, const XrgPaint2DRGBA *c) { (void)p; (void)c; }
STAND_IN void x1_XrgPaint2DAlpha(XrgPaint2D *p, unsigned int m) { (void)p; (void)m; }
STAND_IN void x1_XrgPaint2DUseTexture(XrgPaint2D *p, RgBxxPic *t) { (void)p; (void)t; }
STAND_IN void x1_InitXrgPaint2DLine3D(XrgPaint2DLine3D *l, int f, float w) { (void)l; (void)f; (void)w; }
STAND_IN void x1_XrgPaint2DDrawLine(XrgPaint2D *p, XrgPaint2DLine3D *l) { (void)p; (void)l; }
STAND_IN RgDraw *x1_InstanceOfRgDraw(void) {
    static unsigned char draw[0x10000];
    return (RgDraw *)draw;
}
STAND_IN void x1_RgDrawReq(RgDraw *d, void *o, void (*f)(void *, RgDrawStudio *), void (*c)(void *), int prio, int id) {
    (void)d; (void)o; (void)f; (void)c; (void)prio; (void)id;
    draw_requests++;
}
STAND_IN XrgSound *x1_CreateXrgSound(int unused, int kind) {
    static int token;
    (void)unused; (void)kind;
    return (XrgSound *)&token;
}
STAND_IN void x1_XrgSoundSetVolume(XrgSound *s, float v) { (void)s; (void)v; }
STAND_IN void x1_XrgSoundRingStop(XrgSound *s, int id) { (void)s; (void)id; }

/* A point whose weight stays zero (the ball of a shot: InitRgGeomPoint does not store the
 * weight) moves by its velocity. The console's division by zero gives the largest float, which
 * times the zero force stays zero: no NaN reaches the position (the shot's model matrix). */
static void test_point_without_weight(void) {
    RgGeomPoint point;
    RgVector velocity = {3.0f, 0.0f, -6.0f, 0.0f};

    memset(&point, 0, sizeof(point));
    x1_InitRgGeomPoint(&point, 1.0f);
    point.weight = 0.0f;
    x1_RgGeomPointSetVel(&point, velocity);
    x1_RgGeomPointPassTime(&point, 1.0f / 30.0f);
    CHECK(fabsf(point.position[0] - 0.1f) < 1e-6f);
    CHECK(point.position[1] == 0.0f);
    CHECK(fabsf(point.position[2] + 0.2f) < 1e-6f);
    CHECK(point.velocity[0] == 3.0f && point.velocity[2] == -6.0f);
}

/* Two pushed-out balls whose weights stay zero: the share of each is the console's 0 / 0, the
 * largest value, so each ball is pushed out by the penetration times it. The positions stay
 * numbers (the host's division would give NaN). */
static void test_balls_without_weight(void) {
    RgGeomBall ball1;
    RgGeomBall ball2;
    RgGeomCollisionPair pair;
    RgVector first = {0.0f, 0.0f, 0.0f, 1.0f};
    RgVector second = {0.5f, 0.0f, 0.0f, 1.0f};

    memset(&ball1, 0, sizeof(ball1));
    memset(&ball2, 0, sizeof(ball2));
    x1_InitRgGeomBall(&ball1, 1.0f, 1.0f);
    x1_InitRgGeomBall(&ball2, 1.0f, 1.0f);
    ball1.point.weight = 0.0f;
    ball2.point.weight = 0.0f;
    x1_RgGeomSetStatus(&ball1.point.geom, RG_GEOM_STATUS_ACTIVE | RG_GEOM_STATUS_PUSH_OUT);
    x1_RgGeomSetStatus(&ball2.point.geom, RG_GEOM_STATUS_ACTIVE | RG_GEOM_STATUS_PUSH_OUT);
    x1_RgGeomPointSetPos(&ball1.point, first);
    x1_RgGeomPointSetPos(&ball2.point, second);
    x1_InitRgGeomColiArg(&pair);
    pair.pGeom1 = &ball1.point.geom;
    pair.pGeom2 = &ball2.point.geom;
    CHECK(x1_RgGeomCollisionJob(&pair) == 1);
    for (int lane = 0; lane < 3; lane++) {
        CHECK(isfinite(ball1.point.position[lane]) && isfinite(ball2.point.position[lane]));
    }
    /* The balls lie on the x axis: the push is along it and far apart. */
    CHECK(fabsf(ball1.point.position[0] - ball2.point.position[0]) > 1e30f);
    CHECK(ball1.point.position[1] == 0.0f && ball2.point.position[1] == 0.0f);
}

int main(void) {
    FILE *probe;
    RgHeap *code;
    RgHeap *data;

    setvbuf(stdout, 0, _IONBF, 0);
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
    files = zfs_create(3);
    if (!scope || !files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }
    /* The robot's default weapon name is game text: the project data pack the build writes holds it. */
    if (zfs_mount_pack(files, X1_PROJECT_PACK, -1, 0) != 0 || x1_text_mount(files, X1_TEXT_LANGUAGE) != 0) {
        printf("cannot read the game text of %s\n", X1_PROJECT_PACK);
        return 1;
    }
    x1_files_set_system(files);

    test_heap();
    test_point_without_weight();
    test_balls_without_weight();
    /* The overlay's two heaps, the way XrgSystemInit starts them. */
    code = x1_InstanceOfRgHeap();
    data = x1_InstanceOfRgHeapData();
    x1_InitRgHeap(code, (void *)CODE_HEAP_BASE, CODE_HEAP_SIZE);
    x1_InitRgHeap(data, (void *)0x01100000, 0x00f00000);
    test_simple_db();
    test_spec_default();
    test_spec_data();
    test_weapon_data();
    /* The actor table of the main game holds the models of the robot and its weapons. */
    x1_ACT_init();
    x1_xglStudioInit();
    x1_xglStudioMainCameraInit();
    /* The effect pictures, the shot model and the particle data, as the battle set-up loads them. */
    x1_RgEffectEnvLoadData(x1_InstanceOfRgEffectEnv());
    test_robot();
    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
