/* Overlays in the port. On the console an overlay was a program file loaded over a fixed
 * address range: loading wrote its initialised data and cleared the rest. Here every overlay
 * is linked into the program, and a load restores its data to the state it had at start. */
#ifndef X1_OVERLAY_H
#define X1_OVERLAY_H

/* Takes the snapshot of every overlay's initialised data. Called once, before any game code runs.
 * Overlay 2 is the current one at start, as on the console, where it was part of the boot program. */
void x1_overlay_init(void);
/* Makes an overlay current. Does nothing when it already is. Otherwise its initialised data
 * returns to the snapshot and its zero-initialised data is cleared. */
void x1_overlay_load(int overlay);
int x1_overlay_current(void);
/* Bytes of writable data of an overlay: initialised and zero-initialised. For tests and the debug panel. */
void x1_overlay_sizes(int overlay, unsigned long *data_bytes, unsigned long *zero_bytes);

#endif
