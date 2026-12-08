/*
 * Where the units stand while a command plays (the near and far placement layouts), and the choice of the battle camera
 * and text event that the command starts.
 */
#include "common.h"
#include "main/battleCamShot.h"
#include "main/battle_shared.h"
#include "ov02/combat_session_place.h"
#include "ov02/calc_hit.h"
#include "ov02/unit_tbl.h"
#include "ov02/robo.h"
#include "ov02/unit_cmd.h"

/* Places the units of the session's command (by the handler select nibble, or the far or near layout unless command
 * flag 1 is set), then starts the command's text event. */
void x3_combatSessionPlaceAndStart(CombatSession *session) {
    CombatCommand *command = session->attackers[0].command;
    s32 handlerSelect = (s8)command->unk_1E & 0xF0;
    s32 handled;

    if (!(command->flags & 1 & 0xFF)) {
        handled = 0;
        if (handlerSelect != 0) {
            x3_combatSessionPlaceUnits(session, handlerSelect);
            handled = 1;
        }
        if (handled == 0) {
            if (command->flags & 0x20) {
                x3_combatSessionPlaceFar(session);
            } else {
                x3_combatSessionPlaceNear(session);
            }
        }
    }
    x3_combatSessionStartEvent(session);
}

/* Places the attacker and the targets of the session for the variant layout 0x10, 0x20 or 0x30. */
void x3_combatSessionPlaceUnits(CombatSession *actor, s32 placeLayout) {
    BattleUnit *defenderUnit;
    s32 placeOffsets[2];
    float facing;
    s32 totalPercent;

    switch (placeLayout) {
    case 0x10:
        x3_unitSetPositionPercent(actor->attackers[0].unit, 0, 0);
        facing = actor->attackers[0].facing;
        defenderUnit = actor->targets[0].unit;
        x3_unitSetPositionPercent(defenderUnit, 0, 0);
        if (actor->attackers[0].unit->targetingFlags & 0x80) {
            facing += PI_F;
        }
        x3_unitSetFacing(defenderUnit, facing);
        break;
    case 0x20:
        x3_unitSetPositionPercent(actor->attackers[0].unit, 0, 0);
        defenderUnit = actor->targets[0].unit;
        x3_unitSetPositionPercent(defenderUnit, 0, defenderUnit->stats->percent);
        break;
    case 0x30:
        x3_unitSetPositionPercent(actor->attackers[0].unit, 0, 200);
        totalPercent = actor->targets[0].unit->stats->percent + actor->targets[1].unit->stats->percent + 200;
        placeOffsets[0] = -(totalPercent / 2);
        placeOffsets[1] = totalPercent - totalPercent / 2;
        defenderUnit = actor->targets[0].unit;
        x3_unitSetPositionPercent(defenderUnit, placeOffsets[0], -defenderUnit->stats->percent);
        defenderUnit = actor->targets[1].unit;
        x3_unitSetPositionPercent(defenderUnit, placeOffsets[1], -defenderUnit->stats->percent);
        break;
    }
}

/* Places the attacker, and the target unless command flag 8 is set, 200 units out; a unit whose lookup key is at or
 * above BATTLE_UNIT_COUNT gets the negative of its percent instead. The sign flips with the attacker's targeting flag
 * 0x80. */
void x3_combatSessionPlaceNear(CombatSession *actor) {
    s32 placeOffset = 0xC8;
    BattleUnit *placedUnit;

    placedUnit = actor->attackers[0].unit;
    if (placedUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
        placeOffset = -placedUnit->stats->percent;
    }
    x3_unitSetPositionPercent(actor->attackers[0].unit, 0,
                           (actor->attackers[0].unit->targetingFlags & 0x80) ? -placeOffset : placeOffset);
    placeOffset = 0xC8;
    placedUnit = actor->targets[0].unit;
    if (!(actor->attackers[0].command->flags & 8)) {
        if (placedUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
            placeOffset = -placedUnit->stats->percent;
        }
        x3_unitSetPositionPercent(placedUnit, 0,
                               (actor->attackers[0].unit->targetingFlags & 0x80) ? -placeOffset : placeOffset);
    }
}

/* The far layout of combatSessionPlaceNear: 300 units out, and the negative of the percent plus 300 for the units at or
 * above BATTLE_UNIT_COUNT. */
void x3_combatSessionPlaceFar(CombatSession *actor) {
    BattleUnit *placedUnit;
    s32 amount;

    amount = 0x12C;
    placedUnit = actor->attackers[0].unit;
    if (placedUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
        amount = -0x12C - placedUnit->stats->percent;
    }
    x3_unitSetPositionPercent(placedUnit, 0, amount);

    amount = 0x12C;
    placedUnit = actor->targets[0].unit;
    if (!(actor->attackers[0].command->flags & 8)) {
        if (placedUnit->stats->lookupKey >= BATTLE_UNIT_COUNT) {
            amount = -0x12C - placedUnit->stats->percent;
        }
        x3_unitSetPositionPercent(placedUnit, 0, amount);
    }
}

void x3_camShotEnd(void);

/* Ends the current battle text scene (camShotEnd); nothing is committed or pending. */
void x3_battleTextSceneEnd(void) {
    x3_camShotEnd();
}

/* Starts the text event of the session's command. The kind 2 and 3 commands pick the band or index entry by action kind
 * and command flags; the other kinds pick by the attacker's targeting flags and command flags. */
void x3_combatSessionStartEvent(CombatSession *session) {
    CombatCommand *command;
    BattleUnit *attacker;
    s32 defenderSlot;
    s32 attackerSlot;
    s32 commandId;

    command = session->attackers[0].command;
    attacker = session->attackers[0].unit;
    defenderSlot = session->targets[0].unit->stats->tblSlot;
    attackerSlot = attacker->stats->tblSlot;
    commandId = session->attackers[0].commandId;
    if (command->moveFlags & 0x400) {
        if (command->kind == 2 && (unsigned int)(commandId - 0x41) < 4) {
            x3_battleCameraSetupSpecialMove();
        }
        return;
    }
    switch (command->kind) {
    case 2:
        if (command->actionKind == 1) {
            if (command->flags & 8) {
                x3_camShotSubmitTierAWithFallback(defenderSlot);
            } else {
                x3_camShotSubmitTierA(defenderSlot);
            }
            break;
        }
        if (command->actionKind == 6) {
            if (command->flags & 8) {
                x3_camShotSubmitIndexOrRandomEntry(attackerSlot, defenderSlot);
            } else {
                x3_camShotSubmitIndexEntry(attackerSlot, defenderSlot);
            }
            break;
        }
        /* fall through */
    case 3:
        if (command->flags & 8) {
            x3_camShotSubmitTierBWithFallback(defenderSlot);
        } else {
            x3_camShotSubmitTierB(defenderSlot);
        }
        break;
    default:
        if (attacker->targetingFlags & 0x80) {
            x3_camShotSubmitScoredEntry(attackerSlot, defenderSlot);
        } else if (command->flags & 8) {
            x3_camShotSubmitIndexOrRandomEntry(attackerSlot, defenderSlot);
        } else if (command->flags & 4) {
            x3_camShotSubmitTierB(defenderSlot);
        } else if (command->flags & 0x20) {
            x3_camShotSubmitIndexEntry(attackerSlot, defenderSlot);
        } else {
            x3_camShotSubmitSlotPairByLevel(attackerSlot, defenderSlot);
        }
        break;
    }
}
