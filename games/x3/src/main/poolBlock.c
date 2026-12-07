#include "common.h"
#include "main/poolBlock.h"
#include "main/xc_decode.h"
#include "main/srs.h"
#include "main/runtime.h"

typedef unsigned char u8;
typedef unsigned short u16;
typedef int s32;

/*
 * Block header that sits 0x40 bytes before the payload handed to these functions.
 * magic is 0xAAAA while the block is live; nextTag links the active list; tagWords[] is
 * indexed by a field number (field N is at header + 0x10 + 4 * N).
 */
typedef struct PoolBlockTag PoolBlockTag;
struct PoolBlockTag {
    u16 magic;             /* 0x00 */
    u8 unk_02[2];          /* 0x02 */
    s32 blockUnits;        /* 0x04: payload size in 0x40-byte units (the header is not counted) */
    PoolBlockTag *prevTag; /* 0x08 */
    PoolBlockTag *nextTag; /* 0x0C */
    s32 tagWords[12];      /* 0x10..0x3F; the payloadAddr starts at 0x40 */
};

#define POOL_BLOCK_MAGIC_LIVE 0xAAAA /* magic of an allocated block */
#define POOL_BLOCK_MAGIC_FREE 0x1111 /* magic of a free block */
#define POOL_BLOCK_UNIT_SHIFT 6      /* block size units are 0x40 bytes */

extern PoolBlockTag *x3_gPoolActiveTagHead;
extern s32 x3_gPoolTotalUnits;

/* Initialises the pool: the whole region becomes one free block (blockUnits excludes its own header). */
void x3_poolInit(PoolBlockTag *poolStart, unsigned int poolSizeBytes) {
    PoolBlockTag *blockTag;

    x3_gPoolActiveTagHead = poolStart;
    x3_gPoolTotalUnits = poolSizeBytes >> POOL_BLOCK_UNIT_SHIFT;
    memset(poolStart, 0, 0x40);
    blockTag = x3_gPoolActiveTagHead;
    blockTag->magic = POOL_BLOCK_MAGIC_FREE;
    blockTag->blockUnits = x3_gPoolTotalUnits - 1;
}

/*
 * Allocates size bytes from the pool: best-fit search of the block list (an exact fit ends it), the chosen block
 * becomes live and the unused tail is split off as a new free block. Returns the payload, or 0 when nothing fits.
 * An unknown block magic aborts the search after poolBlockWalkReport reports the list.
 */
void *x3_poolBlockAlloc(s32 requestBytes) {
    PoolBlockTag *followingTag;
    unsigned int foundUnits;
    PoolBlockTag *blockTag;
    unsigned int bestUnits;
    PoolBlockTag *found;
    unsigned int unitsNeeded;

    unitsNeeded = ((unsigned int)requestBytes + 0x3F) >> POOL_BLOCK_UNIT_SHIFT;
    blockTag = x3_gPoolActiveTagHead;
    found = 0;
    bestUnits = x3_gPoolTotalUnits;

    while (blockTag != 0) {
        if (blockTag->magic == POOL_BLOCK_MAGIC_FREE) {
            if (blockTag->blockUnits >= unitsNeeded && blockTag->blockUnits < bestUnits) {
                bestUnits = blockTag->blockUnits;
                found = blockTag;
                if (bestUnits == unitsNeeded) {
                    break;
                }
            }
        } else if (blockTag->magic != POOL_BLOCK_MAGIC_LIVE) {
            x3_poolBlockWalkReport();
            break;
        }
        blockTag = blockTag->nextTag;
    }
    if (found == 0) {
        return 0;
    }
    found->magic = POOL_BLOCK_MAGIC_LIVE;
    memset(&found->tagWords[0], 0, 12);
    foundUnits = found->blockUnits;
    if (foundUnits != unitsNeeded) {
        /* kept: blockTag is reused for the split-off tail block; that decides the register use. */
        blockTag = found + unitsNeeded + 1;
        blockTag->magic = POOL_BLOCK_MAGIC_FREE;
        blockTag->blockUnits = foundUnits - unitsNeeded - 1;
        blockTag->prevTag = found;
        followingTag = found->nextTag;
        blockTag->nextTag = followingTag;
        if (followingTag != 0) {
            followingTag->prevTag = blockTag;
        }
        found->blockUnits = unitsNeeded;
        found->nextTag = blockTag;
    }
    return &found[1];
}

/*
 * Resizes a pool allocation. size 0 frees it; a null payload allocates; a same-size request only clears the tag
 * words; a larger one allocates a new block, copies the old payload and frees it; a smaller one splits the tail off
 * as a free block (merged with a free successor). Returns the payload, or 0.
 */
void *x3_poolBlockResize(void *payloadAddr, s32 requestBytes) {
    PoolBlockTag *blockTag;
    PoolBlockTag *headerTag;
    PoolBlockTag *followingTag;
    void *resultPayload;
    unsigned int unitsNeeded;

    blockTag = (PoolBlockTag *)payloadAddr - 1;
    if (requestBytes == 0) {
        x3_poolBlockFree(payloadAddr);
        return 0;
    }
    if (payloadAddr == 0) {
        return x3_poolBlockAlloc(requestBytes);
    }
    unitsNeeded = ((unsigned int)requestBytes + 0x3F) >> POOL_BLOCK_UNIT_SHIFT;
    if (blockTag->blockUnits == unitsNeeded) {
        memset(&blockTag->tagWords[0], 0, 12);
        return payloadAddr;
    }
    if (blockTag->blockUnits < unitsNeeded) {
        resultPayload = x3_poolBlockAlloc(requestBytes);
        if (resultPayload == 0) {
            return 0;
        }
        bcopy(payloadAddr, resultPayload, blockTag->blockUnits << POOL_BLOCK_UNIT_SHIFT);
        x3_poolBlockFree(payloadAddr);
    } else {
        /* kept: blockTag is reused for the split-off tail block; that decides the register use. */
        headerTag = blockTag;
        blockTag = headerTag + unitsNeeded + 1;
        blockTag->prevTag = headerTag;
        blockTag->magic = POOL_BLOCK_MAGIC_FREE;
        blockTag->blockUnits = headerTag->blockUnits - unitsNeeded - 1;
        blockTag->nextTag = headerTag->nextTag;
        memset(&headerTag->tagWords[0], 0, 12);
        headerTag->blockUnits = unitsNeeded;
        headerTag->nextTag = blockTag;
        followingTag = blockTag->nextTag;
        if (followingTag != 0) {
            followingTag->prevTag = blockTag;
            if (followingTag->magic == POOL_BLOCK_MAGIC_FREE) {
                blockTag->blockUnits = blockTag->blockUnits + followingTag->blockUnits + 1;
                followingTag = followingTag->nextTag;
                blockTag->nextTag = followingTag;
                if (followingTag != 0) {
                    followingTag->prevTag = blockTag;
                }
            }
        }
        resultPayload = &headerTag[1];
    }
    return resultPayload;
}

/*
 * Frees a pool block: it becomes free, then merges with a free successor and with a free predecessor.
 * A null payload or a block that is not live is ignored.
 */
void x3_poolBlockFree(void *payloadAddr) {
    PoolBlockTag *blockTag = payloadAddr;
    PoolBlockTag *neighbour;

    if (blockTag == 0) {
        return;
    }
    blockTag--;
    if (blockTag->magic == POOL_BLOCK_MAGIC_FREE) {
        return;
    }
    if (blockTag->magic != POOL_BLOCK_MAGIC_LIVE) {
        return;
    }
    neighbour = blockTag->nextTag;
    blockTag->magic = POOL_BLOCK_MAGIC_FREE;
    if (neighbour != 0 && neighbour->magic == POOL_BLOCK_MAGIC_FREE) {
        blockTag->blockUnits = blockTag->blockUnits + neighbour->blockUnits + 1;
        neighbour = neighbour->nextTag;
        blockTag->nextTag = neighbour;
        if (neighbour != 0) {
            neighbour->prevTag = blockTag;
        }
    }
    neighbour = blockTag->prevTag;
    if (neighbour != 0 && neighbour->magic == POOL_BLOCK_MAGIC_FREE) {
        PoolBlockTag *after = blockTag->nextTag;

        neighbour->blockUnits = neighbour->blockUnits + blockTag->blockUnits + 1;
        neighbour->nextTag = after;
        if (after != 0) {
            after->prevTag = neighbour;
        }
    }
}

/* Returns the largest free block size in bytes (0 when none, or when the list holds an unknown block). */
u32 x3_poolBlockLargestFree(void) {
    PoolBlockTag *blockTag;
    unsigned int largest;
    unsigned int blockBytes;

    largest = 0;
    blockTag = x3_gPoolActiveTagHead;
    if (blockTag != 0) {
        do {
            if (blockTag->magic != POOL_BLOCK_MAGIC_FREE) {
                if (blockTag->magic != POOL_BLOCK_MAGIC_LIVE) {
                    return 0;
                }
            } else {
                blockBytes = blockTag->blockUnits << POOL_BLOCK_UNIT_SHIFT;
                if (largest < blockBytes) {
                    largest = blockBytes;
                }
            }
            blockTag = blockTag->nextTag;
        } while (blockTag != 0);
    }
    return largest;
}

/* Returns the payload size in bytes of a live block, 0 for a null or non-live payload. */
s32 x3_poolLiveBlockPayloadSize(void *payloadAddr) {
    PoolBlockTag *blockTag;
    s32 payloadBytes = 0;

    if (payloadAddr == 0) {
        return payloadBytes;
    }
    blockTag = (PoolBlockTag *)payloadAddr - 1;
    if (blockTag->magic != POOL_BLOCK_MAGIC_LIVE) {
        return payloadBytes;
    }
    return blockTag->blockUnits << POOL_BLOCK_UNIT_SHIFT;
}

/* Returns tag word fieldNumber of a live block, -1 when the block is not live. */
s32 x3_poolBlockTagWordGet(void *payloadAddr, s32 fieldNumber) {
    PoolBlockTag *blockTag;

    blockTag = payloadAddr;
    blockTag = blockTag - 1; /* sizeof(PoolBlockTag) == 0x40: the headerTag is one block before the payloadAddr */
    if (blockTag->magic == POOL_BLOCK_MAGIC_LIVE) {
        return blockTag->tagWords[fieldNumber];
    }
    return -1;
}

/* Stores storedWord in tag word fieldNumber of a live block; returns 1 when stored, 0 otherwise. */
s32 x3_poolBlockTagWordSet(void *payloadAddr, s32 fieldNumber, s32 storedWord) {
    PoolBlockTag *blockTag;

    blockTag = payloadAddr;
    blockTag = blockTag - 1; /* sizeof(PoolBlockTag) == 0x40: the headerTag is one block before the payloadAddr */
    if (blockTag->magic == POOL_BLOCK_MAGIC_LIVE) {
        blockTag->tagWords[fieldNumber] = storedWord;
        return 1;
    }
    return 0;
}

/* Returns the payload of the first live block whose tag word fieldNumber, masked by mask, equals expected.
 * The search starts after previousPayload, or at the list head when it is null; 0 when none matches. */
void *x3_poolBlockFindByTag(void *previousPayload, s32 fieldNumber, s32 expected, s32 mask) {
    PoolBlockTag *blockTag;

    blockTag = x3_gPoolActiveTagHead;
    if (previousPayload != 0) {
        blockTag = (PoolBlockTag *)previousPayload - 1;
        blockTag = blockTag->nextTag;
    }
    while (blockTag != 0) {
        if (blockTag->magic == POOL_BLOCK_MAGIC_LIVE) {
            if ((blockTag->tagWords[fieldNumber] & mask) == expected) {
                return blockTag + 1;
            }
        }
        blockTag = blockTag->nextTag;
    }
    return 0;
}

/* Frees every live block whose tag word fieldNumber, masked by mask, equals expected; returns how many were freed. The
 * list is rescanned from the head after each free. */
s32 x3_poolReleaseMatching(s32 fieldNumber, s32 expected, s32 mask) {
    s32 releasedCount;
    PoolBlockTag *blockTag;

    blockTag = x3_gPoolActiveTagHead;
    releasedCount = 0;
    if (blockTag != 0) {
        do {
            if ((blockTag->magic == POOL_BLOCK_MAGIC_LIVE) && ((blockTag->tagWords[fieldNumber] & mask) == expected)) {
                releasedCount += 1;
                x3_poolBlockFree(&blockTag->tagWords[12]);
                blockTag = x3_gPoolActiveTagHead;
            } else {
                blockTag = blockTag->nextTag;
            }
        } while (blockTag != 0);
    }
    return releasedCount;
}

/* Frees every live block whose tag word fieldNumber, masked by mask, differs from expected; returns how many were
 * freed. The list is rescanned from the head after each free. */
s32 x3_poolReleaseNonMatching(s32 fieldNumber, s32 expected, s32 mask) {
    s32 releasedCount;
    PoolBlockTag *blockTag;

    blockTag = x3_gPoolActiveTagHead;
    releasedCount = 0;
    if (blockTag != 0) {
        do {
            if ((blockTag->magic == POOL_BLOCK_MAGIC_LIVE) && ((blockTag->tagWords[fieldNumber] & mask) != expected)) {
                releasedCount += 1;
                x3_poolBlockFree(&blockTag->tagWords[12]);
                blockTag = x3_gPoolActiveTagHead;
            } else {
                blockTag = blockTag->nextTag;
            }
        } while (blockTag != 0);
    }
    return releasedCount;
}

/* Local copy of poolBlockTagWordGet for poolBlockWalkReport (kept as a separate copy: it decides the loop-invariant
 * hoisting). */
static inline s32 tagWordGet(void *payloadAddr, s32 fieldNumber) {
    PoolBlockTag *blockTag;

    blockTag = payloadAddr;
    blockTag = blockTag - 1; /* the headerTag is one block before the payloadAddr */
    if (blockTag->magic == POOL_BLOCK_MAGIC_LIVE) {
        return blockTag->tagWords[fieldNumber];
    }
    return -1;
}
/*
 * Walks the pool's live blocks and reports each by its role (tag word 1): an srs effect block looks up its
 * effect name and scans it back to the last '\\' path separator; three roles are skipped (the sound work bank
 * 0xCF800000, the effect block 0xCF102001 and the unpacked map archive 0xCF080000); for any other role the resource key
 * (tag word 0) is passed to xcKeyRecordSuffix when xcKeyRecordName recognises it. Stops at a block with an unknown
 * magic. Case order and the per-case continue statements are kept as written: they fix the original case-tree layout
 * and loop-invariant hoisting.
 */
void x3_poolBlockWalkReport(void) {
    PoolBlockTag *blockTag;
    unsigned int key;
    signed char *name;
    signed char *separator;

    blockTag = x3_gPoolActiveTagHead;
    while (blockTag != 0) {
        if (blockTag->magic == POOL_BLOCK_MAGIC_FREE) {
            blockTag = blockTag->nextTag;
            continue;
        }
        if (blockTag->magic != POOL_BLOCK_MAGIC_LIVE) {
            return;
        }
        key = tagWordGet(&blockTag[1], 1);
        switch (key) {
        case POOL_TAG_SOUND_WORK: blockTag = blockTag->nextTag; continue;
        case POOL_TAG_EFFECT_PARAM:
            name = x3_srsEffectPrepare(tagWordGet(&blockTag[1], 2));
            separator = name + strlen((char *)name);
            do {
                separator--;
            } while (*separator != '\\');
            break;
        case POOL_TAG_EFFECT: blockTag = blockTag->nextTag; continue;
        case POOL_TAG_UNPACKED_MAP: blockTag = blockTag->nextTag; continue;
        default:
            if (x3_xcKeyRecordName(blockTag->tagWords[0]) != 0) {
                x3_xcKeyRecordSuffix(blockTag->tagWords[0]);
            }
            blockTag = blockTag->nextTag;
            continue;
        }
        blockTag = blockTag->nextTag;
    }
}

/* .sdata: the pool block tag words and the 4-byte name strings (each array is followed by its alignment fill). */
PoolBlockTag *x3_gPoolActiveTagHead = 0;
s32 x3_gPoolTotalUnits = 0;
/* Two unused zero words (nothing reads or writes them); they only sit before the "cf\\" string. */
s32 x3_gPoolUnusedWordA = 0;
s32 x3_gPoolUnusedWordB = 0;
char x3_gCfPathPrefixText[4] = "cf\\";
char x3_gAssetCodeB22Text[4] = "B22";
char x3_gAssetCodeB21Text[4] = "B21";
char x3_gAssetCodeB20Text[4] = "B20";
char x3_gAssetCodeB19Text[4] = "B19";
char x3_gAssetCodeB18Text[4] = "B18";
char x3_gAssetCodeB17Text[4] = "B17";
char x3_gAssetCodeB16Text[4] = "B16";
char x3_gAssetCodeB15Text[4] = "B15";
char x3_gAssetCodeB14Text[4] = "B14";
char x3_gAssetCodeB13Text[4] = "B13";
char x3_gAssetCodeB12Text[4] = "B12";
char x3_gAssetCodeB11Text[4] = "B11";
char x3_gAssetCodeB10Text[4] = "B10";
char x3_gAssetCodeB09Text[4] = "B09";
char x3_gAssetCodeB08Text[4] = "B08";
char x3_gAssetCodeB07Text[4] = "B07";
char x3_gAssetCodeB06Text[4] = "B06";
char x3_gAssetCodeB05Text[4] = "B05";
char x3_gAssetCodeB04Text[4] = "B04";
char x3_gAssetCodeB03Text[4] = "B03";
char x3_gAssetCodeB02Text[4] = "B02";
char x3_gAssetCodeB01Text[4] = "B01";
char x3_gAssetCodeM78Text[4] = "M78";
char x3_gAssetCodeM57Text[4] = "M57";
char x3_gAssetCodeM56Text[4] = "M56";
char x3_gAssetCodeM55Text[4] = "M55";
char x3_gAssetCodeM32Text[4] = "M32";
char x3_gAssetCodeM11Text[4] = "M11";
char x3_gAssetCodeM09Text[4] = "M09";
char x3_gAssetCodeM02Text[4] = "M02";
char x3_gAssetCodeS04Text[4] = "S04";
char x3_gAssetCodeS02Text[4] = "S02";
char x3_gAssetCodeS01Text[4] = "S01";
char x3_gAssetCodeA01Text[4] = "A01";
char x3_gAssetCodeC24Text[4] = "C24";
char x3_gAssetCodeC23Text[4] = "C23";
char x3_gAssetCodeC22Text[4] = "C22";
char x3_gAssetCodeC21Text[4] = "C21";
char x3_gAssetCodeC20Text[4] = "C20";
char x3_gAssetCodeC19Text[4] = "C19";
char x3_gAssetCodeC18Text[4] = "C18";
char x3_gAssetCodeC17Text[4] = "C17";
char x3_gAssetCodeC16Text[4] = "C16";
char x3_gAssetCodeC15Text[4] = "C15";
char x3_gAssetCodeC14Text[4] = "C14";
char x3_gAssetCodeC13Text[4] = "C13";
char x3_gAssetCodeC12Text[4] = "C12";
char x3_gAssetCodeC11Text[4] = "C11";
char x3_gAssetCodeC10Text[4] = "C10";
char x3_gAssetCodeC09Text[4] = "C09";
char x3_gAssetCodeC08Text[4] = "C08";
char x3_gAssetCodeC07Text[4] = "C07";
char x3_gAssetCodeC06Text[4] = "C06";
char x3_gAssetCodeC05Text[4] = "C05";
char x3_gAssetCodeC04Text[4] = "C04";
char x3_gAssetCodeC03Text[4] = "C03";
char x3_gAssetCodeC02Text[4] = "C02";
char x3_gAssetCodeC01Text[4] = "C01";
char x3_gAssetCodeE54Text[4] = "E54";
char x3_gAssetCodeE53Text[4] = "E53";
char x3_gAssetCodeE52Text[4] = "E52";
char x3_gAssetCodeE50Text[4] = "E50";
char x3_gAssetCodeE49Text[4] = "E49";
char x3_gAssetCodeE47Text[4] = "E47";
char x3_gAssetCodeE45Text[4] = "E45";
char x3_gAssetCodeE44Text[4] = "E44";
char x3_gAssetCodeE43Text[4] = "E43";
char x3_gAssetCodeE42Text[4] = "E42";
char x3_gAssetCodeE39Text[4] = "E39";
char x3_gAssetCodeE38Text[4] = "E38";
char x3_gAssetCodeE37Text[4] = "E37";
char x3_gAssetCodeE35Text[4] = "E35";
char x3_gAssetCodeE32Text[4] = "E32";
char x3_gAssetCodeE31Text[4] = "E31";
char x3_gAssetCodeE30Text[4] = "E30";
char x3_gAssetCodeE28Text[4] = "E28";
char x3_gAssetCodeE27Text[4] = "E27";
char x3_gAssetCodeE26Text[4] = "E26";
char x3_gAssetCodeE25Text[4] = "E25";
char x3_gAssetCodeE22Text[4] = "E22";
char x3_gAssetCodeE21Text[4] = "E21";
char x3_gAssetCodeE20Text[4] = "E20";
char x3_gAssetCodeE19Text[4] = "E19";
char x3_gAssetCodeE18Text[4] = "E18";
char x3_gAssetCodeE16Text[4] = "E16";
char x3_gAssetCodeE15Text[4] = "E15";
char x3_gAssetCodeE14Text[4] = "E14";
char x3_gAssetCodeE12Text[4] = "E12";
char x3_gAssetCodeE11Text[4] = "E11";
char x3_gAssetCodeE10Text[4] = "E10";
char x3_gAssetCodeE08Text[4] = "E08";
char x3_gAssetCodeE07Text[4] = "E07";
char x3_gAssetCodeE06Text[4] = "E06";
char x3_gAssetCodeE05Text[4] = "E05";
char x3_gAssetCodeE04Text[4] = "E04";
char x3_gAssetCodeE03Text[4] = "E03";
char x3_gAssetCodeE02Text[4] = "E02";
char x3_gAssetCodeE01Text[4] = "E01";
char x3_gSoundBankSuffixText[4] = ".sb";
