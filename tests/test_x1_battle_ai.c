/* The think machine of ov01/cmd.c against the enemy AI programs of the user's pack.
 *
 * The tutorial battle of the opening chain is the stage ST9001 (class JumpBattle): its
 * configuration cf9001.txt loads the map MC_VOK21 (map id 36, entry 1 of the think map
 * table, so data\yamamoto\think\think001.bin), and its script gives the field enemy the
 * monster set 3 (Enepc.setGroup(3, 3, 3, 3)). That set spawns the units 115, 116 and 117 on
 * stage 1 and runs an init script.
 *
 * First an independent decoder written here from documentation/formats/game-tables.md
 * ("Enemy AI programs (think files)") walks every program of the file from its entry points
 * (the scripts of the monster sets and spawn lists), following jumps, calls and jump
 * tables: every instruction, operand, string and target must lie inside the file. The same
 * walk over all 100 files must give the documented use count of every opcode.
 *
 * Then the real interpreter runs the tutorial set: the init script until it ends, then the
 * attack script of each enemy for several turns. The commands the programs issue reach weak
 * stand-ins that record them. Each enemy must act every turn with a normal technique of its
 * own on a living party member, which is what its program allows (ATKTBL, ATKSET, THINKSET).
 * The file lies in an allocation of its exact size, the test is meant to run under the
 * address sanitizer, the interpreter must report no refused access, and the file's bytes
 * must not change. A file larger than the original's think buffer is cut by the copy, and
 * accesses outside a small hand-made program are refused instead of reaching memory.
 *
 * The camera half runs on the camera data of the battle stage file map001.bin. Exit code 77
 * means that the pack is not there. */
#include "cmd.h" /* src/ov01/cmd.h: the records of the think machine */
#include "zohar/zfs.h"
#include "zohar/zmem.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define TUTORIAL_THINK "data\\yamamoto\\think\\think001.bin"
#define TUTORIAL_STAGE "data\\yamamoto\\map\\map001.bin"
#define TUTORIAL_SET 3
#define TURNS 6

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 40)                                                                                         \
                printf("FAILED line %d: %s\n", __LINE__, #condition);                                                  \
        }                                                                                                              \
    } while (0)

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long actual_value = (long long)(actual);                                                                  \
        long long expected_value = (long long)(expected);                                                              \
        checks++;                                                                                                      \
        if (actual_value != expected_value) {                                                                          \
            failures++;                                                                                                \
            if (failures < 40)                                                                                         \
                printf("FAILED line %d: %s is %lld, expected %lld\n", __LINE__, #actual, actual_value,                 \
                       expected_value);                                                                                \
        }                                                                                                              \
    } while (0)

static ZfsSystem *files;

/* Reads a file of the pack into an allocation of exactly its size. */
static unsigned char *read_pack_file(const char *name, int *size_out) {
    ZfsFile *file = zfs_open(files, name);
    unsigned char *bytes;
    int size;

    if (!file)
        return 0;
    size = (int)zfs_size(file);
    bytes = malloc((size_t)size);
    if (bytes && zfs_read(file, 0, bytes, (size_t)size) != 0) {
        free(bytes);
        bytes = 0;
    }
    zfs_close(file);
    *size_out = size;
    return bytes;
}

static uint64_t fnv1a(const unsigned char *bytes, int size) {
    uint64_t hash = 0xcbf29ce484222325ull;
    int i;

    for (i = 0; i < size; i++) {
        hash ^= bytes[i];
        hash *= 0x100000001b3ull;
    }
    return hash;
}

/* ---- The independent decoder ---- */

static int rd16(const unsigned char *bytes, int offset) {
    return (int16_t)(bytes[offset] | (bytes[offset + 1] << 8));
}

/*
 * Operands of each opcode, from the opcode table of the documentation: n a number, r a
 * register, J a jump target, s a string, T a count then that many jump targets. A null
 * entry is an opcode no program may use (30, 31 and those past 98).
 */
static const char *const operandFormat[99] = {
    "",    "J",     "J",     "",     "nnnJ", "nT",   "nT",    "rn",       "r",       "r",   /* 0 */
    "rn",  "rn",    "rn",    "rn",   "rn",   "rn",   "rn",    "rn",       "r",       "r",   /* 10 */
    "rn",  "n",     "r",     "rnn",  "rnn",  "r",    "s",     "nn",       "",        "",    /* 20 */
    0,     0,       "nn",    "sn",   "",     "",     "",      "rnn",      "rn",      "rnn", /* 30 */
    "rnn", "rnn",   "rnnn",  "rn",   "rnn",  "nn",   "nn",    "nn",       "rnnJ",    "rnn", /* 40 */
    "r",   "rn",    "nnn",   "nnnn", "nnnn", "",     "",      "",         "",        "",    /* 50 */
    "",    "",      "",      "",     "",     "nnn",  "nnnnn", "nnnnnnnn", "nnnnnnn", "nnn", /* 60 */
    "nnn", "nnnnn", "nnnnn", "r",    "rn",   "rrr",  "n",     "n",        "n",       "",    /* 70 */
    "rJ",  "n",     "n",     "",     "",     "",     "",      "n",        "nnnn",    "rn",  /* 80 */
    "r",   "n",     "r",     "r",    "r",    "rnnn", "rnnn",  "nnn",      "nn",             /* 90 */
};

/* Opcodes after which the program does not go on with the next instruction. */
static int ends_flow(int op) {
    return op == 0 || op == 1 || op == 3 || op == 5;
}

#define MAX_ENTRIES 4096

typedef struct Walk {
    const unsigned char *bytes;
    int size;
    unsigned char *seen;
    int pending[MAX_ENTRIES];
    int pending_count;
    int entries;
    int instructions;
    int histogram[99];
    int outside;          /* instructions, operands, strings or targets outside the file */
    int register_targets; /* jump targets taken from a register (not followed) */
    int thinkset_seen;
} Walk;

static void walk_push(Walk *walk, int target) {
    if (target < 0 || target + 2 > walk->size) {
        walk->outside++;
        return;
    }
    if (walk->pending_count < MAX_ENTRIES)
        walk->pending[walk->pending_count++] = target & ~1;
}

/* Walks the program at pc and everything it reaches. */
static void walk_from(Walk *walk, int pc) {
    walk_push(walk, pc);
    while (walk->pending_count > 0) {
        pc = walk->pending[--walk->pending_count];
        for (;;) {
            const char *format;
            int op;
            int p;

            if (pc < 0 || pc + 2 > walk->size) {
                walk->outside++;
                break;
            }
            if (walk->seen[pc])
                break;
            walk->seen[pc] = 1;
            op = rd16(walk->bytes, pc);
            if (op < 0 || op >= 99 || operandFormat[op] == 0) {
                walk->outside++;
                break;
            }
            walk->histogram[op]++;
            walk->instructions++;
            if (op == 34)
                walk->thinkset_seen = 1;
            p = pc + 2;
            for (format = operandFormat[op]; *format; format++) {
                if (*format == 's') {
                    int end = p;

                    while (end < walk->size && walk->bytes[end] != 0)
                        end++;
                    if (end >= walk->size) {
                        walk->outside++;
                        return;
                    }
                    p = end + 1;
                    p += p & 1;
                } else if (*format == 'T') {
                    int count;
                    int i;

                    if (p + 2 > walk->size) {
                        walk->outside++;
                        return;
                    }
                    count = rd16(walk->bytes, p);
                    p += 2;
                    for (i = 0; i < count; i++) {
                        int target;

                        if (p + 2 > walk->size) {
                            walk->outside++;
                            return;
                        }
                        target = rd16(walk->bytes, p) & 0xFFFF;
                        p += 2;
                        if (target & 0x8000)
                            walk->register_targets++;
                        else
                            walk_push(walk, target);
                    }
                } else {
                    int value;

                    if (p + 2 > walk->size) {
                        walk->outside++;
                        return;
                    }
                    value = rd16(walk->bytes, p) & 0xFFFF;
                    p += 2;
                    if (*format == 'r' && !(value & 0x8000))
                        walk->outside++;
                    if (*format == 'J') {
                        if (value & 0x8000)
                            walk->register_targets++;
                        else
                            walk_push(walk, value);
                    }
                }
            }
            if (ends_flow(op))
                break;
            pc = p;
        }
    }
}

/* Walks every program of a think file from the scripts of its monster sets and spawn lists.
 * Returns the number of monster sets. */
static int walk_file(Walk *walk, const unsigned char *bytes, int size) {
    int table = rd16(bytes, 0);
    int sets = 0;

    memset(walk, 0, sizeof(*walk));
    walk->bytes = bytes;
    walk->size = size;
    walk->seen = calloc((size_t)size, 1);
    for (; table + 10 <= size && rd16(bytes, table) != 0; table += 10) {
        int spawn = rd16(bytes, table);
        int field;

        sets++;
        for (field = 2; field <= 4; field++) {
            if (rd16(bytes, table + field * 2) != 0) {
                walk->entries++;
                walk_from(walk, rd16(bytes, table + field * 2));
            }
        }
        for (; spawn + 8 <= size && rd16(bytes, spawn) != 0; spawn += 8) {
            for (field = 2; field <= 3; field++) {
                if (rd16(bytes, spawn + field * 2) != 0) {
                    walk->entries++;
                    walk_from(walk, rd16(bytes, spawn + field * 2));
                }
            }
        }
    }
    free(walk->seen);
    walk->seen = 0;
    return sets;
}

/* The use count of every opcode over the 100 files, from the opcode table of the
 * documentation. */
static const int documentedUses[99] = {
    [0] = 1281, [1] = 563,  [2] = 278,  [3] = 244, [4] = 2314, [5] = 27,   [6] = 2,    [7] = 3390, [8] = 145,
    [9] = 341,  [10] = 55,  [11] = 15,  [12] = 22, [13] = 16,  [14] = 21,  [15] = 36,  [16] = 15,  [20] = 736,
    [21] = 24,  [22] = 16,  [23] = 131, [24] = 87, [25] = 54,  [26] = 87,  [32] = 734, [33] = 826, [34] = 871,
    [35] = 21,  [36] = 77,  [37] = 56,  [38] = 14, [39] = 235, [40] = 330, [41] = 71,  [42] = 60,  [43] = 7,
    [44] = 250, [45] = 249, [46] = 5,   [47] = 12, [48] = 114, [49] = 44,  [50] = 3,   [51] = 23,  [82] = 284,
    [84] = 272, [85] = 28,  [86] = 27,  [87] = 77, [89] = 132, [90] = 10,  [91] = 36,  [92] = 11,  [93] = 3,
    [95] = 46,  [96] = 9,   [97] = 7,
};

static void check_all_files(void) {
    int total[99] = {0};
    int sets = 0;
    int outside = 0;
    int bytes_total = 0;
    int number;
    int op;
    int mismatches = 0;

    for (number = 0; number < 100; number++) {
        char name[64];
        unsigned char *bytes;
        int size;
        Walk walk;

        snprintf(name, sizeof(name), "data\\yamamoto\\think\\think%03d.bin", number);
        bytes = read_pack_file(name, &size);
        CHECK(bytes != 0);
        if (!bytes)
            continue;
        bytes_total += size;
        sets += walk_file(&walk, bytes, size);
        outside += walk.outside;
        for (op = 0; op < 99; op++)
            total[op] += walk.histogram[op];
        free(bytes);
    }
    for (op = 0; op < 99; op++) {
        if (total[op] != documentedUses[op]) {
            mismatches++;
            printf("opcode %d: %d uses, the documentation counts %d\n", op, total[op], documentedUses[op]);
        }
    }
    CHECK_INT(bytes_total, 186762);
    CHECK_INT(sets, 1040);
    CHECK_INT(outside, 0);
    CHECK_INT(mismatches, 0);
    printf("all think files: %d bytes, %d monster sets, opcode use counts %s the documentation\n", bytes_total, sets,
           mismatches == 0 ? "equal to" : "DIFFERENT FROM");
}

/* ---- The battle around the interpreter: the test's own definitions, which replace the real
 * ones (the test is linked first with multiple definitions allowed) ---- */
#define STAND_IN

#define UNIT_COUNT 6
#define PARTY_COUNT 3

static BattleUnit units[UNIT_COUNT];
static BattleWork works[UNIT_COUNT];
static CalcUnitParam params[UNIT_COUNT];
static BattleUnit *partyTable[PARTY_COUNT];
static BattleUnit *enemyTable[UNIT_COUNT - PARTY_COUNT];
static unsigned int randomState = 12345;
static int cameraFlag;

/* Every unit command list the programs issued: unit, then the first four words. */
#define MAX_COMMANDS 256
typedef struct IssuedCommand {
    int unit;
    int word[4];
} IssuedCommand;
static IssuedCommand issued[MAX_COMMANDS];
static int issuedCount;
static int messages;
static int messageFramesLeft;
static int pageCheckCalls;
static int vpadEnables;

/* The message task the machine opened, run once per frame like the object scheduler. */
static unsigned char messageSlot[0x80] __attribute__((aligned(16)));
static int (*messageCallback)(XglTaskPrefix *task);

static int unit_number(BattleUnit *unit) {
    int i;

    for (i = 0; i < UNIT_COUNT; i++)
        if (unit == &units[i])
            return i;
    return -1;
}

STAND_IN int zgs_printf(const char *format, ...) {
    va_list arguments;

    if (getenv("THINK_TRACE")) {
        va_start(arguments, format);
        vprintf(format, arguments);
        va_end(arguments);
    }
    return 0;
}
STAND_IN CalcUnitParam *x1_calcUPGet(BattleUnit *unit) {
    int number = unit_number(unit);

    return number >= 0 ? &params[number] : 0;
}
STAND_IN int x1_unitNoGet(BattleUnit *unit) {
    return unit_number(unit);
}
STAND_IN BattleUnit *x1_unitPtrGet(int unitNo) {
    return unitNo >= 0 && unitNo < UNIT_COUNT ? &units[unitNo] : 0;
}
/* The unit references of command words: the unit number plus one, 0 for no unit. */
STAND_IN int x1_unitRefGet(BattleUnit *unit) {
    return unit_number(unit) + 1;
}
STAND_IN BattleUnit *x1_unitRefUnit(int ref) {
    return x1_unitPtrGet(ref - 1);
}
STAND_IN int x1_unitTblGet(int side, BattleUnit ***table) {
    *table = side == 0 ? partyTable : enemyTable;
    return side == 0 ? PARTY_COUNT : UNIT_COUNT - PARTY_COUNT;
}
STAND_IN int x1_unitLiveNumGet(int side) {
    int count = 0;
    int i;

    for (i = side == 0 ? 0 : PARTY_COUNT; i < (side == 0 ? PARTY_COUNT : UNIT_COUNT); i++)
        if (!(works[i].flags & ACTOR_FLAG_DEAD))
            count++;
    return count;
}
STAND_IN int x1_unitCmdListSet(BattleUnit *unit, int *command) {
    if (issuedCount < MAX_COMMANDS) {
        issued[issuedCount].unit = unit_number(unit);
        memcpy(issued[issuedCount].word, command, sizeof(issued[issuedCount].word));
        issuedCount++;
    }
    return 1;
}
STAND_IN int x1_rnd(int max) {
    randomState = randomState * 1103515245u + 12345u;
    return max > 0 ? (int)((randomState >> 16) % (unsigned int)(max + 1)) : 0;
}
static int monsSetNo = TUTORIAL_SET;
STAND_IN int x1_monsSetNoGet(void) {
    return monsSetNo;
}
STAND_IN void x1_monsSetNoSet(int number) {
    monsSetNo = number;
}
static int stageNo = 1;
STAND_IN int x1_mapNoGet(void) {
    return stageNo;
}
STAND_IN void x1_mapNoSet(int number) {
    stageNo = number;
}
STAND_IN int x1_cameraFlagGet(void) {
    return cameraFlag;
}
STAND_IN int x1_calcTrg2PE(BattleUnit *unit, int flags) {
    (void)flags;
    return unit_number(unit) < PARTY_COUNT ? 1 : 0;
}
STAND_IN short x1_calcAtkChk(BattleUnit *unit, BattleUnit *target, int tecId) {
    (void)unit;
    (void)tecId;
    return !(target->work->flags & ACTOR_FLAG_DEAD);
}
STAND_IN int x1_calcLineChk(BattleUnit *unit) {
    (void)unit;
    return 0;
}
STAND_IN int x1_calcBoostChk(BattleUnit *unit, int mode) {
    (void)unit;
    (void)mode;
    return 0;
}
STAND_IN int x1_calcBoost(BattleUnit *unit, int mode) {
    (void)unit;
    (void)mode;
    return 0;
}
STAND_IN int x1_calcStatGet(BattleUnit *unit, int category, int flag) {
    (void)unit;
    (void)category;
    (void)flag;
    return 0;
}
STAND_IN int x1_calcStatSet(BattleUnit *unit, int category, int mask, int force) {
    (void)unit;
    (void)category;
    (void)mask;
    (void)force;
    return 0;
}
STAND_IN void x1_calcStatReset(BattleUnit *unit, int category, int mask, int alt) {
    (void)unit;
    (void)category;
    (void)mask;
    (void)alt;
}
static TecRecord tecRecord;
STAND_IN TecRecord *x1_dataTecGet(int tecId) {
    (void)tecId;
    return &tecRecord;
}
static EthRecord etherRecord;
STAND_IN EthRecord *x1_dataEthGet(int id) {
    (void)id;
    return &etherRecord;
}
STAND_IN BattleUnit *x1_unitEnCreate(short *pl) {
    (void)pl;
    return 0;
}
STAND_IN int x1_dataCdSync(void) {
    return 0;
}
STAND_IN void *x1_dataThinkAdrGet(void) {
    return 0;
}
static void *cameraData;
STAND_IN void *x1_dataMapCameraAdrGet(int mapNo) {
    (void)mapNo;
    return cameraData;
}
STAND_IN void x1_dataVPadSet(int mask) {
    (void)mask;
}
STAND_IN void x1_dataVPadModeSet(int enable) {
    vpadEnables += enable != 0;
}
STAND_IN int x1_menuTimeGet(void) {
    return 0;
}
STAND_IN int x1_cfEncountGet(void) {
    return 0;
}
STAND_IN int x1_cfEventGet(void) {
    return 0;
}
STAND_IN int x1_thinkNoGet(void) {
    return 1;
}
STAND_IN void x1_debugThinkPrint(short cmd, short pc, short newPc) {
    (void)cmd;
    (void)pc;
    (void)newPc;
}
STAND_IN ObjectTask *x1_objEntryPure(int (*callback)(XglTaskPrefix *task)) {
    memset(messageSlot, 0, sizeof(messageSlot));
    messageCallback = callback;
    return (ObjectTask *)messageSlot;
}
STAND_IN void x1_objRemovePure(ObjectTask *task) {
    (void)task;
    messageCallback = 0;
}
STAND_IN void x1_eBattleWinOpen2(void *params) {
    (void)params;
    messages++;
}
STAND_IN void x1_eBattleWinOpen4(void *params) {
    (void)params;
    messages++;
    messageFramesLeft = 30;
}
STAND_IN void x1_eBattleWinMain2(void) {}
STAND_IN void x1_eBattleWinClose2(void) {}
STAND_IN void x1_eBattleWinMain4(void) {}
STAND_IN void x1_eBattleWinClose4(void) {}
STAND_IN int x1_eBattleWinPageCheck4(void) {
    pageCheckCalls++;
    return --messageFramesLeft <= 0;
}
STAND_IN void x1_mapMulSet(const union MapMultiplier *value) {
    (void)value;
}

/* The battle camera: every point set and every move started. */
static int cameraSets;
static int cameraMoves;
static int cameraShakes;
static SdvCameraPoint lastCameraPoint;
static SdvCameraMove lastCameraMove;
STAND_IN void x1_MCamSet(unsigned int kind, SdvCameraPoint *point) {
    (void)kind;
    cameraSets++;
    lastCameraPoint = *point;
}
STAND_IN void x1_MCamMove(unsigned int kind, SdvCameraMove *move) {
    (void)kind;
    cameraMoves++;
    lastCameraMove = *move;
}
STAND_IN Vector4 *x1_MCamGetCurrentCoord(Vector4 *coord, int kind) {
    (void)kind;
    coord->x = 1.0f;
    coord->y = 2.0f;
    coord->z = 3.0f;
    coord->w = 1.0f;
    return coord;
}
STAND_IN void x1_MCamStopMove(unsigned int kind) {
    (void)kind;
}
STAND_IN int x1_MCamIsMoving(unsigned int kind) {
    (void)kind;
    return 0;
}
STAND_IN void x1_MCamShake(unsigned int a, unsigned int b, unsigned int c, unsigned int d, unsigned int e) {
    (void)a;
    (void)b;
    (void)c;
    (void)d;
    (void)e;
    cameraShakes++;
}
STAND_IN float x1_MCamGetLengthActor(int selector) {
    (void)selector;
    return 1.0f;
}
STAND_IN void x1_sefGetNullPosition(Vector4 *position, Actor *actor, unsigned int index, int flag) {
    (void)actor;
    (void)index;
    (void)flag;
    memset(position, 0, sizeof(*position));
}
STAND_IN void x1_xglStudioGetLight(StudioLight **light) {
    static StudioLight studioLight;

    *light = &studioLight;
}
STAND_IN void x1_xglLightIntensityAmbient(StudioLight *light, const XglLightQuadword *intensity) {
    (void)light;
    (void)intensity;
}
STAND_IN void x1_xglLightIntensityParallel(StudioLight *light, unsigned int index, const XglLightQuadword *intensity) {
    (void)light;
    (void)index;
    (void)intensity;
}
STAND_IN void x1_xglLightDirection(StudioLight *light, unsigned int index, const Vector4 *direction) {
    (void)light;
    (void)index;
    (void)direction;
}

/* One frame of the battle: the think processes, then the message task. */
static void battle_frame(void) {
    x1_thinkProcessExec();
    if (messageCallback)
        messageCallback((XglTaskPrefix *)messageSlot);
}

/* Runs frames until no enemy program runs. Returns the number of frames. */
static int run_until_idle(int limit) {
    int frames = 0;

    while (!x1_thinkExecChk() && frames < limit) {
        battle_frame();
        frames++;
    }
    return frames;
}

static void setup_units(const short *spawn) {
    static const short partyIds[PARTY_COUNT] = {2, 3, 1};
    int i;

    memset(units, 0, sizeof(units));
    memset(works, 0, sizeof(works));
    memset(params, 0, sizeof(params));
    for (i = 0; i < UNIT_COUNT; i++) {
        units[i].work = &works[i];
        if (i < PARTY_COUNT) {
            partyTable[i] = &units[i];
            params[i].charaId = partyIds[i];
        } else {
            enemyTable[i - PARTY_COUNT] = &units[i];
            works[i].flags = ACTOR_FLAG_ENEMY;
            /* As unitCreate does: the enemy's spawn entry in the think data. */
            params[i].charaId = spawn[(i - PARTY_COUNT) * 4];
            params[i].posId = spawn[(i - PARTY_COUNT) * 4 + 1];
            params[i].placement = (s16 *)(spawn + (i - PARTY_COUNT) * 4);
            params[i].normalTechniqueId[0] = (short)(100 + i * 10);
            params[i].normalTechniqueId[1] = (short)(101 + i * 10);
        }
        params[i].maxHp = 100;
        params[i].currentHp = 100;
    }
}

static int has_technique(const CalcUnitParam *param, int tec) {
    int i;

    for (i = 0; i < CALC_NORMAL_TECHNIQUE_COUNT; i++)
        if (param->normalTechniqueId[i] != 0 && param->normalTechniqueId[i] == tec)
            return 1;
    return 0;
}

static void run_tutorial(const unsigned char *file, int size) {
    const short *spawn;
    Walk walk;
    int enemy;
    int turn;
    int frames;
    int acted[UNIT_COUNT][TURNS];
    int attacks = 0;
    int observes = 0;
    int errorsBefore;

    memset(acted, 0, sizeof(acted));
    monsSetNo = TUTORIAL_SET;
    x1_thinkFileSet(file, size);
    x1_thinkInit();
    CHECK_INT(x1_thinkDataSizeGet(), size);
    CHECK_INT(x1_thinkMonsTblNumGet(), walk_file(&walk, file, size));
    CHECK_INT(stageNo, rd16(file, rd16(file, 0) + TUTORIAL_SET * 10 + 2));
    spawn = (const short *)x1_thinkMonsTblGet(TUTORIAL_SET);
    CHECK(spawn != 0);
    if (!spawn)
        return;
    CHECK_INT(spawn[0], 115);
    CHECK_INT(spawn[4], 116);
    CHECK_INT(spawn[8], 117);
    CHECK_INT(spawn[12], 0);
    setup_units(spawn);
    errorsBefore = x1_thinkAccessErrorCount();

    /* The set's init script: the tutorial's messages, the virtual pad and the waits. */
    CHECK_INT(x1_thinkInitExec(), 1);
    CHECK(!x1_thinkExecChk());
    frames = run_until_idle(5000);
    CHECK(x1_thinkExecChk());
    CHECK(messages >= 6);
    CHECK(vpadEnables >= 1);
    printf("init script: %d frames, %d messages\n", frames, messages);

    for (turn = 0; turn < TURNS; turn++) {
        /* From the fourth turn on, the second party member is down. */
        if (turn == 3)
            works[1].flags |= ACTOR_FLAG_DEAD;
        for (enemy = PARTY_COUNT; enemy < UNIT_COUNT; enemy++) {
            int first = issuedCount;
            int i;

            /* The enemy's attack script is a program that ends with THINKSET. */
            memset(&walk, 0, sizeof(walk));
            walk.bytes = file;
            walk.size = size;
            walk.seen = calloc((size_t)size, 1);
            walk_from(&walk, spawn[(enemy - PARTY_COUNT) * 4 + 2]);
            free(walk.seen);
            CHECK(walk.thinkset_seen);
            CHECK_INT(walk.outside, 0);

            CHECK_INT(x1_thinkUnitAtkExec(&units[enemy]), 1);
            run_until_idle(1000);
            CHECK(x1_thinkExecChk());
            for (i = first; i < issuedCount; i++) {
                IssuedCommand *command = &issued[i];

                CHECK_INT(command->unit, enemy);
                if (command->word[0] == 1) {
                    int target = command->word[2] - 1; /* a unit reference */

                    CHECK(has_technique(&params[enemy], command->word[1]));
                    CHECK(target >= 0 && target < PARTY_COUNT);
                    CHECK(target >= 0 && target < PARTY_COUNT && !(works[target].flags & ACTOR_FLAG_DEAD));
                    CHECK_INT(command->word[3], -1);
                    acted[enemy][turn] = 1;
                    attacks++;
                } else {
                    /* Without a technique the program ends the turn: command 8 alone. */
                    CHECK_INT(command->word[0], 8);
                }
            }
            /* THINKSET always ends with the unit's end-of-turn command. */
            CHECK(issuedCount > first);
            if (issuedCount > first)
                CHECK_INT(issued[issuedCount - 1].word[0], 8);
            if (!acted[enemy][turn])
                observes++;
        }
    }
    for (enemy = PARTY_COUNT; enemy < UNIT_COUNT; enemy++)
        for (turn = 0; turn < TURNS; turn++)
            CHECK(acted[enemy][turn]);
    CHECK_INT(x1_thinkAccessErrorCount(), errorsBefore);
    printf("tutorial set %d: %d enemies acted in %d turns, %d attacks, %d commands, %d messages\n", TUTORIAL_SET,
           UNIT_COUNT - PARTY_COUNT, TURNS, attacks, issuedCount, messages);
}

/* Every attack and damage script of every monster set of the file, once, with the same
 * battle around it: none may touch memory outside the data. */
static void run_every_set(const unsigned char *file, int size) {
    int table = rd16(file, 0);
    int scripts = 0;
    int errorsBefore = x1_thinkAccessErrorCount();
    int set;

    for (set = 0; rd16(file, table + set * 10) != 0; set++) {
        int spawn = rd16(file, table + set * 10);
        int entry;

        for (entry = 0; entry < UNIT_COUNT - PARTY_COUNT && rd16(file, spawn + entry * 8) != 0; entry++) {
            int script = rd16(file, spawn + entry * 8 + 4);
            ThinkMonsEntry *list = x1_thinkMonsTblGet(set);

            if (script == 0 || list == 0)
                continue;
            params[PARTY_COUNT + entry].placement = (s16 *)list + entry * 4;
            x1_thinkUnitAtkExec(&units[PARTY_COUNT + entry]);
            run_until_idle(2000);
            CHECK(x1_thinkExecChk());
            scripts++;
        }
    }
    CHECK_INT(x1_thinkAccessErrorCount(), errorsBefore);
    printf("every set of the file: %d attack scripts run, %d refused accesses\n", scripts,
           x1_thinkAccessErrorCount() - errorsBefore);
}

/* A file larger than the original's buffer is cut to its size by the copy. */
static void check_oversized(const unsigned char *file, int size) {
    int bigSize = THINK_DATA_CAPACITY + 0x1000;
    unsigned char *big = malloc((size_t)bigSize);
    int i;

    memset(big, 0xA5, (size_t)bigSize);
    memcpy(big, file, (size_t)size);
    monsSetNo = TUTORIAL_SET;
    x1_thinkFileSet(big, bigSize);
    x1_thinkInit();
    CHECK_INT(x1_thinkDataSizeGet(), THINK_DATA_CAPACITY);
    CHECK(x1_thinkMonsTblGet(TUTORIAL_SET) != 0);
    for (i = 0; i < bigSize; i++)
        if (big[i] != (i < size ? file[i] : 0xA5))
            break;
    CHECK_INT(i, bigSize);
    printf("oversized record: %d bytes cut to %d\n", bigSize, x1_thinkDataSizeGet());
    free(big);
}

/* A hand-made program whose table and register accesses fall outside its data. */
static void check_refused_accesses(void) {
    /* +0: monster set table at 2; set 0: spawn list at 14, init script at 26. */
    static const short program[] = {
        2,      14,
        1,      26,
        0,      0, /* set 0 */
        0,         /* end of the sets */
        115,    10,
        0,      0, /* spawn list */
        0,      0, /* end of the list (padding) */
        23,     (short)0x8000,
        0x7000, 0, /* +26 TBLGET R00, 0x7000, 0: a table past the end */
        24,     (short)0x8001,
        0x7FF0, 4, /* TBLSET R01, 0x7FF0, 4: a store past the end */
        7,      (short)0x8002,
        0x6000, /* RSET R02, 0x6000 */
        7,      (short)0xC002,
        1, /* RSET [R02], 1: an indirect store past the end */
        7,      (short)0x8050,
        1,              /* RSET R80: a register the context does not have */
        26,     0x4241, /* PRINT "AB" without a terminator at the end */
    };
    int size = (int)sizeof(program);
    unsigned char *bytes = malloc((size_t)size);
    int errorsBefore;
    uint64_t hash;

    memcpy(bytes, program, (size_t)size);
    hash = fnv1a(bytes, size);
    monsSetNo = 0;
    x1_thinkFileSet(bytes, size);
    x1_thinkInit();
    CHECK_INT(x1_thinkDataSizeGet(), size);
    errorsBefore = x1_thinkAccessErrorCount();
    CHECK_INT(x1_thinkInitExec(), 1);
    run_until_idle(10);
    CHECK(x1_thinkExecChk());
    /* TBLGET, TBLSET, the indirect store, the register 80 and the string were refused. */
    CHECK_INT(x1_thinkAccessErrorCount() - errorsBefore, 5);
    CHECK(fnv1a(bytes, size) == hash);
    printf("hand-made program: %d accesses outside its %d bytes refused\n", x1_thinkAccessErrorCount() - errorsBefore,
           size);
    free(bytes);
}

/* The camera scripts of the battle stage file: its event tables and init script. */
static void run_stage_camera(void) {
    int size;
    unsigned char *file = read_pack_file(TUTORIAL_STAGE, &size);
    ZmemScope *scope = zmem_scope_open(ZMEM_SCREEN, "test stage");
    unsigned char *stage;
    int cameraOffset;
    int tables;
    int type;
    int errorsBefore;

    CHECK(file != 0);
    if (!file)
        return;
    stage = zmem_alloc(scope, (size_t)size, 64, "stage file");
    memcpy(stage, file, (size_t)size);
    cameraOffset = stage[0x10] | (stage[0x11] << 8) | (stage[0x12] << 16) | (stage[0x13] << 24);
    CHECK(cameraOffset > 0 && cameraOffset < size);
    cameraData = stage + cameraOffset;
    cameraFlag = 1;
    x1_camInit();
    tables = x1_thinkCamTblNumGet();
    CHECK(tables > 0);
    errorsBefore = x1_thinkAccessErrorCount();
    x1_camInitExec();
    for (type = 1; type <= 0x19; type++) {
        ThinkCamEvent event;

        memset(&event, 0, sizeof(event));
        event.type = type;
        event.unit = &units[PARTY_COUNT];
        event.target = &units[0];
        x1_camEventExec(&event);
        {
            int frame;

            for (frame = 0; frame < 600 && x1_thinkProcessKindChk(1) != 0; frame++)
                battle_frame();
        }
    }
    CHECK_INT(x1_thinkAccessErrorCount(), errorsBefore);
    CHECK(cameraSets > 0);
    printf("stage camera of %s: %d bytes from +0x%X, %d tables, camera sets %d, moves %d, shakes %d\n", TUTORIAL_STAGE,
           size - cameraOffset, cameraOffset, tables, cameraSets, cameraMoves, cameraShakes);
    if (cameraMoves > 0)
        printf("last camera move: duration %d, path %d, point mode %d\n", lastCameraMove.duration, lastCameraMove.path,
               lastCameraMove.target.mode);
    cameraFlag = 0;
    cameraData = 0;
    zmem_scope_close(scope);
    free(file);
}

int main(void) {
    FILE *probe = fopen(PACK_PATH, "rb");
    unsigned char *file;
    int size;
    uint64_t hash;
    Walk walk;
    int op;
    int sets;

    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    if (zmem_reserve((size_t)64 << 20) != 0) {
        printf("cannot reserve the game memory\n");
        return 1;
    }
    files = zfs_create(2);
    if (!files || zfs_mount_pack(files, PACK_PATH, 0, 0) != 0) {
        printf("cannot mount %s\n", PACK_PATH);
        return 1;
    }

    check_all_files();

    file = read_pack_file(TUTORIAL_THINK, &size);
    CHECK(file != 0);
    if (!file)
        return 1;
    hash = fnv1a(file, size);

    sets = walk_file(&walk, file, size);
    CHECK_INT(walk.outside, 0);
    CHECK(walk.entries > 0);
    printf("%s: %d bytes, %d monster sets, %d programs, %d instructions, %d jumps through registers\n", TUTORIAL_THINK,
           size, sets, walk.entries, walk.instructions, walk.register_targets);
    printf("opcode histogram:");
    for (op = 0; op < 99; op++)
        if (walk.histogram[op])
            printf(" %d:%d", op, walk.histogram[op]);
    printf("\n");

    run_tutorial(file, size);
    run_every_set(file, size);
    CHECK(fnv1a(file, size) == hash);
    run_stage_camera();
    check_oversized(file, size);
    check_refused_accesses();
    CHECK(fnv1a(file, size) == hash);

    x1_thinkRelease();
    CHECK_INT(x1_thinkDataSizeGet(), 0);
    free(file);
    zfs_destroy(files);
    printf("%d checks, %d failures\n", checks, failures);
    if (failures != 0)
        return 1;
    printf("test_x1_battle_ai: all checks passed\n");
    return 0;
}
