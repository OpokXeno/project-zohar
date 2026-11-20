#include "common.h"
#include "shared.h"
#include "main/sef.h"
#include "main/sm_initilize.h"
#include "main/srs.h"
#include "main/sv_get_image_item.h"
#include "main/xgl_cd.h"
#include "main/xgl_debug_file.h"
#include "main/res_get_path.h"


void x2_srsSetLoadMode(int load_mode);
static int _nRead;

#define SRS_EFFECT2_INDEX_ROWS 117 /* _srsEffect2IndexTbl */
#define SRS_PATH_LENGTH 256        /* resolved file path and view path */
#define SRS_SECTOR_SIZE 2048       /* CD file lengths are rounded up to this */
/* File kinds returned by srsGetEffectFileKind: none, a .esp file or a .esd file. */
enum SrsEffectFileKind { SRS_EFFECT_FILE_NONE = 0, SRS_EFFECT_FILE_ESP = 1, SRS_EFFECT_FILE_ESD = 2 };
/* sceOpen flags and sceLseek origins used by the host loader. */
#define SRS_OPEN_RDONLY 1
#define SRS_OPEN_MODE_READ_ALL 0444 /* file mode bits passed to sceOpen (292) */
#define SRS_SEEK_SET 0
#define SRS_SEEK_END 2
/* xglCdReadFile completion callback: the read finished. */
#define SRS_CD_READ_COMPLETE 4
/* xglCdReadFile result that asks for the read to be retried in mode 1. */
#define SRS_CD_READ_RETRY -3
/* svAddImageMapper "height" (the fourth argument) registered for each resource. */
#define SRS_MAPPER_HEIGHT_IMAGE 3000
#define SRS_MAPPER_HEIGHT_EFFECT_IMAGE 3100
#define SRS_MAPPER_HEIGHT_WEAPON 2000
#define SRS_MAPPER_HEIGHT_COMBO 2100
#define SRS_MAPPER_HEIGHT_BATTLE_IMAGE 3400
#define SRS_MAPPER_HEIGHT_CF_IMAGE 3500
#define SRS_MAPPER_HEIGHT_EFFECT 3600
#define SRS_MAPPER_HEIGHT_WAIT_SLOT 2000 /* srsRecordTable wait-slot records, the weapon effects' height */
/*
 * Effect number ranges (first number and count). Each range resolves to one
 * of the SrsResourceType categories in srsAnalyzeEftNo/srsGetEffectType.
 */
#define SRS_EFFECT_COMMON_FIRST 2600 /* default.esp */
/* Weapon effects 2900..2998 share the data of effects 100 lower. */
#define SRS_EFFECT_WEAPON_ALT_FIRST 2900
#define SRS_EFFECT_WEAPON_ALT_COUNT 99
#define SRS_EFFECT_WEAPON_ALT_OFFSET 100
/* effectType written by srsAnalyzeEftNo for .esd effects (also its initial value). */
#define SRS_EFFECT_TYPE_ESD 9

extern int sceOpen(const char *path, int flags, ...);
extern int sceLseek(int descriptor, int offset, int whence);
extern int sceRead(int descriptor, void *buffer, int bytes);
extern int sceClose(int descriptor);
char x2_srsViewPath[SRS_PATH_LENGTH] = "";
extern signed char _srsEffect2IndexTbl[SRS_EFFECT2_INDEX_ROWS];

/* Classifies an effect key from its index (bits 12-21) and kind (bits 28-29):
 * 2 for an .esd effect, 1 for an .esp effect, 0 for none. */
int x2_srsGetEffectFileKind(int index, int kind) {
    int esdCategory = SRS_EFFECT_FILE_ESD;

    if (kind == 2) {
        return SRS_EFFECT_FILE_ESD;
    }
    if (kind == 1) {
        if (index == 200) {
            return SRS_EFFECT_FILE_NONE;
        }
        return ((u32)(index - 300) < 150U) ? kind : esdCategory;
    }
    if ((u32)(index - 1) < 10U) {
        return SRS_EFFECT_FILE_ESP;
    }
    if ((u32)(index - 101) < 3U) {
        return SRS_EFFECT_FILE_ESP;
    }
    if ((u32)(index - 500) < 300U) {
        return SRS_EFFECT_FILE_ESP;
    }
    return ((u32)(index - 300) < 100U) ? SRS_EFFECT_FILE_NONE : esdCategory;
}

int x2_srsLoadMode = 0;
int x2_srsEffectStamp = 0;
char x2_srsPrefixEe[8] = "ee";
char x2_srsPrefixCe[8] = "ce";
char x2_srsPrefixPe[8] = "pe";
char *x2_srsEffectKindPrefix[4] = {x2_srsPrefixPe, x2_srsPrefixCe, x2_srsPrefixEe, 0};

/* Formats the effect stem into buffer: the kind prefix from
 * srsEffectKindPrefix, the index as three digits, and, when withSubNo is
 * nonzero, an underscore and the low ten bits of the key as three digits. A
 * negative key prints "bad effect no:%d" instead. */
void x2_srsFormatEffectStem(int effectNo, char *buffer, int withSubNo) {
    int effectKind = (effectNo >> 28) & 3;
    int effectIndex = (effectNo >> 12) & 0x3ff;
    int effectSub = effectNo & 0x3ff;

    if (effectNo < 0) {
        sprintf(buffer, "bad effect no:%d", effectNo);
        return;
    }
    if (withSubNo != 0) {
        sprintf(buffer, "%s%03d_%03d", x2_srsEffectKindPrefix[effectKind], effectIndex, effectSub);
        return;
    }
    sprintf(buffer, "%s%03d", x2_srsEffectKindPrefix[effectKind], effectIndex);
}

static char srsEffectStemBuffer[16];

/* Returns the effect stem with its sub number, in srsEffectStemBuffer. */
char *x2_srsGetEffectStem(int effectNo) {
    x2_srsFormatEffectStem(effectNo, srsEffectStemBuffer, 1);
    return srsEffectStemBuffer;
}

static char srsEftNameBuffer[256];

/* Writes *charNo (the kind, for an .esp effect) and *effectType, and returns
 * the file name of the effect's .esp or .esd file, or 0 when it has none. */
char *x2_srsAnalyzeEftNo(int effectNo, int *charNo, int *effectType) {
    char *name = 0;
    int effectKind = (effectNo >> 28) & 3;
    int effectIndex = (effectNo >> 12) & 0x3ff;
    int fileKind;

    *charNo = 0;
    *effectType = SRS_EFFECT_TYPE_ESD;
    if (effectNo == 0) {
        return 0;
    }
    fileKind = x2_srsGetEffectFileKind(effectIndex, effectKind);
    switch (fileKind) {
    case SRS_EFFECT_FILE_NONE:
        *charNo = 0;
        *effectType = 0;
        break;
    case SRS_EFFECT_FILE_ESP:
        *charNo = effectKind;
        *effectType = fileKind;
        x2_srsFormatEffectStem(effectNo, srsEftNameBuffer, 0);
        strcat(srsEftNameBuffer, ".esp");
        name = srsEftNameBuffer;
        break;
    case SRS_EFFECT_FILE_ESD:
        *charNo = 0;
        *effectType = SRS_EFFECT_TYPE_ESD;
        x2_srsFormatEffectStem(effectNo, srsEftNameBuffer, 1);
        strcat(srsEftNameBuffer, ".esd");
        name = srsEftNameBuffer;
        break;
    }
    return name;
}

/* Stores the load mode as given: SRS_LOAD_MODE_CD, _HOST, _USB or _DEB. */
void x2_srsSetLoadMode(int load_mode) {
    x2_srsLoadMode = load_mode;
}

/* Returns the load mode set by srsSetLoadMode. */
int x2_srsGetLoadMode(void) {
    return x2_srsLoadMode;
}

void x2_srsSetViewPath(char *path) {
    strcpy(x2_srsViewPath, path);
}

/* Returns the view path set by srsSetViewPath. */
char *x2_srsGetViewPath(void) {
    return x2_srsViewPath;
}

/* Root text of each load mode, copied as one struct: "simajiri/" (CD, 9 chars
 * and the terminator), "host0:/home/xeno/work/" (host) and "usb0:/" (USB). */
typedef struct {
    char text[10];
} SrsCdRoot;

typedef struct {
    char text[23];
} SrsHostRoot;

typedef struct {
    char text[7];
} SrsUsbRoot;

/* Builds the resource path for the current load mode: CD "simajiri/" + fileName;
 * host "host0:/home/xeno/work/" or USB "usb0:/" + srsViewPath + fileName; DEB
 * srsViewPath + fileName. */
int x2_srsMakeFileName(char *buffer, const char *fileName) {
    if (fileName == 0) {
        buffer[0] = 0;
        return 0;
    }
    if (x2_srsLoadMode == SRS_LOAD_MODE_CD) {
        *(SrsCdRoot *)buffer = *(SrsCdRoot *)"simajiri/";
        strcat(buffer, fileName);
    } else if (x2_srsLoadMode == SRS_LOAD_MODE_HOST) {
        *(SrsHostRoot *)buffer = *(SrsHostRoot *)"host0:/home/xeno/work/";
        strcat(buffer, x2_srsViewPath);
        strcat(buffer, fileName);
    } else if (x2_srsLoadMode == SRS_LOAD_MODE_DEB) {
        strcpy(buffer, x2_srsViewPath);
        strcat(buffer, fileName);
    } else if (x2_srsLoadMode == SRS_LOAD_MODE_USB) {
        *(SrsUsbRoot *)buffer = *(SrsUsbRoot *)"usb0:/";
        strcat(buffer, x2_srsViewPath);
        strcat(buffer, fileName);
    }
    return 1;
}

/* Script-record state that scGetKeyRecord (sc_get.c) sets and sef.c reads: the
 * mode of the record found (SEF_START_MODE_* in sef.h), the group count of a
 * mode-0x3E record, the group key sefAdvanceGroupKey steps (a halfword), and
 * the entry of a mode-0x49 record (SefEntryHeader in sef.c). */
int x2_scKeyRecordMode = 0;
int x2_scKeyRecordGroupCount = 0;
/* Read and written as a halfword (sef.c declares it unsigned short). An unsigned short definition
 * leaves the two bytes after it to the alignment pad, and data_carve refuses that .sdata span. */
int x2_sefGroupKey = 0;
struct SefEntryHeader *x2_scKeyRecordEntry = 0;

/* Returns the file length, rounded up to a 2 KB sector, for the CD, host and
 * DEB load modes; 0 when the file cannot be opened, and 0 in USB mode (no
 * size query). */
int x2_srsGetFileLen(const char *fileName) {
    char path[SRS_PATH_LENGTH];
    int fileLen = 0;
    int descriptor;

    if (fileName == 0) {
        return 0;
    }
    if (x2_srsMakeFileName(path, fileName) != 0) {
        if (x2_srsLoadMode == SRS_LOAD_MODE_CD) {
            x2_srsChangeSeparator(path);
            fileLen = x2_xglCdGetFileSize(path);
            if (fileLen <= 0) {
                fileLen = 0;
            }
        } else if (x2_srsLoadMode == SRS_LOAD_MODE_HOST) {
            descriptor = sceOpen(path, SRS_OPEN_RDONLY, SRS_OPEN_MODE_READ_ALL);
            if (descriptor >= 0) {
                fileLen = sceLseek(descriptor, 0, SRS_SEEK_END);
                sceLseek(descriptor, 0, SRS_SEEK_SET);
                sceClose(descriptor);
            }
        } else if (x2_srsLoadMode == SRS_LOAD_MODE_DEB) {
            fileLen = x2_xglDebFileSize(path);
        }
    }
    if (fileLen <= 0) {
        return 0;
    }
    return (fileLen + (SRS_SECTOR_SIZE - 1)) & -SRS_SECTOR_SIZE;
}

void x2_srsChangeSeparator(char *path) {
    int index;

    if (path != 0) {
        for (index = 0; path[index] != '\0'; index++) {
            if (path[index] == '/')
                path[index] = '\\';
        }
    }
}

int x2_fileLoad(void *buffer, const char *name, int readMode) {
    char path[SRS_PATH_LENGTH];
    int size = 0;

    if (x2_srsMakeFileName(path, name) == 0) {
        return -1;
    }
    if (x2_srsLoadMode == SRS_LOAD_MODE_CD) {
        CdCompletionCallback *readCallback;
        int readResult;

        x2_srsChangeSeparator(path);
        size = x2_xglCdGetFileSize(path);
        if (size <= 0) {
            return -1;
        }
        readCallback = x2_srsCdReadCallback;
        _nRead++;
        readResult = x2_xglCdReadFile(path, buffer, readMode, readCallback);
        if (readResult == SRS_CD_READ_RETRY) {
            readResult = x2_xglCdReadFile(path, buffer, 1, readCallback);
            readMode = 1;
        }
        if (readResult > 0 && readMode == 0) {
            size = readResult;
            _nRead--;
            if (_nRead < 0) {
                _nRead = 0;
            }
        } else if (readResult < 0 && readMode == 0) {
            _nRead--;
        }
    } else if (x2_srsLoadMode == SRS_LOAD_MODE_HOST) {
        int descriptor = sceOpen(path, SRS_OPEN_RDONLY);

        if (descriptor < 0) {
            return -1;
        }
        size = sceLseek(descriptor, 0, SRS_SEEK_END);
        sceLseek(descriptor, 0, SRS_SEEK_SET);
        size = sceRead(descriptor, buffer, size);
        sceClose(descriptor);
        x2_sresDataMapping();
    } else if (x2_srsLoadMode == SRS_LOAD_MODE_DEB) {
        size = x2_xglDebFileSize(path);
        if (size <= 0) {
            return -1;
        }
        x2_xglDebFileRead(path, buffer);
        x2_sresDataMapping();
    } else if (x2_srsLoadMode == SRS_LOAD_MODE_USB) {
        size = x2_xglDebFileRead(path, buffer);
        if (size > 0) {
            x2_sresDataMapping();
        }
    }
    return size;
}

/* Loads a file with read mode 0 (fileLoad may retry it in mode 1). */
int x2_srsLoadFileSync(void *buffer, const char *name) {
    return x2_fileLoad(buffer, name, 0);
}

const char x2_srsEsdPathFormat[16] = "esd/%s.esd";
static char srsEsdNameBuffer[256];

/* Returns esd/<stem>.esd for a positive effect number, in srsEsdNameBuffer. */
char *x2_srsGetEffectName(int effectNo) {
    char stem[256];
    char *name;

    name = 0;
    if (effectNo > 0) {
        x2_srsFormatEffectStem(effectNo, stem, 1);
        sprintf(srsEsdNameBuffer, x2_srsEsdPathFormat, stem);
        name = srsEsdNameBuffer;
    }
    return name;
}

const char x2_srsEspPathFormat[16] = "esp/%s.esp";
static char srsEspNameBuffer[256];

/* Returns esp/<stem>.esp for a positive effect number, in srsEspNameBuffer. */
char *x2_srsGetEffectName2(int effectNo) {
    char stem[256];

    if (effectNo <= 0) {
        return 0;
    }
    x2_srsFormatEffectStem(effectNo, stem, 0);
    sprintf(srsEspNameBuffer, x2_srsEspPathFormat, stem);
    return srsEspNameBuffer;
}

/* Maps a kind-0 key whose index is 300..340 to slot (low nibble - 1); any
 * other key gives 100. */
int x2_srsGetEffectSlot(int effectKey) {
    int effectIndex;
    int slot;

    effectIndex = effectKey >> 12;
    slot = 100;
    if (((effectKey >> 28) & 3) == 0 && (unsigned int)((effectIndex & 0x3FF) - 300) < 41) {
        slot = (effectKey & 0xF) - 1;
    }
    return slot;
}

void x2_srsInitCdRead(void) {
    _nRead = 0;
}

/* Returns _nRead, the number of CD reads still counted. */
int x2_srsLeaveCdRead(void) {
    return _nRead;
}

/* Read-completion callback for xglCdReadFile. Code 4 finishes a read: _nRead
 * drops (never below 0) and sresDataMapping runs when none is left. Codes -1
 * and -2 drop _nRead the same way. */
void x2_srsCdReadCallback(int readStatus, int value, int tag) {
    int remaining;

    switch (readStatus) {
    case SRS_CD_READ_COMPLETE:
        remaining = _nRead - 1;
        if (remaining < 0) {
            remaining = 0;
        }
        _nRead = remaining;
        if (remaining == 0) {
            x2_sresDataMapping();
        }
        break;
    case -2:
    case -1:
        remaining = _nRead - 1;
        if (remaining >= 0) {
            goto store; /* store shared with the retry case (bgezl delay-slot store); if/else is if-converted to movn,
                           and a fall-through into the retry case recomputes _nRead - 1 and renumbers registers (both
                           tried) */
        }
        _nRead = 0;
        break;
    case SRS_CD_READ_RETRY:
        remaining = _nRead - 1;
    store:
        _nRead = remaining;
        break;
    case 0:
    case 1:
    case 2:
    case 3: break;
    }
}

int x2_srsLoadEffectData(void *buffer, int effectNo) {
    char *name;

    name = x2_srsGetEffectName(effectNo);
    if (name == 0) {
        return -1;
    }
    return x2_fileLoad(buffer, name, 1);
}

SrsTable x2_srsRecordTable = {0};

/* Clears the 58-record table srsRecordTable and srsEffectStamp. */
void x2_sresInitMemoryRes(void) {
    x2_srsEffectStamp = 0;
    memset(&x2_srsRecordTable, 0, sizeof(x2_srsRecordTable));
}

#define SRS_ESP_BUFFER_SIZE 0x28800 /* buffer of the effect package (record 0) */
/* An effect key: kind in bits 28..29, index in bits 12..21, sub number in bits 0..9. */
#define SRS_EFFECT_KEY(kind, index, sub) (((kind) << 28) | ((index) << 12) | (sub))
/* Index and sub number of the effect package's key (its kind is 1 for cfdef.esp, 0 for default.esp). */
#define SRS_ESP_PACKAGE_INDEX 999
#define SRS_ESP_PACKAGE_SUB 500
#define SRS_SLOT_BUFFER_SIZE 0x1C000  /* buffer of a wait-slot record */
#define SRS_BLOCK_BUFFER_SIZE 0x10000 /* buffer srsLoadEffectBlock gives wait slot 0 */

/* Loads an effect package file ("esp/cfdef.esp" when cfdef is set, else
 * "esp/default.esp") into the buffer of record 0 of srsRecordTable, allocating
 * it on first use. When the buffer already holds the package with the same key
 * and reload is 0, only its image mapper is registered again; otherwise the
 * file is read again. A failed first read clears the key and falls through
 * into that shared tail, so the file is read a second time. */
void x2_srsLoadEspFile(int reload, int cfdef) {
    const char *path;
    int key;

    if (cfdef != 0) {
        path = "esp/cfdef.esp";
    } else {
        path = "esp/default.esp";
    }
    key = cfdef ? SRS_EFFECT_KEY(1, SRS_ESP_PACKAGE_INDEX, SRS_ESP_PACKAGE_SUB)
                : SRS_EFFECT_KEY(0, SRS_ESP_PACKAGE_INDEX, SRS_ESP_PACKAGE_SUB);
    if (x2_srsRecordTable.package.handle == 0) {
        x2_srsRecordTable.package.handle = x2_smAlloc(SRS_ESP_BUFFER_SIZE);
        if (x2_srsRecordTable.package.handle == 0) {
            return;
        }
        x2_srsRecordTable.package.busy = 1;
        x2_srsRecordTable.package.key = key;
        if (x2_fileLoad(x2_srsRecordTable.package.handle, path, 0) >= 0) {
            if (cfdef != 0) {
                x2_xglCdWaitUntilIdle();
            }
            return;
        }
        x2_srsRecordTable.package.busy = 0;
        x2_srsRecordTable.package.key = 0;
        if (x2_srsRecordTable.package.handle == 0) {
            return;
        }
    }
    x2_svDeleteImageMapper(0);
    if (reload == 0 && x2_srsRecordTable.package.key == key) {
        x2_srsRecordTable.package.busy = 1;
        x2_sresDataMapping();
        return;
    }
    x2_srsRecordTable.package.busy = 1;
    x2_srsRecordTable.package.key = key;
    if (x2_fileLoad(x2_srsRecordTable.package.handle, path, 0) >= 0) {
        if (cfdef != 0) {
            x2_xglCdWaitUntilIdle();
        }
    } else {
        x2_srsRecordTable.package.busy = 0;
        x2_srsRecordTable.package.key = 0;
    }
}

/* Loads the default effect package. */
void x2_srsLoadDefaultEsp(void) {
    x2_srsLoadEspFile(0, 0);
}

/* Decodes an effect key: index = bits 12..21, kind = bits 28..29. Returns the
 * index when srsGetEffectFileKind accepts the pair, else 0. */
int x2_srsCheckEffectKey(int effectKey) {
    int index;
    int kind;

    index = (effectKey >> 0xC) & 0x3FF;
    kind = (effectKey >> 0x1C) & 3;
    if (x2_srsGetEffectFileKind(index, kind) != 1) {
        return 0;
    }
    return index;
}

/* Clears every wait-slot record (records 1..8) whose key index equals
 * index, releasing its image mapper and buffer first when it has one. */
void x2_srsReleaseSlotsByIndex(int index) {
    int keyIndex;
    int i;

    for (i = 0; i < SRS_WAIT_SLOT_COUNT; i++) {
        keyIndex = (x2_srsRecordTable.waitSlots[i].key >> 12) & 0x3FF;
        if (keyIndex != 0 && keyIndex == index) {
            if (x2_srsRecordTable.waitSlots[i].handle != 0) {
                x2_svDeleteImageMapper(i + 1);
                x2_smFree(x2_srsRecordTable.waitSlots[i].handle);
            }
            memset(&x2_srsRecordTable.waitSlots[i], 0, sizeof(SrsRecord));
        }
    }
}

/* Releases records 9..56 (image mapper i + 9): the buffer goes back to smFree
 * or GameResBlockFreeByBuffer by kind, then the record is cleared. */
void x2_srsReleaseEffectRecords(void) {
    int i;

    for (i = 0; i < SRS_SLOT_COUNT; i++) {
        if (x2_srsRecordTable.slots[i].handle != 0) {
            x2_svDeleteImageMapper(i + SRS_KEY_RECORD_COUNT);
            if (x2_srsRecordTable.slots[i].kind == SRS_KIND_SM_BLOCK) {
                x2_smFree(x2_srsRecordTable.slots[i].handle);
            } else if (x2_srsRecordTable.slots[i].kind == SRS_KIND_GAME_RES_BLOCK) {
                x2_GameResBlockFreeByBuffer(x2_srsRecordTable.slots[i].handle);
            }
            memset(&x2_srsRecordTable.slots[i], 0, sizeof(SrsRecord));
        }
    }
}

/* Releases every wait-slot record (records 1..8) that holds a buffer. */
void x2_srsReleaseAllSlots(void) {
    int i;

    for (i = 0; i < SRS_WAIT_SLOT_COUNT; i++) {
        if (x2_srsRecordTable.waitSlots[i].handle != 0) {
            x2_svDeleteImageMapper(i + 1);
            x2_smFree(x2_srsRecordTable.waitSlots[i].handle);
            memset(&x2_srsRecordTable.waitSlots[i], 0, sizeof(SrsRecord));
        }
    }
}

void x2_sresFreeReloaderMemory(void) {
    x2_srsReleaseAllSlots();
    x2_srsReleaseEffectRecords();
}

void x2_sresFreeMemoryRes(void) {
    x2_sresFreeReloaderMemory();
    if (x2_srsRecordTable.package.handle != 0) {
        x2_svDeleteImageMapper(0);
        x2_smFree(x2_srsRecordTable.package.handle);
        memset(&x2_srsRecordTable.package, 0, sizeof(SrsRecord));
    }
}

/* Registers the image mapper of every loaded record still flagged
 * busy (image mapper still owed): the effect package (mapper 0), the wait-slot
 * records (mappers 1..8, kind from key bits 28..29) and the effect records
 * (mappers 9..56). */
void x2_sresDataMapping(void) {
    /* svAddImageMapper reads only chunk[0]. Declared as void *chunk[1] (compiled 2026-11-18) the frame is
     * 64 bytes and the saves sit 16 bytes lower; the original reserves 0x20 bytes for it (an 80-byte frame). */
    void *chunk[8];
    int i;

    if (x2_srsRecordTable.package.handle != 0 && x2_srsRecordTable.package.busy != 0) {
        chunk[0] = x2_srsRecordTable.package.handle;
        x2_svAddImageMapper(0, 0, chunk, SRS_MAPPER_HEIGHT_IMAGE);
        x2_srsRecordTable.package.busy = 0;
    }
    for (i = 0; i < SRS_WAIT_SLOT_COUNT; i++) {
        if (x2_srsRecordTable.waitSlots[i].handle != 0 && x2_srsRecordTable.waitSlots[i].busy != 0) {
            chunk[0] = x2_srsRecordTable.waitSlots[i].handle;
            x2_svAddImageMapper(i + 1, (x2_srsRecordTable.waitSlots[i].key >> 28) & 3, chunk, SRS_MAPPER_HEIGHT_WAIT_SLOT);
            x2_srsRecordTable.waitSlots[i].busy = 0;
        }
    }
    for (i = 0; i < SRS_SLOT_COUNT; i++) {
        if (x2_srsRecordTable.slots[i].handle != 0 && x2_srsRecordTable.slots[i].busy != 0) {
            chunk[0] = x2_srsRecordTable.slots[i].handle;
            x2_svAddImageMapper(i + SRS_KEY_RECORD_COUNT, 0, chunk, SRS_MAPPER_HEIGHT_EFFECT);
            x2_srsRecordTable.slots[i].busy = 0;
        }
    }
}

/* Loads the .esp package of every wait slot flagged loadPending into the
 * buffer of wait-slot record i, flags it busy, and sets
 * its key when the file fits. */
void x2_srsLoadPendingEffects(SefSlotTable *slotTable) {
    char *name;
    int size;
    int i;

    for (i = 0; i < SRS_WAIT_SLOT_COUNT; i++) {
        if (slotTable->effectNo[i] > 0 && slotTable->loadPending[i] != 0) {
            slotTable->loadPending[i] = 0;
            name = x2_srsGetEffectName2(slotTable->effectNo[i] << 12);
            if (x2_srsRecordTable.waitSlots[i].handle == 0) {
                x2_srsRecordTable.waitSlots[i].handle = x2_smAlloc(SRS_SLOT_BUFFER_SIZE);
            }
            x2_srsRecordTable.waitSlots[i].busy = 1;
            x2_srsRecordTable.waitSlots[i].effectNo = slotTable->effectNo[i];
            size = x2_fileLoad(x2_srsRecordTable.waitSlots[i].handle, name, 1);
            if (size <= 0) {
                x2_srsRecordTable.waitSlots[i].busy = 0;
            } else if (size <= SRS_SLOT_BUFFER_SIZE) {
                x2_srsRecordTable.waitSlots[i].key = slotTable->effectNo[i] << 12;
            }
        }
    }
}

/* Loads the .esp package of effectKey (its low 10 bits dropped) into wait slot
 * 0 (record 1, image mapper 1), allocating its 0x10000-byte buffer on first
 * use. When the slot already holds the same key, only its image mapper is
 * registered again. Returns -1 without a buffer, else 1. */
int x2_srsLoadEffectBlock(int effectKey) {
    int key = effectKey & ~0x3FF;
    void *buffer = x2_srsRecordTable.waitSlots[0].handle;
    int result = -1;
    char *name;
    int size;

    if (buffer != 0 && x2_srsRecordTable.waitSlots[0].key == key) {
        x2_svDeleteImageMapper(1);
        x2_srsRecordTable.waitSlots[0].busy = 1;
        x2_sresDataMapping();
        return 1;
    }
    if (buffer == 0) {
        x2_srsRecordTable.waitSlots[0].handle = x2_smAlloc(SRS_BLOCK_BUFFER_SIZE);
    } else {
        x2_svDeleteImageMapper(1);
        memset(&x2_srsRecordTable.waitSlots[0], 0, sizeof(SrsRecord));
        x2_srsRecordTable.waitSlots[0].handle = buffer;
        x2_sefReleaseImageRecords();
    }
    if (x2_srsRecordTable.waitSlots[0].handle != 0) {
        name = x2_srsGetEffectName2(key);
        x2_srsRecordTable.waitSlots[0].busy = 1;
        size = x2_fileLoad(x2_srsRecordTable.waitSlots[0].handle, name, 0);
        if (size <= 0) {
            x2_srsRecordTable.waitSlots[0].busy = 0;
        } else if (size <= SRS_BLOCK_BUFFER_SIZE) {
            x2_srsRecordTable.waitSlots[0].key = key;
            x2_xglCdWaitUntilIdle();
        }
        result = 1;
    }
    return result;
}
