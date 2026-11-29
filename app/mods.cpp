/* The mods of a session, see mods.h.
 *
 * The stack, highest first: the generated layer of the mods, the mods (the last of the active list
 * and then the command line on top), the render pack, the main pack and the packs of the discs, the
 * project data pack. A file of a mod replaces the file of the same game path in every pack below
 * it, the project's text tables included (their entries merge layer by layer). */
#include "mods.h"

#include "zohar/zlog.h"
#include "zohar/zp.h"

#include <algorithm>
#include <cstdio>
#include <string>

std::vector<ZcfgOption *> mods_register_options(ZcfgRegistry *settings, const std::vector<std::string> &game_ids) {
    std::vector<ZcfgOption *> options;
    for (const std::string &id : game_ids) {
        const std::string key = "files.mods." + id;
        ZcfgMeta meta = {nullptr, ZCFG_APPLY_RESTART};
        options.push_back(zcfg_register_string(settings, key.c_str(), "", &meta));
    }
    return options;
}

ZcfgOption *mods_active_option(ZcfgRegistry *settings, const char *game_id) {
    return zcfg_find(settings, (std::string("files.mods.") + game_id).c_str());
}

std::string mods_folder(const ZGameModule *game) {
    char folder[1024];
    if (zp_path(ZP_PATH_MODS, folder, sizeof(folder)) != Z_OK)
        return std::string("mods/") + game->id + "/";
    return std::string(folder) + game->id + "/";
}

std::string mods_cache_folder(const ZGameModule *game) {
    char folder[1024];
    if (zp_path(ZP_PATH_USER_DATA, folder, sizeof(folder)) != Z_OK)
        return std::string(game->id) + "/modcache/";
    return std::string(folder) + game->id + "/modcache/";
}

namespace {

std::string trimmed(const std::string &text) {
    const size_t first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos)
        return std::string();
    return text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

} // namespace

std::vector<std::string> mods_split_ids(const std::string &setting) {
    std::vector<std::string> ids;
    size_t at = 0;
    while (at <= setting.size()) {
        const size_t end = std::min(setting.find(',', at), setting.size());
        const std::string id = trimmed(setting.substr(at, end - at));
        at = end + 1;
        if (!id.empty() && std::find(ids.begin(), ids.end(), id) == ids.end())
            ids.push_back(id);
    }
    return ids;
}

std::string mods_join_ids(const std::vector<std::string> &ids) {
    std::string text;
    for (const std::string &id : ids)
        text += (text.empty() ? "" : ",") + id;
    return text;
}

bool mods_set_enabled(std::vector<std::string> &ids, const std::string &id, bool enabled) {
    const auto at = std::find(ids.begin(), ids.end(), id);
    if (enabled == (at != ids.end()))
        return false;
    if (enabled)
        ids.push_back(id);
    else
        ids.erase(at);
    return true;
}

bool mods_move(std::vector<std::string> &ids, size_t index, int delta) {
    const long target = static_cast<long>(index) + delta;
    if (index >= ids.size() || target < 0 || target >= static_cast<long>(ids.size()) || delta == 0)
        return false;
    std::swap(ids[index], ids[static_cast<size_t>(target)]);
    return true;
}

ModsFound::~ModsFound() {
    zmod_list_destroy(list);
}

void ModsFound::scan(const ZGameModule *game) {
    scan_folder(mods_folder(game), game->id);
}

void ModsFound::scan_folder(const std::string &folder, const char *game_id) {
    zmod_list_destroy(list);
    list = zmod_list_create();
    other_game.clear();
    zmod_discover(list, folder.c_str(), game_id);
    for (int i = 0; i < zmod_list_count(list); i++) {
        const ZmodInfo *info = zmod_list_at(list, i);
        ZmodInfo other;
        /* Sound when read without the game's name: the only fault is the game it names. */
        other_game.push_back(!info->valid && zmod_read(info->path, nullptr, &other) == Z_OK && other.valid);
    }
}

const ZmodInfo *ModsFound::find(const std::string &id) const {
    const ZmodInfo *first = nullptr;
    for (int i = 0; i < zmod_list_count(list); i++) {
        const ZmodInfo *info = zmod_list_at(list, i);
        if (id != info->manifest.id)
            continue;
        if (info->valid)
            return info;
        if (!first)
            first = info;
    }
    return first;
}

namespace {

struct ConflictRows {
    const ZmodList *mods;
    std::vector<ModsConflictRow> *rows;
};

std::string mod_name(const ZmodInfo *mod) {
    return mod->manifest.name[0] ? mod->manifest.name : mod->manifest.id;
}

void collect_conflict(void *user, const ZmodConflict *c) {
    const ConflictRows &out = *static_cast<ConflictRows *>(user);
    ModsConflictRow row;
    row.kind = c->kind;
    row.path = c->path;
    row.id = c->id ? c->id : "";
    row.column = c->column ? c->column : "";
    row.winner = mod_name(zmod_list_at(out.mods, c->winner));
    row.loser = mod_name(zmod_list_at(out.mods, c->loser));
    out.rows->push_back(row);
}

} // namespace

std::vector<ModsConflictRow> mods_conflict_rows(const ZGameModule *game, const std::string &main_pack,
                                                const ModsFound &found, const std::vector<std::string> &ids) {
    std::vector<ModsConflictRow> rows;
    ZmodList *active = zmod_list_create();
    zmod_activate(found.list, mods_join_ids(ids).c_str(), active, nullptr, nullptr);
    /* The game's packs, for the values of its data tables. */
    ZfsSystem *files = nullptr;
    if (!main_pack.empty() && zmod_list_count(active) > 1) {
        files = zfs_create(1);
        zfs_mount_pack(files, main_pack.c_str(), 0, nullptr);
        const size_t slash = main_pack.find_last_of("/\\");
        const std::string folder = slash == std::string::npos ? std::string() : main_pack.substr(0, slash + 1);
        for (int d = 0; d < game->disc_count; d++)
            if (game->discs[d].pack)
                zfs_mount_pack(files, (folder + game->discs[d].pack).c_str(), 0, nullptr);
        zfs_set_disc(files, ZFS_DISC_ALL);
    }
    ConflictRows out = {active, &rows};
    zmod_conflicts(active, game->modding, files, collect_conflict, &out);
    if (files)
        zfs_destroy(files);
    zmod_list_destroy(active);
    return rows;
}

namespace {

void log_problem(void *user, const char *text) {
    zlog_write(*static_cast<int *>(user), ZLOG_WARN, "%s", text);
}

struct ConflictLog {
    const ZmodList *mods;
    int channel;
};

void log_conflict(void *user, const ZmodConflict *c) {
    const ConflictLog &log = *static_cast<ConflictLog *>(user);
    const char *winner = zmod_list_at(log.mods, c->winner)->manifest.id;
    const char *loser = zmod_list_at(log.mods, c->loser)->manifest.id;
    switch (c->kind) {
    case ZMOD_CONFLICT_MEMBER:
        zlog_write(log.channel, ZLOG_WARN, "mods %s and %s both replace member %s: the one of %s is used", winner,
                   loser, c->path, winner);
        break;
    case ZMOD_CONFLICT_IMAGE:
        zlog_write(log.channel, ZLOG_WARN, "mods %s and %s both replace the picture %s: the one of %s is used", winner,
                   loser, c->path, winner);
        break;
    case ZMOD_CONFLICT_TEXT:
        zlog_write(log.channel, ZLOG_WARN, "mods %s and %s both change the row %s of %s: the one of %s is used", winner,
                   loser, c->id, c->path, winner);
        break;
    case ZMOD_CONFLICT_TABLE:
        zlog_write(log.channel, ZLOG_WARN,
                   "mods %s and %s both change the column %s of the row %s of %s: the one of %s is used", winner, loser,
                   c->column, c->id, c->path, winner);
        break;
    case ZMOD_CONFLICT_FILE_AND_MEMBER:
        zlog_write(log.channel, ZLOG_WARN,
                   "mods %s and %s change %s, one the whole file and the other a member: "
                   "%s is above",
                   winner, loser, c->path, winner);
        break;
    default:
        zlog_write(log.channel, ZLOG_WARN, "mods %s and %s both hold %s: the one of %s is used", winner, loser, c->path,
                   winner);
        break;
    }
}

} // namespace

ZmodList *mods_active(const ZGameModule *game, const char *active, const std::vector<std::string> &command_line,
                      int log_channel) {
    ZmodList *found = zmod_list_create();
    ZmodList *mods = zmod_list_create();
    if (active && active[0]) {
        zmod_discover(found, mods_folder(game).c_str(), game->id);
        zmod_activate(found, active, mods, log_problem, &log_channel);
    }
    zmod_list_destroy(found);
    for (const std::string &path : command_line) {
        zmod_list_add(mods, path.c_str(), game->id);
        const ZmodInfo *mod = zmod_list_at(mods, zmod_list_count(mods) - 1);
        if (!mod->valid)
            zlog_write(log_channel, ZLOG_ERROR, "mod %s is left out: %s. The game runs without it", path.c_str(),
                       mod->error);
    }
    return mods;
}

void mods_log_conflicts(const ZGameModule *game, const ZmodList *mods, ZfsSystem *files, int log_channel) {
    ConflictLog log = {mods, log_channel};
    zmod_conflicts(mods, game->modding, files, log_conflict, &log);
}

namespace {

struct LayerCallbacks {
    const std::function<void(const ZGameConvertProgress &)> *progress;
    const std::function<bool()> *stop;
};

void layer_progress(void *user, const ZGameConvertProgress *p) {
    const LayerCallbacks &c = *static_cast<LayerCallbacks *>(user);
    if (*c.progress)
        (*c.progress)(*p);
}

bool layer_stop(void *user) {
    const LayerCallbacks &c = *static_cast<LayerCallbacks *>(user);
    return *c.stop && (*c.stop)();
}

} // namespace

int mods_prepare_layer(const ZGameModule *game, const ZmodList *mods, const std::string &main_pack, ZmodLayerJob &job,
                       const std::function<void(const ZGameConvertProgress &)> &progress,
                       const std::function<bool()> &stop) {
    const std::string cache = mods_cache_folder(game);
    LayerCallbacks callbacks = {&progress, &stop};
    job = ZmodLayerJob();
    job.game = game;
    job.mods = mods;
    job.main_pack = main_pack.c_str();
    char program_folder[1024] = "";
    zp_path(ZP_PATH_EXECUTABLE, program_folder, sizeof(program_folder));
    const std::string project_pack = std::string(program_folder) + game->id + ".project.zpk";
    job.project_pack = project_pack.c_str();
    job.cache_folder = cache.c_str();
    job.progress = layer_progress;
    job.stop_requested = layer_stop;
    job.user = &callbacks;
    int result = zmod_layer_prepare(&job);
    job.main_pack = job.cache_folder = job.project_pack = nullptr;
    job.progress = nullptr;
    job.stop_requested = nullptr;
    job.user = nullptr;
    return result;
}

int mods_mount_session(ZfsSystem *files, const ZGameModule *game, const char *active,
                       const std::vector<std::string> &command_line, const std::string &main_pack, int log_channel) {
    ZmodList *mods = mods_active(game, active, command_line, log_channel);
    const int mounted = zmod_mount(files, mods, log_channel);
    if (mounted > 0) {
        mods_log_conflicts(game, mods, files, log_channel);
        /* The layer's progress on the log, at each stage and every tenth of it. */
        std::string stage;
        uint64_t tenth = 0;
        auto progress = [&](const ZGameConvertProgress &p) {
            const uint64_t now = p.files_total ? p.files_done * 10 / p.files_total : 0;
            if (stage == p.stage && now == tenth)
                return;
            if (stage != p.stage)
                zlog_write(log_channel, ZLOG_INFO, "mods: building the generated layer: %s", p.stage);
            stage = p.stage;
            tenth = now;
            zlog_write(log_channel, ZLOG_INFO, "mods: %s %llu of %llu (%s)", p.stage,
                       static_cast<unsigned long long>(p.files_done), static_cast<unsigned long long>(p.files_total),
                       p.current ? p.current : "");
        };
        ZmodLayerJob job;
        int result = mods_prepare_layer(game, mods, main_pack, job, progress, std::function<bool()>());
        if (result != Z_OK)
            zlog_write(log_channel, ZLOG_ERROR,
                       "the generated layer of the mods cannot be built (%d): %s. The mods "
                       "run without the twins of the files they change",
                       result, job.error);
        else if (job.needed && zfs_mount_pack(files, job.path, ZMOD_LAYER_PRIORITY, nullptr) != Z_OK)
            zlog_write(log_channel, ZLOG_ERROR, "the generated layer %s cannot be mounted", job.path);
        else if (job.needed)
            zlog_write(log_channel, ZLOG_INFO, "mods: generated layer %s mounted%s", job.path,
                       job.built ? ", built for this set of mods" : "");
    }
    zmod_list_destroy(mods);
    return mounted;
}
