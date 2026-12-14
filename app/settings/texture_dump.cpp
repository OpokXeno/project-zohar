/* The dump of the twins' images, see texture_dump.h. */
#include "texture_dump.h"

#include <algorithm>
#include <thread>

ZcfgOption *texture_dump_register_option(ZcfgRegistry *settings) {
    ZcfgMeta meta = {"settings.files.dump_textures", ZCFG_APPLY_RESTART};
    return zcfg_register_string(settings, "files.dump_textures", "", &meta);
}

ZcfgOption *texture_ahead_register_option(ZcfgRegistry *settings) {
    ZcfgMeta meta = {"settings.files.decode_textures_ahead", ZCFG_APPLY_RESTART};
    return zcfg_register_bool(settings, "files.decode_textures_ahead", true, &meta);
}

int texture_ahead_threads(ZcfgOption *option) {
    if (!option || !zcfg_get_bool(option))
        return 0;
    const int cores = static_cast<int>(std::thread::hardware_concurrency());
    return std::clamp(cores - 2, 1, 6);
}
