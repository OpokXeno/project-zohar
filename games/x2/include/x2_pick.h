/* The game's side of the pick tool (zohar/zdbg_pick.h): what the owner of a draw is.
 *
 * The draw path names the owner through the key of each scene item: the address of the model file
 * the part belongs to (x2_pxyDrawPartData, key = header address << 16 xor part index). The tool
 * asks x2_pick.c what that model is when a pixel is picked: an actor of the pool (and the map
 * object record that holds it), the map's model or a map object's model. A model that none of
 * the game's records names is reported as having no owner.
 *
 * Not done: the tags of the 2D draws (zr_frame_set_tag), which need calls in the drawing files. */
#ifndef X2_PICK_H
#define X2_PICK_H

/* Gives the tool the game's descriptions. */
void x2_pick_register(void);

#endif
