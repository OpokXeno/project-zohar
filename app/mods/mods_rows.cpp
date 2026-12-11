#include "mods_rows.h"

#include "ui_strings.h"

#include <algorithm>
#include <filesystem>

namespace {

ModsRow line(ModsRowKind kind, const std::string &name) {
    ModsRow row;
    row.kind = kind;
    row.name = name;
    return row;
}

/* A mod without a name or an id is named by its folder. */
/* other: the name of the game that a sound mod of another game is made for. */
ModsRow mod_row(const ZmodInfo &mod, const std::string &other) {
    const ZmodManifest &m = mod.manifest;
    ModsRow row = line(MODS_ROW_MOD, mods_manifest_name(m));
    if (row.name.empty())
        row.name = std::filesystem::path(mod.path).filename().string();
    row.meta = m.version;
    if (m.author[0])
        row.meta += (row.meta.empty() ? "" : " \xC2\xB7 ") + std::string(m.author);
    if (m.description[0])
        row.about.push_back(m.description);
    row.id = m.id;
    row.path = mod.path;
    if (!mod.valid)
        row.problem = other.empty() ? ui_format("launcher.mods.error", {mod.error})
                                    : ui_format("launcher.mods.other_game", {other});
    return row;
}

std::string other_game_label(const ModsFound &found, const ZmodInfo *mod,
                             const std::function<std::string(const char *)> &game_label) {
    for (int i = 0; i < zmod_list_count(found.list); i++) {
        if (zmod_list_at(found.list, i) == mod)
            return found.other_game[static_cast<size_t>(i)] ? game_label(mod->manifest.game) : "";
    }
    return "";
}

} // namespace

std::string mods_manifest_name(const ZmodManifest &m) {
    return m.name[0] ? m.name : m.id;
}

std::string mods_conflict_text(const ModsConflictRow &c) {
    if (c.kind == ZMOD_CONFLICT_TEXT)
        return ui_format("launcher.mods.conflict.text", {c.id, c.path, c.winner, c.loser});
    if (c.kind == ZMOD_CONFLICT_TABLE)
        return ui_format("launcher.mods.conflict.table", {c.column, c.id, c.path, c.winner, c.loser});
    const char *key = c.kind == ZMOD_CONFLICT_MEMBER           ? "launcher.mods.conflict.member"
                      : c.kind == ZMOD_CONFLICT_IMAGE          ? "launcher.mods.conflict.image"
                      : c.kind == ZMOD_CONFLICT_FILE_AND_MEMBER ? "launcher.mods.conflict.file_and_member"
                                                               : "launcher.mods.conflict.file";
    return ui_format(key, {c.path, c.winner, c.loser});
}

bool mods_row_chosen(const ModsRow &row) {
    return row.kind == MODS_ROW_MOD || row.kind == MODS_ROW_CONFLICTS || row.kind == MODS_ROW_ADD;
}

std::vector<ModsRow> mods_rows_list(const ModsFound &found, const std::vector<std::string> &ids,
                                    const std::vector<ModsConflictRow> &conflicts,
                                    const std::function<std::string(const char *)> &game_label) {
    std::vector<ModsRow> rows, others;
    std::vector<const ZmodInfo *> enabled;
    rows.push_back(line(MODS_ROW_HEAD, ui_text("launcher.mods.enabled")));
    for (size_t i = 0; i < ids.size(); i++) {
        const ZmodInfo *mod = found.find(ids[i]);
        /* A mod that is gone stays in the list until it is switched off. */
        ModsRow row = line(MODS_ROW_MOD, ids[i]);
        if (mod) {
            row = mod_row(*mod, other_game_label(found, mod, game_label));
            enabled.push_back(mod);
        } else {
            row.problem = ui_format("launcher.mods.missing", {ids[i]});
        }
        row.id = ids[i];
        row.on = true;
        row.order = static_cast<int>(i);
        rows.push_back(row);
    }
    if (ids.empty())
        rows.push_back(line(MODS_ROW_TEXT, ui_text("launcher.mods.none_active")));
    if (!conflicts.empty()) {
        ModsRow row = line(MODS_ROW_CONFLICTS,
                           ui_format("launcher.mods.conflicts_title", {std::to_string(conflicts.size())}));
        for (const ModsConflictRow &c : conflicts)
            row.about.push_back(mods_conflict_text(c));
        rows.push_back(row);
    }
    for (int i = 0; i < zmod_list_count(found.list); i++) {
        const ZmodInfo *mod = zmod_list_at(found.list, i);
        if (std::find(enabled.begin(), enabled.end(), mod) == enabled.end())
            others.push_back(
                mod_row(*mod, found.other_game[static_cast<size_t>(i)] ? game_label(mod->manifest.game) : ""));
    }
    rows.push_back(line(MODS_ROW_HEAD, ui_text("launcher.mods.others")));
    if (zmod_list_count(found.list) == 0)
        rows.push_back(line(MODS_ROW_TEXT, ui_text("launcher.mods.none")));
    rows.insert(rows.end(), others.begin(), others.end());
    rows.push_back(line(MODS_ROW_ADD, ui_text("launcher.mods.add_title")));
    return rows;
}
