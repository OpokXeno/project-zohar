/* Which flags the scripts that are loaded read and write: every runtime.getFlag and runtime.setFlag call of the
 * images that script threads run, with a constant flag number, found by a pass over the bytecode of each image.
 *
 * The flag store of Episode III is the same kind of thing as the one of Episode II, with one difference: a call names
 * one flag (getFlag(number), setFlag(number, value)), not a run of bits. A number with bit 0x1000 set names a byte of
 * the save's flag bytes (number & 0x1F), any other number a bit of the save's bitmap (scriptFlagGet and scriptFlagSet
 * of scriptCommandNatives.c). The count of every call found is 1.
 *
 * Episode II's tool reads the images in memory, the scripts of the place that is running, and so does this one. A
 * call whose number is computed (not pushed as a constant right before the call) is counted apart and not listed.
 * Nothing here changes the game. */
#ifndef X3_SCRIPT_FLAGS_H
#define X3_SCRIPT_FLAGS_H

#include <stddef.h>

/* The bit of a flag number that selects the save flag bytes (SCRIPT_BIT_SAVE_FLAG of scriptCommandNatives.c). */
#define X3_SCRIPT_FLAG_SAVE_BYTE 0x1000

/* Passes over the images of the running threads and returns the number of flag calls found. */
int x3_script_flags_scan(void);
/* Images that the last pass read, and the calls whose bit or count it could not tell. */
int x3_script_flags_images(void);
int x3_script_flags_computed(void);
/* One call found: the image number (x3_script_image_number), the code position of the call, the flag number
 * (with bit 0x1000 for a save byte) and count (always 1), and whether it writes. False past the last. */
int x3_script_flags_get(int index, int *image, int *position, int *bit, int *count, int *write);
/* The calls that name a flag number in [bit, bit + count) as "img1@0x40 (reads), img2@0x90 (writes)"; returns how many. */
int x3_script_flags_text(int bit, int count, char *out, size_t size);
/* Adds the action x3.script_flags. */
void x3_script_flags_register(void);

#endif
