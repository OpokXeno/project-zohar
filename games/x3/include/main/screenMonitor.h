/* header_harvest: hand-maintained (X3 express integration; tools/header_harvest.py leaves it alone). */
#ifndef INCLUDE_MAIN_SCREENMONITOR_H
#define INCLUDE_MAIN_SCREENMONITOR_H

/* Declarations of src/main/screenMonitor.c used by other TUs. */

typedef struct MonitorMenuBuffer {
    unsigned char unk_00[0x04];
    int packetDataOffset;
    unsigned char unk_08[0x40 - 0x08];
    unsigned char packetBase[0];
} MonitorMenuBuffer;

void x3_monitorSetupRun(MonitorMenuBuffer *overview);

#endif
