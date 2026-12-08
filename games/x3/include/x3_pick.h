/* The game's side of the pick tool (zohar/zdbg_pick.h): what the owner of a draw is.
 *
 * The draw path names the owner through the key of each scene item (pxy_packet_state.c): the address of the model
 * file the part belongs to shifted up 16 bits, xor the part's number, xor a tag in the top four bits for the shadow,
 * outline and second passes. The address's bits 44 to 47 land on the tag's bits, so the tool compares only the bits
 * 16 to 59 of the key with each model the game's records hold: a map unit's actor, the map model (the stage model of
 * the game state block), any other actor of the pool. A model that none of them names is reported as having no owner.
 *
 * Not done: the tags of the 2D draws (zr_frame_set_tag), which need calls in the drawing files. */
#ifndef X3_PICK_H
#define X3_PICK_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Gives the tool the game's descriptions. */
void x3_pick_register(void);
/* Whether key names the model at address model (bits 16 to 59 of the key), for the tests. */
int x3_pick_key_matches(uint64_t key, const void *model);

#ifdef __cplusplus
}
#endif

#endif
