/* The rows of the launcher's Mods screen (launcher_mods.h): the enabled mods of a game in their order, the
 * conflicts between them, the other mods of its folder, and the row that adds one. */
#ifndef ZOHAR_APP_MODS_ROWS_H
#define ZOHAR_APP_MODS_ROWS_H

#include "mods.h"

#include <functional>
#include <string>
#include <vector>

enum ModsRowKind {
    MODS_ROW_HEAD = 0,  /* a heading */
    MODS_ROW_TEXT,      /* a line that says a group is empty */
    MODS_ROW_MOD,
    MODS_ROW_CONFLICTS, /* the number of conflicts; about holds one line for each */
    MODS_ROW_ADD
};

struct ModsRow {
    ModsRowKind kind = MODS_ROW_TEXT;
    std::string name;
    std::string meta;    /* a mod: its version and author */
    std::string problem; /* a mod: why it cannot be used, empty when it can */
    std::vector<std::string> about; /* a mod: its description; the conflicts */
    std::string id, path;           /* a mod: path is empty when it is no longer in the folder */
    bool on = false;
    int order = -1; /* an enabled mod: its place in the list of ids */
};

/* The rows for the mods found in the folder of a game, the ids enabled for it and their conflicts. game_label
 * gives the name of a game by its id, for a mod that is made for another one. */
std::vector<ModsRow> mods_rows_list(const ModsFound &found, const std::vector<std::string> &ids,
                                    const std::vector<ModsConflictRow> &conflicts,
                                    const std::function<std::string(const char *)> &game_label);
/* Whether a row can have the focus. */
bool mods_row_chosen(const ModsRow &row);

/* The mod's name for a message: its manifest's name, else its id. */
std::string mods_manifest_name(const ZmodManifest &m);
/* The text of a conflict: what both mods change and which one wins. */
std::string mods_conflict_text(const ModsConflictRow &c);

#endif
