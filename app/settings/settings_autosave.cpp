/* The settings autosave. */
#include "settings_autosave.h"

#include "zohar/zbase.h"

struct SettingsAutosave {
    ZcfgRegistry *registry = nullptr;
    std::string path;
    int followed = 0; /* options with the callback so far */
    bool dirty = false;
    int result = Z_ERROR_NOT_FOUND;
    int writes = 0;
};

namespace {

void mark_changed(void *user) {
    static_cast<SettingsAutosave *>(user)->dirty = true;
}

void follow_new_options(SettingsAutosave *a) {
    for (; a->followed < zcfg_count(a->registry); a->followed++) {
        ZcfgOption *o = zcfg_at(a->registry, a->followed);
        zcfg_on_change(o, mark_changed, a);
        /* Registered and set since the last flush: the name of a new control profile. */
        a->dirty = a->dirty || !zcfg_is_default(o);
    }
}

} // namespace

int settings_save(ZcfgRegistry *r, const std::string &path) {
    static const char *const kKept[] = {"game.", "input.profiles.", nullptr};
    return zcfg_save_shared(r, path.c_str(), kKept);
}

SettingsAutosave *settings_autosave_start(ZcfgRegistry *r, const std::string &path) {
    SettingsAutosave *a = new SettingsAutosave();
    a->registry = r;
    a->path = path;
    follow_new_options(a);
    a->dirty = false; /* what was read from the file */
    return a;
}

bool settings_autosave_flush(SettingsAutosave *a) {
    if (!a)
        return false;
    follow_new_options(a);
    if (!a->dirty || a->path.empty())
        return false;
    a->dirty = false;
    a->result = settings_save(a->registry, a->path);
    a->writes++;
    return true;
}

int settings_autosave_result(const SettingsAutosave *a) {
    return a ? a->result : Z_ERROR_NOT_FOUND;
}

int settings_autosave_writes(const SettingsAutosave *a) {
    return a ? a->writes : 0;
}
