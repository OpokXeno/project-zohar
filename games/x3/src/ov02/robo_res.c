/*
 * Battle TU 89: 0x00ab1310..0x00ab1918 (15 functions). Disp model binding, the effect resource reference counts and the
 * string lookups.
 */
#include "common.h"
#include "ov02/battle_text.h"
#include "ov02/robo_res.h"
#include "main/assert_fail.h"
#include "main/runtime.h"

typedef signed char s8;

typedef int s32;

extern const char x3_gDispModelPoolFailMessage[];
extern const char x3_gDispModelSourceFile[];

/* Binding record of a disp model: xcBlockClear zeroes it (0x18 bytes); the fields used here are 0x00..0x10. */
typedef struct DispModelBinding {
    s32 bindStatus;      /* 0x00 */
    s8 *name;            /* 0x04 */
    s32 dispModelHandle; /* 0x08 */
    s32 unk_0C;          /* 0x0C */
    s32 unk_10;          /* 0x10 */
} DispModelBinding;

s32 x3_poolBlockTagWordSet();
void x3_xcBlockClear(void *block);
s32 x3_xcLoadToPool();

/* Read-only strings of this file, in address order: the messages and names the functions pass to assertFailed and the
 * table entries. */
const char x3_gDispModelPoolFailMessage[16] = "bSuccess";

const char x3_gDispModelSourceFile[16] = "robo_res.euc.c";

const char x3_gDispModelNotFoundMessage[8] = "adr";

const char x3_gRoboResLoadSizeFormat[32] = "load [%s] bufsize:%dbyte(%dKB)";

const char x3_gRoboResLoadAddressFormat[24] = "load [%s] adr:0x%X";

const char x3_gStringTableNullEntry[8] = "dummy";

const char x3_gRoboResZeroString[16] = "0";

/* Creates the disp model of the name from the pool when no model of that name exists yet. */
void x3_RgDispModelCreateIfMissing(s8 *name) {
    DispModelBinding binding;
    s32 dispModelHandle;

    if (x3_RgDispModelFindByName(name) == 0) {
        x3_xcBlockClear(&binding);
        binding.bindStatus = 0;
        binding.name = name;
        binding.dispModelHandle = 0;
        binding.unk_0C = 0;
        binding.unk_10 = 0;
        dispModelHandle = x3_xcLoadToPool(&binding.bindStatus);
        if (x3_poolBlockTagWordSet(dispModelHandle, 0, name) == 0) {
            x3_assertFailed(x3_gDispModelPoolFailMessage, x3_gDispModelSourceFile, 0x46);
        }
    }
}

extern const char x3_gDispModelNotFoundMessage[];
s32 x3_xcLoadFile();

/* Binds the named record to the disp model handle and loads its file; asserts on a zero handle or a failed pool tag. */
void x3_RgDispModelBindRecord(s8 *name, s32 dispModelHandle) {
    DispModelBinding binding;

    if (dispModelHandle == 0) {
        x3_assertFailed(x3_gDispModelNotFoundMessage, x3_gDispModelSourceFile, 0x4F);
    }
    x3_xcBlockClear(&binding);
    binding.bindStatus = 0;
    binding.name = name;
    binding.dispModelHandle = dispModelHandle;
    binding.unk_0C = 0;
    binding.unk_10 = 0;
    x3_xcLoadFile(&binding.bindStatus);
    if (x3_poolBlockTagWordSet(dispModelHandle, 0, name) == 0) {
        x3_assertFailed(x3_gDispModelPoolFailMessage, x3_gDispModelSourceFile, 0x5A);
    }
}

s32 x3_poolBlockFindByTag(s32 unit, s32 channel, const char *command, s32 timeout);
void x3_RgDispModelBindRecord();

/* Finds the pool entry of modelName and binds it to name. */
void x3_RgDispModelBindNamed(s8 *name, s8 *modelName) {
    s32 dispModelHandle;
    dispModelHandle = x3_poolBlockFindByTag(0, 1, modelName, -1);
    x3_RgDispModelBindRecord(name, dispModelHandle);
}

#include "main/xglCdReadQueue.h"

typedef struct RoboResSlot {
    s8 *name;  /* 0x00 */
    s32 count; /* 0x04 */
} RoboResSlot;

void x3_formatCopyName(char *buffer, s32 size, s8 *dir, s8 *file);
void *x3_bufferAllocThunk(s32 size);
static u64 gRoboResScratchBuffer[32];

/* Loads the named file into a buffer allocated for it and returns that buffer. The path is dirName/fileName, or
 * fileName alone when dirName is null. Asserts when the read request cannot be prepared. */
void *x3_battleFileLoadNew(s8 *dirName, s8 *fileName) {
    struct CdFileRequest fileRequest;
    s32 fileSize;
    void *loadBuffer;
    s32 prepareStatus;

    if (dirName != 0) {
        x3_formatCopyName((char *)gRoboResScratchBuffer, 256, dirName, fileName);
    } else {
        strcpy((char *)gRoboResScratchBuffer, fileName);
    }
    fileSize = x3_xglCdGetAlignedFileSize((char *)gRoboResScratchBuffer);
    x3_debugLogSourcePosition(x3_gDispModelSourceFile, 113, x3_gRoboResLoadSizeFormat, (char *)gRoboResScratchBuffer, fileSize,
                           fileSize / 1024);
    loadBuffer = x3_bufferAllocThunk(fileSize);
    x3_xglCdFileRequestClear(&fileRequest);
    fileRequest.channel = 0;
    fileRequest.path = (char *)gRoboResScratchBuffer;
    fileRequest.fileBuffer = loadBuffer;
    fileRequest.callback = 0;
    fileRequest.callbackParam = 0;
    fileRequest.requestFlags = 1;
    prepareStatus = x3_xglCdReadRecordPrepare(&fileRequest);
    if (prepareStatus == 0) {
        x3_assertFailed(x3_gDispModelPoolFailMessage, x3_gDispModelSourceFile, 131);
    }
    return loadBuffer;
}

/* Loads the named file into loadAddress (the path is dirName/fileName, or fileName alone when dirName is null).
 * Asserts when loadAddress is null or the read request cannot be prepared. */
void x3_battleFileLoadInto(s8 *dirName, s8 *fileName, void *loadAddress) {
    struct CdFileRequest fileRequest;

    if (dirName != 0) {
        x3_formatCopyName((char *)gRoboResScratchBuffer, 256, dirName, fileName);
    } else {
        strcpy((char *)gRoboResScratchBuffer, fileName);
    }
    x3_debugLogSourcePosition(x3_gDispModelSourceFile, 146, x3_gRoboResLoadAddressFormat, (char *)gRoboResScratchBuffer,
                           loadAddress);
    if (loadAddress == 0) {
        x3_assertFailed(x3_gDispModelNotFoundMessage, x3_gDispModelSourceFile, 148);
    }
    x3_xglCdGetAlignedFileSize((char *)gRoboResScratchBuffer);
    x3_xglCdFileRequestClear(&fileRequest);
    fileRequest.channel = 0;
    fileRequest.path = (char *)gRoboResScratchBuffer;
    fileRequest.fileBuffer = loadAddress;
    fileRequest.callback = 0;
    fileRequest.callbackParam = 0;
    if (x3_xglCdReadRecordPrepare(&fileRequest) == 0) {
        x3_assertFailed(x3_gDispModelPoolFailMessage, x3_gDispModelSourceFile, 164);
    }
}

/* Returns the pool handle of the disp model with that name, or 0. */
int x3_RgDispModelFindByName(const char *name) {
    return x3_poolBlockFindByTag(0, 0, name, -1);
}

void x3_poolBlockFreeIf(int dispModel);

/* Looks the disp model up by name and passes its handle to poolBlockFreeIf; asserts when it is missing. */
void x3_RgDispModelSetLocalByName(const char *name) {
    int dispModel;

    dispModel = x3_RgDispModelFindByName(name);
    if (dispModel == 0) {
        x3_assertFailed(x3_gDispModelNotFoundMessage, x3_gDispModelSourceFile, 178);
    }
    x3_poolBlockFreeIf(dispModel);
}

s32 x3_xglCdReadQueuedCount(s32);

/* Nonzero while the CD read queue has entries (argument 3 of xglCdReadQueuedCount). */
s32 x3_RgDispModelIsBusy(void) {
    return x3_xglCdReadQueuedCount(3) != 0;
}

s32 x3_RgDispModelIsBusy();
void x3_xglSleep();

/* Sleeps until the CD read queue is empty. */
void x3_RgDispModelWaitIdle(void) {
    while (x3_RgDispModelIsBusy() != 0) {
        x3_xglSleep();
    }
}

/* The name of the battle unit entryNumber (batUnitNameGet). */
char *x3_battleKeyNameGet(s32 entryNumber) {
    return x3_batUnitNameGet(entryNumber);
}

/* The string table entry, or the empty entry for a negative index. */
char *x3_stringTableEntryGet(s32 stringIndex) {
    if (stringIndex < 0) {
        return (char *)&x3_gStringTableNullEntry;
    }
    return x3_stringTableGet(stringIndex);
}

static s32 gRoboEffectRefs[20];

/* Clears the effect resource reference counts (the ten RoboResSlot entries of gRoboEffectRefs, which holds no
 * battle result). */
void x3_roboEffectRefsReset(void) {
    memset(gRoboEffectRefs, 0, sizeof(gRoboEffectRefs));
}

s32 x3_srsStartResourceLoad();

/* Loads the effect resource of a unit's special move (the second section of its payload) and takes a reference of it.
 */
void x3_roboExtEffectLoad(void *resultRecord) {
    x3_srsStartResourceLoad(resultRecord, 1);
}

s32 x3_srsReleaseEffectRecordsByResource(s8 *resource, s32 enable);

/* Takes one reference of the slot holding name; a name with no slot takes a free slot and starts its resource load.
 * kept: the (RoboResSlot *) cast of the buffer at each use decides the emitted address code. */
void x3_battleResourceRetain(s8 *name) {
    s32 slotIndex;

    if (name == 0) {
        return;
    }
    for (slotIndex = 0; slotIndex < 10; slotIndex++) {
        if (((RoboResSlot *)gRoboEffectRefs)[slotIndex].count > 0 &&
            ((RoboResSlot *)gRoboEffectRefs)[slotIndex].name == name) {
            ((RoboResSlot *)gRoboEffectRefs)[slotIndex].count = ((RoboResSlot *)gRoboEffectRefs)[slotIndex].count + 1;
            return;
        }
    }
    for (slotIndex = 0; slotIndex < 10; slotIndex++) {
        if (((RoboResSlot *)gRoboEffectRefs)[slotIndex].count == 0) {
            ((RoboResSlot *)gRoboEffectRefs)[slotIndex].name = name;
            ((RoboResSlot *)gRoboEffectRefs)[slotIndex].count = 1;
            x3_srsStartResourceLoad(name, 0);
            return;
        }
    }
    x3_assertFailed(x3_gRoboResZeroString, x3_gDispModelSourceFile, 256);
}

/* Releases one reference of the slot holding name; when the last reference drops, releases its effect records and
 * clears the slot. */
void x3_battleResourceRelease(s8 *name) {
    s32 slotIndex;

    if (name == 0) {
        return;
    }
    slotIndex = 0;
    for (;;) {
        if (slotIndex >= 10) {
            return;
        }
        if (((RoboResSlot *)gRoboEffectRefs)[slotIndex].name == name) {
            if (((RoboResSlot *)gRoboEffectRefs)[slotIndex].count == 1) {
                x3_srsReleaseEffectRecordsByResource(((RoboResSlot *)gRoboEffectRefs)[slotIndex].name, 1);
                ((RoboResSlot *)gRoboEffectRefs)[slotIndex].name = 0;
                ((RoboResSlot *)gRoboEffectRefs)[slotIndex].count = 0;
            }
            break;
        }
        slotIndex++;
    }
    if (((RoboResSlot *)gRoboEffectRefs)[slotIndex].count >= 2) {
        ((RoboResSlot *)gRoboEffectRefs)[slotIndex].count--;
    }
}
