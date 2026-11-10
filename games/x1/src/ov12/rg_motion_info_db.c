/*
 * OV12 original TU 13: 0x00a0f490..0x00a10318 (20 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_actor_charid.h"
#include "ov12/rg_actor_motid.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_motion_info_db.h"
#include "ov12/rg_read_text.h"
#include "ov12/rg_singleton_id.h"
#include "ov12/xrg_v_log.h"

/* libgcc float-to-double helper (shared.h cannot declare it: main/matrix_print.c uses another result type). */
extern double fptodp(float value);

/* Bytes of the singleton's allocation, and of the loader's token buffer. */
#define RG_MOTION_INFO_DB_ALLOC_BYTES 0x280
#define RG_MOTINFO_TOKEN_SIZE 0x80

/* Motion frames per second: "action-f" and "hit-shift-f" times are frames. */
#define RG_MOTION_FRAME_RATE 30.0f

/* Defaults of the action InitDB seeds RgMotionInfoDB.defaultShotInfo with. */
#define RG_MOTION_DEFAULT_START 0.1f
#define RG_MOTION_DEFAULT_END 0.2f

/* Text file name, keywords and assertion texts of the motion info loader, defined at the end of this file. */
extern const char x1_motionInfoDbFileName[];
extern const char x1_motionInfoDbActionToken[];
extern const char x1_motionInfoDbAssertStartTimeBeforeEndTime[];
extern const char x1_motionInfoDbActionFrameToken[];
extern const char x1_motionInfoDbAssertStartBeforeEnd[];
extern const char x1_motionInfoDbNextToken[];
extern const char x1_motionInfoDbAssertActNotNil[];
extern const char x1_motionInfoDbEventToken[];
extern const char x1_motionInfoDbHitShiftFrameToken[];
extern const char x1_motionInfoDbShotBodyToken[];
extern const char x1_motionInfoDbShotNotFixToken[];
extern const char x1_motionInfoDbCharToken[];

static void _TableFree(RgMotionInfoDB *db);
static void _InitDB(RgMotionInfoDB *db);
static void _WrapperDestruct(void *db);
RgMotionShotInfo *x1__TableGetMatchChar(RgMotionInfoDB *db, int motionNo, int charId);

const char x1_motionInfoDbAssertInfoNotNil[16] = "pInfo != NIL";

const char x1_motionInfoDbSourcePath[32] = "../rg_motion_info_db.euc.c";

const char x1_motionInfoDbAssertActTableSizeBelowMax[48] = "pInfo->m_uActTblSiz < RG_MOTINFO_ACT_TABLE_SIZE";

const char x1_motionInfoDbAssertTableSizeBelowEntryMax[32] = "pTable->m_uTblSize < ENTRY_MAX";

const char x1_motionInfoDbAssertDbNotNil[16] = "pDB != NIL";

const char x1_motionInfoDbAssertMotInfoNotNil[16] = "pMotInfo != NIL";

const char x1_motionInfoDbDumpHeaderFormat[48] = "dump shot info %d ----------------------\n";

const char x1_motionInfoDbDumpActionFormat[24] = "--- list mot %d ---\n";

const char x1_motionInfoDbDumpCharFormat[24] = "  ** char %d **\n";

const char x1_motionInfoDbDumpMotionIdFormat[16] = "   mot id = %d\n";

const char x1_motionInfoDbDumpMotionFlagFormat[24] = "   mot flag = %x\n";

const char x1_motionInfoDbDumpActionEntryFormat[48] = "    [action %d (%f,%f) shift-mot %d wep %d]\n";

/* Resets info to an entry for motionNo with no actions, no character and no next entry. */
static void _InitRgMotionShotInfo(RgMotionShotInfo *info, int motionNo) {
    if (info == 0) {
        x1_assert_prog(x1_motionInfoDbAssertInfoNotNil, x1_motionInfoDbSourcePath, 51);
    }
    info->motionNo = motionNo;
    info->next = 0;
    info->actionCount = info->shotFlags = 0;
    info->charId = -1;
}

/* Appends an action to info and returns it, with no shift motion. */
static RgMotionAction *_AddActionRgMotion(RgMotionShotInfo *info, int actionNo, float startTime, float endTime) {
    RgMotionAction *action;

    if (!((unsigned int)info->actionCount < RG_MOTINFO_ACT_TABLE_SIZE)) {
        x1_assert_prog(x1_motionInfoDbAssertActTableSizeBelowMax, x1_motionInfoDbSourcePath, 65);
    }
    action = &info->actions[info->actionCount++];
    action->actionNo = actionNo;
    action->startTime = startTime;
    action->endTime = endTime;
    action->shiftMotionNo = -1;
    return action;
}

static void _TableInit(RgMotionInfoDB *db) {
    db->entryCount = 0;
}

/* Sorts the table by motion number with an exchange sort. */
static void _TableSort(RgMotionInfoDB *db) {
    unsigned int count;
    unsigned int first;
    unsigned int second;
    RgMotionShotInfo *entry;
    RgMotionShotInfo **table;

    count = db->entryCount;
    table = db->table;
    for (first = 0; first < count; first++) {
        for (second = first + 1; second < count; second++) {
            if (table[second]->motionNo < table[first]->motionNo) {
                entry = table[second];
                table[second] = table[first];
                table[first] = entry;
            }
        }
    }
}

/* Binary search of the sorted table for motionNo; returns the first entry with that number, or 0. */
RgMotionShotInfo *x1__TableGet(RgMotionInfoDB *db, int motionNo) {
    unsigned int count;
    int low;
    int high;
    int middle;
    RgMotionShotInfo *entry;
    RgMotionShotInfo **table;

    count = db->entryCount;
    if (count == 0) {
        return 0;
    }
    low = 0;
    high = count - 1;
    table = db->table;
    do {
        middle = (low + high) / 2;
        entry = table[middle];
        if (entry->motionNo == motionNo) {
            return entry;
        }
        if (motionNo < entry->motionNo) {
            high = middle - 1;
        } else {
            low = middle + 1;
        }
    } while (high >= low && (unsigned int)low < count && high >= 0);
    return 0;
}

/* Returns the entry for motionNo and charId, falling back to the default (charId -1) entry, then to the first entry for
 * motionNo. */
RgMotionShotInfo *x1__TableGetMatchChar(RgMotionInfoDB *db, int motionNo, int charId) {
    RgMotionShotInfo *info;
    RgMotionShotInfo *defaultInfo;

    info = x1__TableGet(db, motionNo);
    defaultInfo = info;
    if (info != 0 && info->charId != charId) {
        do {
            if (info->charId == -1) {
                defaultInfo = info;
            }
            info = info->next;
        } while (info != 0 && info->charId != charId);
    }
    return info != 0 ? info : defaultInfo;
}

/* Appends entry to the table; asserts when the table is full. */
static void _TableEntry(RgMotionInfoDB *db, RgMotionShotInfo *entry) {
    if ((unsigned int)db->entryCount >= RG_MOTINFO_ENTRY_MAX) {
        x1_assert_prog(x1_motionInfoDbAssertTableSizeBelowEntryMax, x1_motionInfoDbSourcePath, 176);
    }
    db->table[db->entryCount++] = entry;
}

/* Frees every entry of the table, including the entries chained behind each one. */
static void _TableFree(RgMotionInfoDB *db) {
    u32 i;
    RgMotionShotInfo *info;
    RgMotionShotInfo *next;

    for (i = 0; i < (u32)db->entryCount; i++) {
        info = db->table[i];
        while (info != 0) {
            next = info->next;
            x1_RgHeapFree(x1_InstanceOfRgHeap(), info, x1_motionInfoDbSourcePath, 189);
            info = next;
        }
    }
    db->entryCount = 0;
}

/* Empties the table and sets the default shot info to the default action. */
static void _InitDB(RgMotionInfoDB *db) {
    RgMotionShotInfo *info;

    info = &db->defaultShotInfo;
    if (db == 0) {
        x1_assert_prog(x1_motionInfoDbAssertDbNotNil, x1_motionInfoDbSourcePath, 200);
    }
    _TableInit(db);
    _InitRgMotionShotInfo(info, -1);
    _AddActionRgMotion(info, RG_MOTION_ACTION_ACTION, RG_MOTION_DEFAULT_START, RG_MOTION_DEFAULT_END);
}

/* Frees the table entries of db. */
static void _DestructDB(RgMotionInfoDB *db) {
    if (db == 0) {
        x1_assert_prog(x1_motionInfoDbAssertDbNotNil, x1_motionInfoDbSourcePath, 211);
    }
    _TableFree(db);
}

/* Singleton destructor: destructs db and frees it. */
static void _WrapperDestruct(void *db) {
    _DestructDB(db);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), db, x1_motionInfoDbSourcePath, 215);
}

/* Returns the motion info database singleton, creating and registering it on first use. */
RgMotionInfoDB *x1_InstanceOfRgMotionInfoDB(void) {
    RgMotionInfoDB *db;

    db = x1_RgSingletonIDGet(RG_SINGLETON_MOTION_INFO_DB);
    if (db == 0) {
        db = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), RG_MOTION_INFO_DB_ALLOC_BYTES, x1_motionInfoDbSourcePath, 225);
        _InitDB(db);
        x1_RgSingletonIDEntry(RG_SINGLETON_MOTION_INFO_DB, db, _WrapperDestruct);
    }
    return db;
}

/* Reads the motion info text file into db. A second entry for an existing motion number is chained behind the first. */
void x1_RgMotionInfoDBLoad(RgMotionInfoDB *db) {
    RgReadText *reader;
    RgMotionShotInfo *info;
    RgMotionShotInfo *existing;
    RgMotionAction *action;
    char szToken[RG_MOTINFO_TOKEN_SIZE];
    int motionNo;

    if (db == 0) {
        x1_assert_prog(x1_motionInfoDbAssertDbNotNil, x1_motionInfoDbSourcePath, 239);
    }
    reader = x1_CreateRgReadText(x1_motionInfoDbFileName);
    if (reader != 0) {
        /* One motion entry per iteration: its name, then its attribute tokens. */
        while (x1_RgReadTextIsEOF(reader) == 0) {
            x1_RgReadTextGetString(reader, szToken);
            motionNo = x1_RgActorMotIDGetFromName(szToken);
            info = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgMotionShotInfo), x1_motionInfoDbSourcePath, 258);
            _InitRgMotionShotInfo(info, motionNo);

            /* Attribute tokens of this entry; an unknown token is left for the next entry. */
            while (x1_RgReadTextIsEOF(reader) == 0) {
                x1_RgReadTextGetString(reader, szToken);
                if (strcasecmp(szToken, x1_motionInfoDbActionToken) == 0) {
                    float startTime;
                    float endTime;

                    startTime = x1_RgReadTextGetFloat(reader);
                    endTime = x1_RgReadTextGetFloat(reader);
                    if (!(startTime <= endTime)) {
                        x1_assert_prog(x1_motionInfoDbAssertStartTimeBeforeEndTime, x1_motionInfoDbSourcePath, 271);
                    }
                    _AddActionRgMotion(info, RG_MOTION_ACTION_ACTION, startTime, endTime);
                } else if (strcasecmp(szToken, x1_motionInfoDbActionFrameToken) == 0) {
                    float startTime;
                    float endTime;
                    float frameEnd;
                    float frameStart;

                    startTime = x1_RgReadTextGetFloat(reader);
                    endTime = x1_RgReadTextGetFloat(reader);
                    frameStart = startTime / RG_MOTION_FRAME_RATE;
                    frameEnd = endTime / RG_MOTION_FRAME_RATE;
                    if (!(startTime <= endTime)) {
                        x1_assert_prog(x1_motionInfoDbAssertStartBeforeEnd, x1_motionInfoDbSourcePath, 280);
                    }
                    _AddActionRgMotion(info, RG_MOTION_ACTION_ACTION, frameStart, frameEnd);
                } else if (strcasecmp(szToken, x1_motionInfoDbNextToken) == 0) {
                    action = _AddActionRgMotion(info, RG_MOTION_ACTION_NEXT, 0.0f, RG_MOTION_ANY_TIME);
                    if (action == 0) {
                        x1_assert_prog(x1_motionInfoDbAssertActNotNil, x1_motionInfoDbSourcePath, 286);
                    }
                    x1_RgReadTextGetString(reader, szToken);
                    action->shiftMotionNo = x1_RgActorMotIDGetFromName(szToken);
                    x1_RgReadTextGetString(reader, szToken);
                    action->weaponMotionNo = x1_RgActorMotIDGetFromName(szToken);
                } else if (strcasecmp(szToken, x1_motionInfoDbEventToken) == 0) {
                    action = _AddActionRgMotion(info, RG_MOTION_ACTION_EVENT, 0.0f, RG_MOTION_ANY_TIME);
                    if (action == 0) {
                        x1_assert_prog(x1_motionInfoDbAssertActNotNil, x1_motionInfoDbSourcePath, 296);
                    }
                    x1_RgReadTextGetString(reader, szToken);
                    action->shiftMotionNo = x1_RgActorMotIDGetFromName(szToken);
                    x1_RgReadTextGetString(reader, szToken);
                    action->weaponMotionNo = x1_RgActorMotIDGetFromName(szToken);
                } else if (strcasecmp(szToken, x1_motionInfoDbHitShiftFrameToken) == 0) {
                    float startTime;
                    float endTime;

                    startTime = x1_RgReadTextGetFloat(reader);
                    endTime = x1_RgReadTextGetFloat(reader);
                    action = _AddActionRgMotion(info, RG_MOTION_ACTION_HIT_SHIFT, startTime / RG_MOTION_FRAME_RATE,
                                                endTime / RG_MOTION_FRAME_RATE);
                    if (action == 0) {
                        x1_assert_prog(x1_motionInfoDbAssertActNotNil, x1_motionInfoDbSourcePath, 311);
                    }
                    if (!(startTime <= endTime)) {
                        x1_assert_prog(x1_motionInfoDbAssertStartBeforeEnd, x1_motionInfoDbSourcePath, 312);
                    }
                    x1_RgReadTextGetString(reader, szToken);
                    action->shiftMotionNo = x1_RgActorMotIDGetFromName(szToken);
                    x1_RgReadTextGetString(reader, szToken);
                    action->weaponMotionNo = x1_RgActorMotIDGetFromName(szToken);
                } else if (strcasecmp(szToken, x1_motionInfoDbShotBodyToken) == 0) {
                    info->shotFlags |= RG_MOTION_SHOT_BODY;
                } else if (strcasecmp(szToken, x1_motionInfoDbShotNotFixToken) == 0) {
                    info->shotFlags |= RG_MOTION_SHOT_NOTFIX;
                } else if (strcasecmp(szToken, x1_motionInfoDbCharToken) == 0) {
                    x1_RgReadTextGetString(reader, szToken);
                    info->charId = x1_RgActorNameToCharID(szToken);
                } else {
                    x1_RgReadTextUnget(reader, szToken);
                    break;
                }
            }

            existing = x1__TableGet(db, info->motionNo);
            if (existing != 0) {
                info->next = existing->next;
                existing->next = info;
            } else {
                _TableEntry(db, info);
                _TableSort(db);
            }
        }
        x1_DisposeRgReadText(reader);
    }
}

/* Checks db; the motion info table is released by its singleton destructor. */
void x1_RgMotionInfoDBDispose(RgMotionInfoDB *db) {
    if (db == 0) {
        x1_assert_prog(x1_motionInfoDbAssertDbNotNil, x1_motionInfoDbSourcePath, 365);
    }
}

/* Returns the entry for motionNo and charId, or the default shot info when none matches. */
RgMotionShotInfo *x1_RgMotionInfoDBGet(RgMotionInfoDB *db, int motionNo, int charId) {
    RgMotionShotInfo *info;

    if (db == 0) {
        x1_assert_prog(x1_motionInfoDbAssertDbNotNil, x1_motionInfoDbSourcePath, 374);
    }
    info = x1__TableGetMatchChar(db, motionNo, charId);
    if (info == 0) {
        return &db->defaultShotInfo;
    }
    return info;
}

/* Returns 1 when no table entry matches motionNo and charId. */
int x1_RgMotionInfoDBIsDefaultData(RgMotionInfoDB *db, int motionNo, int charId) {
    if (db == 0) {
        x1_assert_prog(x1_motionInfoDbAssertDbNotNil, x1_motionInfoDbSourcePath, 388);
    }
    return x1__TableGetMatchChar(db, motionNo, charId) == 0;
}

/* Returns the first action of actionNo whose time range contains time, or 0. RG_MOTION_ANY_TIME matches any action of
 * actionNo. */
RgMotionAction *x1_RgMotionInfoGetActionInTime(RgMotionShotInfo *info, int actionNo, float time) {
    RgMotionAction *action;
    unsigned int i;

    if (info == 0) {
        x1_assert_prog(x1_motionInfoDbAssertMotInfoNotNil, x1_motionInfoDbSourcePath, 405);
    }
    for (i = 0; i < (unsigned int)info->actionCount; i++) {
        action = &info->actions[i];
        if (action->actionNo == actionNo) {
            if (time == RG_MOTION_ANY_TIME) {
                return action;
            }
            if (action->startTime <= time && time <= action->endTime) {
                return action;
            }
        }
    }
    return 0;
}

/* Returns 0 when an action of actionNo starts before time, 1 otherwise. */
int x1_RgMotionInfoIsBefore(RgMotionShotInfo *info, int actionNo, float time) {
    RgMotionAction *action;
    unsigned int i;

    if (info == 0) {
        x1_assert_prog(x1_motionInfoDbAssertMotInfoNotNil, x1_motionInfoDbSourcePath, 425);
    }
    for (i = 0; i < (unsigned int)info->actionCount; i++) {
        action = &info->actions[i];
        if (action->actionNo == actionNo && action->startTime < time) {
            return 0;
        }
    }
    return 1;
}

/* Returns 0 when an action of actionNo ends after time, 1 otherwise. */
int x1_RgMotionInfoIsAfter(RgMotionShotInfo *info, int actionNo, float time) {
    RgMotionAction *action;
    unsigned int i;

    if (info == 0) {
        x1_assert_prog(x1_motionInfoDbAssertMotInfoNotNil, x1_motionInfoDbSourcePath, 442);
    }
    for (i = 0; i < (unsigned int)info->actionCount; i++) {
        action = &info->actions[i];
        if (action->actionNo == actionNo && time < action->endTime) {
            return 0;
        }
    }
    return 1;
}

/* Writes the table, with its chained entries and their actions, to the log. */
void x1_RgMotionInfoDBDump(RgMotionInfoDB *db) {
    unsigned int tableIndex;
    unsigned int actionIndex;
    int actionNo;
    int shiftedMotionNo;
    int weaponMotionNo;
    double startSeconds;
    double endSeconds;
    RgMotionShotInfo *info;
    RgMotionShotInfo *current;

    if (db == 0) {
        x1_assert_prog(x1_motionInfoDbAssertDbNotNil, x1_motionInfoDbSourcePath, 459);
    }
    x1_XrgLog(x1_motionInfoDbDumpHeaderFormat, x1_motionInfoDbSourcePath, 461, db->entryCount);
    for (tableIndex = 0; tableIndex < (unsigned int)db->entryCount; tableIndex++) {
        current = db->table[tableIndex];
        actionNo = current->motionNo;
        x1_XrgLog(x1_motionInfoDbDumpActionFormat, x1_motionInfoDbSourcePath, 465, actionNo);
        info = current;
        for (; info != 0; info = info->next) {
            x1_XrgLog(x1_motionInfoDbDumpCharFormat, x1_motionInfoDbSourcePath, 469, info->charId);
            x1_XrgLog(x1_motionInfoDbDumpMotionIdFormat, x1_motionInfoDbSourcePath, 470, info->motionNo);
            x1_XrgLog(x1_motionInfoDbDumpMotionFlagFormat, x1_motionInfoDbSourcePath, 471, info->shotFlags);
            for (actionIndex = 0; actionIndex < (unsigned int)info->actionCount; actionIndex++) {
                actionNo = info->actions[actionIndex].actionNo;
                startSeconds = fptodp(info->actions[actionIndex].startTime);
                endSeconds = fptodp(info->actions[actionIndex].endTime);
                shiftedMotionNo = info->actions[actionIndex].shiftMotionNo;
                weaponMotionNo = info->actions[actionIndex].weaponMotionNo;
                x1_XrgLog(x1_motionInfoDbDumpActionEntryFormat, x1_motionInfoDbSourcePath, 473, actionNo, startSeconds,
                       endSeconds, shiftedMotionNo, weaponMotionNo);
            }
        }
    }
}

const char x1_motionInfoDbFileName[16] = "rg_motion.info";

const char x1_motionInfoDbActionToken[8] = "action";

const char x1_motionInfoDbAssertStartTimeBeforeEndTime[24] = "fStartTime <= fEndTime";

const char x1_motionInfoDbActionFrameToken[16] = "action-f";

const char x1_motionInfoDbAssertStartBeforeEnd[16] = "fStart <= fEnd";

const char x1_motionInfoDbNextToken[8] = "next";

const char x1_motionInfoDbAssertActNotNil[16] = "pAct != NIL";

const char x1_motionInfoDbEventToken[8] = "event";

const char x1_motionInfoDbHitShiftFrameToken[16] = "hit-shift-f";

const char x1_motionInfoDbShotBodyToken[16] = "shot-body";

const char x1_motionInfoDbShotNotFixToken[16] = "shot-notfix";

const char x1_motionInfoDbCharToken[8] = "char";
