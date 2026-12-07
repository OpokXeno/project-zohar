#include "common.h"
#include "main/sb_vm.h"

typedef int s32;

typedef signed char s8;

void x3_sbEventHandlersClear(void);
s32 x3_sbClearVmTables();

/* [0] the number of the place file loaded in buffer 0, [1] the key of the battle script loaded in buffer 1 (0: empty).
 */
static s32 gSbLoadedFiles[2];

/* Forgets both loaded files, clears the event handler words and the VM tables (part of the full game reset). */
void x3_sbNativeOwnersReset(void) {
    memset(gSbLoadedFiles, 0, 8);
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

/* Clears the seven event handler words (0x1C bytes) of the place script. */
void x3_sbEventHandlersClear(void) {
    extern s32 x3_gSbEventHandlers[];
    memset(x3_gSbEventHandlers, 0, 0x1C);
}

/* Stores the entry position of the place script handler for event kind nativeSlotIndex; returns 1. */
s32 x3_sbEventHandlerSet(s32 nativeSlotIndex, s32 nativeSlotWord) {
    extern s32 x3_gSbEventHandlers[];

    x3_gSbEventHandlers[nativeSlotIndex] = nativeSlotWord;
    return 1;
}

extern s32 x3_gSbEventHandlers[];
int x3_sbThreadEnqueue(void *key, int entryPc, SbMessage *message, SbThread *sender);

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
    x3_sbThreadEnqueue(x3_gSbPlaceScriptBuffer, entryPc, &message, 0);
    return 1;
}

unsigned char x3_gSbPlaceScriptBuffer[0x14000];
unsigned char x3_gSbBattleScriptArea[0x10000];
s32 x3_gSbEventHandlers[7];
