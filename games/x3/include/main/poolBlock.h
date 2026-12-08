/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_POOLBLOCK_H
#define INCLUDE_MAIN_POOLBLOCK_H

#include "shared.h"

/* The best-fit memory pool of the game. A pool block's tag header sits 0x40 bytes before its payload; these take and
 * return the payload address. Tag word 1 holds the role of the block (0xCFxxxxxx). */

/* Starts the pool over [poolArea, poolArea + poolSizeBytes). The area is upper memory: the original's
 * poolInit(0xE00000, 0x1200000) is x3_poolInit(x3_memUpperAt(0xE00000), 0x1200000) (x3_memory.h). */
void x3_poolInit(void *poolArea, unsigned int poolSizeBytes);
void *x3_poolBlockResize(void *payloadAddr, int requestBytes);
/* The payload size in bytes of a live block, 0 for a null or a free block. */
int x3_poolLiveBlockPayloadSize(void *payloadAddr);
int x3_poolReleaseMatching(int fieldNumber, int expected, int mask);
int x3_poolReleaseNonMatching(int fieldNumber, int expected, int mask);
void x3_poolBlockWalkReport(void);
/* The largest free pool block in bytes (0 when none, or when the list holds an unknown block). */
u32 x3_poolBlockLargestFree(void);
void *x3_poolBlockAlloc(int size);
void x3_poolBlockFree(void *payload);
int x3_poolBlockTagWordGet(void *payloadAddr, int fieldNumber);
int x3_poolBlockTagWordSet(void *payloadAddr, int fieldNumber, int storedWord);
/* Walks the active pool blocks after previousPayload (0 = from the head) and returns the payload of the next live block
 * whose tag word fieldNumber, ANDed with mask, equals expected; 0 when there is none. */
void *x3_poolBlockFindByTag(void *previousPayload, int fieldNumber, int expected, int mask);

/* Block roles kept in tag word 1 of a pool block: the effect file roles, and the roles poolBlockWalkReport skips
 * (the sound work bank and the unpacked map archive). */
#define POOL_TAG_COMMAND_SUBMIT 0xCF100000
#define POOL_TAG_COMMAND_REPLACE 0xCF101000
#define POOL_TAG_EFFECT_PARAM 0xCF102000
#define POOL_TAG_EFFECT 0xCF102001
#define POOL_TAG_SOUND_WORK 0xCF800000
#define POOL_TAG_UNPACKED_MAP 0xCF080000
#define POOL_TAG_MAP_SLOT_BANK_0300                                                                                    \
    0xCF010300 /* a map slot bank of 0x4E080 bytes (stageState); the roster cursor code also finds its payload by this \
                  role */

#endif
