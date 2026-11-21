#include "common.h"
#include "shared.h"
#include "main/xgl_packet.h"
#include "x2_picture.h"

/*
 * Texture sets.
 *
 * The original kept two packets of drawing data for the hardware, one being filled while the other was sent, and
 * every drawing module added to the one being filled. The port's frame takes the draws directly, so of this file
 * only the upload of a texture set is left.
 */

/* Makes the pictures of a texture set the ones that later draws find at their places in texture memory. The original
 * added, for each entry of the set, the transfer of its pixels into texture memory to the frame's packet. The port
 * holds the set's pictures with the buffer the file was read to (x2_picture.h): the set is noted as the last one
 * uploaded. */
void x2_xglPacketTextureTrans(XglTextureTransSet *set) {
    x2_picture_set_uploaded(set);
}
