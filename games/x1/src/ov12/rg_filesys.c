/*
 * OV12 original TU 65: 0x00a33bf8..0x00a34c68 (16 functions)
 */
#include "common.h"
#include "ov12/assert_prog.h"
#include "ov12/rg_filesys.h"
#include "ov12/rg_heap.h"
#include "ov12/rg_singleton_id.h"
#include "rg_filesys.h"
#include "ov12/rg_vector.h"
#include "ov12/rg_error.h"
#include "ov12/xrg_v_log.h"
#include "ov12/rg_linkdata.h"
#include "x1_xrg_models.h"
#include "ov12/xrg_cdread.h"
#include "ov12/xrg_filesys_mode.h"

#define PREPARE_MAX 4

/* RgFileSysData::mode: how the record owns its data. */
#define FILE_MODE_NORMAL 0
#define FILE_MODE_DUP 1
#define FILE_MODE_PREPARED 2

#define PREPARED_REF_COUNT 2
#define FILE_NAME_LEN 64 /* longest name RgFileSysRead accepts, with the terminator */
#define FILE_PATH_LEN 128
#define FILE_VECTOR_CAPACITY 0x80

struct RgFileSys {
    void *files;
    RgFileSysData *prepared_files[PREPARE_MAX];
    unsigned int prepared_count;
};

/*
 * The out parameter _FindInPrepare fills when it locates
 * pszName inside the first prepared link archive: the archive's own record
 * (to bump its reference count), the payload pointer RgLinkDataGet returned,
 * and a size RgFileSysRead stores as-is into the new record.
 */
typedef struct RgFileSysLinkFound {
    RgFileSysData *dupOf;
    void *data;
    unsigned int size;
} RgFileSysLinkFound;

/* Defined here: the assert and log strings below the helpers. */
extern const char x1_fileSysAssertNameNotNil[];
extern const char x1_fileSysAssertFileNameNotNil[];
extern const char x1_fileSysLinkDataTypeName[];
extern const char x1_fileSysNotLinkDataFormat[];

static int _FindInPrepare(RgFileSys *pSys, const char *pszFile, RgFileSysLinkFound *pFound);
static void _WrapperDestruct(void *object);

/* Allocates a file record from the heap and marks it as allocated. */
static RgFileSysData *_AllocFile(void) {
    RgFileSysData *pFile;

    pFile = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgFileSysData), x1_rg_filesys_source_file, 61);
    pFile->allocated = 1;
    return pFile;
}

/* Returns the file record named pszName in the system's file vector, or 0. */
static RgFileSysData *_FindFile(RgFileSys *pSys, const char *pszName) {
    RgFileSysData *found;
    unsigned int index;
    unsigned int count;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 74);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_fileSysAssertNameNotNil, x1_rg_filesys_source_file, 75);
    }
    count = x1_RgVectorSize(pSys->files);
    for (index = 0; index < count; index++) {
        found = x1_RgVectorIndex(pSys->files, index, x1_rg_filesys_source_file, 78);
        if (strcmp(found->name, pszName) == 0) {
            return found;
        }
    }
    return 0;
}

const char x1_rg_filesys_source_file[24] = "../rg_filesys.euc.c";

const char x1_pSys_not_nil[16] = "pSys != NIL";

const char x1_fileSysAssertNameNotNil[16] = "pszName != NIL";

const char x1_fileSysFreeFormat[32] = "free -> %s (mode=%d ref=%d)\n";

const char x1_fileSysAssertNameLengthWithinLimit[32] = "strlen(pszName) <= NAME_LEN";

const char x1_fileSysAssertFileNotNil[16] = "pFile != NIL";

const char x1_fileSysNormalReadOfPreparedFormat[40] = "read prepare data by normal read %s";

const char x1_fileSysAssertOriginalNotNil[16] = "pOrg != NIL";

const char x1_fileSysAssertDuplicateBufNotNil[32] = "pDup->common.m_pBuf != NIL";

const char x1_prepare_count_check[40] = "pSys->m_uPrepareNum < PREPARE_MAX";

const char x1_fileSysAssertPrepareNotNil[16] = "pPrepare != NIL";

const char x1_fileSysPrepareReferencedFormat[32] = "prepare '%s' is referenced (%d)";

const char x1_fileSysPrepareCollectDisposeFormat[32] = "prepare '%s' collect dispose";

const char x1_fileSysAssertBufNotNil[16] = "pBuf != NIL";

const char x1_fileSysOnMemoryAlreadyLoadedFormat[48] = "RgFileSysOnMemory failure (already loaded %s)\n";

const char x1_fileSysOnMemoryLogFormat[40] = "RG_FILESYS : on memory (%s %p:%d)\n";

const char x1_fileSysAssertSysNotNil[24] = "pFile->m_pSys != NIL";

const char x1_fileSysAssertOrgNotNil[24] = "pFile->m_pOrg != NIL";

const char x1_fileSysUnknownErrorFormat[40] = "unknown filesys error (%s) call NIS!";

const char x1_fileSysDumpHeaderFormat[48] = "************* file sys (file=%d) *************\n";

const char x1_fileSysDumpEntryFormat[24] = "[%s]:ptr=%p alloc=%d\n";

const char x1_fileSysDumpNormalFormat[16] = "  normal\n";

const char x1_fileSysDumpDuplicateFormat[16] = "  dup org=%p\n";

const char x1_fileSysDumpPrepareFormat[16] = "  prepare\n";

/* Returns pFile when it is in the system's file vector, or 0. */
static RgFileSysData *_FindFileObj(RgFileSys *pSys, RgFileSysData *pFile) {
    RgFileSysData *found;
    unsigned int index;
    unsigned int count;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 90);
    }
    count = x1_RgVectorSize(pSys->files);
    for (index = 0; index < count; index++) {
        found = x1_RgVectorIndex(pSys->files, index, x1_rg_filesys_source_file, 93);
        if (found == pFile) {
            return found;
        }
    }
    return 0;
}

/*
 * Looks up the base name of pszFile in the first prepared link archive. On a hit,
 * fills *pFound when it is not null and returns 1.
 */
static int _FindInPrepare(RgFileSys *pSys, const char *pszFile, RgFileSysLinkFound *pFound) {
    RgFileSysData *pArchive;
    const char *pLast;
    char szName[FILE_PATH_LEN];
    RgLinkData linkData;
    RgFileSys *sys = pSys;
    unsigned int index;
    const char *p;
    void *payload;
    unsigned int size;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 114);
    }
    if (pszFile == 0) {
        x1_assert_prog(x1_fileSysAssertFileNameNotNil, x1_rg_filesys_source_file, 115);
    }
    pLast = 0;
    for (p = pszFile; *p != 0; p++) {
        if (*p == '\\' || *p == '/') {
            pLast = p;
        }
    }
    if (pLast != 0) {
        strcpy(szName, pLast + 1);
    } else {
        strcpy(szName, pszFile);
    }
    for (index = 0; index < sys->prepared_count; index++) {
        pArchive = sys->prepared_files[index];
        x1_InitRgLinkData(&linkData, pArchive->data);
        if (x1_RgLinkDataMatchDataName(&linkData, x1_fileSysLinkDataTypeName) == 0) {
            x1_RgError(x1_fileSysNotLinkDataFormat, x1_rg_filesys_source_file, 137, pArchive->name);
        }
        payload = x1_RgLinkDataGet(&linkData, szName);
        size = x1_RgLinkDataGetSize(&linkData, szName);
        if (payload != 0 && size != 0) {
            if (pFound != 0) {
                pFound->dupOf = pArchive;
                pFound->data = payload;
                pFound->size = size;
            }
            return 1;
        }
        return 0;
    }
    return 0;
}

static void _InitFileSys(RgFileSys *pSys) {
    void *files;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 156);
    }
    files = x1_CreateRgVector(FILE_VECTOR_CAPACITY, x1_rg_filesys_source_file, 157);
    pSys->prepared_count = 0;
    pSys->files = files;
}

/* Destroys a file system: clears its files, then frees its vector and record. */
static void _WrapperDestruct(void *object) {
    RgFileSys *pSys = object;

    x1_RgFileSysClear(pSys);
    x1_DisposeRgVector(pSys->files, x1_rg_filesys_source_file, 195);
    x1_RgHeapFree(x1_InstanceOfRgHeap(), pSys, x1_rg_filesys_source_file, 196);
}

/* Returns the file system singleton, creating and registering it on first use. */
RgFileSys *x1_InstanceOfRgFileSys(void) {
    RgFileSys *pSys;

    pSys = x1_RgSingletonIDGet(RG_SINGLETON_FILESYS);
    if (pSys == 0) {
        pSys = x1_RgHeapAlloc(x1_InstanceOfRgHeap(), sizeof(RgFileSys), x1_rg_filesys_source_file, 205);
        _InitFileSys(pSys);
        x1_RgSingletonIDEntry(RG_SINGLETON_FILESYS, pSys, _WrapperDestruct);
    }
    return pSys;
}

/* Frees every file record in the system and empties its file vector. */
void x1_RgFileSysClear(RgFileSys *pSys) {
    void *files;
    unsigned int index;
    unsigned int count;
    RgFileSysData *found;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 222);
    }
    files = pSys->files;
    count = x1_RgVectorSize(files);
    for (index = 0; index < count; index++) {
        found = x1_RgVectorIndex(files, index, x1_rg_filesys_source_file, 226);
        x1_XrgLog(x1_fileSysFreeFormat, x1_rg_filesys_source_file, 227, found->name, found->mode, found->ref_count);
        x1_XrgFileSysFree(found->data, x1_rg_filesys_source_file, 228);
        x1_RgHeapFree(x1_InstanceOfRgHeap(), found, x1_rg_filesys_source_file, 229);
    }
    x1_RgVectorClear(files);
}

/*
 * Returns a file record for pszName. A name held by a prepared link archive gives
 * a duplicate of that entry. Otherwise an unloaded file is read from disk under
 * pszRoot, and a loaded one is returned with its reference count raised. Returns 0
 * when the file cannot be read.
 */
RgFileSysData *x1_RgFileSysRead(RgFileSys *pSys, const char *pszName, const char *pszRoot) {
    RgFileSysLinkFound found;
    RgFileSysData *pFile;
    RgFileSysData *pDup;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 274);
    }
    if (!(strlen(pszName) < FILE_NAME_LEN)) {
        x1_assert_prog(x1_fileSysAssertNameLengthWithinLimit, x1_rg_filesys_source_file, 275);
    }
    if (_FindInPrepare(pSys, pszName, &found) != 0) {
        pDup = _AllocFile();
        pDup->dupOf = found.dupOf;
        pDup->size = found.size;
        pDup->ref_count = 1;
        pDup->data = found.data;
        pDup->owner = pSys;
        found.dupOf->ref_count++;
        pDup->mode = FILE_MODE_DUP;
        pDup->allocated = 0;
        strcpy(pDup->name, pszName);
        return pDup;
    }
    pFile = _FindFile(pSys, pszName);
    if (pFile == 0) {
        char szPath[FILE_PATH_LEN];
        unsigned int size;
        unsigned int alignSize;
        void *pBuf;

        if (pszRoot != 0) {
            strcat(strcpy(szPath, pszRoot), pszName);
        } else {
            strcpy(szPath, pszName);
        }
        pFile = _AllocFile();
        if (pFile == 0) {
            x1_assert_prog(x1_fileSysAssertFileNotNil, x1_rg_filesys_source_file, 317);
        }
        size = x1_XrgCdFileSize(szPath);
        pFile->size = size;
        if (size == 0) {
            return 0;
        }
        alignSize = x1_XrgCdFileAlignmentSize(size);
        pBuf = x1_XrgFileSysAlloc(alignSize, x1_rg_filesys_source_file, 326);
        pFile->data = pBuf;
        memset(pBuf, 0, alignSize);
        if (x1_XrgCdFileRead(szPath, pFile->data) == 0) {
            x1_RgHeapFree(x1_InstanceOfRgHeap(), pFile, x1_rg_filesys_source_file, 333);
            return 0;
        }
        strncpy(pFile->name, pszName, FILE_NAME_LEN - 1);
        x1_xrg_models_file_read(szPath, pFile->data);
        pFile->owner = pSys;
        pFile->mode = FILE_MODE_NORMAL;
        pFile->ref_count = 1;
        pFile->dupOf = 0;
        x1_RgVectorPush(pSys->files, pFile);
        return pFile;
    }
    /* Reuse the loaded record. A prepared file must not be read normally. */
    switch (pFile->mode) {
    case FILE_MODE_NORMAL:
    case FILE_MODE_DUP: pFile->ref_count++; break;
    case FILE_MODE_PREPARED:
        x1_RgError(x1_fileSysNormalReadOfPreparedFormat, x1_rg_filesys_source_file, 356, pFile->name);
        break;
    }
    return pFile;
}

/* Returns a new record with its own copy of the data of file pszName. */
RgFileSysData *x1_RgFileSysDup(RgFileSys *pSys, const char *pszName, const char *pszRoot) {
    RgFileSys *owner;
    RgFileSysData *pOrg;
    unsigned int size;
    RgFileSysData *pDup;
    void *pBuf;

    pOrg = x1_RgFileSysRead(pSys, pszName, pszRoot);
    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 372);
    }
    if (pOrg == 0) {
        x1_assert_prog(x1_fileSysAssertOriginalNotNil, x1_rg_filesys_source_file, 373);
    }
    pDup = _AllocFile();
    size = pOrg->size;
    pDup->size = size;
    pBuf = x1_XrgFileSysAlloc(pOrg->size, x1_rg_filesys_source_file, 384);
    pDup->data = pBuf;
    if (pBuf == 0) {
        x1_assert_prog(x1_fileSysAssertDuplicateBufNotNil, x1_rg_filesys_source_file, 385);
    }
    memcpy(pDup->data, pOrg->data, pOrg->size);
    x1_xrg_models_file_copied(pOrg->data, pDup->data);
    pDup->ref_count = 1;
    strcpy(pDup->name, pOrg->name);
    owner = pOrg->owner;
    pDup->dupOf = pOrg;
    pDup->mode = FILE_MODE_DUP;
    pDup->owner = owner;
    return pDup;
}

/* Reads file pszName and keeps it as a prepared file, up to PREPARE_MAX of them. */
void x1_RgFileSysPrepareFile(RgFileSys *pSys, const char *pszName, const char *pszRoot) {
    RgFileSysData *pFile;

    if (pSys == 0)
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 413);

    pFile = x1_RgFileSysRead(pSys, pszName, pszRoot);
    if (pFile == 0)
        return;

    if (!(pSys->prepared_count < PREPARE_MAX)) {
        x1_assert_prog(x1_prepare_count_check, x1_rg_filesys_source_file, 422);
    }

    pSys->prepared_files[pSys->prepared_count++] = (pFile->mode = FILE_MODE_PREPARED, pFile);
    pFile->ref_count = PREPARED_REF_COUNT;
}

/* Releases every prepared file and empties the prepared list. Warns about files that are still referenced. */
void x1_RgFileSysDisposePrepares(RgFileSys *pSys) {
    unsigned int index;
    RgFileSysData *pPrepare;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 434);
    }
    for (index = 0; index < pSys->prepared_count; index++) {
        pPrepare = pSys->prepared_files[index];
        if (pPrepare == 0) {
            x1_assert_prog(x1_fileSysAssertPrepareNotNil, x1_rg_filesys_source_file, 438);
        }
        if (pPrepare->ref_count != PREPARED_REF_COUNT) {
            x1_RgWarn(x1_fileSysPrepareReferencedFormat, x1_rg_filesys_source_file, 440, pPrepare->name, pPrepare->ref_count);
        } else {
            x1_RgWarn(x1_fileSysPrepareCollectDisposeFormat, x1_rg_filesys_source_file, 442, pPrepare->name);
        }
        pPrepare->ref_count = 0;
        x1_DisposeRgFileSysData_sub(pPrepare, x1_rg_filesys_source_file, 445);
    }
    pSys->prepared_count = 0;
}

/* Registers pszName as a file whose data is already in pBuf, and logs it. Errors if the name is loaded. */
RgFileSysData *x1_RgFileSysOnMemory(RgFileSys *pSys, const char *pszName, void *pBuf, unsigned int nSize) {
    RgFileSysData *pFile;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 460);
    }
    if (pBuf == 0) {
        x1_assert_prog(x1_fileSysAssertBufNotNil, x1_rg_filesys_source_file, 461);
    }
    if (pszName == 0) {
        x1_assert_prog(x1_fileSysAssertNameNotNil, x1_rg_filesys_source_file, 462);
    }
    if (_FindFile(pSys, pszName) != 0) {
        x1_RgError(x1_fileSysOnMemoryAlreadyLoadedFormat, x1_rg_filesys_source_file, 467, pszName);
    }
    pFile = _AllocFile();
    pFile->data = pBuf;
    pFile->size = nSize;
    pFile->owner = pSys;
    pFile->ref_count = 1;
    pFile->mode = FILE_MODE_NORMAL;
    pFile->allocated = 0;
    pFile->dupOf = 0;
    strcpy(pFile->name, pszName);
    x1_RgVectorPush(pSys->files, pFile);
    x1_XrgLog(x1_fileSysOnMemoryLogFormat, x1_rg_filesys_source_file, 479, pszName, pBuf, nSize);
    return pFile;
}

/* Drops one reference to pFile. The record, and its data when it was allocated, are freed when none remain. */
void x1_DisposeRgFileSysData_sub(RgFileSysData *pFile, const char *source_file, int line) {
    if (pFile == 0) {
        x1_assert_prog(x1_fileSysAssertFileNotNil, source_file, line);
    }
    if (pFile->owner == 0) {
        x1_assert_prog(x1_fileSysAssertSysNotNil, x1_rg_filesys_source_file, 494);
    }
    if (pFile->mode == FILE_MODE_DUP) {
        if (pFile->dupOf == 0) {
            x1_assert_prog(x1_fileSysAssertOrgNotNil, x1_rg_filesys_source_file, 502);
        }
        x1_DisposeRgFileSysData_sub(pFile->dupOf, source_file, line);
        pFile->ref_count--;
        if (pFile->ref_count == 0) {
            if (pFile->data != 0 && pFile->allocated != 0) {
                x1_XrgFileSysFree(pFile->data, source_file, line);
            }
            x1_RgHeapFree(x1_InstanceOfRgHeap(), pFile, source_file, line);
        }
        return;
    }
    /* A prepared file leaves its owner's list once it has no references left. */
    if (pFile->mode == FILE_MODE_PREPARED) {
        if (_FindFileObj(pFile->owner, pFile) == 0) {
            x1_RgError(x1_fileSysUnknownErrorFormat, x1_rg_filesys_source_file, 522, pFile->name);
        }
        if (pFile->ref_count != 0) {
            pFile->ref_count--;
        } else {
            if (pFile->data != 0 && pFile->allocated != 0) {
                x1_XrgFileSysFree(pFile->data, source_file, line);
            }
            x1_RgVectorRemove(pFile->owner->files, pFile, x1_rg_filesys_source_file, 539);
            x1_RgHeapFree(x1_InstanceOfRgHeap(), pFile, source_file, line);
        }
        return;
    }
    if (_FindFileObj(pFile->owner, pFile) == 0) {
        x1_RgError(x1_fileSysUnknownErrorFormat, x1_rg_filesys_source_file, 551, pFile->name);
    }
    pFile->ref_count--;
    if (pFile->ref_count == 0) {
        if (pFile->data != 0 && pFile->allocated != 0) {
            x1_XrgFileSysFree(pFile->data, source_file, line);
        }
        x1_RgVectorRemove(pFile->owner->files, pFile, x1_rg_filesys_source_file, 565);
        x1_RgHeapFree(x1_InstanceOfRgHeap(), pFile, source_file, line);
    }
}

/* Returns the name of a file record. */
char *x1_RgFileSysDataGetName(RgFileSysData *pFile) {
    if (pFile == 0) {
        x1_assert_prog(x1_fileSysAssertFileNotNil, x1_rg_filesys_source_file, 584);
    }

    return pFile->name;
}

/* Logs every file record in the system with its name, address, allocation flag and kind. */
void x1_RgFileSysDump(RgFileSys *pSys) {
    unsigned int index;
    unsigned int count;
    RgFileSysData *found;

    if (pSys == 0) {
        x1_assert_prog(x1_pSys_not_nil, x1_rg_filesys_source_file, 596);
    }
    count = x1_RgVectorSize(pSys->files);
    x1_XrgLog(x1_fileSysDumpHeaderFormat, x1_rg_filesys_source_file, 599, count);
    for (index = 0; index < count; index++) {
        found = x1_RgVectorIndex(pSys->files, index, x1_rg_filesys_source_file, 601);
        x1_XrgLog(x1_fileSysDumpEntryFormat, x1_rg_filesys_source_file, 602, found->name, found, found->allocated);
        switch (found->mode) {
        case FILE_MODE_NORMAL: x1_XrgLog(x1_fileSysDumpNormalFormat, x1_rg_filesys_source_file, 605); break;
        case FILE_MODE_DUP: x1_XrgLog(x1_fileSysDumpDuplicateFormat, x1_rg_filesys_source_file, 608, found->dupOf); break;
        case FILE_MODE_PREPARED: x1_XrgLog(x1_fileSysDumpPrepareFormat, x1_rg_filesys_source_file, 611); break;
        }
    }
}

const char x1_fileSysAssertFileNameNotNil[16] = "pszFile != NIL";

const char x1_fileSysLinkDataTypeName[8] = "NLNK";

const char x1_fileSysNotLinkDataFormat[24] = "%s is not nlink data";
