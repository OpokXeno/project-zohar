#include "common.h"
#include "x3_original_defect.h"
#include "main/sb_vm.h"

typedef int s32;

typedef signed char s8;

void x3_sbEventHandlersClear(void);
void x3_sbClearVmTables(void);

/* [0] the number of the place file loaded in buffer 0, [1] the key of the battle script loaded in buffer 1 (0: empty).
 */
static s32 gSbLoadedFiles[2];

/* Forgets both loaded files, clears the event handler words and the VM tables (part of the full game reset). */
void x3_sbNativeOwnersReset(void) {
    memset(gSbLoadedFiles, 0, sizeof(gSbLoadedFiles));
    x3_sbEventHandlersClear();
    x3_sbClearVmTables();
}

extern SbNativeMethod x3_gSbCfmapNativeTable[];
extern SbNativeMethod x3_gSbDebugNativeTable[];
extern SbNativeMethod x3_gSbMathNativeTable[];
extern SbNativeMethod x3_gSbObjxNativeTable[];
extern SbNativeMethod x3_gSbRuntimeNativeTable[];
extern SbNativeMethod x3_gSbSoundNativeTable[];

/* Clears the event handler words and the VM tables, then registers the six base native owners (deb, runtime, objx,
   cfmap, math, sound). The loaded file numbers survive, so the buffers can be linked again. */
void x3_sbNativeOwnersInit(void) {
    x3_sbEventHandlersClear();
    x3_sbClearVmTables();
    x3_sbNativeOwnerAdd("deb", x3_gSbDebugNativeTable);
    x3_sbNativeOwnerAdd("runtime", x3_gSbRuntimeNativeTable);
    x3_sbNativeOwnerAdd("objx", x3_gSbObjxNativeTable);
    x3_sbNativeOwnerAdd("cfmap", x3_gSbCfmapNativeTable);
    x3_sbNativeOwnerAdd("math", x3_gSbMathNativeTable);
    x3_sbNativeOwnerAdd("sound", x3_gSbSoundNativeTable);
}

/* Registers the deb and sound owners again. */
void x3_sbNativeOwnersAddExtra(void) {
    x3_sbNativeOwnerAdd("deb", x3_gSbDebugNativeTable);
    x3_sbNativeOwnerAdd("sound", x3_gSbSoundNativeTable);
}

/* Returns the identity of a loaded script file: 0 the place file number, 1 the battle script key (0 when empty). Not an
   owner flag. */
s32 x3_sbLoadedFileGet(s32 ownerIndex) {
    return gSbLoadedFiles[ownerIndex];
}

extern unsigned char x3_gSbPlaceScriptBuffer[];
extern unsigned char x3_gSbBattleScriptArea[];

/* Returns the native buffer of the given index: 0 is gSbPlaceScriptBuffer, 1 is gSbBattleScriptArea, others 0. */
unsigned char *x3_sbNativeBufferGet(s32 nativeBufferId) {
    unsigned char *nativeBuffer = x3_gSbPlaceScriptBuffer;

    switch (nativeBufferId) {
    case 0: break;
    case 1: return x3_gSbBattleScriptArea;
    default: nativeBuffer = 0; break;
    }
    return nativeBuffer;
}

#include "main/xglCdReadQueue.h"
#include "main/xc_decode.h"

struct CdFilePath {
    char path[100];
    char fileName[28];
};

void x3_xglCdFileRequestClear(struct CdFileRequest *fileRequest);
s32 x3_xglCdReadRecordPrepare(struct CdFileRequest *fileRequest);

/* Loads the place script: builds the file name from fileNumber, reads it on the CD channel into buffer 0
 * (gSbPlaceScriptBuffer) and records the number in gSbLoadedFiles[0]; returns 1 on success. */
s32 x3_sbPlaceScriptLoad(short fileNumber, s32 channel) {
    struct CdFileRequest placeFileRequest;
    struct CdFilePath filePath;
    s32 succeeded;

    sprintf(filePath.fileName, "%04d", fileNumber);
    x3_xcKeyBuildNamedPath(filePath.path, 0x6000000, filePath.fileName);
    x3_xglCdFileRequestClear(&placeFileRequest);
    placeFileRequest.channel = channel;
    placeFileRequest.path = filePath.path;
    placeFileRequest.fileBuffer = x3_gSbPlaceScriptBuffer;
    succeeded = x3_xglCdReadRecordPrepare(&placeFileRequest);
    if (succeeded == 0) {
        gSbLoadedFiles[0] = 0;
        return 0;
    }
    gSbLoadedFiles[0] = fileNumber;
    return 1;
}

/* Loads the battle script of fileKey through channel into buffer 1 (gSbBattleScriptArea) and records fileKey in
 * gSbLoadedFiles[1]; returns 1 on success. */
s32 x3_sbBattleScriptLoad(s32 fileKey, s32 channel) {
    XcLoadCommand battleScriptRequest;
    s32 succeeded;

    x3_xcBlockClear(&battleScriptRequest);
    battleScriptRequest.channel = channel;
    battleScriptRequest.key = fileKey;
    battleScriptRequest.buffer = x3_gSbBattleScriptArea;
    succeeded = x3_xcLoadFile(&battleScriptRequest);
    if (succeeded == 0) {
        gSbLoadedFiles[1] = 0;
        return 0;
    }
    gSbLoadedFiles[1] = fileKey;
    return 1;
}

/* Event kinds with a handler word (gSbEventHandlers). */
#define SB_EVENT_HANDLER_COUNT 7

/* Clears the seven event handler words (0x1C bytes) of the place script. */
void x3_sbEventHandlersClear(void) {
    extern s32 x3_gSbEventHandlers[SB_EVENT_HANDLER_COUNT];
    memset(x3_gSbEventHandlers, 0, sizeof(x3_gSbEventHandlers));
}

/* Stores the entry position of the place script handler for event kind nativeSlotIndex; returns 1. */
s32 x3_sbEventHandlerSet(s32 nativeSlotIndex, s32 nativeSlotWord) {
    extern s32 x3_gSbEventHandlers[];

    /* B43: the kind comes from a script (native runtime.event) and the original stores it with no bound.
     * A kind outside the seven handler words is not stored. */
    if ((unsigned int)nativeSlotIndex >= SB_EVENT_HANDLER_COUNT) {
        X3_ORIGINAL_DEFECT(B43, "a script set a handler for an event kind outside the seven");
        return 1;
    }
    x3_gSbEventHandlers[nativeSlotIndex] = nativeSlotWord;
    return 1;
}

extern s32 x3_gSbEventHandlers[];
int x3_sbThreadEnqueue(struct SbImageHeader *key, int entryPc, SbMessage *message, SbThread *sender);

/* Posts a message of the given kind to the place script thread whose entry position is stored in
 * gSbEventHandlers[kind]; returns 0 when no handler is set. */
s32 x3_sbEventMessagePost(s32 messageKind, s32 messageFirstWord, s32 messageSecondWord) {
    SbMessage message;
    s32 entryPc;

    entryPc = x3_gSbEventHandlers[messageKind];
    if (entryPc == 0) {
        return 0;
    }
    message.kind = messageKind;
    message.args[0] = messageFirstWord;
    message.args[1] = messageSecondWord;
    x3_sbThreadEnqueue((struct SbImageHeader *)x3_gSbPlaceScriptBuffer, entryPc, &message, 0);
    return 1;
}

/* The script images are read in place as words, so the buffers are word aligned. */
_Alignas(16) unsigned char x3_gSbPlaceScriptBuffer[0x14000];
_Alignas(16) unsigned char x3_gSbBattleScriptArea[0x10000];
s32 x3_gSbEventHandlers[SB_EVENT_HANDLER_COUNT];
