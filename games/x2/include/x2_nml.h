/* Memory for the records of a frame of the model library.
 *
 * The original copied the block of every submitted model, its matrices and its part flags into
 * the frame's packet buffer, and the flush read them from there. Here they go into frame memory
 * of the library's own. It lives in two generations: the records of the frame that was just
 * flushed stay valid until the flush after it. */
#ifndef X2_NML_H
#define X2_NML_H

#include <stddef.h>

/* A block of the current frame's memory, aligned to 16 bytes and not cleared. Null when there
 * is no memory left. */
void *x2_nml_frame_alloc(size_t size);
/* The same with a copy of the given bytes. */
void *x2_nml_frame_copy(const void *data, size_t size);
/* Ends the frame: the older generation is emptied and takes the next frame's records. */
void x2_nml_frame_flip(void);
/* Bytes handed out for the current frame. */
size_t x2_nml_frame_used(void);
/* Counts the frames ended: memory handed out under one count stays valid while it is current. */
unsigned int x2_nml_frame_serial(void);

#endif
