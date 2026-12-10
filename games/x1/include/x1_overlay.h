/* Overlays in the port. On the console an overlay was a program file loaded over a fixed
 * address range: loading wrote its initialised data and cleared the rest. Here every overlay
 * is linked into the program, and a load restores its data to the state it had at start. */
#ifndef X1_OVERLAY_H
#define X1_OVERLAY_H

#include "zohar/zmem.h"

/* Takes the snapshot of every overlay's initialised data. Called once, before any game code runs.
 * Overlay 2 is the current one at start, as on the console, where it was part of the boot program. */
void x1_overlay_init(void);
/* Makes an overlay current. Does nothing when it already is. Otherwise its initialised data
 * returns to the snapshot and its zero-initialised data is cleared. */
void x1_overlay_load(int overlay);
int x1_overlay_current(void);
/* The memory an overlay takes for itself where the console's overlay used memory outside
 * its slot without asking (the heaps and buffers it placed at fixed addresses of upper
 * memory). Opened on first use. When another overlay is loaded over this one, everything in
 * it is given back: on the console the field reloaded that memory, and the next load of the
 * overlay starts with data that points at none of it. Code that registered twins or other
 * records for bytes in it takes them back before the overlay returns. */
ZmemScope *x1_overlay_scope(int overlay);
/* Bytes of writable data of an overlay: initialised and zero-initialised. For tests and the debug panel. */
void x1_overlay_sizes(int overlay, unsigned long *data_bytes, unsigned long *zero_bytes);

/* Overlay 2 holds the logos, the title screen and the U.M.N. terminal. The main program marks
 * the time it runs the terminal there (x1_UmnInterface and x1_UmnMailMain), so that the debug
 * tools can tell the terminal from the title. The game's flag of an open menu cannot: the
 * title's load screen sets the same bit. Nothing in the game reads the mark. */
void x1_overlay_umn_set_running(int running);
/* True from just before the terminal's load of overlay 2 until just after its load of overlay 1. */
int x1_overlay_umn_running(void);

/* For tests. While tracking is on, every load keeps a copy of the overlay's data as the load
 * left it (the snapshot restored, the zero-initialised data cleared and the text cells
 * filled), which is the state the console had right after it read the file again. */
void x1_overlay_track_loads(int on);
/* The number of bytes of the overlay's writable data that differ now from the copy its last
 * tracked load kept, and in *first_offset the offset of the first of them, counted from the
 * start of the initialised data and continued into the zero-initialised data. -1 when no
 * tracked load of the overlay happened. */
long x1_overlay_changed_bytes(int overlay, unsigned long *first_offset);
/* The number of loads that restored the overlay's data since the start. */
unsigned long x1_overlay_load_count(int overlay);

#endif
