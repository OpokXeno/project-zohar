#ifndef INCLUDE_MAIN_CFLLIGHTTEST_H
#define INCLUDE_MAIN_CFLLIGHTTEST_H

typedef unsigned char u8;

typedef struct ViewerSlotCycle {
    u8 unmodeled_00[0x8];
    unsigned int frameCount; /* +0x08 */
} ViewerSlotCycle;

/* One playback object (actor) of a CF LIGHT test slot; the fields are the ones any of the slot functions reads. */
typedef struct ViewerSlotPlayback {
    u8 unk_00[0x20];
    float posX; /* +0x20 */
    float posY; /* +0x24 */
    float posZ; /* +0x28 */
    u8 unk_2C[0x28];
    float offsetX; /* +0x54 */
    u8 unk_58[0x38];
    unsigned int stateFlags; /* +0x90: bit 0x1000 is set on slot 1 */
    u8 unk_94[0x45C];
    float frameTime; /* +0x4F0: current frame, converted to int for the FRAME n line */
    u8 unk_4F4[0x20];
    ViewerSlotCycle *cycle; /* +0x514 */
} ViewerSlotPlayback;

#endif /* INCLUDE_MAIN_CFLLIGHTTEST_H */
