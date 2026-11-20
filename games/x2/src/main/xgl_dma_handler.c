#include "common.h"
#include "shared.h"
#include "main/xgl_dma_handler.h"
#include "main/xgl_intc.h"

int AddIntcHandler(int cause, int (*handler)(int cause), int next);
int AddDmacHandler(int channel, int (*handler)(int channel), int next);
/* Declared with a second argument: the original clears $a1 before both syscalls, which the
 * one-argument SDK prototype would not do. */
void EnableIntc(unsigned int cause, int value);
void DisableIntc(unsigned int cause, int value);

/* Interrupt and DMA event registry. Two tables of 16-byte records share one layout:
 * {handle, count, id, handler}. The handle comes back from AddIntcHandler or
 * AddDmacHandler (kernel services 0x10 and 0x12); the count is bumped by the
 * DMAC channel handlers below; the id is the INTC cause or the DMAC channel. */

/* DMAC channel event handlers, one per channel registered in xglDmaRecords: VIF0, VIF1, GIF,
 * from IPU, to IPU, from SPR, to SPR (channels 0, 1, 2, 3, 4, 8, 9). The bodies are identical:
 * each bumps the count of its channel's record and returns 0. */
int x2_xglDmaHandlerVif0(int channel) {
    int *count = &x2_xglDmaRecords[x2_xglDmaSlotMap[channel]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglDmaHandlerVif1(int channel) {
    int *count = &x2_xglDmaRecords[x2_xglDmaSlotMap[channel]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglDmaHandlerGif(int channel) {
    int *count = &x2_xglDmaRecords[x2_xglDmaSlotMap[channel]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglDmaHandlerFromIpu(int channel) {
    int *count = &x2_xglDmaRecords[x2_xglDmaSlotMap[channel]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglDmaHandlerToIpu(int channel) {
    int *count = &x2_xglDmaRecords[x2_xglDmaSlotMap[channel]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglDmaHandlerFromSpr(int channel) {
    int *count = &x2_xglDmaRecords[x2_xglDmaSlotMap[channel]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

int x2_xglDmaHandlerToSpr(int channel) {
    int *count = &x2_xglDmaRecords[x2_xglDmaSlotMap[channel]].count;

    (*count)++;
    ExitHandler();
    return 0;
}

/* INTC cause -> its event count, or -1 when no handler is registered for the cause. */
int x2_xglIntcGetEventCount(int cause) {
    volatile int *slot = &x2_xglIntcSlotMap[cause];
    int count = -1;

    if (*slot >= 0) {
        count = x2_xglIntcRecords[*slot].count;
    }
    return count;
}

/* Enables INTC cause `cause` through kernel service 0x14 (EnableIntc) when the cause has a
 * handler. Returns 1 when it did. */
int x2_xglIntcEnable(unsigned int cause) {
    int valid_cause = cause < XGL_INTC_CAUSES;
    int enabled = 0;
    volatile int *slot = &x2_xglIntcSlotMap[cause];

    if (valid_cause && (*slot >= 0)) {
        EnableIntc(cause, 0);
        enabled = 1;
    }
    return enabled;
}

/* Disables INTC cause `cause` through kernel service 0x15 (DisableIntc) when registered. */
int x2_xglIntcDisable(unsigned int cause) {
    int valid_cause = cause < XGL_INTC_CAUSES;
    int disabled = 0;
    volatile int *slot = &x2_xglIntcSlotMap[cause];

    if (valid_cause && (*slot >= 0)) {
        DisableIntc(cause, 0);
        disabled = 1;
    }
    return disabled;
}

/* DMAC channel -> its event count, or -1 when no handler is registered for the channel. */
int x2_xglDmaGetEventCount(int channel) {
    volatile int *slot = &x2_xglDmaSlotMap[channel];
    int count = -1;

    if (*slot >= 0) {
        count = x2_xglDmaRecords[*slot].count;
    }
    return count;
}

int EnableDmac(int channel);
int DisableDmac(int channel);

/* Enables DMAC channel `channel` through kernel service 0x16 (EnableDmac) when a handler
 * is registered for it. Returns 1 when it did. */
int x2_xglDmaEnable(unsigned int channel) {
    int valid_channel = channel < XGL_DMAC_CHANNELS;
    int enabled = 0;
    volatile int *slot = &x2_xglDmaSlotMap[channel];

    if (valid_channel && (*slot >= 0)) {
        EnableDmac(channel);
        enabled = 1;
    }
    return enabled;
}

/* Disables DMAC channel `channel` through kernel service 0x17 (DisableDmac) when registered. */
int x2_xglDmaDisable(unsigned int channel) {
    int valid_channel = channel < XGL_DMAC_CHANNELS;
    int disabled = 0;
    volatile int *slot = &x2_xglDmaSlotMap[channel];

    if (valid_channel && (*slot >= 0)) {
        DisableDmac(channel);
        disabled = 1;
    }
    return disabled;
}

/* Registers the INTC handlers (AddIntcHandler, 0x10) and the DMAC handlers (AddDmacHandler,
 * 0x12) from their tables, fills in the slot maps and clears the timer accumulator. Called by
 * InitializeSystem. */
void x2_xglIntrInit(void) {
    int i;

    for (i = 0; x2_xglIntcRecords[i].id >= 0; i++) {
        x2_xglIntcSlotMap[x2_xglIntcRecords[i].id] = i;
        x2_xglIntcRecords[i].handle = AddIntcHandler(x2_xglIntcRecords[i].id, x2_xglIntcRecords[i].handler, 0);
    }
    for (i = 0; x2_xglDmaRecords[i].id >= 0; i++) {
        x2_xglDmaSlotMap[x2_xglDmaRecords[i].id] = i;
        x2_xglDmaRecords[i].handle = AddDmacHandler(x2_xglDmaRecords[i].id, x2_xglDmaRecords[i].handler, 0);
    }
    x2_intrTimerActive = 0;
    x2_intrTimerStart = 0;
    x2_intrTimerAccum = 0;
}

/* INTC and DMAC handlers that the tables below register (xgl_intc.c and this file). */

/* DMAC slot map: channel -> slot in xglDmaRecords, -1 until xglIntrInit fills it. */
volatile int x2_xglDmaSlotMap[XGL_DMAC_CHANNELS] = {-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1};

/* INTC handler table: {handle, count, cause, handler}; the last record has cause -1. Index 10 repeats the GS handler of
 * index 0 (cause 0): the original table has it twice. */
XglIntrRecord x2_xglIntcRecords[12] = {
    {-1, 0, 0, x2_xglIntcHandlerGs},      {-1, 0, 2, x2_xglIntcHandlerVblankStart}, {-1, 0, 3, x2_xglIntcHandlerVblankEnd},
    {-1, 0, 4, x2_xglIntcHandlerVif0},    {-1, 0, 5, x2_xglIntcHandlerVif1},        {-1, 0, 6, x2_xglIntcHandlerVu0},
    {-1, 0, 7, x2_xglIntcHandlerVu1},     {-1, 0, 8, x2_xglIntcHandlerIpu},         {-1, 0, 9, x2_xglIntcHandlerTimer0},
    {-1, 0, 10, x2_xglIntcHandlerTimer1}, {-1, 0, 0, x2_xglIntcHandlerGs},          {-1, 0, -1, (int (*)(int))-1}};

/* DMAC handler table: {handle, count, channel, handler}; the last record has channel -1. */
XglIntrRecord x2_xglDmaRecords[8] = {{-1, 0, 0, x2_xglDmaHandlerVif0},  {-1, 0, 1, x2_xglDmaHandlerVif1},
                                  {-1, 0, 2, x2_xglDmaHandlerGif},   {-1, 0, 3, x2_xglDmaHandlerFromIpu},
                                  {-1, 0, 4, x2_xglDmaHandlerToIpu}, {-1, 0, 8, x2_xglDmaHandlerFromSpr},
                                  {-1, 0, 9, x2_xglDmaHandlerToSpr}, {-1, 0, -1, (int (*)(int))-1}};
