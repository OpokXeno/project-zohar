/* The mods of a session (zohar/zmod.h): the setting of each game's active mods, the mods of the
 * command line, their mounts and the generated layer above them. */
#ifndef ZOHAR_APP_MODS_H
#define ZOHAR_APP_MODS_H

#include "zohar/zcfg.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zmod.h"

#include <functional>
#include <string>
#include <vector>

/* Registers the setting files.mods.<id> of each game: the ids of the active mods, separated by
 * ',', the first lowest. Returns the options in the order of the ids. */
std::vector<ZcfgOption *> mods_register_options(ZcfgRegistry *settings, const std::vector<std::string> &game_ids);
/* The setting of a game, null before mods_register_options. */
ZcfgOption *mods_active_option(ZcfgRegistry *settings, const char *game_id);

/* Where the user keeps a game's mods: mods/<id>/ in the user folder. */
std::string mods_folder(const ZGameModule *game);
/* Where the generated layers of a game are kept: <id>/modcache/ in the user's data folder. */
std::string mods_cache_folder(const ZGameModule *game);

/* The mods a session mounts, in order: those the active list names, found in the game's mods
 * folder, then those of the command line (--mod), each above the one before. Every mod that is
 * left out is logged with the reason. The caller destroys the list. */
ZmodList *mods_active(const ZGameModule *game, const char *active, const std::vector<std::string> &command_line,
                      int log_channel);
/* Logs the conflicts of the mods, one warning each. */
void mods_log_conflicts(const ZGameModule *game, const ZmodList *mods, int log_channel);

/* Finds or builds the generated layer of the mods (zmod_layer_prepare) for the game's main pack.
 * progress and stop may be empty. */
int mods_prepare_layer(const ZGameModule *game, const ZmodList *mods, const std::string &main_pack, ZmodLayerJob &job,
                       const std::function<void(const ZGameConvertProgress &)> &progress,
                       const std::function<bool()> &stop);

/* For a session: mounts the mods above the game's packs and the generated layer above them,
 * building the layer when it is not in the cache folder (with its progress on the log). Returns
 * the number of mods mounted. */
int mods_mount_session(ZfsSystem *files, const ZGameModule *game, const char *active,
                       const std::vector<std::string> &command_line, const std::string &main_pack, int log_channel);

#endif
