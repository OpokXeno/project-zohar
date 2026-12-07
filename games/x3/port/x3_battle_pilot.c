/* The battle pilot of the port, see x3_battle_pilot.h. */
#include "x3_battle_pilot.h"

#include "x3_battle_report.h"
#include "x3_battle_tools.h"
#include "main/xgl_pad.h"
#include "ov02/battle_advance.h"
#include "ov02/unit_tbl.h"

#include <string.h>

extern PadRecord x3_PadData[2];
/* The vertical cursor of the open command panel (hudScene.c) and the ids of its lines (data_vpad.c). */
s32 x3_sceneStateTick(void);
extern s8 x3_gVPadSlotIds[];
/* Whether a unit is in Break (calc_hit.c): a broken unit loses its turn and has no input. */
s32 x3_unitIsBroken(BattleUnit *battleUnit);

/* Frames before the first press of a unit's input, and between two presses of a plan. */
#define FIRST_WAIT 20
#define PRESS_GAP 8
/* Frames between the Circle presses outside a unit's input. */
#define TAP_GAP 12
/* Frames of one unit's input after which the plan is given up for Defend. */
#define INPUT_LIMIT 900
/* Frames one step of a menu plan may take before the plan backs out. */
#define STEP_LIMIT 120
/* Under this percent of its hit points a party member is healed. */
#define HEAL_PERCENT 35
#define ITEM_USES_MAX 3
/* The ids of the command panel's lines, which the main menu reads from the line under the cursor
 * (advanceMainMenuUpdate, vpadSlotValueGet) and turns into a menu step (gPanelLineMenuSteps): 1 Attack, 2 Tech,
 * 3 Ether, 4 Special Attack, 5 Items, 6 Guard, 7 Change, 8 Escape. */
#define LINE_ATTACK 1
#define LINE_ITEMS 5
#define LINE_DEFEND 6
/* The menu steps of advanceMenuUpdate (gPanelLineMenuSteps): the reset, the main panel, the queue of the end command,
 * the set-up and the targets of Attack, the set-up of Items, its list and its targets, Defend. The set-up steps pass
 * by themselves, so the plan presses nothing in them. */
#define STEP_PANEL 1
#define STEP_QUEUE 2
#define STEP_ATTACK 3
#define STEP_ATTACK_TARGET 5
#define STEP_ITEM 12
#define STEP_ITEM_LIST 13
#define STEP_ITEM_TARGET 14
#define STEP_DEFEND 18
/* The third turn step of the advance block: the current unit runs its turn. */
#define PENDING_RUN 3
/* BattleUnit.targetingFlags bit of a unit that the battle script drives (every enemy, unitEnemyCreate). */
#define UNIT_SCRIPTED 0x4

typedef enum Plan { PLAN_NONE, PLAN_ATTACK, PLAN_ITEM, PLAN_DEFEND, PLAN_BACK } Plan;

static struct {
    int enabled;
    unsigned long frame;
    BattleUnit *unit;   /* the unit the plan is for */
    unsigned long turn; /* the turn count when the plan began */
    Plan plan;
    Plan after_back; /* the plan that follows a back out */
    int wait;        /* frames to hold before the next press */
    int unit_frames; /* frames the unit has had the input */
    int step_frames; /* frames in the current menu step */
    int last_step;
    int items_used;
    int item_failed;
    unsigned long tap_frame;
} pilot;

void x3_battle_pilot_enable(int on) {
    pilot.enabled = on != 0;
}

int x3_battle_pilot_enabled(void) {
    return pilot.enabled;
}

void x3_battle_pilot_begin(void) {
    const int enabled = pilot.enabled;

    memset(&pilot, 0, sizeof(pilot));
    pilot.enabled = enabled;
}

void x3_battle_pilot_end(void) {
    pilot.unit = 0;
    pilot.plan = PLAN_NONE;
}

/* The lowest hit point percent among the living party units, 100 when there is none. */
static int lowest_percent(void) {
    BattleUnit **units;
    int count = x3_unitTblGet(0, &units);
    int i, lowest = 100;

    for (i = 0; i < count; i++) {
        const BattleStats *stats;

        if (!units[i] || !units[i]->stats || (units[i]->targetingFlags & BATTLE_UNIT_UNTARGETABLE))
            continue;
        stats = units[i]->stats;
        if (stats->maxHp > 0) {
            const int percent = (int)((long long)stats->hp * 100 / stats->maxHp);

            if (percent < lowest)
                lowest = percent;
        }
    }
    return lowest;
}

/* The press that moves the panel's cursor to line and confirms it. The panel shows the lines the unit has, in an
 * order of its own, and wraps: the cursor goes down until the line under it is the one asked for. A line the unit
 * does not have never comes, and the step's limit gives the plan up. */
static int line_press(int line) {
    /* The line under the cursor, read without the menu's own input step (vpadSlotValueGet would take the pad). */
    return x3_gVPadSlotIds[x3_sceneStateTick()] == line ? PAD_CIRCLE : PAD_DOWN;
}

/* The press of the plan from the step of the command menu. */
static int plan_press(BattleUnit *unit, int step) {
    if (step != pilot.last_step) {
        pilot.last_step = step;
        pilot.step_frames = 0;
    }
    if (pilot.step_frames++ > STEP_LIMIT && pilot.plan != PLAN_BACK) {
        /* A step that does not go on (a line or an entry the menu refuses): back out and fall to the next plan. */
        x3_battle_report_pilot(x3_battle_tools_unit_number(unit), X3_BATTLE_PILOT_GIVE_UP, step);
        if (pilot.plan == PLAN_ITEM)
            pilot.item_failed = 1;
        pilot.after_back = pilot.plan == PLAN_DEFEND ? PLAN_DEFEND : PLAN_ATTACK;
        pilot.plan = PLAN_BACK;
        pilot.step_frames = 0;
    }
    if (pilot.wait > 0) {
        pilot.wait--;
        return 0;
    }
    pilot.wait = PRESS_GAP;
    if (pilot.plan == PLAN_BACK) {
        if (step == STEP_PANEL) {
            pilot.plan = pilot.after_back;
            if (pilot.plan == PLAN_DEFEND)
                x3_battle_report_pilot(x3_battle_tools_unit_number(unit), X3_BATTLE_PILOT_DEFEND, step);
            return 0;
        }
        return PAD_CROSS;
    }
    switch (step) {
    case STEP_PANEL:
        return line_press(pilot.plan == PLAN_ITEM ? LINE_ITEMS : pilot.plan == PLAN_DEFEND ? LINE_DEFEND : LINE_ATTACK);
    case STEP_ATTACK_TARGET:
    case STEP_ITEM_LIST:
    case STEP_ITEM_TARGET: return PAD_CIRCLE;
    case 0:
    case STEP_QUEUE:
    case STEP_ATTACK:
    case STEP_ITEM:
    case STEP_DEFEND: return 0;
    default:
        /* A list the plan did not ask for (a cursor that a remembered line put elsewhere): back out. */
        return PAD_CROSS;
    }
}

/* The plan for the unit that has the input now. */
static int unit_input(BattleUnit *unit, int step) {
    const unsigned long turn = x3_battle_report_turns();

    if (unit != pilot.unit || turn != pilot.turn) {
        pilot.unit = unit;
        pilot.turn = turn;
        pilot.plan = PLAN_NONE;
        pilot.unit_frames = 0;
        pilot.item_failed = 0;
        pilot.wait = FIRST_WAIT;
        pilot.last_step = -1;
    }
    pilot.unit_frames++;
    if (pilot.plan == PLAN_NONE && step == STEP_PANEL) {
        if (pilot.wait > 0) {
            pilot.wait--;
            return 0;
        }
        if (pilot.items_used < ITEM_USES_MAX && !pilot.item_failed && lowest_percent() < HEAL_PERCENT) {
            pilot.plan = PLAN_ITEM;
            pilot.items_used++;
            x3_battle_report_pilot(x3_battle_tools_unit_number(unit), X3_BATTLE_PILOT_ITEM, lowest_percent());
        } else {
            pilot.plan = PLAN_ATTACK;
            x3_battle_report_pilot(x3_battle_tools_unit_number(unit), X3_BATTLE_PILOT_ATTACK, (int)turn);
        }
    }
    if (pilot.plan == PLAN_NONE)
        return 0;
    if (pilot.unit_frames > INPUT_LIMIT && pilot.plan != PLAN_DEFEND && pilot.plan != PLAN_BACK) {
        /* Back out of whatever is open, then Defend. */
        pilot.plan = PLAN_BACK;
        pilot.after_back = PLAN_DEFEND;
        pilot.step_frames = 0;
    }
    return plan_press(unit, step);
}

BattleUnit *x3_battle_pilot_input_unit(void) {
    const AdvanceBlock *advance = x3_advanceBlockGet();
    BattleUnit *unit = advance->target;

    if (advance->pending != PENDING_RUN || unit == 0 || unit->stats == 0)
        return 0;
    if ((unit->targetingFlags & UNIT_SCRIPTED) || unit->stats->lookupKey >= X3_BATTLE_PARTY_KEY_LIMIT)
        return 0;
    if (x3_unitIsBroken(unit) != 0)
        return 0;
    return unit;
}

void x3_battle_pilot_pad(void) {
    PadRecord *pad = &x3_PadData[0];
    int buttons = 0;

    if (!pilot.enabled)
        return;
    pilot.frame++;
    if (x3_battle_tools_in_battle()) {
        BattleUnit *unit = x3_battle_pilot_input_unit();

        if (unit) {
            buttons = unit_input(unit, x3_advanceBlockGet()->step);
        } else {
            pilot.unit = 0;
            pilot.plan = PLAN_NONE;
            /* The enemies' turns and the commands do not need the buttons, but a message and the victory wait for
             * Circle. */
            if (pilot.frame - pilot.tap_frame >= TAP_GAP) {
                pilot.tap_frame = pilot.frame;
                buttons = PAD_CIRCLE;
            }
        }
    } else if (x3_battle_tools_after_battle()) {
        /* The result screen reads Circle. */
        if (pilot.frame - pilot.tap_frame >= TAP_GAP) {
            pilot.tap_frame = pilot.frame;
            buttons = PAD_CIRCLE;
        }
    } else {
        return;
    }
    /* The battle reads the buttons with the left stick as directions (dataVPadReadButtons), the result screen the
     * plain words: both get the press of this frame. The stick words (dataVPadReadTailWord) hold the left stick in
     * the direction bits and the right stick in the bits of Circle and Square, which the panel reads as jumps of
     * its own: they only get the directions. */
    pad->held = pad->pressed = pad->repeated = (unsigned short)buttons;
    pad->directionHeld = pad->directionPressed = pad->directionRepeated = (unsigned short)buttons;
    pad->groupHeld = pad->groupPressed = pad->groupRepeated = (unsigned short)(buttons & 0xF000);
}
