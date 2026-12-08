#ifndef INCLUDE_MAIN_MOTIONVIEWERMENU_H
#define INCLUDE_MAIN_MOTIONVIEWERMENU_H

typedef unsigned char u8;

struct ViewerSlotCycle {
    u8 unmodeled_00[0x8];
    unsigned int frameCount; /* +0x08 */
};

struct ViewerSlotPlayback {
    u8 unmodeled_00[0x4F0];
    float unk_4F0; /* +0x4F0: current frame of the actor (shown as FRAME n on the info line) */
    u8 unmodeled_4F4[0x20];
    struct ViewerSlotCycle *cycle; /* +0x514 */
};

#endif /* INCLUDE_MAIN_MOTIONVIEWERMENU_H */
