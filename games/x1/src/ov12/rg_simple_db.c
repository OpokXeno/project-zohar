/*
 * OV12 original TU 22: 0x00a14d38..0x00a15600 (17 functions)
 */
#include "common.h"
#include "shared.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_heap.h"
#include "rg_simple_db.h"
#include "ov12/xrg_v_log.h"

/* Defined here: the assert and log strings at the end of the file. */
extern const char x1_simpleDbAssertDbNotNil[];
extern const char x1_simpleDbSourcePath[];
extern const char x1_simpleDbAssertNameNotNil[];
extern const char x1_simpleDbAssertDatNotNil[];
extern const char x1_simpleDbAssertNumOfDataBelowCapacity[];
extern const char x1_simpleDbAlreadyEntriedNameFormat[];
extern const char x1_simpleDbAssertZero[];
extern const char x1_simpleDbAssertDataIdInRange[];

static void _InitDB(RgSimpleDB *pDB, int capacity, int entry_size);
static void _ClearDB(RgSimpleDB *pDB);
static void _DisposeDB(RgSimpleDB *pDB);
static int _GetDataID(RgSimpleDB *pDB, const char *pszName);
static int _GetDataSize(RgSimpleDB *pDB);
static void _EntryDB(RgSimpleDB *pDB, void *pDat, const char *pszName);
static void *_GetDataDB(RgSimpleDB *pDB, int nDataID);
static char *_GetDataDBName(RgSimpleDB *pDB, int nDataID);

/* Allocates the data and name pointer arrays and one name buffer per slot. */
static void _InitDB(RgSimpleDB *pDB, int capacity, int entry_size) {
    int i;
    unsigned int pointer_array_size;

    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 35);
    }
    pDB->m_nNumOfData = 0;
    pointer_array_size = capacity * RG_SIMPLE_DB_ENTRY_STRIDE;
    pDB->m_nDataCapa = capacity;
    pDB->m_nEntrySize = entry_size;
    pDB->m_apData = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), pointer_array_size, x1_simpleDbSourcePath, 39);
    pDB->m_apName = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), pointer_array_size, x1_simpleDbSourcePath, 40);
    for (i = 0; i < capacity; i++) {
        pDB->m_apName[i] = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), entry_size, x1_simpleDbSourcePath, 42);
    }
}

/* Frees the stored data and resets the entry count. The name buffers are kept. */
static void _ClearDB(RgSimpleDB *pDB) {
    int i;

    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 50);
    }
    for (i = 0; i < pDB->m_nNumOfData; i++) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pDB->m_apData[i], x1_simpleDbSourcePath, 52);
    }
    pDB->m_nNumOfData = 0;
}

/* Frees the stored data, the name buffers and both pointer arrays. */
static void _DisposeDB(RgSimpleDB *pDB) {
    int i;

    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 60);
    }
    for (i = 0; i < pDB->m_nNumOfData; i++) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pDB->m_apData[i], x1_simpleDbSourcePath, 63);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pDB->m_apData, x1_simpleDbSourcePath, 64);
    pDB->m_apData = 0;
    for (i = 0; i < pDB->m_nDataCapa; i++) {
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pDB->m_apName[i], x1_simpleDbSourcePath, 68);
    }
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pDB->m_apName, x1_simpleDbSourcePath, 69);
    pDB->m_apName = 0;
}

/* Returns the index of the entry named pszName, or -1 when there is none. */
static int _GetDataID(RgSimpleDB *pDB, const char *pszName) {
    int i;

    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 80);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_simpleDbAssertNameNotNil, x1_simpleDbSourcePath, 81);
    }
    for (i = 0; i < pDB->m_nNumOfData; i++) {
        if (strcmp(pDB->m_apName[i], pszName) == 0) {
            return i;
        }
    }
    return -1;
}

static int _GetDataSize(RgSimpleDB *pDB) {
    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 94);
    }
    return pDB->m_nNumOfData;
}

/* Appends pDat under pszName. Asserts that the name is new and that there is room. */
static void _EntryDB(RgSimpleDB *pDB, void *pDat, const char *pszName) {
    int nIndex;

    nIndex = pDB->m_nNumOfData;
    if (pDat == 0) {
        x1_assert_prog(x1_simpleDbAssertDatNotNil, x1_simpleDbSourcePath, 105);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_simpleDbAssertNameNotNil, x1_simpleDbSourcePath, 106);
    }
    if (!(pDB->m_nNumOfData < pDB->m_nDataCapa)) {
        x1_assert_prog(x1_simpleDbAssertNumOfDataBelowCapacity, x1_simpleDbSourcePath, 107);
    }
    if (_GetDataID(pDB, pszName) >= 0) {
        x1_XrgLog(x1_simpleDbAlreadyEntriedNameFormat, x1_simpleDbSourcePath, 111, pszName);
        x1_assert_prog(x1_simpleDbAssertZero, x1_simpleDbSourcePath, 112);
    }
    pDB->m_apData[nIndex] = pDat;
    strncpy(pDB->m_apName[nIndex], pszName, pDB->m_nEntrySize - 1);
    pDB->m_apName[nIndex][pDB->m_nEntrySize - 1] = 0;
    pDB->m_nNumOfData++;
}

static void *_GetDataDB(RgSimpleDB *pDB, int nDataID) {
    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 130);
    }
    if (!(0 <= nDataID && nDataID < pDB->m_nNumOfData)) {
        x1_assert_prog(x1_simpleDbAssertDataIdInRange, x1_simpleDbSourcePath, 131);
    }
    return pDB->m_apData[nDataID];
}

static char *_GetDataDBName(RgSimpleDB *pDB, int nDataID) {
    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 138);
    }
    if (!(0 <= nDataID && nDataID < pDB->m_nNumOfData)) {
        x1_assert_prog(x1_simpleDbAssertDataIdInRange, x1_simpleDbSourcePath, 139);
    }
    return pDB->m_apName[nDataID];
}

/* Allocates a database with capacity slots and name buffers of entry_size bytes. */
RgSimpleDB *x1_CreateRgSimpleDB(int capacity, int entry_size) {
    RgSimpleDB *pDB;

    pDB = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgSimpleDB), x1_simpleDbSourcePath, 151);
    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 152);
    }
    _InitDB(pDB, capacity, entry_size);
    return pDB;
}

/* Frees the database and its storage. */
void x1_DisposeRgSimpleDB(RgSimpleDB *pDB) {
    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 158);
    }
    _DisposeDB(pDB);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pDB, x1_simpleDbSourcePath, 160);
}

int x1_RgSimpleDBFind(RgSimpleDB *pDB, const char *pszName) {
    return _GetDataID(pDB, pszName);
}

int x1_RgSimpleDBSize(RgSimpleDB *pDB) {
    return _GetDataSize(pDB);
}

void *x1_RgSimpleDBGet(RgSimpleDB *pDB, int nDataID) {
    return _GetDataDB(pDB, nDataID);
}

char *x1_RgSimpleDBGetName(RgSimpleDB *pDB, int nDataID) {
    return _GetDataDBName(pDB, nDataID);
}

void x1_RgSimpleDBEntry(RgSimpleDB *pDB, void *pDat, const char *pszName) {
    _EntryDB(pDB, pDat, pszName);
}

void x1_RgSimpleDBClear(RgSimpleDB *pDB) {
    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 207);
    }
    _ClearDB(pDB);
}

extern const char x1_simpleDbDumpHeaderFormat[];
/* Bound to the assembler name simpleDbDumpEntryFormat, which is defined below. */
extern const char rgSimpleDBDumpFormat[] __asm__("simpleDbDumpEntryFormat");

/* Logs the database header and each entry's index, name and data pointer. */
void x1_RgSimpleDBDump(RgSimpleDB *pDB) {
    int i;

    if (pDB == 0) {
        x1_assert_prog(x1_simpleDbAssertDbNotNil, x1_simpleDbSourcePath, 218);
    }
    x1_XrgLog(x1_simpleDbDumpHeaderFormat, x1_simpleDbSourcePath, 220, pDB);
    for (i = 0; i < pDB->m_nNumOfData; ++i) {
        x1_XrgLog(rgSimpleDBDumpFormat, x1_simpleDbSourcePath, 222, i, pDB->m_apName[i], pDB->m_apData[i]);
    }
}

const char x1_simpleDbAssertDbNotNil[16] = "pDB != NIL";

const char x1_simpleDbSourcePath[24] = "../rg_simple_db.euc.c";

const char x1_simpleDbAssertNameNotNil[16] = "pszName != NIL";

const char x1_simpleDbAssertDatNotNil[16] = "pDat != NIL";

const char x1_simpleDbAssertNumOfDataBelowCapacity[40] = "pDB->m_nNumOfData < pDB->m_nDataCapa";

const char x1_simpleDbAlreadyEntriedNameFormat[40] = "\n***** already entried name '%s'\n\n";

const char x1_simpleDbAssertZero[8] = "0";

const char x1_simpleDbAssertDataIdInRange[48] = "0 <= nDataID && nDataID < pDB->m_nNumOfData";

const char x1_simpleDbDumpHeaderFormat[16] = "data base - %p\n";

const char x1_simpleDbDumpEntryFormat[24] = "data %d : %s (%p)\n";
