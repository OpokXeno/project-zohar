#include "common.h"
#include "shared.h"
#include "main/xgl_dma_handler.h"
#include "main/xgl_intc.h"

/* The INTC handlers registered in xglIntcRecords (main/xgl_dma_handler.h), one per cause: GS, VBlank start,
 * VBlank end, VIF0, VIF1, VU0, VU1, IPU, timer 0, timer 1 (causes 0 and 2..10). Each bumps the
 * count of its cause's record; nine of the ten are the same code, the VIF1 one also runs the timer
 * accumulator. */

/* EE timer 1 count, and VIF1_FBRST, whose STC bit cancels a VIF1 stall. */
#define T1_COUNT ((volatile u32 *)0x10000800)
#define VIF1_FBRST ((volatile u32 *)0x10003c10)
#define VIF_FBRST_STC 8

int x2_xglIntcHandlerGs(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglIntcHandlerVblankStart(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglIntcHandlerVblankEnd(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglIntcHandlerVif0(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

/* The VIF1 handler and timer accumulator. It reads the EE timer 1 count (0x10000800). When
 * intrTimerActive is set it adds the ticks since the start count to intrTimerAccum and clears the
 * flag; otherwise it sets the flag and records the start count. It also bumps its count and
 * cancels a VIF1 stall. */
int x2_xglIntcHandlerVif1(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    if (x2_intrTimerActive) {
        x2_intrTimerAccum += *T1_COUNT - x2_intrTimerStart;
        x2_intrTimerActive = 0;
    } else {
        x2_intrTimerStart = *T1_COUNT;
        x2_intrTimerActive = 1;
    }
    *VIF1_FBRST = VIF_FBRST_STC;
    ExitHandler();
    return 0;
}

/* Clears the timer accumulator. */
void x2_intrTimerReset(void) {
    x2_intrTimerActive = 0;
    x2_intrTimerStart = 0;
    x2_intrTimerAccum = 0;
}

/* Returns the accumulated timer ticks. */
int x2_intrTimerGetAccum(void) {
    return x2_intrTimerAccum;
}

int x2_xglIntcHandlerVu0(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglIntcHandlerVu1(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglIntcHandlerIpu(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglIntcHandlerTimer0(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglIntcHandlerTimer1(int cause) {
    int *count = &x2_xglIntcRecords[x2_xglIntcSlotMap[cause]].count;

    (*count)++;
    ExitHandler();
    return 0;
}
