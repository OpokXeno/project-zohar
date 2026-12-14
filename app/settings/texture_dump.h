/* The dump of the twins' images: the setting files.dump_textures and --dump-textures. */
#ifndef ZOHAR_APP_TEXTURE_DUMP_H
#define ZOHAR_APP_TEXTURE_DUMP_H

#include "zohar/zcfg.h"

/* Registers the setting files.dump_textures: a folder that receives every image the game makes from
 * the twins' pixels (zr_context_set_image_dump), empty for none. */
ZcfgOption *texture_dump_register_option(ZcfgRegistry *settings);

/* Ours (xenosaga, Z5b): registers the setting files.decode_textures_ahead: replacement pictures decoded
 * on worker threads ahead of their use (zr_context_set_image_ahead), so entering a place with a texture
 * mod does not pause. Off gives Zohar's own lookup. */
ZcfgOption *texture_ahead_register_option(ZcfgRegistry *settings);
/* The worker threads for it: the processor's threads less two, from 1 to 6; 0 when off. */
int texture_ahead_threads(ZcfgOption *option);

#endif
