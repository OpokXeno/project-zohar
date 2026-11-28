/* Episode II's hooks for mods (zgame.h, ZGameModding): the containers whose members a mod may
 * replace one by one, and the twins of the files that mods change.
 *
 * The containers, each a list of members that the game reads by their places:
 *
 *   yajima\titlebg2.bin   the title's background scene: an offset archive (engine/zgc_container.h)
 *                         of models, texture files and the records of the scene, whose data the
 *                         title reads from the start rounded up to 64 bytes (title.c,
 *                         x2_titleTableReadNotify). Members at multiples of 64 bytes
 *   yajima\synopsis.bin   the two panels of the synopsis screen (game_disk_change.c), and
 *   yajima\im.bin         the pictures of the intermission (game_over.c): offset archives with
 *                         the same start of the data, members at multiples of 16 bytes and of 1
 *   credit.bin            the slides of the credits (logo.c): an offset archive whose data
 *                         starts at the table's size plus 0x43, rounded down to 64 bytes
 *   *.esd, *.esp          effect files: chunk lists (engine/zgc_container.h)
 *
 * None of the readers expands a packed member, so members are stored as they are. Member n is the
 * n-th of the file in that order, from 0. */
#include "x2_convert.h"
#include "x2_script_forms.h"
#include "x2_sound_forms.h"
#include "x2_model_forms.h"

#include "engine/zgc_container.h"
#include "engine/zgc_glyph_patch.h"
#include "zohar/zgame.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace x2 {

namespace {

std::string lower_text(const std::string &text) {
    std::string lower = text;
    for (char &c : lower)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return lower;
}

bool ends_with(const std::string &text, const char *suffix) {
    const size_t n = std::strlen(suffix);
    return text.size() >= n && text.compare(text.size() - n, n, suffix) == 0;
}

struct ArchiveFile {
    const char *path; /* lowercase */
    zgc::ArchiveLayout layout;
};

const ArchiveFile kArchives[] = {
    {"yajima\\titlebg2.bin", {zgc::ArchiveDataStart::RoundUp64, false, 64}},
    {"yajima\\synopsis.bin", {zgc::ArchiveDataStart::RoundUp64, false, 16}},
    {"yajima\\im.bin", {zgc::ArchiveDataStart::RoundUp64, false, 1}},
    {"credit.bin", {zgc::ArchiveDataStart::After64Plus3, false, 1}},
};

/* The layout of an offset archive, or null for a chunk list or no container. */
const zgc::ArchiveLayout *archive_layout(const std::string &path) {
    const std::string lower = lower_text(path);
    for (const ArchiveFile &a : kArchives)
        if (lower == a.path)
            return &a.layout;
    return nullptr;
}

bool is_effect_path(const std::string &path) {
    const std::string lower = lower_text(path);
    return ends_with(lower, ".esd") || ends_with(lower, ".esp");
}

void copy_error(char *out, size_t size, const std::string &text) {
    if (out && size)
        std::snprintf(out, size, "%s", text.c_str());
}

bool hook_is_container(const char *path) {
    return path && (archive_layout(path) || is_effect_path(path));
}

int hook_split(const char *path, const void *data, size_t size,
               void (*member)(void *user, int index, const void *data, size_t size), void *user, char *error,
               size_t error_size) {
    if (!hook_is_container(path) || !data) {
        copy_error(error, error_size, "not a container");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    std::vector<std::vector<uint8_t>> members;
    std::string why;
    const zgc::ArchiveLayout *layout = archive_layout(path);
    const uint8_t *bytes = static_cast<const uint8_t *>(data);
    if (layout ? !zgc::archive_split(bytes, size, *layout, members, why)
               : !zgc::chunk_list_split(bytes, size, members, why)) {
        copy_error(error, error_size, why);
        return Z_ERROR_FORMAT;
    }
    for (size_t k = 0; k < members.size(); k++)
        member(user, static_cast<int>(k), members[k].data(), members[k].size());
    return static_cast<int>(members.size());
}

int hook_join(const char *path, const void *original, size_t size, const ZGameBytes *members, int count,
              void (*out)(void *user, const void *data, size_t size), void *user, char *error, size_t error_size) {
    if (!hook_is_container(path) || !original || count < 0 || (count > 0 && !members)) {
        copy_error(error, error_size, "not a container");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    std::vector<zgc::MemberBytes> list;
    for (int k = 0; k < count; k++)
        list.push_back({static_cast<const uint8_t *>(members[k].data), members[k].size});
    std::vector<uint8_t> bytes;
    std::string why;
    const zgc::ArchiveLayout *layout = archive_layout(path);
    const uint8_t *from = static_cast<const uint8_t *>(original);
    if (layout ? !zgc::archive_join(from, size, *layout, list, bytes, why)
               : !zgc::chunk_list_join(from, size, list, bytes, why)) {
        copy_error(error, error_size, why);
        return Z_ERROR_FORMAT;
    }
    out(user, bytes.data(), bytes.size());
    return Z_OK;
}

bool hook_feeds_twins(const char *path) {
    if (!path)
        return false;
    const std::string lower = lower_text(path);
    return ends_with(lower, ".xtx") || ends_with(lower, ".txy") || ends_with(lower, ".pxy") ||
           ends_with(lower, ".bin") || is_effect_path(lower) || lower == "font0.us" || lower == "font1.us";
}

int hook_build_twins(ZGameTwinJob *job) {
    if (!job || !job->files || !job->main_pack || !job->writer)
        return Z_ERROR_INVALID_ARGUMENT;
    ConvertOptions options;
    if (job->progress)
        options.progress = [job](const ConvertProgress &p) {
            ZGameConvertProgress out = {p.stage, p.current, p.files_done, p.files_total, p.bytes_done, p.bytes_total};
            job->progress(job->user, &out);
        };
    if (job->stop_requested)
        options.stop_requested = [job]() { return job->stop_requested(job->user); };
    std::vector<std::string> changed;
    for (int i = 0; i < job->changed_count; i++)
        changed.push_back(job->changed[i]);
    RenderPackReport report;
    int result = build_mod_twins(job->files, job->main_pack, changed, job->writer, options, report);
    job->twins_written = report.twins_written;
    job->paths_written = report.paths_written;
    if (job->note)
        for (const std::string &note : report.notes)
            job->note(job->user, note.c_str());
    copy_error(job->error, sizeof(job->error), report.error);
    return result;
}

/* ---- Text tools ---- */

/* A proportional glyph by its index, the number the font code gives a character (glyph indices below
 * 0x180, x2_xglFontGetProportionalSize): its cell follows the first of the proportional block, and
 * its width entry is the index itself. */
uint32_t proportional_slot(uint32_t code) {
    return code;
}

const zgc::GlyphPatchRules kGlyphRules = {kFontLayout, "proportional", 384, proportional_slot};

/* A glyph patch of font0.us or font1.us: the font file, its twin under its content key and the path
 * entry twin:<font> by which the font code finds the twin. */
int hook_glyph_patch(ZfsSystem *files, const char *patch_path,
                     void (*file)(void *user, const char *key, const void *data, size_t size),
                     void (*note)(void *user, const char *text), void *user, char *error, size_t error_size) {
    if (!files || !patch_path || !file)
        return Z_ERROR_INVALID_ARGUMENT;
    std::string font, why;
    if (!zgc::parse_glyph_patch_font(patch_path, font, why)) {
        copy_error(error, error_size, why);
        return Z_ERROR_FORMAT;
    }
    std::vector<uint8_t> bytes;
    ZfsFile *f = zfs_open(files, font.c_str());
    if (f) {
        bytes.resize(static_cast<size_t>(zfs_size(f)));
        if (zfs_read(f, 0, bytes.data(), static_cast<int64_t>(bytes.size())) != Z_OK)
            bytes.clear();
        zfs_close(f);
    }
    if (bytes.empty()) {
        copy_error(error, error_size, "the game has no font file " + font);
        return Z_ERROR_NOT_FOUND;
    }
    zgc::GlyphPatchResult result;
    if (!zgc::apply_glyph_patch(kGlyphRules, patch_path, bytes, result, why)) {
        copy_error(error, error_size, why);
        return Z_ERROR_FORMAT;
    }
    if (note)
        for (const std::string &line : result.lines)
            note(user, line.c_str());
    file(user, result.font.c_str(), result.file.data(), result.file.size());
    file(user, ("twin:" + result.font).c_str(), result.content_key, sizeof(result.content_key));
    file(user, hash_text(result.content_key).c_str(), result.twin.data(), result.twin.size());
    return Z_OK;
}

/* The editable forms: the script images and message libraries as listings (x2_script_forms.h), sound (x2_sound_forms.h),
 * the models as glTF (x2_model_forms.h) and the movies as Matroska (x2_movie_form.cpp), which the game plays itself and
 * so are never imported. A container's models are the forms of its members. */
int hook_export_forms(ZfsSystem *files, const char *path, const void *data, size_t size,
                      void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                      char *error, size_t error_size) {
    if (!path || !form)
        return Z_ERROR_INVALID_ARGUMENT;
    if ((is_script_image(data, size) || is_message_library(data, size)))
        return script_export_forms(files, path, data, size, form, user, error, error_size);
    std::string why;
    const int movie = export_movie_form(files, path, data, size, form, user, why);
    if (movie != 0) {
        if (movie < 0)
            copy_error(error, error_size, why);
        return movie;
    }
    const int count = sound_export_forms(
        files, path, static_cast<const uint8_t *>(data), size,
        [&](const std::string &name, const std::vector<uint8_t> &bytes) {
            form(user, name.c_str(), bytes.data(), bytes.size());
        },
        why);
    if (count < 0) {
        copy_error(error, error_size, why);
        return count;
    }
    if (hook_is_container(path))
        return count;
    std::vector<zgc::FormFile> models;
    const int result = export_model_forms(files, path, static_cast<const uint8_t *>(data), size, models, why);
    if (result < 0) {
        copy_error(error, error_size, why);
        return result;
    }
    for (const zgc::FormFile &f : models)
        form(user, f.name.c_str(), f.data.data(), f.data.size());
    return count + static_cast<int>(models.size());
}

int hook_import_forms(ZfsSystem *files, const char *path, const void *data, size_t size, const ZGameFormFile *forms,
                      int count, void (*replace)(void *user, const void *data, size_t size),
                      void (*entry)(void *user, const char *key, const void *data, size_t size), void *user,
                      char *error, size_t error_size) {
    if (!path || count < 0 || (count > 0 && !forms) || !replace)
        return Z_ERROR_INVALID_ARGUMENT;
    if ((is_script_image(data, size) || is_message_library(data, size)))
        return script_import_forms(files, path, data, size, forms, count, replace, user, error, error_size);
    /* A movie's form is played by the game itself: the import only checks that it plays. */
    {
        std::string why;
        const int movie = import_movie_form(path, data, size, forms, count, why);
        if (movie != Z_ERROR_UNSUPPORTED) {
            if (movie != Z_OK)
                copy_error(error, error_size, why);
            return movie;
        }
    }
    /* The models first: a path whose forms hold no model file goes on to sound. */
    std::vector<zgc::FormFile> list;
    for (int i = 0; i < count; i++) {
        zgc::FormFile f;
        f.name = forms[i].name ? forms[i].name : "";
        const uint8_t *p = static_cast<const uint8_t *>(forms[i].data);
        f.data.assign(p, p + forms[i].size);
        list.push_back(std::move(f));
    }
    ModelFormsImport imported;
    std::string why;
    int result = import_model_forms(files, path, static_cast<const uint8_t *>(data), size, list, imported, why);
    if (result == Z_OK) {
        if (imported.replaced)
            replace(user, imported.bytes.data(), imported.bytes.size());
        for (const auto &e : imported.entries)
            if (entry)
                entry(user, e.first.c_str(), e.second.data(), e.second.size());
        return Z_OK;
    }
    if (result != Z_ERROR_UNSUPPORTED) {
        copy_error(error, error_size, why);
        return result;
    }
    std::vector<uint8_t> bytes;
    result = sound_import_forms(path, static_cast<const uint8_t *>(data), size, forms, count, bytes, why);
    if (result == Z_OK)
        replace(user, bytes.data(), bytes.size());
    else
        copy_error(error, error_size, why);
    return result;
}

/* The strings of the message libraries, one per entry (x2_script_forms.h). */
int hook_script_strings(const char *path, const void *data, size_t size,
                        void (*string)(void *user, const ZGameScriptString *s), void *user, char *error,
                        size_t error_size) {
    return script_strings(path, data, size, string, user, error, error_size);
}

int hook_script_replace(const char *path, const void *data, size_t size, const char *scope, int number,
                        const void *text, size_t text_size, const uint32_t *expect_hash,
                        void (*out)(void *user, const void *data, size_t size), void (*)(void *user, const char *text),
                        void *user, char *error, size_t error_size) {
    return script_replace(path, data, size, scope, number, text, text_size, expect_hash, out, user, error, error_size);
}

} // namespace

} // namespace x2

extern "C" const ZGameModding x2_game_modding = {
    2,
    x2::hook_is_container,
    x2::hook_split,
    x2::hook_join,
    x2::hook_feeds_twins,
    x2::hook_build_twins,
    x2::hook_export_forms,
    x2::hook_import_forms,
    x2::hook_script_strings,
    x2::hook_script_replace,
    x2::hook_glyph_patch,
};
