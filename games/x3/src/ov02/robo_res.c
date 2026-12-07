/*
 * Battle TU 89: 0x00ab1310..0x00ab1918 (15 functions). Disp model binding, the effect resource reference counts and the
 * string lookups.
 */
#include "common.h"
#include "ov04/cd_read.h"
#include "main/control_entry.h"
#include "ov02/robo.h"
#include "ov02/robo_battle.h"
#include "ov02/robo_param.h"
#include "ov02/robo_map.h"
#include "ov02/robo_motion.h"
#include "ov02/robo_order.h"
#include "ov02/robo_cmd.h"
#include "ov02/robo_deadseq.h"
#include "ov02/robo_history.h"
#include "ov02/robo_kaogura.h"
#include "ov02/robo_menu.h"
#include "ov02/robo_pos.h"
#include "ov02/robo_script.h"
#include "ov02/robo_state.h"
#include "ov02/robo_think.h"
#include "ov02/robo_attackseq.h"
#include "ov02/robo_attackseq_state.h"
#include "ov02/robo_unit_natives.h"
#include "ov02/roboFacing.h"
#include "ov02/battle_text.h"
#include "ov02/robo_res.h"
#include "main/assert_fail.h"
#include "main/runtime.h"
#include "main/xc_decode.h"
#include "main/srs.h"
#include "main/poolBlock.h"
#include <stdint.h>

typedef signed char s8;

typedef int s32;

extern const char x3_gDispModelPoolFailMessage[];
extern const char x3_gDispModelSourceFile[];

/* The binding record of a disp model is the load command of the pool (XcLoadCommand): the channel, the file key (the
 * 32-bit tag word of the model, which the original typed as a name string) and the destination block. The key is a
 * number, so the functions of this file take it as s32 and the pool blocks as pointers. */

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
void x3_RgDispModelCreateIfMissing(s32 name) {
    XcLoadCommand binding;
    void *dispModelHandle;

    if (x3_RgDispModelFindByName(name) == 0) {
        x3_xcBlockClear(&binding);
        binding.channel = 0;
        binding.key = name;
        binding.buffer = 0;
        binding.completionCallback = 0;
        binding.callbackParam = 0;
        dispModelHandle = x3_xcLoadToPool(&binding);
        if (x3_poolBlockTagWordSet(dispModelHandle, 0, name) == 0) {
            x3_assertFailed(x3_gDispModelPoolFailMessage, x3_gDispModelSourceFile, 0x46);
        }
    }
}

extern const char x3_gDispModelNotFoundMessage[];

/* Binds the named record to the disp model handle and loads its file; asserts on a zero handle or a failed pool tag. */
void x3_RgDispModelBindRecord(s32 name, void *dispModelHandle) {
    XcLoadCommand binding;

    if (dispModelHandle == 0) {
        x3_assertFailed(x3_gDispModelNotFoundMessage, x3_gDispModelSourceFile, 0x4F);
    }
    x3_xcBlockClear(&binding);
    binding.channel = 0;
    binding.key = name;
    binding.buffer = dispModelHandle;
    binding.completionCallback = 0;
    binding.callbackParam = 0;
    x3_xcLoadFile(&binding);
    if (x3_poolBlockTagWordSet(dispModelHandle, 0, name) == 0) {
        x3_assertFailed(x3_gDispModelPoolFailMessage, x3_gDispModelSourceFile, 0x5A);
    }
}

/* Finds the pool entry of modelName and binds it to name. */
void x3_RgDispModelBindNamed(s32 name, s32 modelName) {
    void *dispModelHandle;
    dispModelHandle = x3_poolBlockFindByTag(0, 1, modelName, -1);
    x3_RgDispModelBindRecord(name, dispModelHandle);
}

#include "main/xglCdReadQueue.h"
#include "ov02/kmisc.h"

/* One effect resource slot: the payload section it holds and its reference count. */
typedef struct RoboResSlot {
    void *name; /* the resource section address */
    s32 count;
} RoboResSlot;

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
        x3_formatCopyName((char *)gRoboResScratchBuffer, 256, (const char *)dirName, (const char *)fileName);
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
        x3_formatCopyName((char *)gRoboResScratchBuffer, 256, (const char *)dirName, (const char *)fileName);
    } else {
        strcpy((char *)gRoboResScratchBuffer, fileName);
    }
    x3_debugLogSourcePosition(x3_gDispModelSourceFile, 146, x3_gRoboResLoadAddressFormat, (char *)gRoboResScratchBuffer,
                           (u32)(uintptr_t)loadAddress);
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
void *x3_RgDispModelFindByName(s32 name) {
    return x3_poolBlockFindByTag(0, 0, name, -1);
}

void x3_poolBlockFreeIf(void *releaseBlock);

/* Looks the disp model up by name and passes its handle to poolBlockFreeIf; asserts when it is missing. */
void x3_RgDispModelSetLocalByName(s32 name) {
    void *dispModel;

    dispModel = x3_RgDispModelFindByName(name);
    if (dispModel == 0) {
        x3_assertFailed(x3_gDispModelNotFoundMessage, x3_gDispModelSourceFile, 178);
    }
    x3_poolBlockFreeIf(dispModel);
}


/* Nonzero while the CD read queue has entries (argument 3 of xglCdReadQueuedCount). */
s32 x3_RgDispModelIsBusy(void) {
    return x3_xglCdReadQueuedCount(3) != 0;
}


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

static RoboResSlot gRoboEffectRefs[10];

/* Clears the effect resource reference counts (the ten RoboResSlot entries of gRoboEffectRefs, which holds no
 * battle result). */
void x3_roboEffectRefsReset(void) {
    memset(gRoboEffectRefs, 0, sizeof(gRoboEffectRefs));
}


/* Loads the effect resource of a unit's special move (the second section of its payload) and takes a reference of it.
 */
void x3_roboExtEffectLoad(void *resultRecord) {
    x3_srsStartResourceLoad(resultRecord, 1);
}


/* Takes one reference of the slot holding name; a name with no slot takes a free slot and starts its resource load.. */
void x3_battleResourceRetain(void *name) {
    s32 slotIndex;

    if (name == 0) {
        return;
    }
    for (slotIndex = 0; slotIndex < 10; slotIndex++) {
        if (gRoboEffectRefs[slotIndex].count > 0 &&
            gRoboEffectRefs[slotIndex].name == name) {
            gRoboEffectRefs[slotIndex].count = gRoboEffectRefs[slotIndex].count + 1;
            return;
        }
    }
    for (slotIndex = 0; slotIndex < 10; slotIndex++) {
        if (gRoboEffectRefs[slotIndex].count == 0) {
            gRoboEffectRefs[slotIndex].name = name;
            gRoboEffectRefs[slotIndex].count = 1;
            x3_srsStartResourceLoad(name, 0);
            return;
        }
    }
    x3_assertFailed(x3_gRoboResZeroString, x3_gDispModelSourceFile, 256);
}

/* Releases one reference of the slot holding name; when the last reference drops, releases its effect records and
 * clears the slot. */
void x3_battleResourceRelease(void *name) {
    s32 slotIndex;

    if (name == 0) {
        return;
    }
    slotIndex = 0;
    for (;;) {
        if (slotIndex >= 10) {
            return;
        }
        if (gRoboEffectRefs[slotIndex].name == name) {
            if (gRoboEffectRefs[slotIndex].count == 1) {
                x3_srsReleaseEffectRecordsByResource(gRoboEffectRefs[slotIndex].name, 1);
                gRoboEffectRefs[slotIndex].name = 0;
                gRoboEffectRefs[slotIndex].count = 0;
            }
            break;
        }
        slotIndex++;
    }
    if (gRoboEffectRefs[slotIndex].count >= 2) {
        gRoboEffectRefs[slotIndex].count--;
    }
}
