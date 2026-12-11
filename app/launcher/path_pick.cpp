#include "path_pick.h"

#include "settings_rows.h"
#include "ui_strings.h"

namespace {

void path_chosen(void *user, const char *path) {
    PathPick *pick = static_cast<PathPick *>(user);
    std::lock_guard<std::mutex> lock(pick->mutex);
    pick->path = path ? path : "";
    pick->ready = true;
}

} // namespace

bool path_pick_open(PathPick *pick, int link, ZcfgRegistry *registry, ZpWindow *window) {
    if (link != SETTINGS_LINK_FONT && link != SETTINGS_LINK_DUMP)
        return false;
    if (pick->option)
        return true; /* a dialog is open */
    pick->option = zcfg_find(registry, link == SETTINGS_LINK_FONT ? "ui.font" : "files.dump_textures");
    if (link == SETTINGS_LINK_FONT)
        zp_open_file_dialog_filtered(window, ui_text("launcher.options.choose_font"), ui_text("launcher.options.fonts"),
                                     "ttf;otf;ttc", path_chosen, pick);
    else
        zp_open_folder_dialog(window, ui_text("launcher.options.choose_dump"), path_chosen, pick);
    return true;
}

bool path_pick_take(PathPick *pick) {
    std::lock_guard<std::mutex> lock(pick->mutex);
    if (!pick->ready)
        return false;
    pick->ready = false;
    if (pick->option && !pick->path.empty())
        zcfg_set_string(pick->option, pick->path.c_str());
    pick->option = nullptr;
    return true;
}
