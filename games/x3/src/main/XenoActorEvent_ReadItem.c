#include "common.h"
#include "x3_original_defect.h"
#include "game_assert.h"
#include "main/xenoActor.h"
#include "main/xgl_cd.h"
#include "main/gameLoop.h"
#include "main/XenoActorEvent.h"
#include "main/poolBlock.h"

#include <stdlib.h>

/* The resources of an event: the packed resource pack (.xep) and its records, the costume table, and the developer
 * loaders that read the same resources as loose files.
 *
 * Port: the actors the records register are XenoActor and their four links are the named resource slots of the actor
 * (rsrc). The unpacked payload is file data: its records hold offsets, and the links are the payload start plus the
 * offsets, as in the original. The pieces of the pack and a costume model were read into the area at 0x980000, which
 * the read ring uses later; here that is the read area of the event player (x3_xevReadArea, 1 MiB). The memory cursors
 * of the loaders, which the original carried in int arguments, are byte pointers. The library's substring search
 * (strstr in the source) is the C library's strstr. */

/* Rounds a memory cursor up to the next 64-byte boundary. */
#define ALIGN_TO_64(p) ((u8 *)(((uintptr_t)(p) + 0x3F) & ~(uintptr_t)0x3F))
/* Size of the stream pool (12 MB) that xenoActorEventAllocStreamPool hands out and the event resource reader fills. */
#define ITEM_STREAM_POOL_SIZE 0x00C00000
/* The resources start after the captions and the actor heap of the event block. */
#define ITEM_PAYLOAD_OFFSET 0x80000

/* Model file paths of the playable characters (mdl/chr/pc/C3<name>), referenced by the costume tables at the end of
 * the file. */
const char x3_gItemModelPathKosmos05[24] = "mdl/chr/pc/C3kosmos05";
const char x3_gItemModelPathKosmos01[24] = "mdl/chr/pc/C3kosmos01";
const char x3_gItemModelPathAllenH02[24] = "mdl/chr/pc/C3allenH02";
const char x3_gItemModelPathAllenH00[24] = "mdl/chr/pc/C3allenH00";
const char x3_gItemModelPathAllen02[24] = "mdl/chr/pc/C3allen02";
const char x3_gItemModelPathAllen01[24] = "mdl/chr/pc/C3allen01";
const char x3_gItemModelPathAllen00[24] = "mdl/chr/pc/C3allen00";
const char x3_gItemModelPathZiggyH00[24] = "mdl/chr/pc/C3ziggyH00";
const char x3_gItemModelPathZiggy00[24] = "mdl/chr/pc/C3ziggy00";
const char x3_gItemModelPathShionH05[24] = "mdl/chr/pc/C3shionH05";
const char x3_gItemModelPathShionH03[24] = "mdl/chr/pc/C3shionH03";
const char x3_gItemModelPathShionH00[24] = "mdl/chr/pc/C3shionH00";
const char x3_gItemModelPathShion05[24] = "mdl/chr/pc/C3shion05";
const char x3_gItemModelPathShion03[24] = "mdl/chr/pc/C3shion03";
const char x3_gItemModelPathShion00[24] = "mdl/chr/pc/C3shion00";
const char x3_gItemModelPathMomoH00[24] = "mdl/chr/pc/C3momoH00";
const char x3_gItemModelPathMomo00[24] = "mdl/chr/pc/C3momo00";
const char x3_gItemModelPathKosmosH05[24] = "mdl/chr/pc/C3kosmosH05";
const char x3_gItemModelPathKosmosH04[24] = "mdl/chr/pc/C3kosmosH04";
const char x3_gItemModelPathKosmosH01[24] = "mdl/chr/pc/C3kosmosH01";
const char x3_gItemModelPathKosmosH00[24] = "mdl/chr/pc/C3kosmosH00";
const char x3_gItemModelPathKosmos04[24] = "mdl/chr/pc/C3kosmos04";
const char x3_gItemModelPathKosmos00[24] = "mdl/chr/pc/C3kosmos00";
const char x3_gItemModelPathJrH00[24] = "mdl/chr/pc/C3jrH00";
const char x3_gItemModelPathJr00[24] = "mdl/chr/pc/C3jr00";
const char x3_gItemModelPathJinH00[24] = "mdl/chr/pc/C3jinH00";
const char x3_gItemModelPathJin00[24] = "mdl/chr/pc/C3jin00";
const char x3_gItemModelPathChaosH00[24] = "mdl/chr/pc/C3chaosH00";
const char x3_gItemModelPathChaos00[24] = "mdl/chr/pc/C3chaos00";
const char x3_gItemModelPathKosmos18[24] = "mdl/chr/pc/C3kosmos18";
const char x3_gItemModelPathAllenH03[24] = "mdl/chr/pc/C3allenH03";
const char x3_gItemModelPathAllen03[24] = "mdl/chr/pc/C3allen03";
const char x3_gItemModelPathZiggyH01[24] = "mdl/chr/pc/C3ziggyH01";
const char x3_gItemModelPathZiggy01[24] = "mdl/chr/pc/C3ziggy01";
const char x3_gItemModelPathShionH06[24] = "mdl/chr/pc/C3shionH06";
const char x3_gItemModelPathShion06[24] = "mdl/chr/pc/C3shion06";
const char x3_gItemModelPathMomoH01[24] = "mdl/chr/pc/C3momoH01";
const char x3_gItemModelPathMomo01[24] = "mdl/chr/pc/C3momo01";
const char x3_gItemModelPathKosmosH07[24] = "mdl/chr/pc/C3kosmosH07";
const char x3_gItemModelPathKosmos07[24] = "mdl/chr/pc/C3kosmos07";
const char x3_gItemModelPathJrH02[24] = "mdl/chr/pc/C3jrH02";
const char x3_gItemModelPathJr02[24] = "mdl/chr/pc/C3jr02";
const char x3_gItemModelPathJinH02[24] = "mdl/chr/pc/C3jinH02";
const char x3_gItemModelPathJin02[24] = "mdl/chr/pc/C3jin02";
const char x3_gItemModelPathChaosH01[24] = "mdl/chr/pc/C3chaosH01";
const char x3_gItemModelPathChaos01[24] = "mdl/chr/pc/C3chaos01";


/* The fixed part of a light record of a cluster (ELGT): 0x118 bytes, the size of its variable part at +0x54. */
typedef struct XevLightRecordHead {
    u8 unk_00[0x54];
    s32 variableSize; /* +0x54 */
} XevLightRecordHead;

#define XEV_LIGHT_RECORD_BYTES 0x118

/*
 * Returns the light record that follows itemsToSkip records of the cluster: the first record sits at the cluster's
 * light offset, every record is 0x118 bytes plus its own variable size.
 */
u8 *x3_xevResourceAt(const XevCluster *cluster, u32 itemsToSkip) {
    u32 walkedCount;
    u8 *itemCursor;

    walkedCount = 0;
    itemCursor = (u8 *)cluster + cluster->lightOffset;
    if (itemsToSkip != 0) {
        do {
            walkedCount += 1;
            itemCursor = itemCursor + XEV_LIGHT_RECORD_BYTES + ((const XevLightRecordHead *)itemCursor)->variableSize;
        } while (walkedCount < itemsToSkip);
    }
    return itemCursor;
}

extern s32 x3_gItemSourceReplacementGroup[];
extern const char *x3_itemSourceExtensions[];

/*
 * Index of the first model path of the costume table that fileName contains; the table ends at the first negative
 * entry of gItemSourceReplacementGroup. Returns -1 when none matches.
 */
s32 x3_xevResourceExtensionIndex(const char *fileName) {
    s32 index;
    for (index = 0; x3_gItemSourceReplacementGroup[index] >= 0; index++) {
        if (strstr(fileName, x3_itemSourceExtensions[index]) != 0) {
            return index;
        }
    }
    return -1;
}

int x3_XenoActorRebuildBuffers(XenoActor *actor);
void *x3_testLoadFile(unsigned char **bufferCursor, const char *name);
void x3_assertFailed(const char *message, const char *file, int line);

/*
 * Loads the resource files named after base (base + .pxy/.txy/.xhr/.epf) from the developer's host into the memory
 * at position and registers linkEntryCount actors that link them. Returns the next 64-byte aligned position.
 */
u8 *x3_xevResourceLoadLinked(u8 *position, char *baseName, s32 linkEntryCount) {
    void *resourceLinks[15];
    s32 extensionOffset;
    u8 *cursor;
    u8 *startPosition;
    char *extension;
    s32 entriesRemaining;
    XenoActor *resourceEntry;

    cursor = position;
    extensionOffset = strlen(baseName);
    startPosition = cursor;
    memset(resourceLinks, 0, sizeof(resourceLinks));
    extension = baseName + extensionOffset;
    extension[0] = '.';
    extension[1] = 'p';
    extension[2] = 'x';
    extension[3] = 'y';
    extension[4] = 0;
    resourceLinks[0] = x3_testLoadFile(&cursor, baseName);
    extension[1] = 't';
    extension[2] = 'x';
    extension[3] = 'y';
    resourceLinks[1] = x3_testLoadFile(&cursor, baseName);
    extension[1] = 'x';
    extension[2] = 'h';
    extension[3] = 'r';
    resourceLinks[2] = x3_testLoadFile(&cursor, baseName);
    extension[1] = 'e';
    extension[2] = 'p';
    extension[3] = 'f';
    resourceLinks[11] = x3_testLoadFile(&cursor, baseName);
    if (resourceLinks[0] == 0) {
        x3_assertFailed("rsrc[XAct_Rsrc_MDL] != NULL", "XenoActorEvent_ReadItem.euc.c", 259);
    }
    if (resourceLinks[1] == 0) {
        x3_assertFailed("rsrc[XAct_Rsrc_TEX] != NULL", "XenoActorEvent_ReadItem.euc.c", 260);
    }
    if (!(resourceLinks[2] == 0 && resourceLinks[11] == 0)) {
        x3_gXevDesc.characterBytes += cursor - startPosition;
    } else {
        x3_gXevDesc.modelBytes += cursor - startPosition;
    }
    if (linkEntryCount > 0) {
        entriesRemaining = linkEntryCount;
        do {
            entriesRemaining -= 1;
            resourceEntry = x3_eventActorRegister();
            resourceEntry->rsrc[XAct_Rsrc_MDL] = resourceLinks[0];
            resourceEntry->rsrc[XAct_Rsrc_TEX] = resourceLinks[1];
            resourceEntry->rsrc[XAct_Rsrc_XHR] = resourceLinks[2];
            resourceEntry->rsrc[XAct_Rsrc_XAP] = resourceLinks[4];
            resourceEntry->rsrc[XAct_Rsrc_EntryTableC] = resourceLinks[11];
            x3_XenoActorRebuildBuffers(resourceEntry);
            resourceEntry->shadowKind = 0;
        } while (entriesRemaining != 0);
    }
    return ALIGN_TO_64(cursor);
}

/* A record of the unpacked resource pack: its kind and the offsets of its pxy, txy, XHR and EPF data from the payload
 * start (0 for none). */
typedef struct XevPackRecord {
    s32 kind;
    s32 links[4];
} XevPackRecord;

/* The start of the unpacked payload: the record count, then the records. */
typedef struct XevPackIndex {
    s32 count;
    XevPackRecord records[];
} XevPackIndex;

_Static_assert(sizeof(XevPackRecord) == 0x14, "the pack record keeps its file size");

/*
 * Registers registerCount actors for one record of the pack: each of the four links is relativeBase plus the record's
 * offset (0 gives no link), then the actor is rebuilt. Returns 1.
 */
s32 x3_xevResourceEntriesRegister(u8 *relativeBase, const XevPackRecord *relativeRecords, s32 registerCount) {
    const XevPackRecord *relativeRecord;
    XenoActor *registeredEntry;
    s32 entriesRemaining;

    if (registerCount > 0) {
        relativeRecord = relativeRecords;
        entriesRemaining = registerCount;
        do {
            registeredEntry = x3_eventActorRegister();
            registeredEntry->rsrc[XAct_Rsrc_MDL] =
                relativeRecord->links[0] != 0 ? relativeBase + relativeRecord->links[0] : 0;
            registeredEntry->rsrc[XAct_Rsrc_TEX] =
                relativeRecord->links[1] != 0 ? relativeBase + relativeRecord->links[1] : 0;
            registeredEntry->rsrc[XAct_Rsrc_XHR] =
                relativeRecord->links[2] != 0 ? relativeBase + relativeRecord->links[2] : 0;
            registeredEntry->rsrc[XAct_Rsrc_EntryTableC] =
                relativeRecord->links[3] != 0 ? relativeBase + relativeRecord->links[3] : 0;
            entriesRemaining -= 1;
            x3_XenoActorRebuildBuffers(registeredEntry);
            registeredEntry->shadowKind = 0;
        } while (entriesRemaining != 0);
    }
    return 1;
}

/* The state of the unpacker, kept between the pieces of the pack. */
typedef struct ItemSourceUnpack {
    u8 *output;
    s32 remaining;
    s32 backOffset;
    s32 backLength;
    u8 flags;
    u8 bitsLeft;
    u8 state;
} ItemSourceUnpack;

/*
 * Resumable LZSS unpacker of the pack: writes unpack->remaining more bytes into unpack->output from input. Each flag
 * byte drives 8 steps: a set bit copies one literal byte, a clear bit reads a length byte and a 16-bit back offset,
 * then copies length+1 bytes from earlier output. A zero length byte returns early.
 */
void x3_xevResourceLzssUnpack(ItemSourceUnpack *unpack, const u8 *inputBytes, s32 inputLeft) {
    u8 *copyFrom;
    s32 copyLength;

    while (unpack->remaining > 0) {
        if (inputLeft == 0) {
            return;
        }
        if (unpack->bitsLeft != 0) {
            if (unpack->flags & 0x80) {
                u8 *outputCursor = unpack->output;
                *outputCursor = *inputBytes;
                outputCursor++;
                unpack->output = outputCursor;
                inputBytes++;
                inputLeft--;
                unpack->remaining--;
                unpack->flags <<= 1;
                unpack->bitsLeft--;
                unpack->state = 0;
            } else if (unpack->state == 0) {
                unpack->backLength = *inputBytes;
                inputBytes++;
                inputLeft--;
                unpack->state = 1;
                if (unpack->backLength == 0) {
                    return;
                }
            } else if (unpack->state == 1) {
                unpack->backOffset = *inputBytes;
                inputBytes++;
                inputLeft--;
                unpack->state = 2;
            } else if (unpack->state == 2) {
                unpack->backOffset = (unpack->backOffset | (*inputBytes << 8)) + 1;
                inputBytes++;
                inputLeft--;
                unpack->state = 3;
            } else {
                u8 *outputCursor;
                copyLength = unpack->backLength + 1;
                unpack->remaining -= copyLength;
                unpack->state = 0;
                outputCursor = unpack->output;
                copyFrom = outputCursor - unpack->backOffset;
                while (unpack->backLength != -1) {
                    *outputCursor = *copyFrom;
                    copyFrom++;
                    unpack->output = outputCursor + 1;
                    outputCursor++;
                    unpack->backLength--;
                }
                unpack->flags <<= 1;
                unpack->bitsLeft--;
            }
            if (inputLeft == 0) {
                return;
            }
        } else {
            unpack->flags = *inputBytes;
            inputBytes++;
            unpack->bitsLeft = 8;
            unpack->state = 0;
            inputLeft--;
        }
    }
}

u8 *x3_xenoActorEventAllocStreamPool(u32 size);
s32 x3_xglCdServiceIfPending(void);
void x3_xglSleep(void);

/*
 * Reads the resource pack from the disc in pieces (first up to 4 MB, at the end of the block, then 1 MB at a time
 * into the read area) and unpacks it into the event block from +0x80000 with xevResourceLzssUnpack. Returns the event
 * block.
 */
u8 *x3_xevResourceStreamLoad(void) {
    ItemSourceUnpack lzState;
    u32 fileSize;
    u32 chunkSize;
    u32 roundedSize;
    u32 readOffset;
    u8 *streamBase;
    u8 *firstChunk;
    s32 payloadSize;
    s32 regionEnd;

    chunkSize = 0x400000;
    fileSize = x3_xglCdGetCachedFileSize();
    x3_poolBlockWalkReport();
    streamBase = x3_xenoActorEventAllocStreamPool(ITEM_STREAM_POOL_SIZE);
    if (streamBase == 0) {
        x3_assertFailed("pTop", "XenoActorEvent_ReadItem.euc.c", 445);
    }
    if (fileSize < chunkSize) {
        chunkSize = fileSize;
    }
    roundedSize = (chunkSize + 2047) & 0xFFFFF800;
    firstChunk = streamBase + ITEM_STREAM_POOL_SIZE - roundedSize;
    x3_xglCdReadFilePart(x3_gXevDesc.pathXep, firstChunk, CD_READ_ASYNC, CD_NOTIFY_CURRENT, 0, chunkSize);
    while (x3_xglCdServiceIfPending()) {
        x3_xglSleep();
    }
    memcpy(&payloadSize, firstChunk + 4, sizeof(payloadSize));
    regionEnd = payloadSize + ITEM_PAYLOAD_OFFSET;
    readOffset = chunkSize;
    x3_gXevDesc.packPayloadSize = payloadSize;
    if (ITEM_STREAM_POOL_SIZE < regionEnd) {
        /* The original freed the block and asked for a larger one, in which the first piece read stays where the
         * smaller block had it: the pool hands out the same start. A pool that gives another start would lose the
         * piece, so it is moved with the block. */
        u8 *largerBase;
        u8 *movedChunk;

        x3_poolBlockFree(streamBase);
        largerBase = x3_xenoActorEventAllocStreamPool(regionEnd);
        if (largerBase != 0 && largerBase != streamBase) {
            movedChunk = largerBase + (firstChunk - streamBase);
            memmove(movedChunk, firstChunk, roundedSize);
            firstChunk = movedChunk;
        }
        streamBase = largerBase;
    }
    x3_gXevDesc.streamCursor = streamBase + ITEM_PAYLOAD_OFFSET;
    memset(&lzState, 0, sizeof(lzState));
    lzState.output = x3_gXevDesc.streamCursor;
    lzState.remaining = payloadSize;
    x3_xevResourceLzssUnpack(&lzState, firstChunk + 16, readOffset - 16);
    while (readOffset < fileSize) {
        chunkSize = 0x100000;
        if (fileSize < readOffset + chunkSize) {
            chunkSize = fileSize - readOffset;
        }
        x3_xglCdReadFilePart(x3_gXevDesc.pathXep, x3_xevReadArea(), CD_READ_ASYNC, CD_NOTIFY_CURRENT, readOffset,
                             chunkSize);
        while (x3_xglCdServiceIfPending()) {
        }
        readOffset += 0x100000;
        x3_xevResourceLzssUnpack(&lzState, x3_xevReadArea(), chunkSize);
    }
    x3_poolBlockWalkReport();
    return streamBase;
}

extern s32 x3_gItemSourceReplaceRollKind[];
extern const char *x3_gItemSourceReplacementNames[];
void x3_xenoActorEventRegisterEffect(u8 *effectBase, const XevPackRecord *effectRef, const char *name);
s32 x3_xenoActorEventGetStatus45C(void);
s32 x3_itemHeldOrWornTest(s32 kind);
int x3_itemLinksLoadFromChr(XenoActor *actor, u8 *chr);

/*
 * Resolves the records of the unpacked pack, record by record against the element list: kind 1 (and kind 2 without a
 * costume) registers the record's actors; kind 2 with a costume reads the costume's .chr from the disc over the
 * record's model; kind 3 registers an effect; kind 4 does nothing. Then xenoActorMatrixTableLoad runs over every
 * registered actor. Returns request.
 */
u8 *x3_xevResourceIndexResolve(u8 *request, const XevResourceList *sourceTable) {
    char replacementName[64];
    u8 *cursor;
    const XevPackRecord *record;
    const XevElement *tableEntry;
    XenoActor *registeredEntry;
    u32 recordCount;
    u32 i;
    s32 registerIndex;
    s32 kind;
    s32 replacementIndex;
    s32 useReplacement;
    s32 baseNameLength;
    s32 replacementSize;
    u8 *replacementDest;

    tableEntry = sourceTable->elements;
    x3_gXevDesc.itemCount = sourceTable->count;
    if (x3_gXevDesc.streamCursor == 0) {
        ASSERT(!"not read", "XenoActorEvent_ReadItem.euc.c", 537);
    }
    cursor = x3_gXevDesc.streamCursor;
    recordCount = ((const XevPackIndex *)cursor)->count;
    if (recordCount != x3_gXevDesc.itemCount) {
        /* JP: アイテム数が一致しません
         * EN: Item count does not match. */
        ASSERT_TEXT(
            !"\245\242\245\244\245\306\245\340\277\364\244\254\260\354\303\327\244\267\244\336\244\273\244\363",
            "!\"\245\242\245\244\245\306\245\340\277\364\244\254\260\354\303\327\244\267\244\336\244\273\244\363\"",
            "XenoActorEvent_ReadItem.euc.c", 543);
    }
    x3_gXevDesc.payloadBytes = x3_xenoActorEventGetStatus45C();
    for (i = 0; i < recordCount; i++) {
        record = &((const XevPackIndex *)cursor)->records[i];
        kind = record->kind;
        if (kind == 1) {
            x3_xevResourceEntriesRegister(cursor, record, tableEntry->count);
        } else if (kind == 2) {
            useReplacement = 0;
            replacementIndex = 0;
            if ((GAME_LOOP_BLOCK->loopFlags & LOOP_FLAG_RANDOM_ROLL) != 0) {
                replacementIndex = x3_xevResourceExtensionIndex(tableEntry->name);
                if (replacementIndex >= 0) {
                    useReplacement = x3_itemHeldOrWornTest(x3_gItemSourceReplaceRollKind[replacementIndex]) != 0;
                }
            }
            if (useReplacement) {
                baseNameLength =
                    strlen(x3_gItemSourceReplacementNames[x3_gItemSourceReplacementGroup[replacementIndex]]);
                strcpy(replacementName,
                       x3_gItemSourceReplacementNames[x3_gItemSourceReplacementGroup[replacementIndex]]);
                replacementName[baseNameLength] = '.';
                replacementName[baseNameLength + 1] = 'c';
                replacementName[baseNameLength + 2] = 'h';
                replacementName[baseNameLength + 3] = 'r';
                replacementName[baseNameLength + 4] = 0;
                replacementSize = x3_xglCdGetFileSize(replacementName);
                if (replacementSize > 0) {
                    u8 *costume = x3_xevReadArea();
                    u8 *costumeHeap = 0;

                    replacementDest = cursor + record->links[0];
                    /* B48: a costume model larger than the 1 MiB read area. The original read it into
                     * 0x980000 whatever its size and overwrote the memory after the area. Here a larger model is
                     * read into a buffer of its own size. */
                    if (replacementSize > XEV_READ_AREA_BYTES) {
                        X3_ORIGINAL_DEFECT(B48, "a costume model is larger than the read area");
                        costumeHeap = malloc((size_t)replacementSize + 2048);
                        costume = costumeHeap;
                    }
                    if (costume != 0) {
                        x3_xglCdReadFile(replacementName, costume, CD_READ_SYNC, CD_NOTIFY_CURRENT);
                        memcpy(replacementDest, costume, replacementSize);
                    }
                    free(costumeHeap);
                    for (registerIndex = 0; (u32)registerIndex < tableEntry->count; registerIndex++) {
                        registeredEntry = x3_eventActorRegister();
                        x3_itemLinksLoadFromChr(registeredEntry, replacementDest);
                        x3_XenoActorRebuildBuffers(registeredEntry);
                        registeredEntry->shadowKind = 0;
                    }
                }
            } else {
                x3_xevResourceEntriesRegister(cursor, record, tableEntry->count);
            }
        } else if (kind == 3) {
            x3_xenoActorEventRegisterEffect(cursor, record, tableEntry->name);
        } else if (kind != 4) {
            if (kind == 0) {
                /* JP: 不正なコンバートが行われました
                 * EN: Invalid conversion was performed. */
                ASSERT_TEXT(!"\311\324\300\265\244\312\245\263\245\363\245\320\241\274\245\310\244\254\271\324\244\357"
                             "\244\354\244\336\244\267\244\277",
                            "!\"\311\324\300\265\244\312\245\263\245\363\245\320\241\274\245\310\244\254\271\324\244"
                            "\357\244\354\244\336\244\267\244\277\"",
                            "XenoActorEvent_ReadItem.euc.c", 635);
            } else {
                /* JP: パッキングデータが壊れています
                 * EN: Packing data is corrupted. */
                ASSERT_TEXT(!"\245\321\245\303\245\255\245\363\245\260\245\307\241\274\245\277\244\254\262\365\244\354"
                             "\244\306\244\244\244\336\244\271",
                            "!\"\245\321\245\303\245\255\245\363\245\260\245\307\241\274\245\277\244\254\262\365\244"
                            "\354\244\306\244\244\244\336\244\271\"",
                            "XenoActorEvent_ReadItem.euc.c", 640);
            }
        }
        tableEntry++;
    }
    i = 0;
    while (i < x3_gXevDesc.actorCount) {
        x3_xenoActorMatrixTableLoad(x3_gXevDesc.actors[i], i);
        i++;
    }
    return request;
}

const char x3_itemWeaponPathPrefix[8] = "mdl/wpn";

extern char x3_gItemNamePrefixE3Text[];

/*
 * Loads one resource file named by path from the disc into the memory at cursor, then registers linkEntryCount
 * actors for it. A name that contains "E3_", or whose file part has "_B0" at its fourth character, loads a .pxy and a
 * .txy file; a name that contains "mdl/wpn" loads a .wpn file; other names load a .chr file. Returns the next 64-byte
 * aligned position.
 */
u8 *x3_xevResourceFileLoad(u8 *cursor, char *path, s32 linkEntryCount) {
    u8 *pxyBlock = 0;
    u8 *txyBlock = 0;
    u8 *chrBlock = 0;
    u8 *startCursor;
    char *scan;
    char *baseName;
    s32 pathLen;
    s32 fileSize;
    s32 i;
    XenoActor *resourceEntry;

    startCursor = cursor;
    pathLen = strlen(path);
    scan = path;
    while (*scan != '\0') {
        scan++;
    }
    while (*scan != '/' && scan != path) {
        scan--;
    }
    baseName = (*scan == '/') ? scan + 1 : path;
    if (strstr(path, x3_gItemNamePrefixE3Text) != 0 ||
        (baseName[3] == '_' && baseName[4] == 'B' && baseName[5] == '0')) {
        path[pathLen] = '.';
        path[pathLen + 1] = 'p';
        path[pathLen + 2] = 'x';
        path[pathLen + 3] = 'y';
        path[pathLen + 4] = '\0';
        fileSize = x3_xglCdGetFileSize(path);
        if (fileSize > 0) {
            x3_xglCdReadFile(path, cursor, CD_READ_SYNC, CD_NOTIFY_CURRENT);
            pxyBlock = cursor;
            cursor += fileSize;
            cursor = ALIGN_TO_64(cursor);
        }
        path[pathLen + 1] = 't';
        path[pathLen + 2] = 'x';
        path[pathLen + 3] = 'y';
        fileSize = x3_xglCdGetFileSize(path);
        if (fileSize > 0) {
            x3_xglCdReadFile(path, cursor, CD_READ_SYNC, CD_NOTIFY_CURRENT);
            txyBlock = cursor;
            cursor += fileSize;
            cursor = ALIGN_TO_64(cursor);
        }
    } else {
        if (strstr(path, x3_itemWeaponPathPrefix) != 0) {
            path[pathLen] = '.';
            path[pathLen + 1] = 'w';
            path[pathLen + 2] = 'p';
            path[pathLen + 3] = 'n';
            path[pathLen + 4] = '\0';
        } else {
            path[pathLen] = '.';
            path[pathLen + 1] = 'c';
            path[pathLen + 2] = 'h';
            path[pathLen + 3] = 'r';
            path[pathLen + 4] = '\0';
        }
        fileSize = x3_xglCdGetFileSize(path);
        if (fileSize > 0) {
            x3_xglCdReadFile(path, cursor, CD_READ_SYNC, CD_NOTIFY_CURRENT);
            chrBlock = cursor;
            cursor += fileSize;
            cursor = ALIGN_TO_64(cursor);
        }
    }

    if (chrBlock != 0) {
        x3_gXevDesc.characterBytes += cursor - startCursor;
    } else {
        x3_gXevDesc.modelBytes += cursor - startCursor;
    }

    if (chrBlock != 0) {
        for (i = 0; i < linkEntryCount; i++) {
            resourceEntry = x3_eventActorRegister();
            x3_itemLinksLoadFromChr(resourceEntry, chrBlock);
            x3_XenoActorRebuildBuffers(resourceEntry);
            resourceEntry->shadowKind = 0;
        }
    } else if (linkEntryCount > 0) {
        /* Only the pxy and txy links can be set here; the other three of the original's block stay empty. */
        i = linkEntryCount;
        do {
            i--;
            resourceEntry = x3_eventActorRegister();
            resourceEntry->rsrc[XAct_Rsrc_MDL] = pxyBlock;
            resourceEntry->rsrc[XAct_Rsrc_TEX] = txyBlock;
            resourceEntry->rsrc[XAct_Rsrc_XHR] = 0;
            resourceEntry->rsrc[XAct_Rsrc_XAP] = 0;
            resourceEntry->rsrc[XAct_Rsrc_EntryTableC] = 0;
            x3_XenoActorRebuildBuffers(resourceEntry);
            resourceEntry->shadowKind = 0;
        } while (i != 0);
    }
    return cursor;
}

void x3_xenoActorEventLoadEffectCd(const char *path, u8 **cursor);
void x3_xenoActorEventLoadEffectFile(const char *path, u8 **cursor);

/*
 * Loads the resource files of the element list from the disc or the developer's host: CM_* and PS2* elements are
 * skipped; the effects ("?e???_*" with e, c or p first) go through xenoActorEventLoadEffectCd or
 * xenoActorEventLoadEffectFile; the others are models. Then xenoActorMatrixTableLoad runs over every element.
 * Returns the next free memory position.
 */
u8 *x3_xevResourceListLoad(u8 *diskPosition, const XevResourceList *eventList) {
    const XevElement *file;
    u32 i;

    x3_gXevDesc.itemCount = eventList->count;
    file = eventList->elements;
    for (i = 0; i < eventList->count; i++) {
        char hostPath[128] = "host0:/home/xeno/work/EV_EP3/VCD/";
        char loosePath[sizeof(file->name) + 8];
        const char *fileName = file->name;

        if (fileName[0] == 'C' && fileName[1] == 'M' && fileName[2] == '_') {
        } else if (fileName[0] == 'P' && fileName[1] == 'S' && fileName[2] == '2') {
        } else if ((fileName[0] == 'e' || fileName[0] == 'c' || fileName[0] == 'p') && fileName[1] == 'e' &&
                   fileName[5] == '_') {
            if (x3_xevModeLooseFiles()) {
                x3_xenoActorEventLoadEffectCd(file->name, &diskPosition);
            } else {
                x3_xenoActorEventLoadEffectFile(file->name, &diskPosition);
            }
            x3_gXevDesc.loadedBytes += file->count;
            file++;
            continue;
        } else if (x3_xevModeLooseFiles()) {
            /* The original added the extension in the header buffer itself, past a name that fills its 32 bytes
             * into the count after it. Here the name is copied first. */
            memset(loosePath, 0, sizeof(loosePath));
            memcpy(loosePath, file->name, sizeof(file->name));
            diskPosition = x3_xevResourceFileLoad(diskPosition, loosePath, file->count);
        } else {
            strncat(hostPath, file->name, sizeof(file->name));
            diskPosition = x3_xevResourceLoadLinked(diskPosition, hostPath, file->count);
        }
        file++;
    }
    for (i = 0; i < eventList->count; i++) {
        x3_xenoActorMatrixTableLoad(x3_gXevDesc.actors[i], i);
    }
    return diskPosition;
}

s32 x3_gItemSourceReplacementGroup[30] = {
    0, 1, 2, 3, 4, 5, 6, 6, 7, 7, 7, 7, 8, 9, 10, 10, 10, 11, 11, 11, 12, 13, 14, 14, 14, 15, 15, 16, 16, -1,
};

s32 x3_gItemSourceReplaceRollKind[30] = {
    6, 6, 2, 2, 7, 7, 5, 5, 5, 5, 5, 5, 3, 3, 1, 1, 1, 1, 1, 1, 4, 4, 10, 10, 10, 10, 10, 5, 5, -1,
};

const char *x3_itemSourceExtensions[30] = {
    x3_gItemModelPathChaos00,   x3_gItemModelPathChaosH00,  x3_gItemModelPathJin00,
    x3_gItemModelPathJinH00,    x3_gItemModelPathJr00,      x3_gItemModelPathJrH00,
    x3_gItemModelPathKosmos00,  x3_gItemModelPathKosmos04,  x3_gItemModelPathKosmosH00,
    x3_gItemModelPathKosmosH01, x3_gItemModelPathKosmosH04, x3_gItemModelPathKosmosH05,
    x3_gItemModelPathMomo00,    x3_gItemModelPathMomoH00,   x3_gItemModelPathShion00,
    x3_gItemModelPathShion03,   x3_gItemModelPathShion05,   x3_gItemModelPathShionH00,
    x3_gItemModelPathShionH03,  x3_gItemModelPathShionH05,  x3_gItemModelPathZiggy00,
    x3_gItemModelPathZiggyH00,  x3_gItemModelPathAllen00,   x3_gItemModelPathAllen01,
    x3_gItemModelPathAllen02,   x3_gItemModelPathAllenH00,  x3_gItemModelPathAllenH02,
    x3_gItemModelPathKosmos01,  x3_gItemModelPathKosmos05,  0,
};

const char *x3_gItemSourceReplacementNames[18] = {
    x3_gItemModelPathChaos01,  x3_gItemModelPathChaosH01,  x3_gItemModelPathJin02,
    x3_gItemModelPathJinH02,   x3_gItemModelPathJr02,      x3_gItemModelPathJrH02,
    x3_gItemModelPathKosmos07, x3_gItemModelPathKosmosH07, x3_gItemModelPathMomo01,
    x3_gItemModelPathMomoH01,  x3_gItemModelPathShion06,   x3_gItemModelPathShionH06,
    x3_gItemModelPathZiggy01,  x3_gItemModelPathZiggyH01,  x3_gItemModelPathAllen03,
    x3_gItemModelPathAllenH03, x3_gItemModelPathKosmos18,  0,
};

char x3_gItemNamePrefixE3Text[4] = "E3_";
