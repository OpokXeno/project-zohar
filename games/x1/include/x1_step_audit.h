/* The developer's checks of the step layer: which checks are on, and their report lines.
 *
 * X1_STEP_AUDIT=1 produces every actor's pose once more with no time gone by and compares the
 * actor records and the game memory. X1_STEP_AUDIT=2 compares the logic frame's own poses with
 * that pass instead. X1_STEP_FREEZE=1 lets no time go by on the pieces that start no logic
 * frame, so the frames made of them must repeat the picture and the joint matrices before them. */
#ifndef X1_STEP_AUDIT_H
#define X1_STEP_AUDIT_H

#include <stddef.h>

/* 0 off, 1 or 2 as above, 3 for the report of the largest joint move of every drawn frame. */
int x1_step_audit_mode(void);
/* X1_STEP_DELAY_MS: sleeps this long in every drawn frame, to stand in for a display or a
 * machine that shows fewer pictures than the frame rate asks for. */
void x1_step_test_delay(void);
/* X1_STEP_PLAYER_WHOLE=1: the player takes whole logic frame steps and the picture follows
 * them, as the other movers do. A recording then plays the same route at every frame rate, which
 * lets two rates be compared over a whole run. */
int x1_step_player_whole(void);
/* 1 while time is frozen between logic frames. */
int x1_step_freeze(void);

void x1_step_audit_word(int actor, const char *model, unsigned int offset, unsigned int old_value,
                        unsigned int new_value);
void x1_step_audit_memory(size_t block_bytes, const char *model, size_t offset, unsigned int old_value,
                          unsigned int new_value);
/* The joints of an actor whose drawn matrices differ: count indexes, then the first difference. */
void x1_step_audit_matrices(int actor, const char *model, int parent, const size_t *joints, int count, size_t word,
                            float old_value, float new_value);

/* The largest squared move of a joint against its root in a drawn frame, and the actor it is in. */
void x1_step_audit_jump(int actor, int tick, float squared_move);

#endif
