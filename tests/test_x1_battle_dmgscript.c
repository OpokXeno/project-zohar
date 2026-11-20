/* The registers that an enemy's damage script receives from scenarioBatEnd (ov01/battle_init.c).
 *
 * The original hands thinkUnitDmgExec the finished action record itself: register 0x8015 gets
 * the low half of the action type (+4), 0x8016 the technique id (+8) and 0x8017 the item, ether
 * or weapon slot id (+0xC). Enemy damage scripts branch on them (which technique, ether or item
 * hit the enemy). The test plays one ether hit and one item use on an AI enemy through the real
 * scenario records and scenarioBatEnd, with a stand-in thinkUnitDmgExec that keeps what it got.
 * No data of the user's pack is read. */
#include "ov01/actor.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "zohar/zrt.h"

#include <stdio.h>
#include <string.h>

#undef printf

static int failures;
static int checks;

#define CHECK_INT(actual, expected)                                                                                    \
    do {                                                                                                               \
        long long a_ = (long long)(actual), e_ = (long long)(expected);                                                \
        checks++;                                                                                                      \
        if (a_ != e_) {                                                                                                \
            failures++;                                                                                                \
            printf("FAILED line %d: %s = %lld, expected %lld\n", __LINE__, #actual, a_, e_);                           \
        }                                                                                                              \
    } while (0)

/* thinkUnitDmgExec's record (UnitDmgInfo of src/ov01/cmd.h). */
typedef struct TestDmgInfo {
    BattleUnit *attacker;
    unsigned short reg8015;
    unsigned short reg8016;
    unsigned short reg8017;
} TestDmgInfo;

static int calls;
static BattleUnit *seen_unit;
static TestDmgInfo seen;

/* Replaces the think machine's entry (linked first, --allow-multiple-definition). */
int x1_thinkUnitDmgExec(BattleUnit *unit, TestDmgInfo *info) {
    calls++;
    seen_unit = unit;
    seen = *info;
    return 1;
}

int zgs_printf(const char *format, ...) {
    (void)format;
    return 0;
}

void x1_scenarioBatInit(void);
int x1_scenarioSrcSet(const ScenarioStep *source);
int x1_scenarioDstSet(const ScenarioDstEntry *entry);
void x1_scenarioBatEnd(void);

static BattleUnit player_unit, enemy_unit;
static BattleWork player_work, enemy_work;
static CalcUnitParam player_param, enemy_param;

static void play(int type, int tecId, int slotOrItemId) {
    ScenarioStep step;
    ScenarioDstEntry dst;

    x1_scenarioBatInit();
    memset(&dst, 0, sizeof(dst));
    dst.unit = &enemy_unit;
    dst.kind = 9;
    dst.word08 = 0;
    dst.word0c = 0; /* no hit mode: calcHpDmg leaves the HP alone */
    dst.word18 = 8; /* no status set */
    dst.word20 = 8; /* no status cleared */
    x1_scenarioDstSet(&dst);
    memset(&step, 0, sizeof(step));
    step.exec.unit = &player_unit;
    step.exec.type = type;
    step.exec.tecId = tecId;
    step.exec.slotOrItemId = slotOrItemId;
    step.stride = 1;
    x1_scenarioSrcSet(&step);
    calls = 0;
    x1_scenarioBatEnd();
}

int main(void) {
    zrt_float_mode_enter();
    player_unit.work = &player_work;
    enemy_unit.work = &enemy_work;
    player_work.up = &player_param;
    enemy_work.up = &enemy_param;
    player_param.charaId = 3;
    player_param.maxHp = player_param.currentHp = 80;
    enemy_param.charaId = 115;
    enemy_param.maxHp = enemy_param.currentHp = 300;
    enemy_work.flags = ACTOR_FLAG_ENEMY | 0x20; /* an AI unit: its damage script runs */

    /* An ether (action type 2): technique 0x23A cast from ether 0x11. */
    play(2, 0x23A, 0x11);
    CHECK_INT(calls, 1);
    CHECK_INT(seen_unit == &enemy_unit, 1);
    CHECK_INT(seen.attacker == &player_unit, 1);
    CHECK_INT(seen.reg8015, 2);
    CHECK_INT(seen.reg8016, 0x23A);
    CHECK_INT(seen.reg8017, 0x11);

    /* An item (action type 3) with item 5: the technique word is 0. */
    play(3, 0, 5);
    CHECK_INT(calls, 1);
    CHECK_INT(seen.reg8015, 3);
    CHECK_INT(seen.reg8016, 0);
    CHECK_INT(seen.reg8017, 5);

    /* A party unit without the AI flag gets no damage script. */
    enemy_work.flags = ACTOR_FLAG_ENEMY;
    play(2, 0x23A, 0x11);
    CHECK_INT(calls, 0);

    printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
