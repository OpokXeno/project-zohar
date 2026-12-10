#include "common.h"
#include "main/pad.h"
#include "main/sound_driver.h"
#include "main/game_camera.h"
#include "main/pt_member.h"
#include "main/txd_table_entry.h"
#include "x2_text.h"
#include "main/msg_state.h"
#include "main/game_data.h"

#include "shared.h"
#include "main/menu_scene.h"
#include "main/xgl_flags.h"
#include "main/tya_display_setting.h"
#include "ov01/calc.h"
#include "main/xgl_cd.h"
#include "main/msg_balance.h"
#include "main/save_party_init.h"
#include "main/menu_selection.h"

/* Member ids from 11 on are back members: they take the back slots 7-9. */
#define BACK_MEMBER_ID 11
/* memberClothIdTable layout (ptGetClothId): the late-story cloth ids of members 1-7 (indexed by member - 1), then
 * the early ones (the same index + MEMBER_CLOTH_EARLY_SHIFT), then the mid-story id of member 1 followed by the ids of
 * the back members 11-13 (indexed by id + MEMBER_CLOTH_BACK_SHIFT). */
#define MEMBER_CLOTH_EARLY_SHIFT 7
#define MEMBER_CLOTH_MID_FIRST 14
#define MEMBER_CLOTH_BACK_SHIFT 4

/* The member the menu shows: front slot menuSlot, or in split mode back
 * slot 7 + menuSlot for 0-2 and roster entry menuSlot - 3 after them. */
PartyMember *x2_ptGetMenuMember(void) {
    PartyMember *member;

    if (x2_ptState.splitMode == 1) {
        if (x2_ptState.menuSlot < 3) {
            member = x2_ptState.slots[x2_ptState.menuSlot + PARTY_FRONT_SLOTS];
        } else {
            member = x2_ptState.roster[x2_ptState.menuSlot - 3];
        }
    } else {
        member = x2_ptState.slots[x2_ptState.menuSlot];
    }
    return member;
}

/* The battle state record of the member the menu shows. */
StatBlock *x2_ptGetMenuMemberState(void) {
    return x2_calcTotalParaMenu(x2_ptGetMenuMember()->id);
}

extern int x2_uwamonoCurrentIndex;

/* The index of the slot holding member id, or -1. */
int x2_ptFindSlot(int id) {
    PartyMember *record;
    int found;
    int i;

    found = -1;
    for (i = 0; i < PARTY_SLOTS; i++) {
        record = x2_ptState.slots[i];
        if (record != 0 && record->id == id) {
            found = i;
            break;
        }
    }
    return found;
}

PartyMember *x2_ptFindRecord(int id) {
    PartyMember *record;
    PartyMember *found;
    int misses;
    PartyMember **slot;
    PartyState *party;

    found = 0;
    misses = 0;
    party = &x2_ptState;
    slot = party->slots;
    for (;;) {
        record = *slot;
        slot++;
        if (record != 0 && record->id == id) {
            found = record;
            break;
        }
        misses++;
        if (misses >= 10) {
            break;
        }
    }
    return found;
}

/* Swaps slots a and b (both 0-9 and occupied). frontIndex follows its member
 * when both are below 3, backIndex when both are 7 or 8; two back slots also
 * swap roster entries a - 7 / b - 7 and a - 4 / b - 4. */
void x2_ptSwapSlots(int a, int b) {
    PartyMember *member;

    if (a >= PARTY_SLOTS) {
        return;
    }
    if (b >= PARTY_SLOTS) {
        return;
    }
    if (a < 0) {
        return;
    }
    if (b < 0) {
        return;
    }
    if (x2_ptState.slots[a] == 0) {
        return;
    }
    if (x2_ptState.slots[b] == 0) {
        return;
    }
    if (a < 3 && b < 3) {
        if (x2_ptState.frontIndex == a) {
            x2_ptState.frontIndex = b;
        } else if (x2_ptState.frontIndex == b) {
            x2_ptState.frontIndex = a;
        }
    }
    member = x2_ptState.slots[a];
    x2_ptState.slots[a] = x2_ptState.slots[b];
    x2_ptState.slots[b] = member;
    if (a >= PARTY_FRONT_SLOTS && b >= PARTY_FRONT_SLOTS) {
        if (a < 9 && b < 9) {
            if (x2_ptState.backIndex + PARTY_FRONT_SLOTS == a) {
                x2_ptState.backIndex = b - PARTY_FRONT_SLOTS;
            } else if (x2_ptState.backIndex + PARTY_FRONT_SLOTS == b) {
                x2_ptState.backIndex = a - PARTY_FRONT_SLOTS;
            }
        }
        x2_ptSwapRosterEntries(a - 7, b - 7);
        x2_ptSwapRosterEntries(a - 4, b - 4);
    }
}

/* Swaps the second roster's slots a and b (bounds-checked). */
void x2_ptSwapRosterEntries(int a, int b) {
    PartyMember *member;

    if (a < PARTY_SLOTS) {
        if (b < PARTY_SLOTS) {
            if (a >= 0) {
                if (b >= 0) {
                    member = x2_ptState.roster[a];
                    x2_ptState.roster[a] = x2_ptState.roster[b];
                    x2_ptState.roster[b] = member;
                }
            }
        }
    }
}

extern PartyMember ptMemberRecords[];
/* ptAddMember and ptRefresh address ptProgressRecord by its symbol, as the original does; the save
 * functions go through ptState.progress. */

/* Puts member id (unless a slot already holds it) into the first free slot
 * of its group: ids 11 and up go to the back slots 7-9, the others to the
 * front slots 0-6. Its bit in ptProgressRecord.memberMask is set and the counts kept up. */
void x2_ptAddMember(int id) {
    PartyMember *record;
    int split;
    int slot;
    int i;

    if (x2_ptFindRecord(id) != 0) {
        return;
    }
    record = 0;
    for (i = 0; i < PARTY_SLOTS; i++) {
        if (ptMemberRecords[i].id == id) {
            record = &ptMemberRecords[i];
            break;
        }
    }
    split = x2_ptState.splitMode;
    if (split == 1) {
        x2_ptLeaveSplit();
    }
    if (record != 0) {
        slot = -1;
        if (id >= BACK_MEMBER_ID) {
            for (i = PARTY_FRONT_SLOTS; i < PARTY_SLOTS; i++) {
                if (x2_ptState.slots[i] == 0) {
                    x2_ptState.counts[2]++;
                    x2_ptProgressRecord.memberMask |= 1 << (id - 4);
                    slot = i;
                    break;
                }
            }
        } else {
            for (i = 0; i < PARTY_FRONT_SLOTS; i++) {
                if (x2_ptState.slots[i] == 0) {
                    x2_ptState.counts[1]++;
                    x2_ptProgressRecord.memberMask |= 1 << (id - 1);
                    slot = i;
                    break;
                }
            }
        }
        if (slot != -1) {
            x2_ptState.slots[slot] = record;
            x2_ptState.counts[0]++;
        }
        x2_ptRefresh();
    }
    if (split == 1) {
        x2_ptEnterSplit();
    }
}

/* Removes member id from its slot, closing the gap within its group (front
 * slots 0-6 or back slots 7-9) and keeping frontIndex/backIndex on the same
 * members. Split mode is left for the move and restored afterwards. */
void x2_ptRemoveMember(int id) {
    int split;
    int i;
    int k;

    if (x2_ptFindRecord(id) == 0) {
        return;
    }
    split = x2_ptState.splitMode;
    if (split == 1) {
        x2_ptLeaveSplit();
    }
    for (i = 0; i < PARTY_SLOTS; i++) {
        if (x2_ptState.slots[i] != 0 && x2_ptState.slots[i]->id == id) {
            /* The original compares the slot index unsigned (sltiu). */
            if ((unsigned int)i < PARTY_FRONT_SLOTS) {
                if (x2_ptState.frontIndex == i) {
                    x2_ptState.frontIndex = 0;
                }
                for (k = i; k < 6; k++) {
                    x2_ptState.slots[k] = x2_ptState.slots[k + 1];
                    if (x2_ptState.frontIndex == k + 1) {
                        x2_ptState.frontIndex = k;
                    }
                }
            } else {
                if (x2_ptState.backIndex + PARTY_FRONT_SLOTS == i) {
                    x2_ptState.backIndex = 0;
                }
                for (k = i; k < 9; k++) {
                    x2_ptState.slots[k] = x2_ptState.slots[k + 1];
                    /* backIndex counts from slot 7: slot k + 1 is backIndex k - 6. */
                    if (x2_ptState.backIndex == k - 6) {
                        x2_ptState.backIndex = k - 7;
                    }
                }
            }
            x2_ptState.slots[k] = 0;
            x2_ptState.counts[0]--;
            if (id >= BACK_MEMBER_ID) {
                x2_ptState.counts[2]--;
            } else {
                x2_ptState.counts[1]--;
            }
            x2_ptRefresh();
            break;
        }
    }
    if (split == 1) {
        x2_ptEnterSplit();
    }
}

void x2_ptResetSlots(void) {
    int i;

    for (i = 9; i >= 0; i--) {
        x2_ptState.slots[i] = 0;
    }
    x2_ptState.counts[2] = 0;
    x2_ptState.counts[1] = 0;
    x2_ptState.counts[0] = 0;
    x2_ptState.frontIndex = 0;
    x2_ptState.backIndex = 0;
    x2_ptRefresh();
}

void x2_ptSetCurrentSlot(int slot) {
    if (x2_ptState.slots[slot] == 0) {
        return;
    }
    if (slot >= PARTY_FRONT_SLOTS) {
        x2_ptState.backIndex = slot - PARTY_FRONT_SLOTS;
        return;
    }
    x2_ptState.frontIndex = slot;
}

void x2_ptSelectMember(int id) {
    int slot;

    slot = x2_ptFindSlot(id);
    if (slot != -1) {
        x2_ptSetCurrentSlot(slot);
    }
}

int x2_ptGetCurrentSlot(void) {
    if (x2_ptState.splitMode == 1) {
        return x2_ptState.backIndex + PARTY_FRONT_SLOTS;
    }
    return x2_ptState.frontIndex;
}

int x2_ptGetCurrentId(void) {
    if (x2_ptState.splitMode == 1) {
        return x2_ptState.slots[x2_ptState.backIndex + PARTY_FRONT_SLOTS]->id;
    }
    return x2_ptState.slots[x2_ptState.frontIndex]->id;
}

/* Index 0-6 of the front slot holding the member that roster entry secondIndex
 * names, or -1 when no front slot holds it. */
int x2_ptFindFrontSlot(int secondIndex) {
    PartyMember **frontSlot;
    PartyMember *secondRecord;
    int frontIndex;
    int found;

    found = -1;
    secondRecord = x2_ptState.roster[secondIndex];
    frontSlot = x2_ptState.slots;
    frontIndex = 0;
    for (;;) {
        if (secondRecord == 0) {
            frontIndex++;
        } else if (*frontSlot == secondRecord) {
            found = frontIndex;
            break;
        } else {
            frontIndex++;
        }
        frontSlot++;
        if (frontIndex >= PARTY_FRONT_SLOTS) {
            break;
        }
    }
    return found;
}

/* Index of the second roster slot holding id, or -1 when none does. */
int x2_ptFindRosterEntry(int id) {
    PartyMember *record;
    int found;
    int i;

    found = -1;
    for (i = 0; i < PARTY_SLOTS; i++) {
        record = x2_ptState.roster[i];
        if (record != 0 && record->id == id) {
            found = i;
            break;
        }
    }
    return found;
}

#define STORY_PROGRESS_FLAG 0x191

extern int x2_memberClothProgressTable[];
extern int x2_memberClothIdTable[18];

/* The model (cloth) id of member id: ptApplyCurrentModel passes it to
 * uwamonoChangePlayerModel, ptLoadPartyModels to resPlayerSlotsLoadModels, and
 * ptRefresh keeps it in ptStatusBlock's clothIds. Ids 11 and up (back members) read
 * the last three entries of memberClothIdTable; the others compare the story-progress flag with a per-member
 * threshold, member 1 with an extra threshold/table pair. */
int x2_ptGetClothId(int id) {
    int progress;

    if (id >= BACK_MEMBER_ID) {
        return x2_memberClothIdTable[id + MEMBER_CLOTH_BACK_SHIFT];
    }
    progress = x2_xglFlagsGet8(STORY_PROGRESS_FLAG);
    id--;
    if (id != 0) {
        if (progress >= x2_memberClothProgressTable[id]) {
            return x2_memberClothIdTable[id];
        }
        return x2_memberClothIdTable[id + MEMBER_CLOTH_EARLY_SHIFT];
    }
    if (progress >= x2_memberClothProgressTable[7]) {
        if (progress >= x2_memberClothProgressTable[0]) {
            return x2_memberClothIdTable[0];
        }
        return x2_memberClothIdTable[MEMBER_CLOTH_MID_FIRST];
    }
    return x2_memberClothIdTable[MEMBER_CLOTH_EARLY_SHIFT];
}

void x2_ptRefreshCurrent(void) {
    int flag;

    flag = 0;
    if (x2_uwamonoCurrentIndex != -1) {
        if (!(x2_uwamonoRecords[x2_uwamonoCurrentIndex].form < 5.0f)) {
            flag = 1;
        }
        flag = flag == x2_ptState.splitMode;
    }
    if (flag != 0) {
        x2_uwamonoLoadCurrent();
    }
    x2_ptApplyCurrentModel();
    if (flag != 0) {
        x2_uwamonoStoreCurrent();
    }
}

/* Passes the current member's ptGetClothId value to uwamonoChangePlayerModel;
 * in split mode (the back member) with bit 31 set. */
void x2_ptApplyCurrentModel(void) {
    PartyMember *record;
    int request;

    if (x2_ptState.splitMode == 1) {
        record = x2_ptState.slots[x2_ptState.backIndex + PARTY_FRONT_SLOTS];
        if (record != 0) {
            request = x2_ptGetClothId(record->id);
            x2_uwamonoChangePlayerModel(request | 0x80000000);
        }
        return;
    }
    record = x2_ptState.slots[x2_ptState.frontIndex];
    if (record != 0) {
        request = x2_ptGetClothId(record->id);
        x2_uwamonoChangePlayerModel(request);
        return;
    }
}

void x2_ptPlaceMember(int id) {
    int slot;

    /* ids 11 and up go to the back slot 7 in split mode; the others to front slot 0. */
    x2_ptAddMember(id);
    if (id >= BACK_MEMBER_ID) {
        x2_ptEnterSplit();
        slot = x2_ptFindSlot(id);
        x2_ptSwapSlots(PARTY_FRONT_SLOTS, slot);
        x2_ptSetCurrentSlot(PARTY_FRONT_SLOTS);
    } else {
        x2_ptLeaveSplit();
        slot = x2_ptFindSlot(id);
        x2_ptSwapSlots(0, slot);
        x2_ptSetCurrentSlot(0);
    }
    x2_ptLoadPartyModels();
    x2_ptRefreshCurrent();
}

/* Copies each front member (slots 0-6) that the roster does not hold yet
 * into the next free roster entry 3-5 whose back slot (entry + 4) is filled;
 * returns when no such entry is left. */
void x2_ptFillCopilots(void) {
    int i;
    int entry;

    entry = 3;
    for (i = 0; i < PARTY_FRONT_SLOTS; i++) {
        if (x2_ptState.slots[i] != 0 && x2_ptFindRosterEntry(x2_ptState.slots[i]->id) == -1) {
            while (entry < 6) {
                if (x2_ptState.roster[entry] != 0 || x2_ptState.slots[entry + 4] == 0) {
                    entry++;
                    continue;
                }
                break;
            }
            if (entry < 6) {
                x2_ptState.roster[entry] = x2_ptState.slots[i];
            } else {
                return;
            }
        }
    }
}

/* Copies every front member that the roster does not hold yet into the free
 * roster entries 6-9. */
void x2_ptFillReserve(void) {
    int i;
    int entry;

    entry = 6;
    for (i = 0; i < PARTY_FRONT_SLOTS; i++) {
        if (x2_ptState.slots[i] != 0 && x2_ptFindRosterEntry(x2_ptState.slots[i]->id) == -1) {
            for (;;) {
                if (entry < 10 && x2_ptState.roster[entry] != 0) {
                    entry++;
                } else {
                    break;
                }
            }
            if (entry >= 10) {
                break;
            }
            x2_ptState.roster[entry] = x2_ptState.slots[i];
        }
    }
}

/* {2, 6, 7}: the front member id paired with each of the back ids 11-13
 * (three bytes of save_party_init.c's .sdata). */
extern unsigned char x2_backMemberCounterpartIdTable[3];

/* Enters split mode when the party has back members. Roster entries 0-2 take
 * the backMemberCounterpartIdTable counterpart of the member in back slots 7-9. Entries 3-9
 * drop a member that left the party or that entries 0-2 now hold; entries
 * 3-5 are also dropped when their back slot (entry + 4) is empty. Then
 * ptFillCopilots and ptFillReserve fill the free entries. */
void x2_ptEnterSplit(void) {
    int i;
    int id;
    PartyMember *member;

    if (x2_ptState.splitMode == 1) {
        return;
    }
    if (x2_ptState.counts[2] != 0) {
        for (i = 0; i < 3; i++) {
            member = x2_ptState.slots[i + PARTY_FRONT_SLOTS];
            if (member != 0) {
                id = member->id;
                x2_ptState.roster[i] = x2_ptFindRecord(x2_backMemberCounterpartIdTable[id - BACK_MEMBER_ID]);
            } else {
                x2_ptState.roster[i] = 0;
            }
        }
        for (i = 3; i < 6; i++) {
            if (x2_ptState.roster[i] != 0) {
                if (x2_ptFindRecord(x2_ptState.roster[i]->id) == 0) {
                    x2_ptState.roster[i] = 0;
                } else if (x2_ptFindRosterEntry(x2_ptState.roster[i]->id) < 3) {
                    x2_ptState.roster[i] = 0;
                } else if (x2_ptState.slots[i + 4] == 0) {
                    x2_ptState.roster[i] = 0;
                }
            }
        }
        for (i = 6; i < 10; i++) {
            if (x2_ptState.roster[i] != 0) {
                if (x2_ptFindRecord(x2_ptState.roster[i]->id) == 0) {
                    x2_ptState.roster[i] = 0;
                } else if (x2_ptFindRosterEntry(x2_ptState.roster[i]->id) < 3) {
                    x2_ptState.roster[i] = 0;
                }
            }
        }
        x2_ptFillCopilots();
        x2_ptFillReserve();
        x2_ptState.splitMode = 1;
        x2_ptRefresh();
    }
}

void x2_ptLeaveSplit(void) {
    if (x2_ptState.splitMode == 0) {
        return;
    }
    if (x2_ptState.counts[1] != 0) {
        x2_ptState.splitMode = 0;
        x2_ptRefresh();
    }
}

void x2_ptResetSplitReserve(void) {
    int i;
    PartyState *party;
    PartyMember **slots;

    /* Roster entries 3-5. */
    party = &x2_ptState;
    slots = &party->roster[3];
    for (i = 0; i < 3; i++) {
        *slots = 0;
        slots++;
    }
    x2_ptFillReserve();
}

/* The id in roster entry slot - PARTY_FRONT_SLOTS (0-2) for a back member, else 0. */
int x2_ptGetMainPilotId(int id) {
    int slot;
    PartyMember *member;

    if (id < BACK_MEMBER_ID) {
        return 0;
    }
    slot = x2_ptFindSlot(id);
    if (slot < PARTY_FRONT_SLOTS) {
        return 0;
    }
    member = x2_ptState.roster[slot - PARTY_FRONT_SLOTS];
    if (member != 0) {
        return member->id;
    }
    return 0;
}

/* The id in roster entry slot - 4 (3-5) for a back member, else 0: the
 * member that menu_draw.c's special-attack list treats as its copilot. */
int x2_ptGetCopilotId(int id) {
    int slot;
    PartyMember *member;

    if (id < BACK_MEMBER_ID) {
        return 0;
    }
    slot = x2_ptFindSlot(id);
    if (slot < PARTY_FRONT_SLOTS) {
        return 0;
    }
    member = x2_ptState.roster[slot - 4];
    if (member != 0) {
        return member->id;
    }
    return 0;
}

/* 1 when every occupied back slot 7-9 has its roster entry 3-5 filled. */
int x2_ptAllCopilotsAssigned(void) {
    int result;
    int i;

    result = 1;
    for (i = 0; i < 3; i++) {
        if (x2_ptState.slots[i + PARTY_FRONT_SLOTS] == 0) {
            continue;
        }
        if (x2_ptState.roster[i + 3] != 0) {
            continue;
        }
        result = 0;
        break;
    }
    return result;
}

int x2_ptGroupCount(void) {
    int count;

    if (x2_ptState.splitMode == 1) {
        count = x2_ptState.counts[2];
        if (count >= 2) {
            count = 2;
        }
    } else {
        count = x2_ptState.counts[1];
        if (count >= 3) {
            count = 3;
        }
    }
    return count;
}

static PartyStatusBlock ptStatusBlock;

void x2_ptResetStatusBlock(void) {
    int *clothIds;
    int i;

    memset(&ptStatusBlock, 0, sizeof(ptStatusBlock));
    clothIds = ptStatusBlock.clothIds;
    for (i = 0; i < 7; i++) {
        clothIds[i] = x2_memberClothIdTable[i];
    }
}

extern PartyMemberStatus ptMemberStatuses[10];

/* Rebuilds ptStatusBlock from the party and pairs the members for the
 * current split mode. */
void x2_ptRefresh(void) {
    PartyStatusBlock *block;
    PartyMember *leader;
    int progress;
    int i;

    block = &ptStatusBlock;
    if (x2_ptState.splitMode == 1) {
        leader = x2_ptState.slots[x2_ptState.backIndex + PARTY_FRONT_SLOTS];
        if (leader != 0) {
            block->leaderId = leader->id;
        } else {
            block->leaderId = 0;
        }
        block->memberIds[2] = 0;
        for (i = 0; i < 2; i++) {
            if (x2_ptState.slots[i + PARTY_FRONT_SLOTS] != 0) {
                block->memberIds[i] = x2_ptState.slots[i + PARTY_FRONT_SLOTS]->id;
            } else {
                block->memberIds[i] = 0;
            }
        }
        block->presentMask = 0;
        for (i = 0; i < 3; i++) {
            if (x2_ptState.slots[i + PARTY_FRONT_SLOTS] != 0) {
                block->presentMask |= 1 << (x2_ptState.slots[i + PARTY_FRONT_SLOTS]->id - 4);
            }
        }
        for (i = 0; i < 3; i++) {
            if (x2_ptState.slots[i + PARTY_FRONT_SLOTS] != 0) {
                if (x2_ptState.roster[i] != 0) {
                    x2_battleSlotLinkedSlotSet(x2_ptState.slots[i + PARTY_FRONT_SLOTS]->id, 0, x2_ptState.roster[i]->id);
                } else {
                    x2_battleSlotLinkedSlotSet(x2_ptState.slots[i + PARTY_FRONT_SLOTS]->id, 0, 0);
                }
                if (x2_ptState.roster[i + 3] != 0) {
                    x2_battleSlotLinkedSlotSet(x2_ptState.slots[i + PARTY_FRONT_SLOTS]->id, 1, x2_ptState.roster[i + 3]->id);
                } else {
                    x2_battleSlotLinkedSlotSet(x2_ptState.slots[i + PARTY_FRONT_SLOTS]->id, 1, 0);
                }
            }
        }
    } else {
        leader = x2_ptState.slots[x2_ptState.frontIndex];
        if (leader != 0) {
            block->leaderId = leader->id;
        } else {
            block->leaderId = 0;
        }
        for (i = 0; i < 3; i++) {
            if (x2_ptState.slots[i] != 0) {
                block->memberIds[i] = x2_ptState.slots[i]->id;
            } else {
                block->memberIds[i] = 0;
            }
        }
        block->presentMask = 0;
        for (i = 0; i < PARTY_FRONT_SLOTS; i++) {
            if (x2_ptState.slots[i] != 0) {
                block->presentMask |= 1 << (x2_ptState.slots[i]->id - 1);
            }
        }
    }
    block->memberMask = x2_ptProgressRecord.memberMask;
    for (i = 0; i < 7; i++) {
        block->clothIds[i] = x2_ptGetClothId(i + 1);
    }
    progress = x2_xglFlagsGet8(STORY_PROGRESS_FLAG);
    for (i = 9; i >= 0; i--) {
        ptMemberStatuses[i].memberIndex = i;
    }
    /* From story progress 0x2B entries 2 and 5 take the indices 11 and 12,
     * from 0x57 entry 1 the index 10, after the others. */
    i = 10;
    if (progress >= 0x57) {
        ptMemberStatuses[1].memberIndex = i;
    }
    if (progress >= 0x2B) {
        ptMemberStatuses[2].memberIndex = 11;
        ptMemberStatuses[5].memberIndex = 12;
    }
    if (x2_xglFlagsGet8(0x1EE) > 0) {
        /* The original leaves through dataSkillLearnSet in cases 1 and 2 (a jump)
         * and calls it in case 3. */
        switch (x2_xglFlagsGet2(0x1D6)) {
        case 1: x2_dataSkillLearnSet(3, 0x37); return;
        case 2: x2_dataSkillLearnSet(3, 0x38); return;
        case 3: x2_dataSkillLearnSet(3, 0x39); break;
        }
    }
}

/* One row of the table ptFlagCombinationIndex searches: the four two-bit flag values
 * it is chosen for; a row whose first value is 0 ends the table. */
typedef struct FlagCombination {
    unsigned char values[4];
} FlagCombination;

extern FlagCombination x2_flagCombinationTable[];

/* 1-based index of the last row of flagCombinationTable that matches the flags
 * 0x1DE, 0x1E1, 0x1D6 and 0x1DB, or 0 when none does. */
int x2_ptFlagCombinationIndex(void) {
    int flags[4];
    int found;
    int i;

    found = 0;
    flags[0] = x2_xglFlagsGet2(0x1DE);
    flags[1] = x2_xglFlagsGet2(0x1E1);
    flags[2] = x2_xglFlagsGet2(0x1D6);
    flags[3] = x2_xglFlagsGet2(0x1DB);
    for (i = 0; x2_flagCombinationTable[i].values[0] != 0; i++) {
        if (x2_flagCombinationTable[i].values[0] == flags[0] && x2_flagCombinationTable[i].values[1] == flags[1] &&
            x2_flagCombinationTable[i].values[2] == flags[2] && x2_flagCombinationTable[i].values[3] == flags[3]) {
            found = i + 1;
        }
    }
    return found;
}

/* Loads the models of the three party members on screen: back slots 7-9 in
 * split mode, front slots 0-2 otherwise. */
void x2_ptLoadPartyModels(void) {
    int modelId0;
    int modelId1;
    int modelId2;

    modelId0 = 0;
    modelId1 = 0;
    modelId2 = 0;
    x2_ptRefresh();
    if (x2_ptState.splitMode == 1) {
        if (x2_ptState.slots[7] != 0) {
            modelId0 = x2_ptGetClothId(x2_ptState.slots[7]->id);
        }
        if (x2_ptState.slots[8] != 0) {
            modelId1 = x2_ptGetClothId(x2_ptState.slots[8]->id);
        }
        if (x2_ptState.slots[9] != 0) {
            modelId2 = x2_ptGetClothId(x2_ptState.slots[9]->id);
        }
    } else {
        if (x2_ptState.slots[0] != 0) {
            modelId0 = x2_ptGetClothId(x2_ptState.slots[0]->id);
        }
        if (x2_ptState.slots[1] != 0) {
            modelId1 = x2_ptGetClothId(x2_ptState.slots[1]->id);
        }
        if (x2_ptState.slots[2] != 0) {
            modelId2 = x2_ptGetClothId(x2_ptState.slots[2]->id);
        }
    }
    x2_resPlayerSlotsLoadModels(modelId0, modelId1, modelId2);
}

extern SaveBattleSlots x2_battleSlotTable;
extern SaveSlotRecords x2_slotRecordTable;
extern SaveShortTable x2_dataBoxQuantityTable1;
extern SaveShortTable x2_dataBoxQuantityTable2;
extern SaveShortTable x2_dataBoxQuantityTable3;
extern SaveShortTable x2_dataBoxQuantityTable4;
extern int x2_startStockCount;
extern SaveWords4 x2_brokenEnemyBuf;
extern QuestFlagBlock x2_questFlags;
extern CitizenFlagBlock x2_citizenFlags;
extern SegFlagBlock x2_segAddrOnFlags;

/* The image checksum: every byte of a copy of the image (its checksum field
 * zeroed) weighted by its 1-based position, plus 0x793 per byte. */
void x2_saveChecksum(struct x2_SaveData *image, long long *sum) {
    struct x2_SaveData copy;
    unsigned char *byte;
    int i;

    copy = *image;
    copy.checksum = 0;
    *sum = 0;
    byte = (unsigned char *)&copy;
    for (i = 0; i < sizeof(struct x2_SaveData); i++) {
        *sum = *sum + *byte++ * (long long)(i + 1) + 0x793;
    }
}

/* Fills the save image: play time, the global blocks, the party and the
 * counters, then the checksum. The blocks are copied through their address
 * (the original addresses them as SaveData+offset constants, not from the
 * SaveData base). */
#define MAP_ID_GAME_END 0x1B91 /* game_over.c's name; entering it sets the progress record's mapFlag */
#define SAVE_VERSION 200

void x2_saveWriteImage(void) {
    XglClock now;
    long long sum;
    StatBlock *leaderInfo;
    SaveParty *party;
    int i;

    x2_ptRefresh();
    x2_xglClockRead(&now);
    x2_xglClockUInt2DayTime(&x2_SaveData.playTime, x2_xglClockDayTime2UInt(&now) - x2_ptState.progress->playTime);
    *(SaveBattleSlots *)(u8 *)&x2_SaveData.battleSlots = x2_battleSlotTable;
    *(SaveSlotRecords *)(unsigned char *)&x2_SaveData.slotRecords = x2_slotRecordTable;
    *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[0] = x2_dataBoxQuantityTable1;
    *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[1] = x2_dataBoxQuantityTable2;
    *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[2] = x2_dataBoxQuantityTable3;
    *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[3] = x2_dataBoxQuantityTable4;
    *(SaveWords4 *)(unsigned char *)&x2_SaveData.x2_brokenEnemyBuf = x2_brokenEnemyBuf;
    x2_SaveData.x2_startStockCount = x2_startStockCount;
    party = &x2_SaveData.party;
    if (x2_gameWork.mapId == MAP_ID_GAME_END) {
        x2_ptState.progress->mapFlag = 1;
    }
    party->mapFlag = x2_ptState.progress->mapFlag;
    party->memberMask = x2_ptState.progress->memberMask;
    party->splitMode = x2_ptState.splitMode;
    party->frontIndex = x2_ptState.frontIndex;
    party->backIndex = x2_ptState.backIndex;
    party->counts[0] = x2_ptState.counts[0];
    party->counts[1] = x2_ptState.counts[1];
    party->counts[2] = x2_ptState.counts[2];
    party->mapId = x2_ptState.progress->mapId;
    party->position[0] = x2_ptState.progress->position[0];
    party->position[1] = x2_ptState.progress->position[1];
    party->savedSplitMode = x2_ptState.progress->savedSplitMode;
    party->eligibility = x2_ptState.progress->eligibility;
    for (i = 0; i < PARTY_SLOTS; i++) {
        if (x2_ptState.slots[i] != 0) {
            party->slotIds[i] = x2_ptState.slots[i]->id;
        } else {
            party->slotIds[i] = 0;
        }
        if (x2_ptState.roster[i] != 0) {
            party->rosterIds[i] = x2_ptState.roster[i]->id;
        } else {
            party->rosterIds[i] = 0;
        }
        party->takenBits[i] = x2_ptMemberTakenTable[i];
    }
    if (x2_ptState.splitMode == 0) {
        PartyMember *leader = x2_ptState.slots[x2_ptState.frontIndex];

        if (leader != 0) {
            party->leaderId = leader->id;
            leaderInfo = x2_calcTotalParaMenu(leader->id);
            party->leaderLevel = leaderInfo->expLevel;
        } else {
            party->leaderId = 0;
            party->leaderLevel = 0;
        }
        for (i = 0; i < PARTY_FRONT_SLOTS; i++) {
            if (x2_ptState.slots[i] != 0) {
                party->slotValues[i] = x2_ptState.slots[i]->status->memberIndex + 1;
            } else {
                party->slotValues[i] = 0;
            }
        }
    } else {
        PartyMember *leader = x2_ptState.slots[x2_ptState.backIndex + PARTY_FRONT_SLOTS];

        if (leader != 0) {
            party->leaderId = leader->id;
            leaderInfo = x2_calcTotalParaMenu(leader->id);
            party->leaderLevel = leaderInfo->expLevel;
        } else {
            party->leaderId = 0;
            party->leaderLevel = 0;
        }
        for (i = 0; i < PARTY_BACK_SLOTS; i++) {
            if (x2_ptState.slots[i + PARTY_FRONT_SLOTS] != 0) {
                party->slotValues[i] = x2_ptState.slots[i + PARTY_FRONT_SLOTS]->status->memberIndex + 1;
            } else {
                party->slotValues[i] = 0;
            }
        }
        for (; i < PARTY_FRONT_SLOTS; i++) {
            party->slotValues[i] = 0;
        }
    }
    *(GameWork *)(unsigned char *)&x2_SaveData.game = x2_gameWork;
    *(QuestFlagBlock *)(unsigned char *)&x2_SaveData.x2_questFlags = x2_questFlags;
    *(CitizenFlagBlock *)(unsigned char *)&x2_SaveData.x2_citizenFlags = x2_citizenFlags;
    *(SegFlagBlock *)(unsigned char *)&x2_SaveData.segFlags = x2_segAddrOnFlags;
    x2_SaveData.balance = x2_msgBalanceGet();
    x2_SaveData.saveCount++;
    x2_SaveData.version = SAVE_VERSION;
    x2_xglClockRead(&x2_SaveData.saveTime);
    x2_saveChecksum(&x2_SaveData, &sum);
    x2_SaveData.checksum = sum;
}

/* Restores the play time base, the global blocks and the party from the save
 * image: the reverse of saveWriteImage. The blocks are read through a cast of
 * their address: with plain assignments (battleSlotTable = SaveData.battleSlots;
 * ...) gcc computes the later source addresses from one SaveData base register
 * and allocates other registers; through the cast each source is a
 * SaveData+offset constant (lui/addiu), as in the original. */
void x2_saveReadImage(void) {
    XglClock now;
    unsigned int playTime;
    SaveParty *party;
    int i;

    x2_cursorBufferTablesInit();
    x2_xglClockRead(&now);
    playTime = x2_xglClockDayTime2UInt(&x2_SaveData.playTime);
    x2_ptState.progress->playTime = x2_xglClockDayTime2UInt(&now) - playTime;
    x2_battleSlotTable = *(SaveBattleSlots *)(unsigned char *)&x2_SaveData.battleSlots;
    x2_slotRecordTable = *(SaveSlotRecords *)(unsigned char *)&x2_SaveData.slotRecords;
    x2_dataBoxQuantityTable1 = *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[0];
    x2_dataBoxQuantityTable2 = *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[1];
    x2_dataBoxQuantityTable3 = *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[2];
    x2_dataBoxQuantityTable4 = *(SaveShortTable *)(unsigned char *)&x2_SaveData.shortTables[3];
    x2_brokenEnemyBuf = *(SaveWords4 *)(unsigned char *)&x2_SaveData.x2_brokenEnemyBuf;
    x2_startStockCount = x2_SaveData.x2_startStockCount;
    party = &x2_SaveData.party;
    x2_ptState.progress->mapFlag = party->mapFlag;
    x2_ptState.progress->memberMask = party->memberMask;
    x2_ptState.splitMode = party->splitMode;
    x2_ptState.frontIndex = party->frontIndex;
    x2_ptState.backIndex = party->backIndex;
    x2_ptState.counts[0] = party->counts[0];
    x2_ptState.counts[1] = party->counts[1];
    x2_ptState.counts[2] = party->counts[2];
    x2_ptState.progress->mapId = party->mapId;
    x2_ptState.progress->position[0] = party->position[0];
    x2_ptState.progress->position[1] = party->position[1];
    x2_ptState.progress->savedSplitMode = party->savedSplitMode;
    x2_ptState.progress->eligibility = party->eligibility;
    for (i = 0; i < PARTY_SLOTS; i++) {
        if (party->slotIds[i] != 0) {
            x2_ptState.slots[i] = x2_ptMemberRecordFindById(party->slotIds[i]);
        } else {
            x2_ptState.slots[i] = 0;
        }
        if (party->rosterIds[i] != 0) {
            x2_ptState.roster[i] = x2_ptMemberRecordFindById(party->rosterIds[i]);
        } else {
            x2_ptState.roster[i] = 0;
        }
        x2_ptMemberTakenTable[i] = party->takenBits[i];
    }
    x2_ptRefresh();
}

#define MAP_ID_GAME_END_RESUME 0x9EC /* the map a save made on MAP_ID_GAME_END loads into */

/* Restores gameWork, the quest, citizen and segment flags and the balance
 * from the save image. A save made on MAP_ID_GAME_END resumes on
 * MAP_ID_GAME_END_RESUME with story progress 0x75. CONTROL_SOFT_RESET and
 * the control bits 27, 26 and 20 do not survive a load (runtimeSystem in runtime.c
 * sets 27 and toggles 20). The original copies the flag blocks inline in the
 * order quest, citizen, segment, all addressed from &SaveData.questFlags. A
 * plain memcpy is a call (the build has -fno-builtin), and plain struct
 * assignments (questFlags = SaveData.questFlags; ...) are scheduled by
 * priority whatever their order: the segment block is copied before the
 * citizen block and the control mask moves ahead of the copies. With
 * __builtin_memcpy in the order below the moves come out as in the original.
 * gameWork is read through a cast of its address as in saveReadImage: plain
 * gameWork = SaveData.game; addresses the copy from the SaveData base. */
void x2_saveReadGameWork(void) {
    int control;
    int balance;

    x2_gameWork = *(GameWork *)(unsigned char *)&x2_SaveData.game;
    x2_gameWork.nextMap = x2_gameWork.mapId;
    if (x2_gameWork.mapId == MAP_ID_GAME_END) {
        x2_gameWork.mapId = x2_gameWork.nextMap = MAP_ID_GAME_END_RESUME;
        x2_xglFlagsSet8(STORY_PROGRESS_FLAG, 0x75);
    }
    control = x2_gameWork.control;
    __builtin_memcpy(&x2_questFlags, &x2_SaveData.x2_questFlags, sizeof(x2_questFlags));
    balance = x2_SaveData.balance;
    __builtin_memcpy(&x2_segAddrOnFlags, &x2_SaveData.segFlags, sizeof(x2_segAddrOnFlags));
    __builtin_memcpy(&x2_citizenFlags, &x2_SaveData.x2_citizenFlags, sizeof(x2_citizenFlags));
    x2_gameWork.control = control & ~(CONTROL_SOFT_RESET | 0x08000000 | 0x04000000 | CONTROL_CFE_NO_FADE);
    x2_msgBalanceSet(balance);
}

void x2_padApplySaveSettings(void) {
    /* PORT: the options are the program's settings, which take the place of those the save brought (x2_options.h). */
    x2_saveDataApplyOptions();
    x2_PadData[0].actuatorMode = x2_PadData[1].actuatorMode = x2_SaveData.actuatorMode;
    x2_soundStereoSet(x2_SaveData.soundMode != 0);
    x2_tyaSetDisplayOffset(x2_SaveData.displayOffsetX, x2_SaveData.displayOffsetY);
}

int menuMainTxdBuffer[16384 / sizeof(int)];

/* PORT: the entries of the menu's text table that speak of the console's memory cards, and the text about the
 * save folder of a computer that stands in for each (games/x2/text/main.en.txt). These texts carry no slot
 * mark, so x2_saveMessageSetChoice leaves them as they are. */
static const struct {
    short index;
    short text;
} menuMainTxdSaveFolderText[] = {
    {0xD0, X2_TEXT_MAIN_SAVE_PC_FOLDER_UNUSABLE},   {0xDA, X2_TEXT_MAIN_SAVE_PC_CHECKING_SHORT},
    {0xDB, X2_TEXT_MAIN_SAVE_PC_DO_NOT_CLOSE},      {0xDC, X2_TEXT_MAIN_SAVE_PC_FOLDER_UNUSABLE},
    {0xDD, X2_TEXT_MAIN_SAVE_PC_FOLDER_NOT_READY},  {0xDE, X2_TEXT_MAIN_SAVE_PC_FOLDER_UNUSABLE},
    {0xDF, X2_TEXT_MAIN_SAVE_PC_FOLDER_NOT_READY},  {0xE0, X2_TEXT_MAIN_SAVE_PC_CHECK_FOLDER},
    {380, X2_TEXT_MAIN_SAVE_PC_AUDIO_OUTPUT},       {381, X2_TEXT_MAIN_SAVE_PC_VIBRATION},
    {0x213, X2_TEXT_MAIN_SAVE_PC_CHECKING_SHORT},   {0x214, X2_TEXT_MAIN_SAVE_PC_CHECKING_SHORT},
    {0x21B, X2_TEXT_MAIN_SAVE_PC_PREPARING},        {0x21D, X2_TEXT_MAIN_SAVE_PC_PREPARE_FAILED},
    {0x21F, X2_TEXT_MAIN_SAVE_PC_FOLDER_UNUSABLE},  {0x220, X2_TEXT_MAIN_SAVE_PC_CHECKING},
    {0x221, X2_TEXT_MAIN_SAVE_PC_NO_ACCESS},        {0x222, X2_TEXT_MAIN_SAVE_PC_PREPARE_QUESTION},
    {0x223, X2_TEXT_MAIN_SAVE_PC_NO_SPACE},         {0x224, X2_TEXT_MAIN_SAVE_PC_CREATING},
    {0x225, X2_TEXT_MAIN_SAVE_PC_SAVING},           {0x227, X2_TEXT_MAIN_SAVE_PC_SAVE_FAILED},
    {0x229, X2_TEXT_MAIN_SAVE_PC_FOLDER_NOT_READY}, {0x22D, X2_TEXT_MAIN_SAVE_PC_LOADING},
    {0x22F, X2_TEXT_MAIN_SAVE_PC_LOAD_FAILED},
};

void *x2_menuMainTxdEntry(int index) {
    unsigned int i;

    for (i = 0; i < sizeof(menuMainTxdSaveFolderText) / sizeof(menuMainTxdSaveFolderText[0]); i++) {
        if (menuMainTxdSaveFolderText[i].index == index) {
            return (void *)x2_text((X2TextId)menuMainTxdSaveFolderText[i].text);
        }
    }
    return x2_txdTableEntry(menuMainTxdBuffer, index);
}

int menuTutorialTxdBuffer[8192 / sizeof(int)];

void *x2_menuTutorialTxdEntry(int index) {
    return x2_txdTableEntry(menuTutorialTxdBuffer, index);
}

PartyState *x2_ptGetState(void) {
    return &x2_ptState;
}

PartyMember *x2_ptGetMember(int index) {
    return x2_ptState.slots[index];
}

PartyStatusBlock *x2_ptGetStatusBlock(void) {
    return &ptStatusBlock;
}

/* Data of main/pt_member.c, in address order. */
int x2_memberClothIdTable[18] = {65552, 65546, 65538, 65574, 65571, 65564, 65558, 65553, 65547,
                              65541, 65575, 65571, 65565, 65560, 65554, 81922, 81923, 81925};

int x2_memberClothProgressTable[8] = {31, 87, 43, 22, 0, 43, 31, 22};

FlagCombination x2_flagCombinationTable[82] = {
    {1, 1, 1, 1}, {2, 2, 2, 2}, {3, 3, 3, 3}, {1, 1, 1, 2}, {1, 1, 1, 3}, {1, 1, 2, 1}, {1, 1, 2, 2}, {1, 1, 2, 3},
    {1, 1, 3, 1}, {1, 1, 3, 2}, {1, 1, 3, 3}, {1, 2, 1, 1}, {1, 2, 1, 2}, {1, 2, 1, 3}, {1, 2, 2, 1}, {1, 2, 2, 2},
    {1, 2, 2, 3}, {1, 2, 3, 1}, {1, 2, 3, 2}, {1, 2, 3, 3}, {1, 3, 1, 1}, {1, 3, 1, 2}, {1, 3, 1, 3}, {1, 3, 2, 1},
    {1, 3, 2, 2}, {1, 3, 2, 3}, {1, 3, 3, 1}, {1, 3, 3, 2}, {1, 3, 3, 3}, {2, 1, 1, 1}, {2, 1, 1, 2}, {2, 1, 1, 3},
    {2, 1, 2, 1}, {2, 1, 2, 2}, {2, 1, 2, 3}, {2, 1, 3, 1}, {2, 1, 3, 2}, {2, 1, 3, 3}, {2, 2, 1, 1}, {2, 2, 1, 2},
    {2, 2, 1, 3}, {2, 2, 2, 1}, {2, 2, 2, 3}, {2, 2, 3, 1}, {2, 2, 3, 2}, {2, 2, 3, 3}, {2, 3, 1, 1}, {2, 3, 1, 2},
    {2, 3, 1, 3}, {2, 3, 2, 1}, {2, 3, 2, 2}, {2, 3, 2, 3}, {2, 3, 3, 1}, {2, 3, 3, 2}, {2, 3, 3, 3}, {3, 1, 1, 1},
    {3, 1, 1, 2}, {3, 1, 1, 3}, {3, 1, 2, 1}, {3, 1, 2, 2}, {3, 1, 2, 3}, {3, 1, 3, 1}, {3, 1, 3, 2}, {3, 1, 3, 3},
    {3, 2, 1, 1}, {3, 2, 1, 2}, {3, 2, 1, 3}, {3, 2, 2, 1}, {3, 2, 2, 2}, {3, 2, 2, 3}, {3, 2, 3, 1}, {3, 2, 3, 2},
    {3, 2, 3, 3}, {3, 3, 1, 1}, {3, 3, 1, 2}, {3, 3, 1, 3}, {3, 3, 2, 1}, {3, 3, 2, 2}, {3, 3, 2, 3}, {3, 3, 3, 1},
    {3, 3, 3, 2}, {0, 0, 0, 0}};

/* The party state (0x60 bytes), declared in pt_member.h. */
PartyState x2_ptState = {0};

unsigned char x2_selectionUsableItemList[256] = {0};

unsigned char x2_selectionAccessoryList[256] = {0};

/* .bss of this file after its own (0x6ABBC0), read by menu_selection.c. */
u16 x2_selectionFlagTable[44];
