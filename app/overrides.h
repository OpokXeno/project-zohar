/* Override mounts of a session: mods and translations mounted above the game's packs. */
#ifndef ZOHAR_APP_OVERRIDES_H
#define ZOHAR_APP_OVERRIDES_H

#include "zohar/zcfg.h"
#include "zohar/zfs.h"

#include <string>
#include <vector>

/* Registers the setting files.overrides: folders and packs separated by ';'. */
ZcfgOption *overrides_register_option(ZcfgRegistry *settings);

/* Mounts the overrides of the setting, then those of the command line, each above the one
 * before it, so that the last one named wins. An override that is missing or damaged is
 * reported on the log channel and left out, the session runs without it. Returns the number
 * mounted. */
int overrides_mount(ZfsSystem *files, const ZcfgOption *setting, const std::vector<std::string> &command_line,
                    int log_channel);

#endif
