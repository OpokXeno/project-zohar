/* The dump of the twins' images, see texture_dump.h. */
#include "texture_dump.h"

ZcfgOption *texture_dump_register_option(ZcfgRegistry *settings) {
    ZcfgMeta meta = {"settings.files.dump_textures", ZCFG_APPLY_RESTART};
    return zcfg_register_string(settings, "files.dump_textures", "", &meta);
}
