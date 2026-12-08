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

/* The two values of x3_monitorSetupRun's argument that are no buffer: apply the saved adjustment, and reset it. */
#define MONITOR_APPLY_SAVED ((MonitorMenuBuffer *)0)
#define MONITOR_RESET ((MonitorMenuBuffer *)1)

void x3_monitorSetupRun(MonitorMenuBuffer *overview);
/* The screen offset of the screen adjustment, in the original's steps (x: 5 units of the display, y: 1 line). The
 * original moved the picture on the television with them. */
void x3_monitorScreenOffsetGet(int *x, int *y);
void x3_monitorApplyOffset(int dxStep, int dyStep);

#endif
