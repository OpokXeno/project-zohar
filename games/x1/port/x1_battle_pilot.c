/* The battle pilot of the port, see x1_battle_pilot.h. */
#include "x1_battle_pilot.h"

#include "shared.h"
#include "ov01/actor.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/unit_cmd.h"
#include "main/xgl_pad.h"
#include "x1_run_report.h"

/* The states of manInput's tgtSelect (enum ManSelectState of ov01/battle_init.c). */
enum {
    PILOT_ROOT = 0,
    PILOT_KEY_PICKED = 1,
    PILOT_BAT_OPEN = 2,
    PILOT_BAT_MENU = 3,
    PILOT_COMMAND_DONE = 4,
    PILOT_ETH_OPEN = 5,
    PILOT_ETH_MENU = 6,
    PILOT_ETH_TARGET = 7,
    PILOT_ITM_OPEN = 8,
    PILOT_ITM_MENU = 9,
    PILOT_ITM_TARGET = 0xA,
    PILOT_ITM_TARGET_WIDE = 0xB,
};

/* The lines of the command menu of a character (chaTbl of ov01/menu.c). */
enum { PILOT_LINE_ETHER = 0, PILOT_LINE_ITEM = 1, PILOT_LINE_GUARD = 4 };

/* Item ids of the battle's item window: 1 to 0x23 (menuOpenItm). */
#define PILOT_ITEM_FIRST 1
#define PILOT_ITEM_END 0x24
#define PILOT_ETHER_SLOTS 12
/* calcUseItem's effect bits that restore hit points. */
#define PILOT_ITEM_HP_BITS (0x0001 | 0x0008 | 0x2000)
/* calcHit's effect type of a technique that restores hit points. */
#define PILOT_ETHER_HEAL_TYPE 1
#define PILOT_HEAL_PERCENT 40
#define PILOT_GUARD_PERCENT 25
/* Frames between two presses, so that each press lands on a settled state. */
#define PILOT_PRESS_GAP 6
/* Frames after a press with no change of the action points or the input state: the battle
 * refused the button. */
#define PILOT_REFUSED_FRAMES 24
#define PILOT_PLAN_PRESSES 48
#define PILOT_TARGET_PRESSES 10
#define PILOT_RETARGETS 5

extern int x1_dataItmBoxChk(int id);
extern int x1_calcEthEnableChk(BattleUnit *unit, int etherId);
extern int x1_calcItmEnableChk(BattleUnit *unit, int itmId);
extern int x1_calcPilotItemInfo(int itmId, int *trgFlags);
extern int x1_calcPilotEtherInfo(int etherId, int *attr);
extern int x1_calcTgtUnitTbl(BattleUnit *unit, int trgFlags, BattleUnit **table);
extern BattleUnit *x1_tgtUnitGet(void);
extern void x1_menuPilotView(int *batLine, int *ethLine, int *itmLine);
extern int x1_dataVPadModeGet(void);
/* MAIN's two pad records, as ov01/data_unit_org_get.c reads them. */
extern XglPadRecord x1_PadData[2];

static int enabled;
static unsigned long frameNo;
static int buttons;  /* this frame's buttons */
static int cooldown; /* frames before the next press */

/* The unit asked for its command, the frame and input state it was asked in. */
static BattleUnit *askedUnit;
static unsigned long askedFrame;
static int askedState;

/* The plan of the current command. */
static struct {
    BattleUnit *unit;
    int kind;
    int id;       /* ether or item id */
    int line;     /* its line in the ether or item window */
    BattleUnit *target;
    int presses;  /* presses spent on the plan */
    int targetPresses;
    int keyStep;  /* attack keys accepted in this command */
    int refused;  /* attack buttons refused since the last accepted one */
    int lastAp, lastState;
    int sinceChange; /* frames since the last button with no answer */
    int waiting;     /* 1 while the battle has not answered the last button */
    int lastKey;
    int giveUp;
    int retargets; /* targets tried after the buttons were refused */
    int combo[3];  /* the buttons of a Tech Attack */
    int carry;    /* one attack and the end of the command, to carry AP */
} plan;

/* The pilot's memory of the battle: the hit points of each unit's attack target when its last
 * attack began, to learn that attacks do not hurt that enemy (an armoured unit, a boss under a
 * protection, an enemy out of reach). */
#define PILOT_MEMORY 8
static struct {
    BattleUnit *unit;
    BattleUnit *target;
    int targetHp;
    int useless; /* attacks of this unit in a row that left the target's hit points as they were */
} memory[PILOT_MEMORY];

void x1_battle_pilot_enable(int on) {
    enabled = on != 0;
    __builtin_memset(memory, 0, sizeof(memory));
}

int x1_battle_pilot_enabled(void) {
    return enabled;
}

static int alive(BattleUnit *unit) {
    return unit != 0 && !(unit->work->flags & ACTOR_FLAG_DEAD);
}

static int hpPercent(BattleUnit *unit) {
    CalcUnitParam *up = x1_calcUPGet(unit);

    return up->maxHp > 0 ? up->currentHp * 100 / up->maxHp : 100;
}

static int unitChara(BattleUnit *unit) {
    return unit != 0 ? x1_calcUPGet(unit)->charaId : 0;
}

/* The living enemy with the fewest hit points (the first such in the enemy table). */
static BattleUnit *weakestEnemy(void) {
    BattleUnit **table;
    BattleUnit *best = 0;
    int count = x1_unitTblGet(1, &table);
    int i;

    for (i = 0; i < count; i++) {
        if (alive(table[i]) && (best == 0 || x1_calcUPGet(table[i])->currentHp < x1_calcUPGet(best)->currentHp))
            best = table[i];
    }
    return best;
}

/* The line of item id in the item window: the items held, in id order. */
static int itemLine(int id) {
    int line = 0;
    int i;

    for (i = PILOT_ITEM_FIRST; i < id; i++) {
        if (x1_dataItmBoxChk(i) > 0)
            line++;
    }
    return line;
}

/* An item the unit may use that restores hit points (revive: one that targets dead units). */
static int findItem(BattleUnit *unit, int revive) {
    int id;
    int trgFlags;
    int effect;

    for (id = PILOT_ITEM_FIRST; id < PILOT_ITEM_END; id++) {
        if (x1_dataItmBoxChk(id) <= 0 || !x1_calcItmEnableChk(unit, id))
            continue;
        effect = x1_calcPilotItemInfo(id, &trgFlags);
        if (!(effect & PILOT_ITEM_HP_BITS) || (trgFlags & CALC_TRG_ALL_PARTY))
            continue;
        if (revive ? (trgFlags & CALC_TRG_DEAD_UNITS) != 0 : (trgFlags & CALC_TRG_DEAD_UNITS) == 0)
            return id;
    }
    return 0;
}

/* A healing ether the unit can cast now, with its line in the ether window. */
static int findEther(BattleUnit *unit, int *line) {
    CalcUnitParam *up = x1_calcUPGet(unit);
    int slot;
    int n = 0;
    int attr;

    for (slot = 0; slot < PILOT_ETHER_SLOTS; slot++) {
        int id = up->etherId[slot];

        if (id == 0)
            continue;
        if (x1_calcEthEnableChk(unit, id) && x1_calcPilotEtherInfo(id, &attr) == PILOT_ETHER_HEAL_TYPE) {
            *line = n;
            return id;
        }
        n++;
    }
    return 0;
}

/* An ether the unit can cast now on the enemy target that does not heal (an attack or a status),
 * with its line in the ether window: the targets the rules allow for its technique
 * (calcTgtUnitTbl) must hold the enemy. */
static int findAttackEther(BattleUnit *unit, BattleUnit *target, int *line) {
    CalcUnitParam *up = x1_calcUPGet(unit);
    BattleUnit *targets[8];
    int slot;
    int n = 0;
    int attr;
    int count;
    int i;

    for (slot = 0; slot < PILOT_ETHER_SLOTS; slot++) {
        int id = up->etherId[slot];

        if (id == 0)
            continue;
        if (x1_calcEthEnableChk(unit, id) && x1_calcPilotEtherInfo(id, &attr) != PILOT_ETHER_HEAL_TYPE) {
            count = x1_calcTgtUnitTbl(unit, attr, targets);
            for (i = 0; i < count && i < 8; i++) {
                if (targets[i] == target) {
                    *line = n;
                    return id;
                }
            }
        }
        n++;
    }
    return 0;
}

/* The count of the unit's attacks in a row that left their target's hit points as they were,
 * with this attack's target and its hit points noted for the next. */
static int uselessAttacks(BattleUnit *unit, BattleUnit *target) {
    int i;
    int slot = -1;

    for (i = 0; i < PILOT_MEMORY && slot < 0; i++) {
        if (memory[i].unit == unit)
            slot = i;
    }
    if (slot < 0) {
        for (i = 0; i < PILOT_MEMORY && slot < 0; i++) {
            if (memory[i].unit == 0)
                slot = i;
        }
        if (slot < 0)
            slot = 0;
        memory[slot].unit = unit;
        memory[slot].target = 0;
        memory[slot].useless = 0;
    }
    if (memory[slot].target == target && alive(target) && x1_calcUPGet(target)->currentHp >= memory[slot].targetHp)
        memory[slot].useless++;
    else
        memory[slot].useless = 0;
    memory[slot].target = target;
    memory[slot].targetHp = x1_calcUPGet(target)->currentHp;
    return memory[slot].useless;
}

static void note(int kind, int id, BattleUnit *target) {
    x1_run_report_battle_note(X1_BATTLE_NOTE_PILOT, unitChara(plan.unit), kind, id, unitChara(target));
}

/* The plan of a new command of unit (x1_battle_pilot.h). */
static void choosePlan(BattleUnit *unit) {
    BattleUnit **party;
    BattleUnit *low = 0;
    BattleUnit *dead = 0;
    int count = x1_unitTblGet(0, &party);
    int i;
    int id;
    int line = 0;
    int agws = (x1_calcUPGet(unit)->flags & CALC_UNIT_FLAG_IS_AGWS) != 0;

    __builtin_memset(&plan, 0, sizeof(plan));
    plan.unit = unit;
    plan.lastAp = x1_calcUPGet(unit)->dblActKind;
    plan.lastState = -1;
    for (i = 0; i < count; i++) {
        if (party[i] == 0)
            continue;
        if (!alive(party[i])) {
            if (dead == 0)
                dead = party[i];
        } else if (hpPercent(party[i]) < PILOT_HEAL_PERCENT && (low == 0 || hpPercent(party[i]) < hpPercent(low))) {
            low = party[i];
        }
    }
    /* An A.G.W.S. has no item and no ether line: it attacks. */
    if (!agws && dead != 0 && (id = findItem(unit, 1)) != 0) {
        plan.kind = X1_BATTLE_PILOT_ITEM;
        plan.id = id;
        plan.line = itemLine(id);
        plan.target = dead;
    } else if (!agws && low != 0 && (id = findEther(unit, &line)) != 0) {
        plan.kind = X1_BATTLE_PILOT_ETHER;
        plan.id = id;
        plan.line = line;
        plan.target = low;
    } else if (!agws && low != 0 && (id = findItem(unit, 0)) != 0) {
        plan.kind = X1_BATTLE_PILOT_ITEM;
        plan.id = id;
        plan.line = itemLine(id);
        plan.target = low;
    } else if (!agws && hpPercent(unit) < PILOT_GUARD_PERCENT) {
        plan.kind = X1_BATTLE_PILOT_GUARD;
    } else {
        plan.kind = X1_BATTLE_PILOT_ATTACK;
        plan.target = weakestEnemy();
        /* Attacks that twice in a row left their target's hit points as they were: an ether
         * that reaches it instead, when the unit has one. */
        if (!agws && plan.target != 0 && uselessAttacks(unit, plan.target) >= 2 &&
            (id = findAttackEther(unit, plan.target, &line)) != 0) {
            plan.kind = X1_BATTLE_PILOT_ETHER;
            plan.id = id;
            plan.line = line;
        } else {
            /* The note's id of an attack: the first Tech Attack set on a three-button command. */
            for (i = 0; i < 4 && plan.id == 0; i++)
                plan.id = x1_calcUPGet(unit)->comboTechniqueId[i];
        }
    }
    note(plan.kind, plan.id, plan.target);
}

static void press(int button) {
    buttons = button;
    plan.waiting = 1;
    plan.sinceChange = 0;
    cooldown = PILOT_PRESS_GAP;
    plan.presses++;
}

/* Moves the cursor of the ether or item window to line, then Circle. The windows have two
 * columns (WindowSPSelect, control type 2): Up and Down move by a row of two lines, Left and
 * Right by one line. */
static void windowStep(int current, int line) {
    int diff = line - current;

    if (current < 0)
        return;
    if (diff == 0)
        press(PAD_CIRCLE);
    else if (diff >= 2 || diff <= -2)
        press(diff > 0 ? PAD_DOWN : PAD_UP);
    else
        press(diff > 0 ? PAD_RIGHT : PAD_LEFT);
}

/* The target cursor onto plan.target: Right until it is there (Up switches the side when the
 * list runs out), then Circle. */
static void targetStep(void) {
    if (x1_tgtUnitGet() == plan.target || plan.targetPresses >= 2 * PILOT_TARGET_PRESSES) {
        press(PAD_CIRCLE);
        return;
    }
    plan.targetPresses++;
    press(plan.targetPresses == PILOT_TARGET_PRESSES ? PAD_UP : PAD_RIGHT);
}

/* One step of a menu plan (ether, item, guard) in input state state. */
static void menuStep(int state) {
    int batLine;
    int ethLine;
    int itmLine;
    int menuLine;

    x1_menuPilotView(&batLine, &ethLine, &itmLine);
    if (plan.giveUp || plan.presses > PILOT_PLAN_PRESSES) {
        /* Back out to the root of the input and attack instead. */
        if (!plan.giveUp) {
            plan.giveUp = 1;
            note(X1_BATTLE_PILOT_GIVE_UP, plan.id, plan.target);
        }
        if (state == PILOT_ROOT) {
            plan.kind = X1_BATTLE_PILOT_ATTACK;
            plan.target = weakestEnemy();
            plan.giveUp = 0;
            return;
        }
        press(PAD_CROSS);
        return;
    }
    menuLine = plan.kind == X1_BATTLE_PILOT_ETHER  ? PILOT_LINE_ETHER
               : plan.kind == X1_BATTLE_PILOT_ITEM ? PILOT_LINE_ITEM
                                                   : PILOT_LINE_GUARD;
    switch (state) {
    case PILOT_ROOT: press(PAD_CROSS); break;
    case PILOT_BAT_MENU:
        if (batLine >= 0)
            press(batLine == menuLine ? PAD_CIRCLE : PAD_DOWN);
        break;
    case PILOT_ETH_OPEN:
    case PILOT_ETH_MENU:
        if (plan.kind == X1_BATTLE_PILOT_ETHER)
            windowStep(ethLine, plan.line);
        else
            press(PAD_CROSS);
        break;
    case PILOT_ITM_OPEN:
    case PILOT_ITM_MENU:
        if (plan.kind == X1_BATTLE_PILOT_ITEM)
            windowStep(itmLine, plan.line);
        else
            press(PAD_CROSS);
        break;
    case PILOT_ETH_TARGET:
    case PILOT_ITM_TARGET:
    case PILOT_ITM_TARGET_WIDE: targetStep(); break;
    default:
        /* A state of another command (position, attack menu): leave it. */
        if (state > PILOT_ITM_TARGET_WIDE + 1)
            press(PAD_CROSS);
        break;
    }
}

/*
 * At the start of an attack: the buttons of a Tech Attack when the unit has one on a
 * three-button command (CalcUnitParam.comboTechniqueId, commands 13 to 16 of keyCmd2tid) and
 * 6 AP, or else one attack and the end of the command to carry the AP to the next turn, while
 * no party member needs help. An A.G.W.S. fires its weapons as they come.
 */
static void planCombo(BattleUnit *unit) {
    static const int combos[4][3] = {{PAD_SQUARE, PAD_SQUARE, PAD_CIRCLE},
                                     {PAD_SQUARE, PAD_TRIANGLE, PAD_CIRCLE},
                                     {PAD_TRIANGLE, PAD_TRIANGLE, PAD_CIRCLE},
                                     {PAD_TRIANGLE, PAD_SQUARE, PAD_CIRCLE}};
    CalcUnitParam *up = x1_calcUPGet(unit);
    int i;

    plan.combo[0] = plan.combo[1] = plan.combo[2] = 0;
    plan.carry = 0;
    if (up->flags & CALC_UNIT_FLAG_IS_AGWS)
        return;
    for (i = 0; i < 4; i++) {
        if (up->comboTechniqueId[i] != 0)
            break;
    }
    if (i == 4)
        return;
    if (up->dblActKind >= 6) {
        plan.combo[0] = combos[i][0];
        plan.combo[1] = combos[i][1];
        plan.combo[2] = combos[i][2];
    } else if (up->dblActKind == 4 && plan.target != 0 && hpPercent(plan.target) > 20) {
        plan.carry = 1;
    }
}

/* One step of the attack plan in input state state (root or a key command picked). */
static void attackStep(BattleUnit *unit, int state) {
    static const int keys[] = {PAD_SQUARE, PAD_TRIANGLE, PAD_CIRCLE};
    int key;

    if (state != PILOT_ROOT && state != PILOT_KEY_PICKED) {
        /* A menu left open: close it. */
        press(PAD_CROSS);
        return;
    }
    if (state == PILOT_ROOT && plan.keyStep == 0) {
        if (plan.retargets == 0 && !alive(plan.target))
            plan.target = weakestEnemy();
        if (plan.target != 0 && x1_tgtUnitGet() != plan.target && plan.targetPresses < PILOT_TARGET_PRESSES) {
            plan.targetPresses++;
            press(PAD_RIGHT);
            plan.waiting = 0; /* the cursor moves at once, the input state does not change */
            return;
        }
    }
    if (plan.refused >= 3) {
        /* No attack button is taken on this target: the next target and the buttons again,
         * through the enemies, then the end of the command. */
        if (state == PILOT_ROOT && plan.retargets < PILOT_RETARGETS) {
            plan.retargets++;
            plan.refused = 0;
            plan.target = 0; /* the cursor's choice from here on */
            press(PAD_RIGHT);
            plan.waiting = 0;
            plan.lastKey = PAD_RIGHT;
            return;
        }
        if (state == PILOT_ROOT) {
            /* Cross opens the menu at the root: guard ends the command there. */
            plan.kind = X1_BATTLE_PILOT_GUARD;
            plan.presses = 0;
            note(X1_BATTLE_PILOT_GUARD, 0, 0);
            return;
        }
        press(PAD_CROSS);
        plan.lastKey = PAD_CROSS;
        return;
    }
    if (plan.keyStep == 0 && plan.refused == 0 && state == PILOT_ROOT)
        planCombo(unit);
    if (plan.carry && plan.keyStep >= 1 && state == PILOT_KEY_PICKED) {
        /* One attack, then the end of the command: 2 AP are carried to the next turn, which
         * then has the 6 AP of a Tech Attack (the tutorial's advice). */
        press(PAD_CROSS);
        plan.lastKey = PAD_CROSS;
        return;
    }
    /* The buttons of the Tech Attack set on a three-button command, or Square twice and then
     * Circle. A refused button is followed by the next one of the list. */
    if (plan.refused == 0 && plan.keyStep < 3 && plan.combo[plan.keyStep] != 0)
        key = plan.combo[plan.keyStep];
    else if (plan.keyStep < 2)
        key = keys[plan.refused % 3];
    else
        key = keys[(2 + plan.refused) % 3];
    plan.lastKey = key;
    press(key);
}

/* The pilot's buttons in the first pad's record, in the button words the battle reads (the
 * mapped words: held, pressed, repeated), as the pad would give them for one frame. */
static void padWrite(int word) {
    x1_PadData[0].directions = (unsigned short)word;
    x1_PadData[0].direction_pressed = (unsigned short)word;
    x1_PadData[0].direction_repeated = (unsigned short)word;
}

void x1_battle_pilot_frame(void) {
    BattleUnit *unit;
    int state;
    int ap;

    frameNo++;
    buttons = 0;
    if (!enabled || askedUnit == 0 || askedFrame + 1 != frameNo)
        return;
    /* The battle asked the party for a command in the frame before: this frame's buttons are
     * the pilot's. */
    unit = askedUnit;
    state = askedState;
    if (x1_dataVPadModeGet() != 0) {
        /* The battle's script drives the pad (a tutorial's messages): the recording moves its
         * messages on, and the pilot waits without counting the time against a button. */
        plan.sinceChange = 0;
        plan.waiting = 0;
        return;
    }
    if (plan.unit != unit || plan.kind == 0) {
        choosePlan(unit);
        cooldown = PILOT_PRESS_GAP;
    }
    ap = x1_calcUPGet(unit)->dblActKind;
    if (ap != plan.lastAp || state != plan.lastState) {
        /* The battle answered the last button: an attack button taken costs its AP. */
        if (ap < plan.lastAp && plan.kind == X1_BATTLE_PILOT_ATTACK) {
            plan.keyStep++;
            plan.refused = 0;
        }
        plan.lastAp = ap;
        plan.lastState = state;
        plan.waiting = 0;
    } else if (plan.waiting && ++plan.sinceChange >= PILOT_REFUSED_FRAMES) {
        /* No answer: the battle refused the button. */
        if (plan.kind == X1_BATTLE_PILOT_ATTACK && plan.lastKey != PAD_RIGHT)
            plan.refused++;
        plan.waiting = 0;
    }
    if (cooldown > 0) {
        cooldown--;
    } else if (plan.kind == X1_BATTLE_PILOT_ATTACK) {
        /* The next button once the battle has answered the last one. */
        if (!plan.waiting)
            attackStep(unit, state);
    } else {
        menuStep(state);
    }
    padWrite(buttons);
}

void x1_battle_pilot_turn(BattleUnit *unit, int tgtSelect) {
    if (!enabled)
        return;
    /* A new command when the input was not asked for in the frame before: from here on the
     * frame's buttons are the pilot's, and a fresh command starts with none. */
    if (askedUnit != unit || askedFrame + 1 != frameNo) {
        plan.kind = 0;
        if (x1_dataVPadModeGet() == 0)
            padWrite(0);
    }
    askedUnit = unit;
    askedFrame = frameNo;
    askedState = tgtSelect;
}
