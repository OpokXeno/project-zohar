/*
 * OV12 original TU 9: 0x00a0db58..0x00a0df70 (8 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/rg_simple_db.h"
#include "ov12/rg_singleton_id.h"
#include "rg_robot_db.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_actor_charid.h"
#include "ov12/rg_error.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_read_text.h"
#include "ov12/xrg_v_log.h"

#define RG_ROBOT_DB_CAPACITY 0x20
#define RG_ROBOT_DB_ENTRY_SIZE 0x10
/* Bytes RgRobotDBRead allocates for each spec. */
#define RG_ROBOT_SPEC_ALLOC_SIZE sizeof(RgRobotSpec)

extern const char x1_robotDbCharIdHasNoNameFormat[]; /* "char id (%d) has no char-name" */

static void _WrapperDestruct(void *database) {
    x1_DisposeRgSimpleDB(database);
}

/* Returns the robot database singleton, creating and clearing it on first use. */
RgSimpleDB *x1_InstanceOfRgRobotDB(void) {
    RgSimpleDB *database;

    database = x1_RgSingletonIDGet(RG_SINGLETON_ROBOT_DB);
    if (database == 0) {
        database = x1_CreateRgSimpleDB(RG_ROBOT_DB_CAPACITY, RG_ROBOT_DB_ENTRY_SIZE);
        x1_RgSingletonIDEntry(RG_SINGLETON_ROBOT_DB, database, _WrapperDestruct);
        x1_RgRobotDBClear(database);
    }
    return database;
}

const char x1_robotDbAssertDbNotNil[] = "pDB != NIL";
const char x1_robotDbSourcePath[] = "../rg_robot_db.euc.c";

void x1_RgRobotDBClear(RgSimpleDB *database) {
    if (database == 0) {
        x1_assert_prog(x1_robotDbAssertDbNotNil, x1_robotDbSourcePath, 49);
    }
    x1_RgSimpleDBClear(database);
}

/* Returns the spec stored under name, or 0 when the database has no such entry. */
void *x1_RgRobotDBGet(RgSimpleDB *database, const char *name) {
    int dataID;

    if (database == 0) {
        x1_assert_prog(x1_robotDbAssertDbNotNil, x1_robotDbSourcePath, 64);
    }
    dataID = x1_RgSimpleDBFind(database, name);
    if (dataID >= 0) {
        return x1_RgSimpleDBGet(database, dataID);
    }
    return 0;
}

/* Returns the spec of the character with charID, looked up through its name. Raises an error when the ID has no name.
 */
void *x1_RgRobotDBGetByID(RgSimpleDB *database, int charID) {
    const char *name;

    name = x1_RgActorCharIDToName(charID);
    if (database == 0) {
        x1_assert_prog(x1_robotDbAssertDbNotNil, x1_robotDbSourcePath, 76);
    }
    if (name == 0) {
        x1_RgError(x1_robotDbCharIdHasNoNameFormat, x1_robotDbSourcePath, 78, charID);
    }
    return x1_RgRobotDBGet(database, name);
}

/* Assertion, parse, and diagnostic strings used by this translation unit. */
const char x1_robotDbCharIdHasNoNameFormat[] = "char id (%d) has no char-name";
const char x1_robotDbAssertReaderNotNil[] = "pReader != NIL";
const char x1_robotDbCharacterParagraphName[] = "character";
const char x1_robotDbCharacterDefinedTwiceFormat[] = "character '%s' is defined more than twice";
const char x1_robotDbCharacterNameUnusableFormat[] = "character name '%s' cannot be used";
const char x1_robotDbDumpNameFormat[] = "NAME [%s] -------\n";

/* Returns a shared default robot spec, reset to its initial values on each call. */
RgRobotSpec *x1_RgRobotDBGetDefault(void) {
    static RgRobotSpec inSpec;

    x1_InitRgRobotSpec(&inSpec);
    return &inSpec;
}

/* Reads every "character" paragraph from pReader, allocating a spec for each and adding it to the database. */
void x1_RgRobotDBRead(RgSimpleDB *database, RgReadText *pReader) {
    char szToken[0x80];
    RgRobotSpec *pSpec;
    int charID;

    if (database == 0) {
        x1_assert_prog(x1_robotDbAssertDbNotNil, x1_robotDbSourcePath, 104);
    }
    if (pReader == 0) {
        x1_assert_prog(x1_robotDbAssertReaderNotNil, x1_robotDbSourcePath, 105);
    }
    x1_RgReadTextRewind(pReader);
    while (x1_RgReadTextFindParagraph(pReader, x1_robotDbCharacterParagraphName, 0) != 0) {
        x1_RgReadTextGetString(pReader, szToken);
        if (x1_RgRobotDBGet(database, szToken) != 0) {
            x1_RgError(x1_robotDbCharacterDefinedTwiceFormat, x1_robotDbSourcePath, 119, szToken);
        }
        charID = x1_RgActorNameToCharID(szToken);
        if (charID == -1) {
            x1_RgError(x1_robotDbCharacterNameUnusableFormat, x1_robotDbSourcePath, 124, szToken);
        }
        pSpec = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), RG_ROBOT_SPEC_ALLOC_SIZE, x1_robotDbSourcePath, 127);
        x1_InitRgRobotSpec(pSpec);
        x1_RgRobotSpecReadFromText(pSpec, pReader);
        pSpec->charID = charID;
        x1_RgSimpleDBEntry(database, pSpec, szToken);
    }
}

/* Logs each entry's name followed by its robot spec. */
void x1_RgRobotDBDump(RgSimpleDB *database) {
    unsigned int count;
    unsigned int dataID;
    char *name;

    if (database == 0) {
        x1_assert_prog(x1_robotDbAssertDbNotNil, x1_robotDbSourcePath, 144);
    }
    count = x1_RgSimpleDBSize(database);
    for (dataID = 0; dataID < count; dataID++) {
        name = x1_RgSimpleDBGetName(database, dataID);
        x1_XrgLog(x1_robotDbDumpNameFormat, x1_robotDbSourcePath, 147, name);
        x1_RgRobotSpecDump(x1_RgSimpleDBGet(database, dataID));
    }
}
