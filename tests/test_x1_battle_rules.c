/* The battle rules of ov01/calc.c and the unit commands of ov01/unit_cmd.c on the tutorial
 * battle's units, read from data\yamamoto\batdat.bin of the user's pack.
 *
 * The units are character 3 (at its starting values from dataPlUnitInit) and enemy unit
 * 115, the first enemy of the tutorial battle: the stage ST9001 (cf9001.txt loads MC_VOK21, map
 * id 36, think file think001.bin) starts the battle with the field enemy's group 3, and monster
 * set 3 of think001.bin spawns units 115 (position 13), 116 and 117.
 *
 * Part 1 runs the rules with the random generator seeded (xglRandSeedInit) and compares each
 * result with the documented formula (documentation/game/battle.md, "Damage calculation" and
 * the following sections) evaluated here from the file's bytes, which this test reads itself at
 * the offsets of documentation/formats/game-tables.md. The rules draw their numbers through
 * rnd(max) = xglSRand() % (max + 1); the test follows the same generator (the linear
 * congruential step of games/x1/port/x1_random.c) to know each draw.
 *
 * Part 1b runs the rules with each cheat (x1_cheats.h) off and on, for the party and for the enemy.
 *
 * Part 2 creates the two units with unitCreate and drives a normal attack and a guard through
 * unitCmdSet and the units' frame function, with recording stand-ins for the motions, effects,
 * sounds and the battle scenario. The motions of the stand-in actor library end after
 * MOTION_FRAMES frames.
 *
 * Exit code 77 means that the pack is not there and the test was skipped. */
#include "main/sdv.h"
#include "ov01/actor.h"
#include "ov01/calc.h"
#include "ov01/data_unit_org_get.h"
#include "ov01/unit_cmd.h"
#include "x1_cheats.h"
#include "x1_files.h"
#include "x1_options.h"
#include "zohar/zcfg.h"
#include "zohar/zfs.h"
#include "zohar/zmem.h"
#include "zohar/zrt.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "x1_test_data.h"

#undef printf

#define PACK_PATH X1_TEST_MAIN_PACK
#define FILE_PATH "data\\yamamoto\\batdat.bin"
#define FILE_SIZE 0xE0D0

static int failures;
static int checks;

#define CHECK(condition)                                                                                               \
    do {                                                                                                               \
        checks++;                                                                                                      \
        if (!(condition)) {                                                                                            \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s\n", __LINE__, #condition);                                                  \
        }                                                                                                              \
    } while (0)
#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long a_ = (long long)(actual), e_ = (long long)(expected);                                                \
        checks++;                                                                                                      \
        if (a_ != e_) {                                                                                                \
            failures++;                                                                                                \
            if (failures < 60)                                                                                         \
                printf("FAILED line %d: %s = %lld, expected %lld\n", __LINE__, #actual, a_, e_);                       \
        }                                                                                                              \
    } while (0)

static ZfsSystem *files;
static ZmemScope *scope;

/* ---- The independent reader of batdat.bin ---- */
static unsigned char file_bytes[FILE_SIZE];

static int rd8s(int offset) {
    return (signed char)file_bytes[offset];
}
static int rd16(int offset) {
    return file_bytes[offset] | (file_bytes[offset + 1] << 8);
}
static int rd16s(int offset) {
    return (int16_t)rd16(offset);
}

/* Section offsets and record sizes (documentation/formats/game-tables.md). */
#define SEC_UNIT 0x0050
#define SEC_TEC 0x2618
#define SEC_WPN 0x92A8
#define SEC_ATT 0xAF00
#define SEC_ACC 0xB8BC
static int unit_at(int id) {
    return SEC_UNIT + 0x34 * (id - 1);
}
static int tec_at(int id) {
    return SEC_TEC + 0x18 * (id - 1);
}
static int wpn_at(int id) {
    return SEC_WPN + 0x20 * (id - 1);
}
static int att_at(int id) {
    return SEC_ATT + 0x0E * (id - 1);
}
static int acc_at(int id) {
    return SEC_ACC + 0x10 * (id - 1);
}

/* ---- The generator the rules draw from, followed here ---- */
static unsigned long long ref_seed;

static void ref_seed_init(void) {
    ref_seed = 0x12345678ULL;
}
/* rnd(max): a number from 0 to max. */
static int ref_rnd(int max) {
    ref_seed = ref_seed * 1103515245ULL + 12345ULL;
    return (int)((ref_seed >> 16) & 0x7fff) % (max + 1);
}

void x1_xglRandSeedInit(void);

/* ---- Recording stand-ins ---- */
#define STAND_IN __attribute__((weak))

static int verbose;
static int game_prints;

STAND_IN BattleDataStorage x1_batDatBuf;
STAND_IN unsigned char x1_orgData[33][0x180];
STAND_IN unsigned char x1_plChaData[16][0xA8];

int zgs_printf(const char *format, ...) {
    va_list ap;

    game_prints++;
    if (!verbose)
        return 0;
    va_start(ap, format);
    vprintf(format, ap);
    va_end(ap);
    return 0;
}

/* The event log of part 2: what the unit commands asked of the other files, in order. */
enum EventKind {
    EV_CMD = 1,  /* debugCmdPrint: a command starts (the selector) */
    EV_MOTION,   /* the motion actor's motion (number, 1-based) */
    EV_FACE,     /* the face actor's motion */
    EV_SE,       /* sndSeTransPlay (kind * 16 + number) */
    EV_SYS_SE,   /* sndSysSePlay */
    EV_DECO,     /* decoEffCall */
    EV_SCN_INIT, /* scenarioBatInit */
    EV_SCN_DST,  /* scenarioDstSet (the reaction kind) */
    EV_SCN_SRC,  /* scenarioSrcSet (the number of targets) */
    EV_HIT,      /* the test's playback: the hit signal reached (calcHitMotChk) */
    EV_DAMAGE,   /* the test's playback: calcHpDmg applied (the damage) */
    EV_TURN_END  /* the test: calcTurnEnd */
};

typedef struct Event {
    int frame;
    int kind;
    int unit; /* 0 the party unit, 1 the enemy, -1 other */
    int value;
} Event;

static Event events[2048];
static int event_count;
static int frame_number;
static BattleUnit *party_unit;
static BattleUnit *enemy_unit;

static int unit_index(const BattleUnit *unit) {
    return unit == party_unit ? 0 : unit == enemy_unit ? 1 : -1;
}
static int actor_unit(const Actor *actor) {
    if (party_unit && actor == party_unit->x1_actor)
        return 0;
    if (enemy_unit && actor == enemy_unit->x1_actor)
        return 1;
    return -1;
}
static void log_event(int kind, int unit, int value) {
    if (event_count < (int)(sizeof(events) / sizeof(events[0]))) {
        events[event_count].frame = frame_number;
        events[event_count].kind = kind;
        events[event_count].unit = unit;
        events[event_count].value = value;
        event_count++;
    }
}
/* The index of the first event of kind/unit/value at or after start, or -1. value -1 takes any. */
static int find_event(int start, int kind, int unit, int value) {
    int i;

    for (i = start < 0 ? 0 : start; i < event_count; i++)
        if (events[i].kind == kind && events[i].unit == unit && (value == -1 || events[i].value == value))
            return i;
    return -1;
}

/* Motions: the stand-in actor library plays every motion for MOTION_FRAMES frames. */
#define MOTION_FRAMES 10
typedef struct MotionState {
    Actor *actor;
    int played;
} MotionState;
static MotionState motions[16];
static int motion_count;
static Actor actor_pool[8];
static int actor_pool_used;

static MotionState *motion_state(Actor *actor) {
    int i;

    for (i = 0; i < motion_count; i++)
        if (motions[i].actor == actor)
            return &motions[i];
    motions[motion_count].actor = actor;
    motions[motion_count].played = 0;
    return &motions[motion_count++];
}

Actor *x1_ACT_create(int slot, int id) {
    Actor *actor = &actor_pool[actor_pool_used++];

    (void)slot;
    (void)id;
    memset(actor, 0, sizeof(*actor));
    return actor;
}
void x1_ACT_initMotion(Actor *actor) {
    (void)actor;
}
void x1_ACT_dispose(Actor *actor) {
    (void)actor;
}
void *x1_ACT_animGetData(Actor *actor, unsigned int dataId) {
    static int present;

    (void)actor;
    (void)dataId;
    return &present;
}
void x1_ACT_setMotion2(Actor *actor, int motionId, unsigned int flags) {
    MotionState *state = motion_state(actor);

    (void)flags;
    state->played = 0;
    actor->animation.slot.frame = 0.0f;
    actor->animation.slot.speed = 0.033333335f;
    actor->animation.slot.flags &= ~BATTLE_ACTOR_MOTION_END;
    log_event(actor_unit(actor) >= 0 ? EV_MOTION : EV_FACE, actor_unit(actor), motionId + 1);
}
void x1_ACT_setMotion(Actor *actor, unsigned int dataId) {
    (void)actor;
    (void)dataId;
}
/* unitActupdate's call: one frame of the motion. */
void x1_ACT_updateMotion(Actor *actor) {
    MotionState *state = motion_state(actor);

    actor->animation.slot.frame += actor->animation.slot.speed;
    if (++state->played >= MOTION_FRAMES)
        actor->animation.slot.flags |= BATTLE_ACTOR_MOTION_END;
}
float x1_UnduGet(float x, float z) {
    (void)x;
    (void)z;
    return 0.0f;
}

/* The battle scenario of battle_init.c: the destinations and the source of an action. */
typedef struct TestDst {
    BattleUnit *unit;
    int kind;
    int damage;
    int hit;
    int ichigekiHit;
    unsigned char unmodeled_14[4];
    int setCategory;
    int setMask;
    int clearCategory;
    int clearMask;
} TestDst;
/* ScenarioStep of ov01/battle_init.h: the action record, then the number of targets. */
typedef struct TestSrc {
    struct {
        BattleUnit *unit;
        int mode;
        int tecId;
        int itmId;
    } exec;
    int stride;
} TestSrc;
static TestDst scenario_dst[12];
static int scenario_dst_count;
static TestSrc scenario_src;

void x1_scenarioBatInit(void) {
    scenario_dst_count = 0;
    log_event(EV_SCN_INIT, -1, 0);
}
int x1_scenarioDstSet(const TestDst *entry) {
    if (scenario_dst_count >= 12)
        return 0;
    scenario_dst[scenario_dst_count++] = *entry;
    log_event(EV_SCN_DST, unit_index(entry->unit), entry->kind);
    return 1;
}
int x1_scenarioSrcSet(const TestSrc *source) {
    scenario_src = *source;
    log_event(EV_SCN_SRC, unit_index(source->exec.unit), source->stride);
    return 1;
}

/* The motion trigger data: key 1 is the hit frame of the attack motion. */
static int mtd_hit_frame = -1;
int x1_dataMtdRead(BattleUnit *unit, int key) {
    (void)unit;
    if (key == 1)
        return frame_number == mtd_hit_frame ? 1 : (mtd_hit_frame >= 0 ? 2 : 0);
    return 0;
}

void x1_decoEffCall(BattleUnit *unit, int type) {
    log_event(EV_DECO, unit_index(unit), type);
}
void x1_sndSeTransPlay(BattleUnit *unit, int kind, int number) {
    log_event(EV_SE, unit_index(unit), kind * 16 + number);
}
int x1_sndSysSePlay(int soundId) {
    log_event(EV_SYS_SE, -1, soundId);
    return 0;
}
void x1_debugCmdPrint(BattleUnit *unit, int selector) {
    log_event(EV_CMD, unit_index(unit), selector);
}
static int cansel_calls;
void x1_cmdListCansel(BattleUnit *unit) {
    (void)unit;
    cansel_calls++;
}
void x1_statEffProc(BattleUnit *unit) {
    (void)unit;
}
void x1_statEffOn(BattleUnit *unit) {
    (void)unit;
}
void x1_statEffOff(BattleUnit *unit) {
    (void)unit;
}
void x1_transWepIn(BattleUnit *unit, int slot) {
    (void)unit;
    (void)slot;
}
void x1_transWepOut(BattleUnit *unit, int slot) {
    (void)unit;
    (void)slot;
}

/* The battle state of battle_init.c that the rules read. */
static BattleUnit *act_stock[10];
static BattleUnit *acting_unit;
BattleUnit **x1_actStockGet(void) {
    return act_stock;
}
BattleUnit *x1_actUnitGet(void) {
    return acting_unit;
}
static int menu_time;
int x1_menuTimeGet(void) {
    return menu_time;
}
void x1_menuTimeSet(int value) {
    menu_time = value;
}
static int cf_event;
u8 x1_cfEventGet(void) {
    return (u8)cf_event;
}
int x1_plMutekiGet(void) {
    return 0;
}
int x1_enMutekiGet(void) {
    return 0;
}
int x1_plIchigekiGet(void) {
    return 0;
}
int x1_moveTbl[6][5] = {{2, 4, 5, -1, -1}, {1, 3, 4, 5, 6}, {2, 5, 6, -1, -1},
                        {1, 2, 5, -1, -1}, {1, 2, 3, 4, 6}, {2, 3, 5, -1, -1}};

/* dataUnitInitSet of data_unit_org_get.c keeps the parameter blocks in 0x180-byte slots, which
 * do not hold CalcUnitParam's pointer tail on a 64-bit build. This version keeps them in blocks
 * of sizeof(CalcUnitParam) and fills them the same way, through the same getters. */
struct NormalInitRecord *x1_dataNormInitGet(int entry);
struct EtherInitRecord *x1_dataEtherInitGet(int entry);
void *x1_dataUnitOrgGet(int id);
void x1_calcCopyParaMake(void *origin, unsigned char *table);
int x1_calcSkillInit(BattleUnit *unit);
static CalcUnitParam unit_params[8];
static int unit_params_used;

static void fill_param(BattleUnit *unit, CalcUnitParam *up, int charaId) {
    memset(up, 0, sizeof(*up));
    unit->work->up = up;
    if (charaId <= 32) {
        x1_calcCopyParaMake(x1_dataUnitOrgGet(charaId), (unsigned char *)up);
        x1_calcSkillInit(unit);
    } else {
        memcpy(up, x1_dataUnitInitGet(charaId), 0x34);
        up->currentHp = up->maxHp;
        up->currentEp = up->maxEp;
        memcpy(up->normalTechniqueId, x1_dataNormInitGet(charaId), 0x0C);
        memcpy(up->etherId, x1_dataEtherInitGet(charaId), 0x18);
    }
}
void x1_dataUnitInitSet(BattleUnit *unit, int charaId) {
    fill_param(unit, &unit_params[unit_params_used++], charaId);
}

/* ---- Symbols of files that are not linked, never reached ---- */
#define NOT_REACHED(name)                                                                                              \
    void not_reached_##name(void) __asm__(#name);                                                                      \
    STAND_IN void not_reached_##name(void) {                                                                           \
        printf("reached the stand-in of %s\n", #name);                                                                 \
        exit(1);                                                                                                       \
    }
NOT_REACHED(x1_initLight2)
NOT_REACHED(x1_initLight3)
NOT_REACHED(x1_updateLight)
NOT_REACHED(x1_updateWind)
NOT_REACHED(x1_drawBox2)
NOT_REACHED(x1_drawRect2)
NOT_REACHED(x1_HexToStr)
NOT_REACHED(x1_initCursor)
NOT_REACHED(x1_monsGainPtrGet)
NOT_REACHED(x1_specEscapeProc)
NOT_REACHED(x1_dataSndSeRegLoad)
NOT_REACHED(x1_dataUnitFileLoad2Sub)
NOT_REACHED(x1_dataUnitFileLoadMdl)
NOT_REACHED(x1_dataUnitFileLoadMot)
NOT_REACHED(x1_dataUnitFileLoadWep)
static int removed_effects;
int x1_sndSeRegRemove(int id) {
    (void)id;
    removed_effects++;
    return 0;
}
void x1_sefReleaseID(int id) {
    (void)id;
    removed_effects++;
}
void x1_sefDeleteEffect2(void *scheduler) {
    (void)scheduler;
    removed_effects++;
}
void x1_sefDeleteEffectWait(int id) {
    (void)id;
}
STAND_IN int x1_collflg, x1_dispflg, x1_lineflg, x1_printflg;
STAND_IN unsigned char UmnDataBaseStateData[0x1000], x1_EvtItemTbl[0x1000], x1_ItemBoxTbl[0x1000];
STAND_IN unsigned char x1_PauseMenuFieldObjectLabel[0x100];

/* ---- The functions under test and the data getters ---- */
void x1_dataBatDatLoad(void);
void x1_dataPlUnitInit(void);
void x1_xglCdInitial(void);
struct PlSpecialSlot *x1_dataSpecDataGet(int cid, int specialId);
int x1_calcHitRate(BattleUnit *unit, TgtCmd *cmd);
int x1_calcSkill(BattleUnit *unit, int kind, int mask);
int x1_calcBoostChk(BattleUnit *unit, int mode);
int x1_calcHitMotChk(BattleUnit *unit);
void x1_calcStatTurn(BattleUnit *unit);
void x1_calcStatProtectSet(BattleUnit *unit, int group, int mask);
void x1_objInit(void);
void x1_unitDispOn(int side);

/* ---- Part 1: the rules on records of their own ---- */
static BattleUnit shion_unit_r, enemy_unit_r;
static BattleWork shion_work_r, enemy_work_r;
static CalcUnitParam shion_param_r, enemy_param_r;

static void make_rule_units(void) {
    memset(&shion_unit_r, 0, sizeof(shion_unit_r));
    memset(&enemy_unit_r, 0, sizeof(enemy_unit_r));
    memset(&shion_work_r, 0, sizeof(shion_work_r));
    memset(&enemy_work_r, 0, sizeof(enemy_work_r));
    shion_unit_r.work = &shion_work_r;
    enemy_unit_r.work = &enemy_work_r;
    fill_param(&shion_unit_r, &shion_param_r, 3);
    shion_param_r.charaId = 3;
    shion_param_r.posId = 2;
    fill_param(&enemy_unit_r, &enemy_param_r, 115);
    enemy_param_r.charaId = 115;
    enemy_param_r.posId = -13;
    enemy_work_r.flags = ACTOR_FLAG_ENEMY | 0x20;
    x1_unitInit();
    x1_unitTblSet(0, &shion_unit_r);
    x1_unitTblSet(1, &enemy_unit_r);
}

/* The weapon attack of a slot (calcWpnAtkGet without the boost percentage): the ammo record's
 * attack when the weapon's equipped byte is set, else the weapon's own. */
static int ref_weapon_attack(const CalcUnitParam *up, int slot) {
    int weapon = up->weaponId[slot];

    if (weapon == 0)
        return 0;
    if (file_bytes[wpn_at(weapon) + 0x10] != 0)
        return up->attachmentId[slot] ? rd16s(att_at(up->attachmentId[slot])) : 0;
    return rd16s(wpn_at(weapon));
}
/* calcPhyDefGet and calcMagDefGet: the accessories' defence bytes, plus the weapons' P.Def. */
static int ref_phy_armor(const CalcUnitParam *up) {
    int i, sum = 0;

    for (i = 0; i < 3; i++) {
        if (up->accessoryId[i])
            sum += file_bytes[acc_at(up->accessoryId[i]) + 0x0C];
        if (up->weaponId[i])
            sum += rd16s(wpn_at(up->weaponId[i]) + 0x1C);
    }
    return sum;
}
static int ref_mag_armor(const CalcUnitParam *up) {
    int i, sum = 0;

    for (i = 0; i < 3; i++)
        if (up->accessoryId[i])
            sum += file_bytes[acc_at(up->accessoryId[i]) + 0x0D];
    return sum;
}

/* The two hit rolls of calcHitRate: 0 clean, 1 blocked, 2 evaded, with the target's unit
 * flags 0x1 and 0x2 that forbid an evasion and a block and the technique flag 0x400 that forbids
 * an evasion. */
static int ref_hit_rate(int hit, int evade, int targetFlags, int tecFlags) {
    int margin = hit - evade;

    if (ref_rnd(100) - margin >= 90 && !(targetFlags & 1) && !(tecFlags & 0x400))
        return 2;
    if (ref_rnd(100) - margin >= 85 && !(targetFlags & 2))
        return 1;
    return 0;
}

/* The physical formula: dmg = 4a * powLev / 20 - 3d, plus rnd(dmg / 10 + 2). */
static int ref_physical(int a, int d, int powLev) {
    int dmg = (4 * a) * powLev / 20 - 3 * d;

    if (dmg < 0)
        return 0;
    return dmg + ref_rnd(dmg / 10 + 2);
}
/* The ether formula: dmg = 5 * magAttack * powLev / 20 - 4 * (magDefense + magArm), plus the same random part. */
static int ref_ether(int magAtk, int magDef, int powLev) {
    int dmg = (5 * magAtk) * powLev / 20 - 4 * magDef;

    if (dmg < 0)
        return 0;
    return dmg + ref_rnd(dmg / 10 + 2);
}
/* calcCrit on a clean hit: rate 10 (no weakness, slot, Event Slot or skill terms), x1.5. */
static int ref_crit(int *dmg) {
    if (ref_rnd(99) + 1 <= 10) {
        *dmg = *dmg * 3 / 2;
        return 1;
    }
    return 0;
}

static void set_cmd(TgtCmd *cmd, int tecId, BattleUnit *target, int itmId, int mode) {
    cmd->tecId = tecId;
    cmd->target = target;
    cmd->itmId = itmId;
    cmd->mode = mode;
}

static void part1_rules(void) {
    CalcUnitParam *shion = &shion_param_r, *enemy = &enemy_param_r;
    int s = unit_at(3), e = unit_at(115);
    TgtCmd cmd;
    CalcHitInfo hit;
    int expected, crit, rate, a, d, powLev, before, i, wct;

    make_rule_units();

    /* The records hold the file's values. */
    CHECK_INT(shion->maxHp, rd16(s));
    CHECK_INT(shion->currentHp, rd16(s));
    CHECK_INT(shion->baseAtk, rd16s(s + 4));
    CHECK_INT(shion->phyDefense, rd16s(s + 6));
    CHECK_INT(shion->magAttack, rd16s(s + 8));
    CHECK_INT(shion->hitStat, rd8s(s + 0x0C));
    CHECK_INT(shion->evadeStat, rd8s(s + 0x0D));
    CHECK_INT(shion->agility, rd8s(s + 0x0E));
    CHECK_INT(enemy->maxHp, rd16(e));
    CHECK_INT(enemy->currentHp, rd16(e));
    CHECK_INT(enemy->baseAtk, rd16s(e + 4));
    CHECK_INT(enemy->phyDefense, rd16s(e + 6));
    CHECK_INT(enemy->magDefense, rd16s(e + 0x0A));
    CHECK_INT(enemy->flags, rd16(e + 0x1C));
    CHECK_INT(enemy->normalTechniqueId[0], 266);
    CHECK_INT(shion->normalTechniqueId[0], 13);
    CHECK_INT(shion->normalTechniqueId[1], 14);
    printf("Shion: HP %d EP %d Str %d Vit %d Eatk %d Edef %d Hit %d Eva %d Agl %d weapon %d ammo %d "
           "accessories %d %d %d\n",
           shion->maxHp, shion->maxEp, shion->baseAtk, shion->phyDefense, shion->magAttack, shion->magDefense,
           shion->hitStat, shion->evadeStat, shion->agility, shion->weaponId[0], shion->attachmentId[0],
           shion->accessoryId[0], shion->accessoryId[1], shion->accessoryId[2]);
    printf("enemy 115: HP %d EP %d Str %d Vit %d Eatk %d Edef %d Hit %d Eva %d Agl %d flags %04X\n", enemy->maxHp,
           enemy->maxEp, enemy->baseAtk, enemy->phyDefense, enemy->magAttack, enemy->magDefense, enemy->hitStat,
           enemy->evadeStat, enemy->agility, enemy->flags);
    /* No skill changes these numbers (the formulas below leave the skill terms out). */
    CHECK_INT(x1_calcSkill(&shion_unit_r, 0x4000, 0x8000), 0);
    CHECK_INT(x1_calcSkill(&shion_unit_r, 0x2000, 0x8000), 0);
    CHECK_INT(x1_calcSkill(&enemy_unit_r, 0x2000, 0x8000), 0);

    /* 1. Normal attack: the party unit's first normal technique (13, the square button) on the enemy, 200
     * times in a row. The enemy's unit flags 0x1 and 0x2 forbid evasion and block, so the hit
     * rolls are drawn and every attack hits. */
    {
        int total_crit = 0, min_dmg = 99999, max_dmg = 0;

        x1_xglRandSeedInit();
        ref_seed_init();
        for (i = 0; i < 200; i++) {
            int r;

            set_cmd(&cmd, 13, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
            shion_work_r.flags &= ~0x2000;
            x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
            r = ref_hit_rate(shion->hitStat, enemy->evadeStat, enemy->flags, rd16(tec_at(13) + 2));
            CHECK_INT(r, 0);
            a = shion->baseAtk + ref_weapon_attack(shion, 0);
            d = enemy->phyDefense + ref_phy_armor(enemy);
            expected = ref_physical(a, d, file_bytes[tec_at(13) + 6]);
            crit = ref_crit(&expected);
            CHECK_INT(hit.result, 1 | (crit ? 0x100 : 0));
            CHECK_INT(hit.damage, expected);
            CHECK_INT(hit.ichigekiHit, crit);
            CHECK_INT(hit.setCategory, 8);
            CHECK_INT(!!(shion_work_r.flags & 0x2000), crit);
            total_crit += crit;
            if (hit.damage < min_dmg)
                min_dmg = hit.damage;
            if (hit.damage > max_dmg)
                max_dmg = hit.damage;
        }
        printf("normal attack (technique 13): a=%d d=%d power %d: damage %d to %d, %d criticals in 200\n",
               shion->baseAtk + ref_weapon_attack(shion, 0), enemy->phyDefense, file_bytes[tec_at(13) + 6], min_dmg,
               max_dmg, total_crit);
        CHECK(min_dmg >= 15 && max_dmg <= 27);
    }

    /* 2. Guarded attack: the enemy's normal technique (266) on the party unit. While it guards
     * (ACTOR_FLAG_GUARD) calcHitRate answers "blocked" without drawing; the block takes 50% (20%
     * when the attribute carries bit 2), and a blocked hit cannot be critical. */
    {
        int attribute = rd16(tec_at(266) + 0x12);

        x1_xglRandSeedInit();
        ref_seed_init();
        shion_work_r.flags |= ACTOR_FLAG_GUARD;
        set_cmd(&cmd, 266, &shion_unit_r, -1, TGT_CMD_MODE_ATTACK);
        CHECK_INT(x1_calcHitRate(&enemy_unit_r, &cmd), 1);
        x1_calcHitDmg(&enemy_unit_r, &cmd, &hit);
        a = enemy->baseAtk;
        d = shion->phyDefense + ref_phy_armor(shion);
        expected = ref_physical(a, d, file_bytes[tec_at(266) + 6]);
        rate = (attribute & 2) ? 20 : 50;
        expected -= expected * rate / 100;
        CHECK_INT(hit.result, 0x201);
        CHECK_INT(hit.damage, expected);
        CHECK_INT(hit.ichigekiHit, 0);
        printf("guarded attack (technique 266): a=%d d=%d power %d: blocked, damage %d\n", a, d,
               file_bytes[tec_at(266) + 6], hit.damage);
        /* The same attack without the guard: the rolls decide between evasion, block and hit. */
        shion_work_r.flags &= ~ACTOR_FLAG_GUARD;
        x1_xglRandSeedInit();
        ref_seed_init();
        {
            int evaded = 0, blocked = 0, clean = 0;

            for (i = 0; i < 300; i++) {
                int r;

                x1_calcHitDmg(&enemy_unit_r, &cmd, &hit);
                r = ref_hit_rate(enemy->hitStat, shion->evadeStat, shion->flags, rd16(tec_at(266) + 2));
                enemy_work_r.flags &= ~0x2000;
                if (r == 2) {
                    CHECK_INT(hit.result & 0xFF, 0);
                    CHECK_INT(hit.damage, 0);
                    evaded++;
                    continue;
                }
                expected = ref_physical(a, d, file_bytes[tec_at(266) + 6]);
                if (r == 1) {
                    expected -= expected * rate / 100;
                    CHECK_INT(hit.result, 0x201);
                    blocked++;
                } else {
                    crit = ref_crit(&expected);
                    CHECK_INT(hit.result, 1 | (crit ? 0x100 : 0));
                    clean++;
                }
                CHECK_INT(hit.damage, expected);
            }
            printf("unguarded attack (technique 266), 300 tries: %d evaded, %d blocked, %d hit\n", evaded, blocked,
                   clean);
            CHECK(evaded > 0 && blocked > 0 && clean > 0);
        }
    }

    /* 3. Technique: the party unit's Tech Attack 60 (kind 2). Its power is the record's base plus the unit's
     * special-technique bonus (dataSpecDataGet +0x04). Boost points: 10 for kind 2. */
    {
        const unsigned char *spec = (const unsigned char *)x1_dataSpecDataGet(3, 60);
        int bonus = spec ? (int16_t)(spec[4] | spec[5] << 8) : 0;
        int agility = spec ? (int16_t)(spec[6] | spec[7] << 8) : 0;

        x1_xglRandSeedInit();
        ref_seed_init();
        set_cmd(&cmd, 60, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
        x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
        CHECK_INT(ref_hit_rate(shion->hitStat, enemy->evadeStat, enemy->flags, rd16(tec_at(60) + 2)), 0);
        powLev = file_bytes[tec_at(60) + 6] + bonus;
        a = shion->baseAtk + ref_weapon_attack(shion, 0);
        d = enemy->phyDefense + ref_phy_armor(enemy);
        expected = ref_physical(a, d, powLev);
        crit = ref_crit(&expected);
        CHECK_INT(hit.result, 1 | (crit ? 0x100 : 0));
        CHECK_INT(hit.damage, expected);
        printf("technique 60 (Tech Attack): power %d+%d: damage %d%s\n", file_bytes[tec_at(60) + 6], bonus, hit.damage,
               crit ? " (critical)" : "");
        shion_work_r.flags &= ~0x2000;
        CHECK_INT(x1_calcPlusAglGet(&shion_unit_r, 60), rd8s(tec_at(60) + 7) + agility);
        shion->bpGauge = 0;
        shion->bcValue = 0;
        shion->bcLimit = 3;
        x1_calcBp2Tid(&shion_unit_r, 60);
        CHECK_INT(shion->bpGauge, 10);
        x1_calcBp2Tid(&shion_unit_r, 13);
        CHECK_INT(shion->bpGauge, 14);
        /* The enemy fills no gauge. */
        enemy->bpGauge = 0;
        x1_calcBp2Tid(&enemy_unit_r, 266);
        CHECK_INT(enemy->bpGauge, 0);
    }

    /* 4. Ether attack: the party unit's triangle technique 14, whose doubleDamageKind 1 selects the ether
     * formula. */
    {
        x1_xglRandSeedInit();
        ref_seed_init();
        set_cmd(&cmd, 14, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
        x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
        CHECK_INT(ref_hit_rate(shion->hitStat, enemy->evadeStat, enemy->flags, rd16(tec_at(14) + 2)), 0);
        CHECK_INT(file_bytes[tec_at(14) + 5], 1);
        expected = ref_ether(shion->magAttack, enemy->magDefense + ref_mag_armor(enemy), file_bytes[tec_at(14) + 6]);
        crit = ref_crit(&expected);
        CHECK_INT(hit.result, 1 | (crit ? 0x100 : 0));
        CHECK_INT(hit.damage, expected);
        printf("ether attack (technique 14): Eatk %d Edef %d power %d: damage %d%s\n", shion->magAttack,
               enemy->magDefense, file_bytes[tec_at(14) + 6], hit.damage, crit ? " (critical)" : "");
        shion_work_r.flags &= ~0x2000;
    }

    /* 5. Status effects. Ether 17 (technique 570) is a status-only technique on the user: status
     * (2, 0x400) at 100%. It lasts turn_1[2][10] = 5 turns and raises the physical attack by a
     * quarter. */
    {
        int t = tec_at(570);
        int category = rd8s(t + 0x0C), mask = rd16(t + 0x0E);

        CHECK_INT(file_bytes[t + 4], 3);
        CHECK_INT(category, 2);
        CHECK_INT(mask, 0x400);
        CHECK_INT(rd8s(t + 0x0D), 100);
        x1_xglRandSeedInit();
        ref_seed_init();
        set_cmd(&cmd, 570, &shion_unit_r, 17, TGT_CMD_MODE_ETHER);
        x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
        CHECK(ref_rnd(99) + 1 <= 100); /* the one draw, calcStatAtk's */
        CHECK_INT(hit.result, 5);
        CHECK_INT(hit.damage, 0);
        CHECK_INT(hit.setCategory, 2);
        CHECK_INT(hit.setMask, 0x400);
        CHECK_INT(x1_calcTakeEpGet(&shion_unit_r, 570), rd8s(t + 1));
        /* scenarioBatEnd sets the status the hit carries. */
        CHECK_INT(x1_calcStatSet(&shion_unit_r, hit.setCategory, hit.setMask, 0), 1);
        CHECK(x1_calcStatGet(&shion_unit_r, 2, 0x400) != 0);
        CHECK_INT(shion->statTurnCount[2][10], 5);
        /* With it, the normal attack's a gains a quarter. */
        x1_xglRandSeedInit();
        ref_seed_init();
        set_cmd(&cmd, 13, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
        x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
        ref_hit_rate(shion->hitStat, enemy->evadeStat, enemy->flags, 0);
        a = shion->baseAtk + ref_weapon_attack(shion, 0);
        a += a / 4;
        expected = ref_physical(a, enemy->phyDefense, file_bytes[tec_at(13) + 6]);
        crit = ref_crit(&expected);
        CHECK_INT(hit.damage, expected);
        shion_work_r.flags &= ~0x2000;
        /* The status counts down at each turn end and ends after five. */
        for (i = 4; i >= 0; i--) {
            x1_calcStatTurn(&shion_unit_r);
            CHECK_INT(shion->statTurnCount[2][10], i);
            CHECK_INT(!!x1_calcStatGet(&shion_unit_r, 2, 0x400), i > 0);
        }
        /* The enemy's unit flag 0x1000 refuses status categories 0 to 3. */
        CHECK_INT(x1_calcStatSet(&enemy_unit_r, 0, 0x20, 0), 0);
        CHECK_INT(x1_calcStatSet(&enemy_unit_r, 2, 0x400, 0), 0);
        /* A protected status is refused, unless forced into the alternate mask. */
        x1_calcStatProtectSet(&shion_unit_r, 1, 0x100);
        CHECK_INT(x1_calcStatSet(&shion_unit_r, 1, 0x100, 0), 0);
        CHECK_INT(x1_calcStatSet(&shion_unit_r, 1, 0x100, 1), 1);
        CHECK_INT(shion->statAltMask[1], 0x100);
        x1_calcStatReset(&shion_unit_r, 1, 0x100, 1);
        CHECK_INT(shion->statAltMask[1], 0);
        shion->statProtect[1] = 0;
        /* Haste (2, 0x100) takes a quarter off the wait count: base (turnBias - agility) * 9 + 180. */
        wct = (0 - shion->agility) * 9 + 0xB4;
        shion->turnBias = 0;
        CHECK_INT(x1_calcWct(&shion_unit_r), wct);
        x1_calcStatSet(&shion_unit_r, 2, 0x100, 0);
        CHECK_INT(x1_calcWct(&shion_unit_r), wct - wct / 4);
        CHECK_INT(shion->statTurnCount[2][8], 5);
        x1_calcStatReset(&shion_unit_r, 2, 0x100, 0);
        CHECK_INT(x1_calcWct(&shion_unit_r), wct);
    }

    /* 6. HP, EP, AP and boost clamps, death at zero HP, the damage cap. */
    {
        before = enemy->currentHp;
        CHECK_INT(x1_calcHpDmg(&shion_unit_r, &enemy_unit_r, 1, 30), 1);
        CHECK_INT(enemy->currentHp, before - 30);
        CHECK_INT(x1_calcHp(&enemy_unit_r, 5000), 1);
        CHECK_INT(enemy->currentHp, enemy->maxHp);
        CHECK_INT(x1_calcHpDmg(&shion_unit_r, &enemy_unit_r, 1, 5000), 0); /* dead */
        CHECK_INT(enemy->currentHp, 0);
        set_cmd(&cmd, 13, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
        CHECK_INT(x1_calcHitRate(&shion_unit_r, &cmd), 0); /* 0 HP: never hit */
        enemy->currentHp = enemy->maxHp;
        shion->currentEp = 3;
        x1_calcEp(&shion_unit_r, -10);
        CHECK_INT(shion->currentEp, 0);
        x1_calcEp(&shion_unit_r, 500);
        CHECK_INT(shion->currentEp, shion->maxEp);
        /* Drain (mode 9): EP from the target to the source. */
        enemy->currentEp = 5;
        shion->currentEp = 0;
        x1_calcHpDmg(&shion_unit_r, &enemy_unit_r, 9, 4);
        CHECK_INT(enemy->currentEp, 1);
        CHECK_INT(shion->currentEp, 4);
        /* AP: four per turn, at most six, a cost larger than the stock is refused. */
        shion->dblActKind = 0;
        CHECK_INT(x1_calcAp(&shion_unit_r, -2), 0);
        CHECK_INT(shion->dblActKind, 0);
        x1_calcTurnStart(&shion_unit_r); /* no queue needed: flag 0x800 is clear */
        CHECK_INT(shion->dblActKind, 4);
        x1_calcAp(&shion_unit_r, -2);
        CHECK_INT(shion->dblActKind, 2);
        x1_calcTurnStart(&shion_unit_r);
        CHECK_INT(shion->dblActKind, 6);
        x1_calcTurnStart(&shion_unit_r);
        CHECK_INT(shion->dblActKind, 6);
        /* Boost: 50 points make one boost, the count stops at bcLimit and the gauge empties. */
        shion->bcValue = 0;
        shion->bcLimit = 3;
        shion->bpGauge = 0;
        x1_calcBp(&shion_unit_r, 49);
        CHECK_INT(shion->bcValue, 0);
        x1_calcBp(&shion_unit_r, 6);
        CHECK_INT(shion->bcValue, 1);
        CHECK_INT(shion->bpGauge, 5);
        x1_calcBc(&shion_unit_r, 5);
        CHECK_INT(shion->bcValue, 3);
        x1_calcBp(&shion_unit_r, 20);
        CHECK_INT(shion->bpGauge, 0);
        shion->bcValue = 1;
        memset(act_stock, 0, sizeof(act_stock));
        shion_work_r.flags &= ~0x490;
        CHECK_INT(x1_calcBoostChk(&shion_unit_r, 1), 1);
        x1_calcBoost(&shion_unit_r, 1);
        CHECK_INT(shion->bcValue, 0);
        CHECK(shion_work_r.flags & 0x400);
        CHECK(act_stock[4 + 1] == &shion_unit_r);
        CHECK_INT(x1_calcBoostChk(&shion_unit_r, 1), 0);
        shion_work_r.flags &= ~0x400;
        act_stock[5] = 0;
        CHECK_INT(x1_calcBoostChk(&shion_unit_r, 1), 0); /* no boost left */
        /* The damage cap: a strength no record has. */
        before = shion->baseAtk;
        shion->baseAtk = 30000;
        x1_xglRandSeedInit();
        set_cmd(&cmd, 13, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
        x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
        CHECK_INT(hit.damage, 9999);
        shion->baseAtk = before;
        shion_work_r.flags &= ~0x2000;
        /* cfEvent bit 0x01: party attacks on enemies deal nothing. */
        cf_event = 1;
        x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
        CHECK_INT(hit.damage, 0);
        cf_event = 0;
        shion_work_r.flags &= ~0x2000;
        /* The wait count: (turnBias - agility) * 9 + 0xB4 at the turn end, which clears turnBias. */
        shion->turnBias = 2;
        shion_work_r.flags |= 0x6418;
        x1_calcTurnEnd(&shion_unit_r);
        CHECK_INT(shion->waitCount, (2 - shion->agility) * 9 + 0xB4);
        CHECK_INT(shion->waitCountBase, shion->waitCount);
        CHECK_INT(shion->turnBias, 0);
        CHECK_INT(shion_work_r.flags & 0x6418, 0);
    }
}

/* ---- Part 1b: the cheats ---- */
static void set_cheat(ZcfgRegistry *registry, X1Option option, const char *value) {
    ZcfgOption *o = zcfg_find(registry, x1_option_key(option));

    CHECK(o != 0 && zcfg_set_from_text(o, value) == Z_OK);
}

static void part1b_cheats(void) {
    ZcfgRegistry *registry = zcfg_registry_create();
    CalcHitInfo hit = {0};
    TgtCmd cmd = {0};

    x1_options_register(registry);
    make_rule_units();
    shion_param_r.maxHp = enemy_param_r.maxHp = 100;
    shion_param_r.maxEp = enemy_param_r.maxEp = 100;
    shion_param_r.bcLimit = enemy_param_r.bcLimit = 100;

    /* A loss of 10 for each side, with the cheat off and on: only the party keeps what it has. */
#define CHECK_LOSS(option, change, field)                                                                              \
    do {                                                                                                               \
        for (int on = 0; on < 2; on++) {                                                                               \
            set_cheat(registry, option, on ? "true" : "false");                                                        \
            shion_param_r.field = enemy_param_r.field = 20;                                                            \
            change(&shion_unit_r, -10);                                                                                \
            change(&enemy_unit_r, -10);                                                                                \
            CHECK_INT(shion_param_r.field, on ? 20 : 10);                                                              \
            CHECK_INT(enemy_param_r.field, 10);                                                                        \
            change(&shion_unit_r, 5); /* a gain always counts */                                                       \
            CHECK_INT(shion_param_r.field, on ? 25 : 15);                                                              \
        }                                                                                                              \
        set_cheat(registry, option, "false");                                                                          \
    } while (0)
    CHECK_LOSS(X1_OPTION_CHEAT_NO_DAMAGE, x1_calcHp, currentHp);
    CHECK_LOSS(X1_OPTION_CHEAT_INFINITE_EP, x1_calcEp, currentEp);
    CHECK_LOSS(X1_OPTION_CHEAT_FREE_BOOSTS, x1_calcBc, bcValue);
#undef CHECK_LOSS

    /* Forty attacks each way: every hit of the party is critical or deadly, those of the enemy stay as they were. */
    for (int on = 0; on < 2; on++) {
        int hits = 0, criticals = 0, enemy_hits = 0, enemy_criticals = 0;

        set_cheat(registry, X1_OPTION_CHEAT_ALWAYS_CRITICAL, on ? "true" : "false");
        x1_xglRandSeedInit();
        for (int i = 0; i < 40; i++) {
            shion_work_r.flags &= ~0x2000;
            enemy_work_r.flags &= ~0x2000;
            memset(&hit, 0, sizeof(hit));
            set_cmd(&cmd, 13, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
            x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
            if ((hit.result & 0xFF) == 1) {
                hits++;
                criticals += (hit.result & 0x100) != 0;
            }
            memset(&hit, 0, sizeof(hit));
            set_cmd(&cmd, 266, &shion_unit_r, -1, TGT_CMD_MODE_ATTACK);
            x1_calcHitDmg(&enemy_unit_r, &cmd, &hit);
            if ((hit.result & 0xFF) == 1) {
                enemy_hits++;
                enemy_criticals += (hit.result & 0x100) != 0;
            }
        }
        CHECK(hits > 0 && enemy_hits > 0);
        CHECK(on ? criticals == hits : criticals < hits);
        CHECK(enemy_criticals < enemy_hits);
    }
    set_cheat(registry, X1_OPTION_CHEAT_ALWAYS_CRITICAL, "false");
    shion_work_r.flags &= ~0x2000;
    enemy_work_r.flags &= ~0x2000;

    enemy_param_r.maxHp = 7777;
    shion_param_r.maxHp = 7777;
    set_cheat(registry, X1_OPTION_CHEAT_ONE_HIT, "true");
    set_cmd(&cmd, 13, &enemy_unit_r, 0, TGT_CMD_MODE_ATTACK);
    x1_calcHitDmg(&shion_unit_r, &cmd, &hit);
    CHECK_INT(hit.damage, 7777);
    set_cmd(&cmd, 266, &shion_unit_r, -1, TGT_CMD_MODE_ATTACK);
    x1_calcHitDmg(&enemy_unit_r, &cmd, &hit);
    CHECK(hit.damage != 7777);
    CHECK(!x1_cheat_one_hit(&shion_unit_r, &shion_unit_r)); /* a heal or an item for the party */
    set_cheat(registry, X1_OPTION_CHEAT_ONE_HIT, "false");
    CHECK(!x1_cheat_one_hit(&shion_unit_r, &enemy_unit_r));

    {
        MonsGain gain = {.exp = 100, .tp = 4, .ep = 5, .sp = 6, .money = 70};

        x1_cheat_rewards(&gain);
        CHECK(gain.exp == 100 && gain.tp == 4 && gain.ep == 5 && gain.sp == 6 && gain.money == 70);
        set_cheat(registry, X1_OPTION_CHEAT_EXPERIENCE, "3");
        x1_cheat_rewards(&gain);
        CHECK(gain.exp == 300 && gain.tp == 12 && gain.ep == 15 && gain.sp == 18 && gain.money == 70);
        set_cheat(registry, X1_OPTION_CHEAT_EXPERIENCE, "1");
        set_cheat(registry, X1_OPTION_CHEAT_MONEY, "10");
        x1_cheat_rewards(&gain);
        CHECK(gain.exp == 300 && gain.money == 700);
        gain.money = 2000000000;
        x1_cheat_rewards(&gain);
        CHECK_INT(gain.money, 9999999);
    }

    x1_options_register(0);
    zcfg_registry_destroy(registry);
}

/* ---- Part 2: the unit commands ---- */
static void run_frame(void) {
    BattleUnit *units[2] = {party_unit, enemy_unit};
    int i;

    frame_number++;
    x1_unitPlFunc(&party_unit->task);
    x1_unitEnFunc(&enemy_unit->task);
    for (i = 0; i < 2; i++)
        if (units[i]->x1_actor->update)
            units[i]->x1_actor->update(units[i]->x1_actor);
}
/* Runs frames until the unit has no command pending (at most limit frames); returns the frames run. */
static int run_until_idle(BattleUnit *unit, int limit) {
    int n = 0;

    while ((unit->work->flags & ACTOR_FLAG_CMD_PENDING) && n < limit) {
        run_frame();
        n++;
    }
    return n;
}
static void queue(BattleUnit *unit, int selector, int argument, int extra, int itmId, int mode) {
    CmdEntry cmd;

    cmd.selector = selector;
    cmd.argument = argument;
    cmd.extra = extra;
    cmd.itmId = itmId;
    cmd.mode = mode;
    x1_unitCmdSet(unit, &cmd);
}

static float ground_distance(const Actor *a, const Actor *b) {
    float dx = a->position.x - b->position.x, dz = a->position.z - b->position.z;

    return __builtin_sqrtf(dx * dx + dz * dz);
}

static void part2_commands(void) {
    s16 party_pl[2] = {3, 2};
    s16 enemy_pl[4] = {115, 13, 0, 0};
    CalcUnitParam *shion, *enemy;
    int start, i, j, n, hp_before, ep_before, damage;
    float home_x, home_z;

    x1_objInit();
    x1_unitInit();
    unit_params_used = 0;
    party_unit = x1_unitCreate(party_pl, 0, x1_unitPlFunc);
    x1_unitTblSet(0, party_unit);
    enemy_unit = x1_unitCreate(enemy_pl, 1, x1_unitEnFunc);
    x1_unitTblSet(1, enemy_unit);
    CHECK(party_unit != 0 && enemy_unit != 0);
    if (!party_unit || !enemy_unit)
        return;
    x1_unitDispOn(2);
    shion = x1_calcUPGet(party_unit);
    enemy = x1_calcUPGet(enemy_unit);
    CHECK_INT(shion->charaId, 3);
    CHECK_INT(enemy->charaId, 115);
    CHECK_INT(shion->posId, 2);
    CHECK_INT(enemy->posId, -13);
    CHECK(enemy_unit->work->flags & ACTOR_FLAG_ENEMY);
    CHECK(enemy->placement == enemy_pl);
    CHECK(shion->placement == 0);
    CHECK_INT(shion->waitCount, (0 - shion->agility) * 9 + 0xB4);
    CHECK_INT(shion->bcLimit, 3);
    /* The unit references of command words. */
    CHECK(x1_unitRefUnit(x1_unitRefGet(enemy_unit)) == enemy_unit);
    CHECK(x1_unitRefGet(party_unit) != x1_unitRefGet(enemy_unit));
    CHECK(x1_unitRefUnit(0) == 0);
    CHECK(x1_unitPtrGet(3) == enemy_unit);
    home_x = party_unit->x1_actor->position.x;
    home_z = party_unit->x1_actor->position.z;
    printf("units: Shion at (%.3f, %.3f), enemy 115 at (%.3f, %.3f), %.3f apart\n", home_x, home_z,
           enemy_unit->x1_actor->position.x, enemy_unit->x1_actor->position.z,
           ground_distance(party_unit->x1_actor, enemy_unit->x1_actor));

    /* The normal attack as battleCtrlMan and unitCmdListSet queue it for a melee technique: TGTSET
     * (technique, target, weapon slot, kind 1), MOVECHA, then ATK. */
    x1_xglRandSeedInit();
    ref_seed_init();
    event_count = 0;
    frame_number = 0;
    shion->dblActKind = 6;
    shion->bpGauge = 0;
    shion->bcValue = 0;
    ep_before = shion->currentEp;
    hp_before = enemy->currentHp;
    CHECK_INT(file_bytes[tec_at(13)] & 3, 0); /* range class 0: the unit walks up to the target */
    queue(party_unit, 0xE, 13, x1_unitRefGet(enemy_unit), 0, 1);
    queue(party_unit, 0x11, 13, x1_unitRefGet(enemy_unit), 0, 1);
    queue(party_unit, 0x1, 13, x1_unitRefGet(enemy_unit), 0, 1);
    CHECK(party_unit->work->flags & ACTOR_FLAG_CMD_PENDING);
    /* Run until the attack has been computed (ATK's move state 1). */
    for (n = 0; n < 400; n++) {
        run_frame();
        if (x1_unitCmdPtrGet(party_unit)->selector == 1 && party_unit->work->moveState == 1)
            break;
    }
    CHECK(n < 400);
    CHECK(party_unit->work->targetUnit == enemy_unit);
    {
        /* debugCmdPrint marks the first frame of a command whose run frame counter is 0. A move
         * handler returns 0 on the frame it advances the queue, so the next command starts with the
         * counter at 1 and is not printed: ATK is seen through its scenarioBatInit. */
        int tgt = find_event(0, EV_CMD, 0, 0xE);
        int move = find_event(tgt, EV_CMD, 0, 0x11);
        int jump = find_event(move, EV_MOTION, 0, 0xD);
        int flight = find_event(jump, EV_MOTION, 0, 0xE);
        int land = find_event(flight, EV_MOTION, 0, 0x11);
        int atk = find_event(land, EV_SCN_INIT, -1, -1);
        int dst = find_event(atk, EV_SCN_DST, 1, 9);
        int src = find_event(dst, EV_SCN_SRC, 0, 1);

        CHECK(tgt >= 0 && move > tgt && atk > move && dst > atk && src > dst);
        CHECK_INT(find_event(0, EV_CMD, 0, 0x1), -1);
        /* The approach: the jump of moveKindId 0 over a short distance (MOVECHA turns into
         * MOVECHAJUMP, cmdId 3): take-off motion 0xD, flight motion 0xE, landing motion 0x11, with
         * the step sounds 1 and 2 of kind 1. */
        CHECK(jump > move && flight > jump && land > flight && atk > land);
        CHECK(find_event(move, EV_SE, 0, 1 * 16 + 1) > move);
        CHECK(find_event(move, EV_SE, 0, 1 * 16 + 2) > flight);
        CHECK(find_event(move, EV_DECO, 0, 0x65) > move);
        printf("normal attack: TGTSET at frame %d, MOVECHA %d (take-off %d, flight %d, landing %d), ATK computed "
               "at %d\n",
               tgt >= 0 ? events[tgt].frame : -1, move >= 0 ? events[move].frame : -1,
               jump >= 0 ? events[jump].frame : -1, flight >= 0 ? events[flight].frame : -1,
               land >= 0 ? events[land].frame : -1, atk >= 0 ? events[atk].frame : -1);
        /* TGTSET takes one frame and hands over to MOVECHA, which starts the take-off on its own
         * first frame; the take-off and the landing motions play to their ends (the flight in
         * between is unitCmdMoveCalc's straight-line steps), and ATK runs on the frame after the
         * landing motion ends. */
        if (tgt >= 0 && move >= 0 && jump >= 0 && flight >= 0 && land >= 0 && atk >= 0) {
            CHECK_INT(events[move].frame - events[tgt].frame, 1);
            CHECK_INT(events[jump].frame, events[move].frame);
            CHECK_INT(events[flight].frame - events[jump].frame, MOTION_FRAMES);
            CHECK_INT(events[atk].frame - events[land].frame, MOTION_FRAMES + 1);
        }
    }
    /* The landing ends next to the target, the collision distance (coliMove + coliTarget) / 100 short. */
    {
        float gap = (shion->coliMove + enemy->coliTarget) / 100.0f;

        printf("approach: Shion stopped at (%.3f, %.3f), %.3f from the target (gap %.3f)\n",
               party_unit->x1_actor->position.x, party_unit->x1_actor->position.z,
               ground_distance(party_unit->x1_actor, enemy_unit->x1_actor), gap);
        CHECK(__builtin_fabsf(ground_distance(party_unit->x1_actor, enemy_unit->x1_actor) - gap) < 0.001f);
    }
    /* The computed attack: one destination, the reaction kind 9 (damage), the formula's damage. */
    CHECK_INT(scenario_dst_count, 1);
    CHECK(scenario_dst[0].unit == enemy_unit);
    CHECK_INT(scenario_dst[0].kind, 9);
    ref_hit_rate(shion->hitStat, enemy->evadeStat, enemy->flags, 0);
    damage = ref_physical(shion->baseAtk + ref_weapon_attack(shion, 0), enemy->phyDefense, file_bytes[tec_at(13) + 6]);
    i = ref_crit(&damage);
    CHECK_INT(scenario_dst[0].damage, damage);
    CHECK_INT(scenario_dst[0].hit, 1 | (i ? 0x100 : 0));
    CHECK(scenario_src.exec.unit == party_unit);
    CHECK_INT(scenario_src.exec.mode, 1);
    CHECK_INT(scenario_src.exec.tecId, 13);
    CHECK_INT(scenario_src.stride, 1);
    CHECK(enemy->lastAttacker == party_unit);
    CHECK_INT(enemy->lastTecId, 13);
    CHECK_INT(shion->currentEp, ep_before - rd8s(tec_at(13) + 1));
    CHECK_INT(shion->bpGauge, 4); /* kind 0: four boost points */
    CHECK_INT(shion->turnBias, rd8s(tec_at(13) + 7));
    CHECK_INT(enemy->currentHp, hp_before); /* nothing applied yet */
    printf("attack computed: damage %d, hit word %03X\n", scenario_dst[0].damage, scenario_dst[0].hit);

    /* The playback of battle_init.c: the attack motion's trigger key 1 is the hit signal, which
     * calcHitMotChk reports while ATK (selectors 1 to 3) is the current command. */
    mtd_hit_frame = frame_number + 3;
    start = event_count;
    for (j = 0; j < 6; j++) {
        run_frame();
        CHECK_INT(x1_calcHitMotChk(party_unit), frame_number == mtd_hit_frame);
        if (frame_number == mtd_hit_frame) {
            log_event(EV_HIT, 0, frame_number);
            /* scenarioBatEnd: the result through calcHpDmg, then the target's reaction command
             * (DMG, kind 0: motion 4 and face 0x3A). */
            CHECK_INT(x1_calcHpDmg(party_unit, scenario_dst[0].unit, scenario_dst[0].hit, scenario_dst[0].damage), 1);
            log_event(EV_DAMAGE, 1, scenario_dst[0].damage);
            queue(enemy_unit, 9, 0, 0, 0, 0);
        }
    }
    mtd_hit_frame = -1;
    CHECK_INT(enemy->currentHp, hp_before - damage);
    n = run_until_idle(enemy_unit, 100);
    {
        int dmg_cmd = find_event(start, EV_CMD, 1, 9);
        int dmg_motion = find_event(dmg_cmd, EV_MOTION, 1, 4);
        int stand = find_event(dmg_motion + 1, EV_MOTION, 1, 1);

        CHECK(dmg_cmd >= 0 && dmg_motion > dmg_cmd && stand > dmg_motion);
        CHECK(find_event(dmg_cmd, EV_SE, 1, 2 * 16 + 1) > dmg_cmd);
        /* The damage motion plays to its end, then the stand motion, and the command ends. */
        if (stand > 0 && dmg_motion >= 0)
            CHECK_INT(events[stand].frame - events[dmg_motion].frame, MOTION_FRAMES);
        printf("reaction: DMG at frame %d, motion 4 to frame %d, idle after %d frames\n",
               dmg_cmd >= 0 ? events[dmg_cmd].frame : -1, stand > 0 ? events[stand].frame : -1, n);
    }
    /* The attack ends: unitCmdAtkEnd clears the queue and stands the unit. CMD_END then brings it
     * back with MOVEPOS (unitCmdListSet: the unit moved this turn) and ends with END. */
    start = event_count;
    x1_unitCmdAtkEnd(party_unit);
    CHECK_INT(x1_unitCmdPtrGet(party_unit)->selector, 0);
    CHECK(find_event(start, EV_MOTION, 0, 1) >= start);
    queue(party_unit, 0x12, shion->posId, 0, 0, 0);
    queue(party_unit, 0x8, 0, 0, 0, 0);
    n = run_until_idle(party_unit, 400);
    CHECK(n < 400);
    {
        /* MOVEPOS turns into MOVEPOSJUMP (cmdId 4): backward take-off 0x12 and landing 0x16; END
         * (unitCmdStand) stands the unit and clears ACTOR_FLAG_CMD_PENDING. */
        int back = find_event(start, EV_CMD, 0, 0x12);
        int jump = find_event(back, EV_MOTION, 0, 0x12);
        int land = find_event(jump, EV_MOTION, 0, 0x16);
        int stand = find_event(land, EV_MOTION, 0, 1);
        int end_stand = find_event(stand + 1, EV_MOTION, 0, 1);

        CHECK(back >= start && jump > back && land > jump && stand > land && end_stand > stand);
        /* unitCmdMoveNext (mode 1) stands the unit when the landing motion ends; END stands it again
         * on the next frame. */
        if (land >= 0 && stand >= 0 && end_stand >= 0) {
            CHECK_INT(events[stand].frame - events[land].frame, MOTION_FRAMES);
            CHECK_INT(events[end_stand].frame - events[stand].frame, 1);
        }
        printf("return: MOVEPOS at frame %d (backward take-off %d, landing %d), END stands the unit at %d, "
               "%d frames\n",
               back >= 0 ? events[back].frame : -1, jump >= 0 ? events[jump].frame : -1,
               land >= 0 ? events[land].frame : -1, stand >= 0 ? events[stand].frame : -1, n);
    }
    CHECK(__builtin_fabsf(party_unit->x1_actor->position.x - home_x) < 0.01f);
    CHECK(__builtin_fabsf(party_unit->x1_actor->position.z - home_z) < 0.01f);
    CHECK(!(party_unit->work->flags & ACTOR_FLAG_CMD_PENDING));
    /* The turn ends (battleExecNorm on CMD_END): the wait count from the technique's delay. */
    i = shion->turnBias;
    x1_calcTurnEnd(party_unit);
    log_event(EV_TURN_END, 0, shion->waitCount);
    CHECK_INT(shion->waitCount, (i - shion->agility) * 9 + 0xB4);
    CHECK_INT(shion->turnBias, 0);

    /* The guard: GUARD plays motion 0x1B, sets ACTOR_FLAG_GUARD and, when the motion ends, the
     * guard stand 0x1D; the command ends there. */
    start = event_count;
    shion->dblActKind = 6;
    queue(party_unit, 0x4, 0, 0, 0, 0);
    run_frame();
    CHECK(party_unit->work->flags & ACTOR_FLAG_GUARD);
    n = 1 + run_until_idle(party_unit, 100);
    {
        int guard = find_event(start, EV_CMD, 0, 0x4);
        int pose = find_event(guard, EV_MOTION, 0, 0x1B);
        int stand = find_event(pose + 1, EV_MOTION, 0, 0x1D);

        CHECK(guard >= 0 && pose > guard && stand > pose);
        if (stand > 0 && pose >= 0)
            CHECK_INT(events[stand].frame - events[pose].frame, MOTION_FRAMES);
        printf("guard: GUARD at frame %d, motion 0x1B, guard stand 0x1D at frame %d, idle after %d frames\n",
               guard >= 0 ? events[guard].frame : -1, stand > 0 ? events[stand].frame : -1, n);
    }
    /* The enemy's attack on the guarding party unit is blocked: hit word 0x201, reaction kind 0xB (DEF). */
    x1_xglRandSeedInit();
    queue(enemy_unit, 0xE, 266, x1_unitRefGet(party_unit), -1, 1);
    queue(enemy_unit, 0x1, 266, x1_unitRefGet(party_unit), -1, 1);
    for (n = 0; n < 50; n++) {
        run_frame();
        if (x1_unitCmdPtrGet(enemy_unit)->selector == 1 && enemy_unit->work->moveState == 1)
            break;
    }
    ref_seed_init();
    CHECK_INT(scenario_dst_count, 1);
    CHECK(scenario_dst[0].unit == party_unit);
    CHECK_INT(scenario_dst[0].hit, 0x201);
    CHECK_INT(scenario_dst[0].kind, 0xB);
    damage = ref_physical(enemy->baseAtk, shion->phyDefense + ref_phy_armor(shion), file_bytes[tec_at(266) + 6]);
    damage -= damage * 50 / 100;
    CHECK_INT(scenario_dst[0].damage, damage);
    hp_before = shion->currentHp;
    x1_calcHpDmg(enemy_unit, party_unit, scenario_dst[0].hit, scenario_dst[0].damage);
    CHECK_INT(shion->currentHp, hp_before - damage);
    printf("blocked attack on the guarding Shion: damage %d, HP %d -> %d\n", damage, hp_before, shion->currentHp);
    /* DEF on the guarding unit: motion 0x1E, no follow-up 0x1C while guarding, then the guard stand. */
    start = event_count;
    queue(party_unit, 0xB, 0, 0, 0, 0);
    n = run_until_idle(party_unit, 100);
    CHECK(find_event(start, EV_MOTION, 0, 0x1E) >= 0);
    CHECK_INT(find_event(start, EV_MOTION, 0, 0x1C), -1);
    CHECK(find_event(start, EV_MOTION, 0, 0x1D) >= 0);
    x1_unitCmdAtkEnd(enemy_unit);
    /* The party unit's next turn start queues MOT 0x1C to end the guard pose and clears the flag. */
    shion->dblActKind = 0;
    start = event_count;
    x1_calcTurnStart(party_unit);
    CHECK(!(party_unit->work->flags & ACTOR_FLAG_GUARD));
    CHECK_INT(shion->dblActKind, 4);
    CHECK_INT(x1_unitCmdPtrGet(party_unit)->selector, 0xD);
    CHECK_INT(x1_unitCmdPtrGet(party_unit)->argument, 0x1C);
    n = run_until_idle(party_unit, 100);
    CHECK(find_event(start, EV_MOTION, 0, 0x1C) >= 0);

    /* Death at zero HP: unitCmdDeadSet queues DEAD, which marks the enemy dead and takes it out of
     * the table. */
    enemy->currentHp = 1;
    x1_calcHpDmg(party_unit, enemy_unit, 1, 999);
    CHECK_INT(enemy->currentHp, 0);
    CHECK_INT(x1_unitCmdDeadSet(enemy_unit), 1);
    start = event_count;
    run_frame();
    CHECK(enemy_unit->work->flags & ACTOR_FLAG_DEAD); /* an enemy is marked on DEAD's first frame */
    CHECK_INT(x1_unitCmdDeadSet(enemy_unit), 0);
    for (n = 1; n < 100 && x1_unitPtrGet(3) == enemy_unit; n++)
        run_frame();
    /* The enemy leaves the table and its object is removed (its work slot goes back to the pool). */
    CHECK(x1_unitPtrGet(3) == 0);
    CHECK(find_event(start, EV_MOTION, 1, 6) >= 0);
    CHECK(find_event(start, EV_SYS_SE, -1, (enemy->flags & 0x1000) ? 0x23 : 0x21) >= 0);
    CHECK_INT(removed_effects, 2); /* the enemy's effect and sound registrations */
    printf("death: DEAD ran %d frames, enemy removed from the table\n", n);
}

int main(void) {
    FILE *probe;

    probe = fopen(PACK_PATH, "rb");
    if (!probe) {
        printf("skipped: %s does not exist\n", PACK_PATH);
        return 77;
    }
    fclose(probe);
    zrt_float_mode_enter();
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
    {
        ZfsFile *file = zfs_open(files, FILE_PATH);

        CHECK(file != 0);
        if (!file)
            return 1;
        CHECK_INT(zfs_size(file), FILE_SIZE);
        CHECK(zfs_read(file, 0, file_bytes, FILE_SIZE) == 0);
        zfs_close(file);
    }
    x1_files_set_system(files);
    x1_xglCdInitial();
    x1_dataBatDatLoad();
    x1_dataPlUnitInit();

    part1_rules();
    part1b_cheats();
    part2_commands();

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
