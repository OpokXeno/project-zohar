/* Override mounts of a session, see overrides.h.
 *
 * The stack, highest first: the overrides (the last one named on top), the render pack, the
 * main pack, the project data pack. The render pack and the main pack hold different paths. A
 * file of an override replaces the file of the same game path in every pack below it, the
 * project's text tables included. */
#include "overrides.h"

#include "zohar/zlog.h"

ZcfgOption *overrides_register_option(ZcfgRegistry *settings) {
    ZcfgMeta meta = {"settings.files.overrides", ZCFG_APPLY_RESTART};
    ZcfgOption *option = zcfg_register_string(settings, "files.overrides", "", &meta);
    if (option)
        zcfg_set_description(option, "Folders and packs mounted over the game's data, separated by ';'. A file in "
                                     "one replaces the game file of the same path. The last one named wins. "
                                     "--override adds more for one run.");
    return option;
}

namespace {

int mount_one(ZfsSystem *files, const std::string &path, int priority, int log_channel) {
    ZfsOverrideInfo info = {};
    int result = zfs_mount_override(files, path.c_str(), priority, &info);
    if (result == Z_OK) {
        zlog_write(log_channel, ZLOG_INFO, "override %s mounted: %s with %llu files", path.c_str(),
                   info.folder ? "a folder" : "a pack", static_cast<unsigned long long>(info.entry_count));
        return 1;
    }
    const char *why = result == Z_ERROR_NOT_FOUND ? "it does not exist"
                      : result == Z_ERROR_CORRUPT ? "it is damaged"
                      : result == Z_ERROR_FORMAT  ? "it is not a folder or a pack"
                                                  : "it cannot be read";
    zlog_write(log_channel, ZLOG_ERROR, "override %s is left out: %s (%d). The game runs without it", path.c_str(), why,
               result);
    return 0;
}

} // namespace

int overrides_mount(ZfsSystem *files, const ZcfgOption *setting, const std::vector<std::string> &command_line,
                    int log_channel) {
    std::vector<std::string> paths;
    const char *list = setting ? zcfg_get_string(setting) : nullptr;
    std::string piece;
    for (const char *p = list ? list : "";; p++) {
        if (*p == ';' || *p == 0) {
            size_t first = piece.find_first_not_of(" \t");
            size_t last = piece.find_last_not_of(" \t");
            if (first != std::string::npos)
                paths.push_back(piece.substr(first, last - first + 1));
            piece.clear();
            if (*p == 0)
                break;
        } else {
            piece += *p;
        }
    }
    paths.insert(paths.end(), command_line.begin(), command_line.end());
    int mounted = 0;
    for (size_t i = 0; i < paths.size(); i++)
        mounted += mount_one(files, paths[i], ZFS_OVERRIDE_PRIORITY + static_cast<int>(i), log_channel);
    return mounted;
}
