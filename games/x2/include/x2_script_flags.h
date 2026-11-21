/* Which flags the scripts that are loaded read and write: every runtime.getFlag and runtime.setFlag call of the
 * images that script threads run, with a constant bit offset and count, found by a pass over the bytecode of each image.
 *
 * Episode I's tool reads every script volume of the pack. Episode II keeps its scripts in the resource archives of the
 * places, which the port reads only when a place loads, so this pass reads the images in memory: the scripts of the
 * place that is running. A call whose bit or count is computed (not pushed as constants right before the call) is counted
 * apart and not listed. Nothing here changes the game. */
#ifndef X2_SCRIPT_FLAGS_H
#define X2_SCRIPT_FLAGS_H

#include <stddef.h>

/* Passes over the images of the running threads and returns the number of flag calls found. */
int x2_script_flags_scan(void);
/* Images that the last pass read, and the calls whose bit or count it could not tell. */
int x2_script_flags_images(void);
int x2_script_flags_computed(void);
/* One call found: the image number (x2_script_image_number), the code position of the call, the bit offset and count,
 * and whether it writes. False past the last. */
int x2_script_flags_get(int index, int *image, int *position, int *bit, int *count, int *write);
/* The calls that overlap the bits [bit, bit + count) as "img1@0x40 (reads), img2@0x90 (writes)"; returns how many. */
int x2_script_flags_text(int bit, int count, char *out, size_t size);
/* Adds the action x2.script_flags. */
void x2_script_flags_register(void);

#endif
