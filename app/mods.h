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

/* ---- The manager page's model (the launcher's Mods page draws it) ---- */

/* The ids of a setting's value: separated by ',', trimmed, empty ones and repeats left out. */
std::vector<std::string> mods_split_ids(const std::string &setting);
/* The setting's value of a list of ids. */
std::string mods_join_ids(const std::vector<std::string> &ids);
/* Enables or disables a mod in the list of active ids: enabled, it goes last (the highest);
 * disabled, it leaves the list. Returns false when nothing changed. */
bool mods_set_enabled(std::vector<std::string> &ids, const std::string &id, bool enabled);
/* Moves the id at index by delta places (-1 earlier, +1 later), stopping at the ends. Returns
 * false when it did not move. */
bool mods_move(std::vector<std::string> &ids, size_t index, int delta);

/* The mods a game's folder holds. */
struct ModsFound {
    ZmodList *list = nullptr;
    /* For each mod of list: it is a sound mod that names another game. */
    std::vector<bool> other_game;
    ModsFound() = default;
    ModsFound(const ModsFound &) = delete;
    ModsFound &operator=(const ModsFound &) = delete;
    ~ModsFound();
    /* Reads the game's mods folder again. */
    void scan(const ZGameModule *game);
    /* Reads a folder for the mods of the game with this id. */
    void scan_folder(const std::string &folder, const char *game_id);
    /* The first mod of the list with this id, valid ones first, or null. */
    const ZmodInfo *find(const std::string &id) const;
};

/* One conflict between enabled mods, with the names of both. */
struct ModsConflictRow {
    int kind = 0;              /* ZMOD_CONFLICT_ */
    std::string path;          /* as a mod folder holds it: textures/data/x.xtx/02.png */
    std::string id;            /* the row of a text or data table (ZMOD_CONFLICT_TEXT, _TABLE), empty for the others */
    std::string column;        /* the column of a data table's cell (ZMOD_CONFLICT_TABLE), empty for the others */
    std::string winner, loser; /* names, the id when a mod has none */
};
/* The conflicts of the mods that the ids enable, as the session would report them. main_pack is the
 * game's main pack (the disc packs beside it), whose data tables tell which cells of the mods'
 * tables change a value; empty when the game has no data yet. */
std::vector<ModsConflictRow> mods_conflict_rows(const ZGameModule *game, const std::string &main_pack,
                                                const ModsFound &found, const std::vector<std::string> &ids);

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
void mods_log_conflicts(const ZGameModule *game, const ZmodList *mods, ZfsSystem *files, int log_channel);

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
