/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SEFEFFECTRUNTIME_H
#define INCLUDE_MAIN_SEFEFFECTRUNTIME_H

/* Types owned by main/sefEffectRuntime and shared with other TUs. */

#include "shared.h"

/* Sef entry table in .data at 0x4541A0: 24 entries of 0x15A0 bytes, then the entry count at +0x20710. */
typedef struct SefEntry {
    unsigned char unmodeled_000[0xCC0];
    Vector4 slotVectors[64]; /* +0xCC0 */
    unsigned char unmodeled_10C0[0x1550 - 0x10C0];
    int id;               /* +0x1550 */
    int effectEntryFlags; /* +0x1554 */
    unsigned char unmodeled_1558[0x155C - 0x1558];
    signed char slotFlags[0x20]; /* +0x155C: bit 0 = slot set */
    unsigned char unmodeled_157C[0x1592 - 0x157C];
    short unmodeled_1592; /* +0x1592 */
    unsigned char unmodeled_1594[0x15A0 - 0x1594];
} SefEntry;

/* The entry table of the effect system in .data at 0x4541A0: 24 entries of 0x15A0 bytes, then the entry count at
 * +0x20710. */
typedef struct SefEntryTable {
    SefEntry effectEntries[24];
    unsigned char unmodeled_20700[0x10];
    int effectEntryCount; /* +0x20710 */
    unsigned char unmodeled_20714[0x0C];
} SefEntryTable;

/* .data word at 0x3E46B0; the object is larger than the -G8 small-data limit, so it is addressed absolutely. */
typedef struct SefFlagBlock {
    int flags; /* +0x00 */
    unsigned char unmodeled_04[0x08 - 0x04];
    short placeNumber; /* +0x08: GameLoopBlock.placeNumber, the current place number (0x1DB0 counts in the save image
                              pack); signed here, the original loads it signed */
    unsigned char unmodeled_0A[0x10 - 0x0A];
} SefFlagBlock;

extern SefFlagBlock x3_gGameLoopRuntimeStorage;

/* Clears the status words of gRenderStateBlock; takes no argument. */
void x3_sefResetDrawState(void);

/* One spawn request (the argument of sefSpawnEffectFromRequest); the unk_ words keep their offsets. */
typedef struct SefSpawnRequest {
    int sourceActor; /* +0x00: the XenoActor, an int in main like the next four */
    int target;      /* +0x04 */
    int children[3]; /* +0x08: children 0, 1 and 3 of the sourceActor */
    int unk_14;
    int unk_18;
    int unk_1C;
    int unk_20;
    int playState; /* +0x24: play state (0 attaches the effect to its actors; any other value places it with the vectors
                      below) */
    int effectName;              /* +0x28: name of the effect (char *); when nonzero the effect key is
                                    srsParseEffectFileName(effectName) */
    int effectKey;               /* +0x2C: effect key */
    float speed;                 /* +0x30: speed (1.0 by default) */
    int reuseRecord;             /* +0x34: record to reuse, or -1 for a new one */
    unsigned short spawnCounter; /* +0x38: copied into the scheduler entry */
    unsigned short unk_3A;
    unsigned short unk_3C;
    unsigned short unk_3E;
    AlignedVector4 vector40; /* +0x40 */
    AlignedVector4 vector50; /* +0x50 */
    AlignedVector4 vector60; /* +0x60 */
    AlignedVector4 vector70; /* +0x70 */
} SefSpawnRequest;

#endif
