#include "common.h"
#include "main/quest_flag_set.h"
#include "shared.h"

/* Table lengths: quest flags 0..35 and citizen flags 0..49. */
#define QUEST_FLAG_COUNT 0x24U
#define CITIZEN_FLAG_COUNT 0x32U

/*
 * Core of the quest-flag setter (script native setQuestFlag):
 * stores value in the 36-entry byte table questFlags; values 2 and 3 also get
 * bit 0x10, which questFlagGet masks off again.
 */
extern u8 x2_questFlags[];

void x2_questFlagSet(u32 index, int value) {
    if (index < QUEST_FLAG_COUNT) {
        x2_questFlags[index] = (u8)value;
        if (((value + 0xFE) & 0xFF) < 2U) {
            x2_questFlags[index] = (u8)(value | 0x10);
        }
    }
}

extern u8 x2_citizenFlags[];

/* Core of the citizen-flag setter (script native setCitizenFlag): 50-entry byte table. */
void x2_citizenFlagSet(u32 index, int value) {
    if (index < CITIZEN_FLAG_COUNT) {
        x2_citizenFlags[index] = (u8)value;
    }
}

/* Core of the quest-flag getter (script native getQuestFlag): 0 for an index outside the 36-entry table. */
int x2_questFlagGet(u32 index) {
    if (!(index < QUEST_FLAG_COUNT)) {
        return 0;
    }
    return x2_questFlags[index] & 0xEF;
}
