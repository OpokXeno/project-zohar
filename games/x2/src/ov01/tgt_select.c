#include "common.h"
#include "main/pad.h"
#include "main/game_data.h"
#include "ov01/obj_slot.h"
#include "ov01/unit_cmd.h"
#include "ov01/unit_tbl.h"
#include "ov01/battle_init.h"
#include "ov01/calc.h"
#include "ov01/cmd_exec.h"
#include "ov01/tgt_select.h"
#include "ov01/choice_menu.h"
#include "ov01/scene.h"
#include "ov01/data_record_get.h"
#include "ov01/think_dispatch.h"
#include "ov01/menu_unit_panel_open.h"
#include "ov01/menu_icon_list.h"
#include "ov01/menu_combo_panel.h"
#include "ov01/deco_flags.h"
#include "ov01/handle_state.h"
#include "ov01/snd_play.h"
#include "ov01/data_file_load.h"
#include "ov01/menu.h"
#include "ov01/menu_panel.h"

/*
 * A battle candidate is a unit object (BattleUnit in ov01/unit_cmd.h). Its flags word at +0x0c: 0x08 is set when
 * tgtSelectBegin takes it, 0x10 is the highlight (set by tgtSelectActivate, cleared by tgtSelectUnhighlight
 * below), 0x20 gates the cursor stage, 0x01 is set and 0x1000 cleared when tgtSelectConfirm picks it.
 */

void x2_tgtSelectActivate(void);
void x2_tgtSelectBegin(void);
int x2_tgtSelectCursor(int inputHandled);
void x2_tgtSelectExecute(void);
void x2_tgtSelectConfirm(BattleUnit *object);
int x2_battleEndChk(void);
int x2_battleCtrlBoostPl(void);

/* Clears the selection state, numbers the three slots and arms the begin stage (flag 1). */
void x2_tgtSelectInit(void) {
    int i;

    memset(&x2_tgtSelectState, 0, sizeof(x2_tgtSelectState));
    for (i = 0; i < 3; i++) {
        x2_ov01PartyTable[i].position = i;
        x2_ov01PartyTable[i].direction = 180;
    }
    x2_tgtSelectState.flags |= 1;
    x2_tgtSelectState.phase = 0;
}

/* Runs the stage handlers whose bits are set in state->flags, then the status update;
 * returns its result (1 when the selection is done). */
int x2_tgtSelectStep(void) {
    BattleState *state = &x2_tgtSelectState;
    int inputHandled;

    if (state->flags & 1) {
        x2_tgtSelectBegin();
    }
    if (state->flags & 2) {
        x2_tgtSelectActivate();
    }
    inputHandled = x2_battleCtrlBoostPl();
    if (state->flags & 4) {
        x2_tgtSelectCursor(inputHandled);
    }
    if (state->flags & 8) {
        x2_tgtSelectExecute();
    }
    return x2_battleEndChk();
}

/* Side arguments of the unit counts. */
#define TGT_SIDE_PARTY 0
#define TGT_SIDE_ENEMY 1
/* Side argument for both tables. */
#define TGT_SIDE_ALL 2

/* Status codes battleEndChk leaves in BattleState.status (0 while the battle goes on). */
enum {
    TGT_STATUS_ENEMY_GONE = 1, /* unitLiveNumGet2(enemies) is 0 */
    TGT_STATUS_PARTY_GONE = 2, /* unitLiveNumGet2(party) is 0 */
    TGT_STATUS_PARTY_LEFT = 3, /* transition 1 */
    TGT_STATUS_ENEMY_LEFT = 4, /* transition 2 */
    TGT_STATUS_TIME_UP = 5     /* time limit reached */
};

/* bgmPlayTrack track of the victory. */
#define TGT_VICTORY_BGM 6
/* streamPlayByKey key of the victory line and unitScriptEventSend selector of the victory camera. */
#define TGT_VICTORY_STREAM 7
#define TGT_VICTORY_CAMERA 7

/* Returns 1 once the battle is over. While a unit is busy it returns 0. An enemy-gone status starts the victory
 * once (BGM, the line of a party unit, the camera on the last party unit, UNIT_CMD_PHASE_2C_WAIT for every
 * party unit that is not down) and then ends on circle or when no party unit is still moving; the other statuses
 * end at once. */
int x2_battleAfter(void) {
    Ov01Command command;
    UnitScriptEvent focus;
    BattleUnit **units;
    BattleUnit *speaker;
    int count;
    int i;

    if (x2_unitNumBusyGet(TGT_SIDE_ALL) > 0) {
        return 0;
    }
    switch (x2_battleRetCodeGet()) {
    case TGT_STATUS_ENEMY_GONE:
        if (x2_cfEventGet() & CF_EVENT_SKIP_VICTORY) {
            return 1;
        }
        if (x2_tgtSelectState.victoryStarted == 0) {
            x2_bgmPlayTrack(TGT_VICTORY_BGM);
            speaker = x2_selectPL(x2_tgtSelectState.lastPartyUnit);
            if (speaker != 0) {
                x2_streamPlayByKey(speaker, TGT_VICTORY_STREAM);
            }
            focus.unit = x2_tgtSelectState.lastPartyUnit;
            if (focus.unit == 0 || (focus.unit->flags & UNIT_FLAG_DOWN)) {
                focus.unit = speaker;
            }
            x2_unitScriptEventSend(TGT_VICTORY_CAMERA, &focus);
            count = x2_unitTblGet(TGT_SIDE_PARTY, &units);
            for (i = 0; i < count; i++) {
                if (units[i] != 0 && !(units[i]->flags & UNIT_FLAG_DOWN)) {
                    command.command = UNIT_CMD_PHASE_2C_WAIT;
                    x2_unitCmdSet(units[i], &command);
                }
            }
            x2_tgtSelectState.victoryStarted = 1;
            x2_decoFlagsSetAll();
            return 0;
        }
        if (!(x2_dataPadRead(1) & PAD_CIRCLE)) {
            if (x2_busyUnitChk(TGT_SIDE_PARTY) != 0) {
                return 0;
            }
        }
        /* fall through: the battle is over */
    case TGT_STATUS_PARTY_GONE: return 1;
    case TGT_STATUS_PARTY_LEFT: return 1;
    case TGT_STATUS_ENEMY_LEFT: return 1;
    case TGT_STATUS_TIME_UP: return 1;
    }
    return 0;
}

/* Candidate flag of the highlighted candidate (tgtSelectActivate sets it). */
#define TGT_OBJECT_HIGHLIGHT 0x10
/* Candidate flags tgtSelectBegin sets and clears when it takes a candidate. */
#define TGT_OBJECT_TAKEN 0x8
#define TGT_OBJECT_CLEARED_ON_TAKE 0x200
/* Stage bits of BattleState.flags. */
#define TGT_STAGE_BEGIN 0x1
#define TGT_STAGE_ACTIVATE 0x2
#define TGT_STAGE_EXECUTE 0x8
/* Party units have keys below this (StatBlock.key). */
#define TGT_PARTY_KEY_LIMIT 16

/* Stage 1: takes the next candidate (actStockPick), arms the activate stage and moves
 * the path objects for the stock level. */
void x2_tgtSelectBegin(void) {
    BattleUnit *object;
    int level;

    object = x2_actStockPick();
    x2_tgtSelectState.current = object;
    if (object != 0) {
        object->flags = (object->flags & ~TGT_OBJECT_CLEARED_ON_TAKE) | TGT_OBJECT_TAKEN;
        x2_tgtSelectState.flags = (x2_tgtSelectState.flags & ~TGT_STAGE_BEGIN) | TGT_STAGE_ACTIVATE;
        switch (x2_actStockGet()->pickSource) {
        case 1: x2_menuStockNext(); break;
        case 0: x2_menuStockStart(); break;
        default: x2_menuStockBoost(); break;
        }
        x2_calcTurnStart(x2_tgtSelectState.current);
    }
}

/* Stage 2: once unitQueueIsEmpty reports the current candidate ready, highlights it and moves to the cursor stage (flag
 * 4). */
void x2_tgtSelectActivate(void) {
    BattleState *state = &x2_tgtSelectState;
    UnitScriptEvent event;

    if (x2_unitQueueIsEmpty(state->current) != 0) {
        event.unit = state->current;
        event.unit->flags |= 0x10;
        state->active = 1;
        state->mode = 0;
        state->flags = (state->flags & ~2) | 4;
        x2_unitScriptEventSend(4, &event);
    }
}

int x2_battleCtrlThink(BattleUnit *object);
int x2_battleCtrlMan(BattleUnit *object);

/* Candidate flag that lets the cursor stage confirm on its own (battleCtrlThink). */
#define TGT_OBJECT_AUTO 0x20
/* Pad bits that flip the side toggle (L2 and L1). */
#define TGT_SIDE_TOGGLE_PAD 0x5

/* Stage 4: an automatic candidate confirms once battleCtrlThink agrees; otherwise, unless the input was already
 * handled, L1/L2 flip the side toggle and battleCtrlMan decides. Declared int although it returns no value:
 * the original does not tail-call tgtSelectConfirm, which gcc only does for a void function here. */
int x2_tgtSelectCursor(int inputHandled) {
    BattleState *state = &x2_tgtSelectState;

    if (state->current->flags & TGT_OBJECT_AUTO) {
        if (x2_battleCtrlThink(state->current) != 0) {
            x2_tgtSelectConfirm(state->current);
        }
    } else if (inputHandled != 1) {
        if (x2_dataPadRead(1) & TGT_SIDE_TOGGLE_PAD) {
            state->sideToggle = (state->sideToggle + 1) & 1;
        }
        if (x2_battleCtrlMan(state->current) != 0) {
            x2_tgtSelectConfirm(state->current);
        }
    }
}

/*
 * Confirms object: it becomes lastObject and the execute stage (flag 8) is armed. If the current
 * candidate has lost its highlight, the selection is dropped and the cursor stage (flag 4) cleared.
 */
void x2_tgtSelectConfirm(BattleUnit *object) {
    BattleState *state = &x2_tgtSelectState;
    int flags;

    object->flags = (object->flags | 1) & ~0x1000;
    state->lastObject = object;
    flags = state->flags | 8;
    state->flags = flags;
    if (!(state->current->flags & 0x10)) {
        state->active = 0;
        state->current = 0;
        state->selectionKind = 0;
        state->selection = 0;
        state->flags = flags & ~4;
    }
}

/* Candidate flag set while the picked unit's turn is over (tgtSelectConfirm clears it). */
#define TGT_OBJECT_TURN_DONE 0x1000
/* Phases of the execute stage (BattleState.phase). */
enum {
    TGT_PHASE_RUN = 0,     /* run the head command of the list */
    TGT_PHASE_EVENTS = 1,  /* drain the event queue */
    TGT_PHASE_TURN_END = 2 /* wait for the units, then end the turn */
};

void x2_tgtSelectTurnEnd(BattleUnit *unit);

/* Stage 8: runs the picked command, drains its events and, once the unit's turn is
 * done and no unit is busy, ends the turn and arms the begin stage again. */
void x2_tgtSelectExecute(void) {
    BattleState *state = &x2_tgtSelectState;
    UnitScriptEvent event;

    switch (state->phase) {
    case TGT_PHASE_RUN:
        x2_battleExecNorm();
        state->phase = TGT_PHASE_EVENTS;
        /* fall through */
    case TGT_PHASE_EVENTS:
        if (x2_eventQueueRun() == 0) {
            return;
        }
        if (x2_tgtSelectState.lastObject->flags & TGT_OBJECT_TURN_DONE) {
            x2_tgtSelectState.phase = TGT_PHASE_TURN_END;
            return;
        }
        x2_tgtSelectState.phase = TGT_PHASE_RUN;
        return;
    case TGT_PHASE_TURN_END:
        if (x2_busyUnitChk(TGT_SIDE_ALL) != 0) {
            return;
        }
        x2_tgtSelectTurnEnd(state->lastObject);
        x2_menuPanelHide();
        x2_calcTurnEnd(state->lastObject);
        event.unit = state->current;
        x2_unitScriptEventSend(5, &event);
        x2_actStepCounterAdvance();
        x2_dataEntryBlockReset();
        if (state->lastObject->stats->key < TGT_PARTY_KEY_LIMIT) {
            state->lastPartyUnit = state->lastObject;
        }
        state->flags = (state->flags & ~TGT_STAGE_EXECUTE) | TGT_STAGE_BEGIN;
        state->lastObject = 0;
        state->phase = TGT_PHASE_RUN;
        state->object = 0;
        state->commandKind = 0;
        state->hitDamage = 0;
        return;
    }
}

/* Sets the battle status (TGT_STATUS_*) unless the execute stage runs; 1 when the
 * battle is over. */
int x2_battleEndChk(void) {
    BattleState *state = &x2_tgtSelectState;

    state->status = 0;
    if (state->flags & TGT_STAGE_EXECUTE) {
        return 0;
    }
    if ((x2_cfEventGet() & CF_EVENT_TIME_LIMIT) && x2_gameWork.panelValue <= 0) {
        state->status = TGT_STATUS_TIME_UP;
        return 1;
    }
    if (x2_unitLiveNumGet2(TGT_SIDE_PARTY) == 0) {
        x2_tgtSelectState.status = TGT_STATUS_PARTY_GONE;
        return 1;
    }
    if (x2_unitLiveNumGet2(TGT_SIDE_ENEMY) == 0) {
        x2_tgtSelectState.status = TGT_STATUS_ENEMY_GONE;
        return 1;
    }
    if (x2_tgtSelectState.transition == 1) {
        x2_tgtSelectState.status = TGT_STATUS_PARTY_LEFT;
        return 1;
    }
    if (x2_tgtSelectState.transition == 2) {
        x2_tgtSelectState.status = TGT_STATUS_ENEMY_LEFT;
        return 1;
    }
    return 0;
}

/* Returns the status word at state+0x30 (codes 1 to 5), which battleAfter switches on. */
int x2_battleRetCodeGet(void) {
    return x2_tgtSelectState.status;
}

/* StatBlock.breakState values whose units get an end-of-turn command. */
#define TGT_UNIT_STATE_RATIO 2
#define TGT_UNIT_STATE_PANEL 3
/* menuUnitPanelOpen mode of the UNIT_CMD_MOVE_RAMP command TGT_UNIT_STATE_PANEL units get. */
#define TGT_PANEL_MODE 2

/* End of a turn of unit: unless the boost unit is on the unit's side, every unit not
 * held is reset and steps its state (units in state 2 or 3 first get their command);
 * then the target's panels follow its state. */
void x2_tgtSelectTurnEnd(BattleUnit *unit) {
    Ov01Command command;
    BattleUnit **units;
    BattleUnit *x2_boost;
    BattleUnit *target;
    int count;
    int i;
    int state;

    x2_boost = x2_actStockGet()->x2_boost[1];
    if (x2_boost == 0 || x2_unitSidesDiffer(x2_boost, unit) != 0) {
        count = x2_unitTblGet(TGT_SIDE_ALL, &units);
        for (i = 0; i < count; i++) {
            if (units[i] == 0) {
                continue;
            }
            if (units[i]->flags & UNIT_FLAG_DOWN) {
                continue;
            }
            x2_unitEntryTableClear(units[i]);
            x2_calcComboReset(units[i]);
            state = units[i]->stats->breakState;
            if (state == TGT_UNIT_STATE_RATIO) {
                command.command = UNIT_CMD_MOVE_RATIO;
                x2_unitCmdClear(units[i]);
                x2_unitCmdSet(units[i], &command);
            } else if (state == TGT_UNIT_STATE_PANEL) {
                command.command = UNIT_CMD_MOVE_RAMP;
                x2_unitCmdClear(units[i]);
                x2_unitCmdSet(units[i], &command);
                x2_menuUnitPanelOpen(units[i], TGT_PANEL_MODE);
            }
            x2_unitStateAdvance(units[i]);
        }
    }
    target = x2_tgtUnitGet();
    if (target == 0) {
        return;
    }
    state = target->stats->breakState;
    if (state == 0) {
        x2_menuUnitPanelArmTimer();
    } else {
        x2_menuIconListClose();
    }
    if (x2_unitEntriesAllMarked(target) == 0) {
        x2_unitEntryTableClear(target);
        x2_menuIconListClose();
    }
    if (target->stats->comboHits < 2) {
        x2_menuComboPanelArmTick();
    }
}

/* Buttons that open the boost menu while held, and the effect a boost starts. */
#define TGT_BOOST_HELD (PAD_R2 | PAD_R1)
#define TGT_BOOST_EFFECT_HIGH 0x140
#define TGT_BOOST_EFFECT_LOW 7
/* seVoiceStartTagged tag and id of the boost voice. */
#define TGT_BOOST_VOICE_TAG 2
#define TGT_BOOST_VOICE_ID 1

/* Boost input: while R1 or R2 is held the boost cursor shows and square, triangle or
 * circle boosts party unit 0, 1 or 2 (when calcBoostChk allows it); 1 while the boost
 * menu is open, else the cursor is hidden and 0 returned. */
int x2_battleCtrlBoostPl(void) {
    BattleUnit **units;
    unsigned short pressed;
    int slot;

    pressed = x2_dataPadRead(1);
    if (x2_dataPadRead(0) & TGT_BOOST_HELD) {
        x2_menuBoostDispOn();
        slot = 0;
        if (!(pressed & PAD_SQUARE)) {
            slot = 1;
            if (!(pressed & PAD_TRIANGLE)) {
                slot = (pressed & PAD_CIRCLE) ? 2 : -1;
            }
        }
        x2_unitTblGet(TGT_SIDE_PARTY, &units);
        if (slot != -1) {
            if (units[slot] != 0 && x2_calcBoostChk(units[slot], 1) != 0) {
                x2_calcBoost(units[slot], 1);
                x2_unitEffectStart(units[slot], TGT_BOOST_EFFECT_HIGH, TGT_BOOST_EFFECT_LOW);
                x2_seVoiceStartTagged(TGT_BOOST_VOICE_TAG, TGT_BOOST_VOICE_ID);
            }
        }
        return 1;
    }
    x2_menuBoostDispOff();
    return 0;
}

void x2_tgtSelectUnhighlight(BattleUnit *unit) {
    x2_tgtSelectState.current->flags &= ~TGT_OBJECT_HIGHLIGHT;
    x2_thinkSendEnd(unit);
}

/* StatBlock row-1 status bit that lets an automatic candidate give up its turn. */
#define TGT_STAT1_SKIP 0x400
/* Percent chance of that. */
#define TGT_SKIP_PERCENT 20

void x2_tgtSelectUnhighlight(BattleUnit *unit);

/* Automatic candidate: in mode 0 a unit with the skip status may give up its turn (20 %);
 * otherwise its think request is queued and mode 1 waits; in a later mode the candidate
 * is confirmed (highlight dropped) once no party unit is busy. */
int x2_battleCtrlThink(BattleUnit *object) {
    UnitScriptPairEvent request;

    switch (x2_tgtSelectState.mode) {
    case 0:
        if (x2_calcStatGet(object, 1, TGT_STAT1_SKIP) != 0 && x2_ov01RollPercent(TGT_SKIP_PERCENT) != 0) {
            x2_tgtSelectUnhighlight(object);
            return 1;
        }
        request.unit = object;
        request.other = 0;
        x2_unitScriptPairEventSend(1, &request);
        x2_tgtSelectState.mode = 1;
        break;
    case 1: break;
    default:
        if (x2_unitNumBusyGet(TGT_SIDE_PARTY) > 0) {
            return 0;
        }
        x2_tgtSelectState.current->flags &= ~TGT_OBJECT_HIGHLIGHT;
        return 1;
    }
    return 0;
}

void x2_tgtSelectModeEnd(void) {
    x2_tgtSelectState.mode = 2;
}

/* BattleState.selection value that leaves the menu without a command. */
#define TGT_SELECTION_BACK 0x15

/* Manual candidate: opens the target menu on the first call (the unit list of the
 * candidate's side), runs the battle menu and, once a command was chosen, queues it;
 * the think-end command also drops the highlight. 1 when a command was queued. */
int x2_battleCtrlMan(BattleUnit *object) {
    CmdListBody command;
    BattleUnit *target;
    int party;

    party = object->stats->key < TGT_PARTY_KEY_LIMIT;
    target = x2_tgtUnitGet();
    if (x2_tgtSelectState.menuMode == 0) {
        x2_curSelGrpSet(1, 0);
        x2_curEnProcInit(&target, party);
        x2_curEnProc(&target);
        x2_tgtUnitSet(target);
        x2_dataTargetShow(target, 0);
    }
    x2_manInput(object);
    if (x2_tgtSelectState.selection != 0 && x2_tgtSelectState.selection != TGT_SELECTION_BACK) {
        x2_convKey2unit(object, &command, target);
        x2_cmdListSet(object, &command);
        if (command.command == CMD_KIND_THINK_END) {
            x2_tgtSelectState.current->flags &= ~TGT_OBJECT_HIGHLIGHT;
        }
        return 1;
    }
    return 0;
}

TgtSlot x2_ov01PartyTable[4] = {
    {1, 0, 180},
    {4, 1, 180},
    {5, 2, 180},
    {0},
};

BattleState x2_tgtSelectState;
