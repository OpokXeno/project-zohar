/* Stand-ins for the functions and data of other files that the ether, technique and skill
 * pages of the main menu (menu_ether.c, ether_tree.c, menu_tec.c, menu_skill.c) use and that
 * have no definition yet. Each is weak, as in x1_pending.c: the real definition replaces it at
 * link time when its file joins the build. A stand-in whose original is a few lines computes
 * what the original computes, so the pages behave as they will with the real file. */
#include "x1_port.h"
#include "x1_run_report.h"

#include "main/chara_record.h"

#include <string.h>

#define X1_PENDING __attribute__((weak))

UnitOrgRecord *x1_dataUnitOrgGet(int id);

/* ---- Menu helpers (main/menu_1.c) ---- */

/* The main characters are the ids 1 (chaos) to 7 (Jr.). */
X1_PENDING int x1_MenuMainCharCheck(int charId) {
    X1_PENDING_CALLED();
    return (unsigned int)(charId - 1) < 7U;
}

/* The slot (1 to 3) of the unit record that holds skillId, 0 when none does. */
X1_PENDING int x1_MenuSkillEquipCheck(int charId, int skillId) {
    UnitOrgRecord *unit = X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)((short)charId);
    int slot;

    X1_PENDING_CALLED();
    for (slot = 0; slot < UNIT_ORG_SKILL_SLOTS; slot++) {
        if (unit->skillId[slot] == (short)skillId)
            return slot + 1;
    }
    return 0;
}

/* Sets skillId in the given slot, or in the first empty slot when slot is negative. */
X1_PENDING void x1_MenuSkillEquip(int charId, int skillId, int slot) {
    UnitOrgRecord *unit = X1_OVERLAY_CALL(1, x1_dataUnitOrgGet)((short)charId);
    int index;

    X1_PENDING_CALLED();
    if (slot >= 0) {
        unit->skillId[slot] = (short)skillId;
        return;
    }
    for (index = 0; index < UNIT_ORG_SKILL_SLOTS; index++) {
        if (unit->skillId[index] == 0) {
            unit->skillId[index] = (short)skillId;
            break;
        }
    }
}

/*
 * The decimal text of number. digitsBeforeUnits is the number of digit places before the
 * units digit (negative for the natural width, at most ten), leadingZeroes == 1 pads with
 * zero digits. The text lives in one static buffer, as in the original.
 */
X1_PENDING char *x1_MenuNumberTextGet(long long number, int digitsBeforeUnits, int leadingZeroes) {
    static const char *const digits[10] = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
    static char text[0x18];
    long long divisor;
    long long remaining;
    int digitCount;
    int places;
    int started;

    X1_PENDING_CALLED();
    text[0] = 0;
    if (digitsBeforeUnits < 0) {
        divisor = 10;
        digitCount = 1;
        while (number / divisor != 0) {
            divisor *= 10;
            digitCount++;
        }
        digitsBeforeUnits = digitCount;
    }
    places = digitsBeforeUnits < 11 ? digitsBeforeUnits : 10;
    started = leadingZeroes == 1;
    remaining = number;
    while (places > 0) {
        int exponent;

        divisor = 10;
        for (exponent = 1; exponent < places; exponent++)
            divisor *= 10;
        if (started || remaining / divisor != 0) {
            started = 1;
            strcat(text, digits[(int)(remaining / divisor)]);
        }
        places--;
        remaining %= divisor;
    }
    strcat(text, digits[(int)(remaining % 10)]);
    return text;
}

/* ---- Menu texts (main/menu_system.c) ---- */

X1_PENDING const char x1_MenuSkillSetSuffixText[8] = "/Set";
X1_PENDING const char x1_MenuSkillTitleText[8] = "Skills";
