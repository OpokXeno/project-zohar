/* What the model library needs from the port: memory for the records of a frame, a check
 * for pointers to game data, and the twins that the scene renderer draws.
 *
 * The original copied the settings, the matrices and the clip bytes of every entered model
 * into the upper end of the frame's packet buffer, and the flush read them from there. Here
 * they go into frame memory of the library's own. It lives in two generations: the records
 * of the frame that was just flushed stay valid until the flush after it, so whatever the
 * flush handed on by pointer can still be read while the next frame is entered.
 *
 * The original accepted a model or a texture set by its address: inside the console's
 * memory above the program and aligned to 16 bytes. The port accepts a pointer into the
 * game range with the same alignment.
 *
 * The game knows a model as the file in memory. The scene renderer draws its twin. Whoever
 * loads a model or a texture set registers the twin for the address of the game data, and
 * the entry looks it up. */
#ifndef X1_NML_H
#define X1_NML_H

#include <stddef.h>

/* A block of the current frame's memory, aligned to 16 bytes. The contents are not
 * cleared. Null when the game range is full. */
void *x1_nml_frame_alloc(size_t size);
/* The same with a copy of the given bytes. */
void *x1_nml_frame_copy(const void *data, size_t size);
/* Ends the frame: the older generation is emptied and takes the next frame's records. */
void x1_nml_frame_flip(void);
/* Bytes handed out for the current frame. */
size_t x1_nml_frame_used(void);

/* Nonzero when the pointer may be game data: not null, inside the game range and aligned
 * to 16 bytes. */
int x1_nml_data_pointer_ok(const void *data);

/* Registers the twin of a model file or of a texture set in memory, by the address of the
 * game data. A null twin removes the registration, as does x1_nml_twin_remove. Returns 0,
 * or -1 when the table is full. */
int x1_nml_twin_set(const void *game_data, void *twin);
void x1_nml_twin_remove(const void *game_data);
/* The registered twin, or null. */
void *x1_nml_twin_get(const void *game_data);

#endif
