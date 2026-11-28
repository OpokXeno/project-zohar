/* Episode I's script volumes as editable forms: see x1_script_forms.h. */
#include "x1_script_forms.h"

#include "x1_script_volume.h"

#include <cstdio>
#include <cstring>
#include <map>
#include <memory>

namespace x1 {

namespace {

void copy_error(char *out, size_t size, const std::string &text) {
    if (out && size)
        std::snprintf(out, size, "%s", text.c_str());
}

bool read_file(ZfsSystem *files, const char *path, std::vector<uint8_t> &out) {
    if (!files)
        return false;
    ZfsFile *f = zfs_open(files, path);
    if (!f)
        return false;
    int64_t size = zfs_size(f);
    bool ok = size >= 0;
    if (ok) {
        out.resize(static_cast<size_t>(size));
        ok = out.empty() || zfs_read(f, 0, out.data(), size) == Z_OK;
    }
    zfs_close(f);
    return ok;
}

/* The classes the machine finds while a scene runs: the two library volumes first, then the
 * volume itself. */
struct Classes {
    std::map<std::string, zgc::ClassMembers> by_name;
    void add(const std::vector<ScriptVolumeEntry> &entries) {
        const zgc::ClassDialect dialect = script_dialect();
        for (const ScriptVolumeEntry &e : entries) {
            std::string name, error;
            zgc::ClassMembers members;
            if (zgc::class_members(e.bytes.data(), e.bytes.size(), dialect, name, members, error))
                by_name.emplace(name, members);
        }
    }
};

const char *const kLibraries[] = {"data\\system.evt", "data\\base.evt"};

/* The name of an entry's listing: its group and name, without ".class" (a group "." adds nothing),
 * which is the name of the class it holds. */
std::string form_name(const ScriptVolumeEntry &e) {
    std::string name = e.name;
    if (name.size() > 6 && name.compare(name.size() - 6, 6, ".class") == 0)
        name.resize(name.size() - 6);
    if (!e.group.empty() && e.group != ".")
        name = e.group + "/" + name;
    return name + ".txt";
}

std::string lower(std::string text) {
    for (char &c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return text;
}

} // namespace

zgc::ClassDialect script_dialect() {
    zgc::ClassDialect d;
    d.sipush_unsigned = true;
    d.terminated_texts = true;
    d.implemented_only = true;
    return d;
}

bool is_script_volume(const std::string &path) {
    const std::string l = lower(path);
    return l.size() > 4 && l.compare(l.size() - 4, 4, ".evt") == 0;
}

bool script_volume_split(const uint8_t *data, size_t size, std::vector<ScriptVolumeEntry> &entries,
                         std::string &error) {
    script::Volume volume;
    volume.data.assign(data, data + size);
    entries.clear();
    if (!script::parse_volume(volume, error))
        return false;
    for (const script::VolumeEntry &e : volume.entries) {
        ScriptVolumeEntry entry;
        entry.group = e.group;
        entry.name = e.name;
        entry.bytes.assign(data + e.offset, data + e.offset + e.length);
        entries.push_back(std::move(entry));
    }
    return true;
}

bool script_volume_join(const uint8_t *original, size_t size, const std::vector<std::vector<uint8_t>> &data,
                        std::vector<uint8_t> &out, std::string &error) {
    script::Volume volume;
    volume.data.assign(original, original + size);
    if (!script::parse_volume(volume, error))
        return false;
    if (data.size() != volume.entries.size()) {
        error = "the volume has another number of entries";
        return false;
    }
    return script::relayout(volume, data, out, error);
}

int script_export_forms(ZfsSystem *, const char *path, const void *data, size_t size,
                        void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                        char *error, size_t error_size) {
    std::vector<ScriptVolumeEntry> entries;
    std::string reason;
    if (!script_volume_split(static_cast<const uint8_t *>(data), size, entries, reason)) {
        copy_error(error, error_size, std::string(path) + ": " + reason);
        return Z_ERROR_FORMAT;
    }
    const zgc::ClassDialect dialect = script_dialect();
    int written = 0;
    for (size_t i = 0; i < entries.size(); i++) {
        const ScriptVolumeEntry &e = entries[i];
        std::string text;
        const std::string title = "Episode I script class from " + std::string(path) + ", entry " + std::to_string(i) +
                                  " (" + e.group + " " + e.name + ")";
        if (!zgc::class_to_text(e.bytes.data(), e.bytes.size(), dialect, title, text, reason)) {
            copy_error(error, error_size, std::string(path) + ": " + e.group + " " + e.name + ": " + reason);
            return Z_ERROR_FORMAT;
        }
        if (form)
            form(user, form_name(e).c_str(), text.data(), text.size());
        written++;
    }
    return written;
}

int script_import_forms(ZfsSystem *files, const char *path, const void *data, size_t size, const ZGameFormFile *forms,
                        int count, void (*replace)(void *user, const void *data, size_t size), void *user, char *error,
                        size_t error_size) {
    std::vector<ScriptVolumeEntry> entries;
    std::string reason;
    if (!script_volume_split(static_cast<const uint8_t *>(data), size, entries, reason)) {
        copy_error(error, error_size, std::string(path) + ": " + reason);
        return Z_ERROR_FORMAT;
    }
    const zgc::ClassDialect dialect = script_dialect();
    std::map<std::string, size_t> by_form;
    for (size_t i = 0; i < entries.size(); i++)
        by_form.emplace(form_name(entries[i]), i);
    std::vector<const ZGameFormFile *> listings;
    for (int k = 0; k < count; k++) {
        const std::string name = forms[k].name ? forms[k].name : "";
        if (name.size() > 4 && name.compare(name.size() - 4, 4, ".txt") == 0)
            listings.push_back(&forms[k]);
    }
    if (listings.empty())
        return Z_ERROR_UNSUPPORTED;

    /* The classes the references are checked against. */
    Classes classes;
    for (const char *library : kLibraries) {
        if (lower(path) == library)
            continue;
        std::vector<uint8_t> bytes;
        std::vector<ScriptVolumeEntry> library_entries;
        if (read_file(files, library, bytes) &&
            script_volume_split(bytes.data(), bytes.size(), library_entries, reason))
            classes.add(library_entries);
    }
    classes.add(entries);
    const zgc::ClassFinder finder = [&classes](const std::string &name) -> const zgc::ClassMembers * {
        auto it = classes.by_name.find(name);
        return it == classes.by_name.end() ? nullptr : &it->second;
    };

    std::vector<std::vector<uint8_t>> data_of;
    for (const ScriptVolumeEntry &e : entries)
        data_of.push_back(e.bytes);
    std::string errors;
    bool changed = false;
    for (const ZGameFormFile *f : listings) {
        auto it = by_form.find(f->name);
        if (it == by_form.end()) {
            errors += std::string(errors.empty() ? "" : "\n") + f->name + ": the volume holds no class of this name";
            continue;
        }
        std::string text(static_cast<const char *>(f->data), f->size);
        std::vector<uint8_t> bytes;
        if (!zgc::class_from_text(text, dialect, finder, bytes, reason)) {
            std::string prefixed;
            size_t at = 0;
            while (at < reason.size()) {
                size_t end = reason.find('\n', at);
                if (end == std::string::npos)
                    end = reason.size();
                prefixed += std::string(prefixed.empty() ? "" : "\n") + f->name + ": " + reason.substr(at, end - at);
                at = end + 1;
            }
            errors += std::string(errors.empty() ? "" : "\n") + prefixed;
            continue;
        }
        if (bytes != data_of[it->second]) {
            data_of[it->second] = std::move(bytes);
            changed = true;
        }
    }
    if (!errors.empty()) {
        copy_error(error, error_size, std::string(path) + ":\n" + errors);
        return Z_ERROR_FORMAT;
    }
    if (!changed)
        return Z_OK;
    std::vector<uint8_t> out;
    if (!script_volume_join(static_cast<const uint8_t *>(data), size, data_of, out, reason)) {
        copy_error(error, error_size, std::string(path) + ": " + reason);
        return Z_ERROR_FORMAT;
    }
    if (replace)
        replace(user, out.data(), out.size());
    return Z_OK;
}

} // namespace x1
