/* The dump of the twins' images: the setting files.dump_textures and --dump-textures. */
#ifndef ZOHAR_APP_TEXTURE_DUMP_H
#define ZOHAR_APP_TEXTURE_DUMP_H

#include "zohar/zcfg.h"

/* Registers the setting files.dump_textures: a folder that receives every image the game makes from
 * the twins' pixels (zr_context_set_image_dump), empty for none. */
ZcfgOption *texture_dump_register_option(ZcfgRegistry *settings);

#endif
