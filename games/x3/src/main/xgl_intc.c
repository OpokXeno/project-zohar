#include "common.h"
#include "shared.h"
#include "main/xgl_intc.h"

extern XglIntrRecord x3_xglIntcRecords[];

/* INTC cause / DMAC channel -> slot of its record in the table; -1 when none is registered.
 * Both slot maps are volatile: the interrupt handlers read them asynchronously while the
 * main thread (xglIntrInit and the enable/disable calls) writes and tests them. */
extern volatile int x3_xglIntcSlotMap[];

/* Timer accumulator of the VIF1 handler (xgl_intc.c): active flag, start count, ticks total. */
extern int x3_intrTimerActive;

extern int x3_intrTimerStart;

extern int x3_intrTimerAccum;

int x3_xglIntcHandlerGs(int cause);

int x3_xglIntcHandlerVblankStart(int cause);

int x3_xglIntcHandlerVblankEnd(int cause);

int x3_xglIntcHandlerVif0(int cause);

int x3_xglIntcHandlerVif1(int cause);

int x3_xglIntcHandlerVu0(int cause);

int x3_xglIntcHandlerVu1(int cause);

int x3_xglIntcHandlerIpu(int cause);

int x3_xglIntcHandlerTimer0(int cause);

int x3_xglIntcHandlerTimer1(int cause);

/* EE timer 1 count, and VIF1_FBRST, whose STC bit cancels a VIF1 stall. */
#define T1_COUNT ((volatile u32 *)0x10000800)

#define VIF1_FBRST ((volatile u32 *)0x10003c10)

#define VIF_FBRST_STC 8

/* INTC handler for GS: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerGs(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC handler for VBLANK start: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerVblankStart(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC handler for VBLANK end: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerVblankEnd(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC handler for VIF0: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerVif0(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* The VIF1 handler and timer accumulator. It reads the EE timer 1 count (0x10000800). When
 * intrTimerActive is set it adds the ticks since the start count to intrTimerAccum and clears the
 * flag; otherwise it sets the flag and records the start count. It also bumps its event count and
 * cancels a VIF1 stall. */
int x3_xglIntcHandlerVif1(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    if (x3_intrTimerActive) {
        x3_intrTimerAccum += *T1_COUNT - x3_intrTimerStart;
        x3_intrTimerActive = 0;
    } else {
        x3_intrTimerStart = *T1_COUNT;
        x3_intrTimerActive = 1;
    }
    *VIF1_FBRST = VIF_FBRST_STC;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* Clears the timer accumulator. */
void x3_intrTimerReset(void) {
    x3_intrTimerActive = 0;
    x3_intrTimerStart = 0;
    x3_intrTimerAccum = 0;
}

/* Returns the accumulated timer ticks. */
int x3_intrTimerGetAccum(void) {
    return x3_intrTimerAccum;
}

/* INTC handler for VU0: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerVu0(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC handler for VU1: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerVu1(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC handler for IPU: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerIpu(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC handler for timer 0: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerTimer0(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC handler for timer 1: counts one event for its cause, then ends the handler (sync, ei). */
int x3_xglIntcHandlerTimer1(int cause) {
    int *eventCount = &x3_xglIntcRecords[x3_xglIntcSlotMap[cause]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* The INTC causes and DMAC channels the slot maps cover. */
#define XGL_INTC_CAUSES 11

#define XGL_DMAC_CHANNELS 16

void x3_xglIntrInit(void);

int x3_xglIntcGetEventCount(int cause);

int x3_xglIntcEnable(unsigned int cause);

int x3_xglIntcDisable(unsigned int cause);

int x3_xglDmaGetEventCount(int channel);

int x3_xglDmaEnable(unsigned int channel);

int x3_xglDmaDisable(unsigned int channel);

extern int AddIntcHandler(int cause, int (*handler)(int cause), int next);

extern int AddDmacHandler(int channel, int (*handler)(int channel), int next);

void EnableIntc(unsigned int cause, int value);

/* Kernel service 0x15; returns the previous state. */
int DisableIntc(unsigned int cause);

int EnableDmac(int channel);

int DisableDmac(int channel);

/* DMAC slot map: channel -> slot in xglDmaRecords, -1 until xglIntrInit fills it. */
extern volatile int x3_xglDmaSlotMap[XGL_DMAC_CHANNELS];

/* INTC handler table: {handle, count, cause, handler}; the last record has cause -1. */
extern XglIntrRecord x3_xglIntcRecords[12];

/* DMAC handler table: {handle, count, channel, handler}; the last record has channel -1. */
extern XglIntrRecord x3_xglDmaRecords[8];

/* DMAC channel event handlers, one per channel registered in xglDmaRecords: VIF0, VIF1, GIF,
 * from IPU, to IPU, from SPR, to SPR (channels 0, 1, 2, 3, 4, 8, 9). The bodies are identical:
 * each bumps the count of its channel's record and returns 0. */
/* DMAC handler for VIF0: counts one event for its channel's record, then ends the handler (sync, ei). */
int x3_xglDmaHandlerVif0(int channel) {
    int *eventCount = &x3_xglDmaRecords[x3_xglDmaSlotMap[channel]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* DMAC handler for VIF1: counts one event for its channel's record, then ends the handler (sync, ei). */
int x3_xglDmaHandlerVif1(int channel) {
    int *eventCount = &x3_xglDmaRecords[x3_xglDmaSlotMap[channel]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* DMAC handler for GIF: counts one event for its channel's record, then ends the handler (sync, ei). */
int x3_xglDmaHandlerGif(int channel) {
    int *eventCount = &x3_xglDmaRecords[x3_xglDmaSlotMap[channel]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* DMAC handler for IPU-to-EE (from IPU): counts one event for its channel's record, then ends the handler (sync, ei).
 */
int x3_xglDmaHandlerFromIpu(int channel) {
    int *eventCount = &x3_xglDmaRecords[x3_xglDmaSlotMap[channel]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* DMAC handler for EE-to-IPU (to IPU): counts one event for its channel's record, then ends the handler (sync, ei). */
int x3_xglDmaHandlerToIpu(int channel) {
    int *eventCount = &x3_xglDmaRecords[x3_xglDmaSlotMap[channel]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* DMAC handler for SPR-to-EE (from SPR): counts one event for its channel's record, then ends the handler (sync, ei).
 */
int x3_xglDmaHandlerFromSpr(int channel) {
    int *eventCount = &x3_xglDmaRecords[x3_xglDmaSlotMap[channel]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* DMAC handler for EE-to-SPR (to SPR): counts one event for its channel's record, then ends the handler (sync, ei). */
int x3_xglDmaHandlerToSpr(int channel) {
    int *eventCount = &x3_xglDmaRecords[x3_xglDmaSlotMap[channel]].eventCount;

    (*eventCount)++;
    /* The end of an INTC/DMAC handler (SDK eekernel.h ExitHandler): sync, then re-enable interrupts. */
    __asm__ volatile("sync" ::: "memory");
    __asm__ volatile("ei" ::: "memory");
    return 0;
}

/* INTC cause -> its event count, or -1 when no handler is registered for the cause. */
int x3_xglIntcGetEventCount(int cause) {
    volatile int *causeSlot = &x3_xglIntcSlotMap[cause];
    int eventCount = -1;

    if (*causeSlot >= 0) {
        eventCount = x3_xglIntcRecords[*causeSlot].eventCount;
    }
    return eventCount;
}

/* Enables INTC cause `cause` through kernel service 0x14 (EnableIntc) when the cause has a
 * handler. Returns 1 when it did. */
int x3_xglIntcEnable(unsigned int cause) {
    int valid_cause = cause < XGL_INTC_CAUSES;
    int enabled = 0;
    volatile int *causeSlot = &x3_xglIntcSlotMap[cause];

    if (valid_cause && (*causeSlot >= 0)) {
        EnableIntc(cause, 0);
        enabled = 1;
    }
    return enabled;
}

/* Disables INTC cause `cause` through kernel service 0x15 (DisableIntc) when registered. */
int x3_xglIntcDisable(unsigned int cause) {
    int valid_cause = cause < XGL_INTC_CAUSES;
    int disabled = 0;
    volatile int *causeSlot = &x3_xglIntcSlotMap[cause];

    if (valid_cause && (*causeSlot >= 0)) {
        DisableIntc(cause);
        disabled = 1;
    }
    return disabled;
}

/* DMAC channel -> its event count, or -1 when no handler is registered for the channel. */
int x3_xglDmaGetEventCount(int channel) {
    volatile int *channelSlot = &x3_xglDmaSlotMap[channel];
    int eventCount = -1;

    if (*channelSlot >= 0) {
        eventCount = x3_xglDmaRecords[*channelSlot].eventCount;
    }
    return eventCount;
}

/* Enables DMAC channel `channel` through kernel service 0x16 (EnableDmac) when a handler
 * is registered for it. Returns 1 when it did. */
int x3_xglDmaEnable(unsigned int channel) {
    int valid_channel = channel < XGL_DMAC_CHANNELS;
    int enabled = 0;
    volatile int *channelSlot = &x3_xglDmaSlotMap[channel];

    if (valid_channel && (*channelSlot >= 0)) {
        EnableDmac(channel);
        enabled = 1;
    }
    return enabled;
}

/* Disables DMAC channel `channel` through kernel service 0x17 (DisableDmac) when registered. */
int x3_xglDmaDisable(unsigned int channel) {
    int valid_channel = channel < XGL_DMAC_CHANNELS;
    int disabled = 0;
    volatile int *channelSlot = &x3_xglDmaSlotMap[channel];

    if (valid_channel && (*channelSlot >= 0)) {
        DisableDmac(channel);
        disabled = 1;
    }
    return disabled;
}

/* Registers the INTC handlers (AddIntcHandler, 0x10) and the DMAC handlers (AddDmacHandler,
 * 0x12) from their tables, fills in the slot maps and clears the timer accumulator. Called by
 * InitializeSystem. */
void x3_xglIntrInit(void) {
    int i;

    for (i = 0; x3_xglIntcRecords[i].id >= 0; i++) {
        x3_xglIntcSlotMap[x3_xglIntcRecords[i].id] = i;
        x3_xglIntcRecords[i].handle = AddIntcHandler(x3_xglIntcRecords[i].id, x3_xglIntcRecords[i].handler, 0);
    }
    for (i = 0; x3_xglDmaRecords[i].id >= 0; i++) {
        x3_xglDmaSlotMap[x3_xglDmaRecords[i].id] = i;
        x3_xglDmaRecords[i].handle = AddDmacHandler(x3_xglDmaRecords[i].id, x3_xglDmaRecords[i].handler, 0);
    }
    x3_intrTimerActive = 0;
    x3_intrTimerStart = 0;
    x3_intrTimerAccum = 0;
}

int RemoveIntcHandler(int cause, int handlerId);
int RemoveDmacHandler(int channel, int handlerId);

/* Removes every handler xglIntrInit registered (RemoveIntcHandler / RemoveDmacHandler, kernel services
 * 0x11 and 0x13) and disables its INTC cause or DMAC channel. */
void x3_xglIntrRemoveHandlers(void) {
    int i;

    for (i = 0; x3_xglIntcRecords[i].id >= 0; i++) {
        RemoveIntcHandler(x3_xglIntcRecords[i].id, x3_xglIntcRecords[i].handle);
        DisableIntc(x3_xglIntcRecords[i].id);
    }
    for (i = 0; x3_xglDmaRecords[i].id >= 0; i++) {
        RemoveDmacHandler(x3_xglDmaRecords[i].id, x3_xglDmaRecords[i].handle);
        DisableDmac(x3_xglDmaRecords[i].id);
    }
}

/* DMAC channel -> slot map, -1 until xglIntrInit fills it (volatile: read by the DMAC handlers). */
volatile int x3_xglDmaSlotMap[XGL_DMAC_CHANNELS] = {
    -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1,
};

/* INTC handler table: {handle, count, cause, handler}; the last record has cause -1. */
XglIntrRecord x3_xglIntcRecords[12] = {
    {-1, 0, 0, x3_xglIntcHandlerGs},      {-1, 0, 2, x3_xglIntcHandlerVblankStart}, {-1, 0, 3, x3_xglIntcHandlerVblankEnd},
    {-1, 0, 4, x3_xglIntcHandlerVif0},    {-1, 0, 5, x3_xglIntcHandlerVif1},        {-1, 0, 6, x3_xglIntcHandlerVu0},
    {-1, 0, 7, x3_xglIntcHandlerVu1},     {-1, 0, 8, x3_xglIntcHandlerIpu},         {-1, 0, 9, x3_xglIntcHandlerTimer0},
    {-1, 0, 10, x3_xglIntcHandlerTimer1}, {-1, 0, 0, x3_xglIntcHandlerGs},          {-1, 0, -1, (int (*)(int cause))-1},
};

/* DMAC handler table: {handle, count, channel, handler}; the last record has channel -1. */
XglIntrRecord x3_xglDmaRecords[8] = {
    {-1, 0, 0, x3_xglDmaHandlerVif0},    {-1, 0, 1, x3_xglDmaHandlerVif1},       {-1, 0, 2, x3_xglDmaHandlerGif},
    {-1, 0, 3, x3_xglDmaHandlerFromIpu}, {-1, 0, 4, x3_xglDmaHandlerToIpu},      {-1, 0, 8, x3_xglDmaHandlerFromSpr},
    {-1, 0, 9, x3_xglDmaHandlerToSpr},   {-1, 0, -1, (int (*)(int cause))-1},
};
