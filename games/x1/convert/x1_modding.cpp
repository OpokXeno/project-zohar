/* Episode I's hooks for mods (zgame.h, ZGameModding): the containers whose members a mod may
 * replace one by one, and the twins of the files that mods change.
 *
 * The containers, each a list of members that the game reads by their places:
 *
 *   data\scene\*.a            scene archives: an offset archive (engine/zgc_container.h) whose
 *                              members may be packed. The loader (res_get_path.c, next_arc_size)
 *                              expands a member that starts with the packed header and copies
 *                              any other, so a new member is stored as it is
 *   data\yamamoto\map\*.bin   battle stage files: the stage model, its texture set and the
 *                              camera block (stage_member_span), at the offsets of the header
 *   data\carddata\*.bin        card set chains: texture sets back to back (card_chain_member_span)
 *   data\nisimori\*.rbg        background containers of the shooting game (link_entries), each
 *                              entry at a multiple of 0x800 bytes after the first
 *   *.esd, *.esp               effect files: chunk lists (engine/zgc_container.h)
 *
 * Member n is the n-th of the file in that order, from 0, which is also the n of the twin entries
 * twin:<path>#<n> of the scene archives, the stage files, the card set chains and the background
 * containers. */
#include "x1_convert.h"
#include "x1_script_forms.h"
#include "x1_sound_forms.h"
#include "x1_model_forms.h"

#include "x1_font_twin.h"
#include "x1_script_volume.h"

#include "engine/zgc_container.h"
#include "engine/zgc_glyph_patch.h"
#include "zohar/zgame.h"

#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

namespace x1 {

namespace {

std::string lower_text(std::string text) {
    for (char &c : text)
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    return text;
}

bool ends_with(const std::string &text, const char *suffix) {
    const size_t n = std::strlen(suffix);
    return text.size() >= n && text.compare(text.size() - n, n, suffix) == 0;
}

uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

void put_u32(uint8_t *p, uint64_t value) {
    for (int i = 0; i < 4; i++)
        p[i] = static_cast<uint8_t>(value >> (8 * i));
}

enum class Kind { None, SceneArchive, Stage, CardChain, Link, Effect };

Kind container_kind(const std::string &path) {
    const std::string lower = lower_text(path);
    if (lower.rfind("data\\scene\\", 0) == 0 && ends_with(lower, ".a"))
        return Kind::SceneArchive;
    if (is_stage_file(path))
        return Kind::Stage;
    if (is_card_chain_file(path))
        return Kind::CardChain;
    if (is_link_model_file(path))
        return Kind::Link;
    if (ends_with(lower, ".esd") || ends_with(lower, ".esp"))
        return Kind::Effect;
    return Kind::None;
}

const zgc::ArchiveLayout kSceneArchive = {zgc::ArchiveDataStart::After64, true, 64};

/* A container's members as they are stored: their places in the file. The bytes before the first
 * member and after the last are kept as they are by a join. */
struct Spans {
    std::vector<size_t> offset, length;
};

bool stage_spans(const uint8_t *data, size_t size, Spans &spans) {
    for (int member = kStageModel; member <= kStageCamera; member++) {
        size_t offset = 0, length = 0;
        if (!stage_member_span(data, size, member, offset, length))
            return false;
        spans.offset.push_back(offset);
        spans.length.push_back(length);
    }
    return true;
}

bool card_spans(const uint8_t *data, size_t size, Spans &spans) {
    size_t offset = 0, length = 0;
    for (int k = 0; card_chain_member_span(data, size, k, offset, length); k++) {
        spans.offset.push_back(offset);
        spans.length.push_back(length);
    }
    return !spans.offset.empty();
}

/* The entries of a background container in the order of its table, which is the order of the
 * file in every container of the game. */
bool link_spans(const uint8_t *data, size_t size, Spans &spans) {
    std::vector<LinkEntry> entries;
    if (!link_entries(data, size, entries))
        return false;
    for (size_t k = 0; k < entries.size(); k++) {
        if (k > 0 && entries[k].offset != spans.offset[k - 1] + spans.length[k - 1])
            return false;
        spans.offset.push_back(entries[k].offset);
        spans.length.push_back(entries[k].length);
    }
    return true;
}

bool spans_of(Kind kind, const uint8_t *data, size_t size, Spans &spans) {
    switch (kind) {
    case Kind::Stage: return stage_spans(data, size, spans);
    case Kind::CardChain: return card_spans(data, size, spans);
    case Kind::Link: return link_spans(data, size, spans);
    default: return false;
    }
}

bool split(Kind kind, const uint8_t *data, size_t size, std::vector<std::vector<uint8_t>> &members,
           std::string &error) {
    if (kind == Kind::SceneArchive)
        return zgc::archive_split(data, size, kSceneArchive, members, error);
    if (kind == Kind::Effect)
        return zgc::chunk_list_split(data, size, members, error);
    Spans spans;
    if (!spans_of(kind, data, size, spans)) {
        error = kind == Kind::Stage       ? "the header of the stage file does not describe its members"
                : kind == Kind::CardChain ? "the file is not a chain of texture sets"
                                          : "the tables of the background container do not describe its entries";
        return false;
    }
    members.clear();
    for (size_t k = 0; k < spans.offset.size(); k++)
        members.emplace_back(data + spans.offset[k], data + spans.offset[k] + spans.length[k]);
    return true;
}

/* Joins the members of a stage file, a card set chain or a background container: the members
 * one after the other from where the first was, a new one padded with zeros to the container's
 * step, then the header's offsets and sizes written again. */
bool join_spans(Kind kind, const uint8_t *original, size_t size, const std::vector<zgc::MemberBytes> &members,
                std::vector<uint8_t> &out, std::string &error) {
    Spans spans;
    if (!spans_of(kind, original, size, spans)) {
        error = "the file does not describe its members";
        return false;
    }
    if (members.size() != spans.offset.size()) {
        error =
            "the file has " + std::to_string(spans.offset.size()) + " members, not " + std::to_string(members.size());
        return false;
    }
    const size_t step = kind == Kind::Link ? 0x800 : 16;
    const size_t first = spans.offset[0];
    const size_t last_end = spans.offset.back() + spans.length.back();
    out.assign(original, original + first);
    std::vector<size_t> starts;
    for (size_t k = 0; k < members.size(); k++) {
        const zgc::MemberBytes &m = members[k];
        starts.push_back(out.size());
        if (m.size == spans.length[k] && std::memcmp(m.data, original + spans.offset[k], m.size) == 0) {
            out.insert(out.end(), m.data, m.data + m.size);
            continue;
        }
        const char *magic = kind == Kind::CardChain                      ? "XTX"
                            : kind == Kind::Stage && k == kStageModel    ? "lex"
                            : kind == Kind::Stage && k == kStageTextures ? "XTX"
                                                                         : nullptr;
        if (magic && (m.size < 16 || std::memcmp(m.data, magic, 4) != 0)) {
            error = "member " + std::to_string(k) + " is not a " +
                    (std::strcmp(magic, "lex") == 0 ? "model" : "texture set");
            return false;
        }
        out.insert(out.end(), m.data, m.data + m.size);
        out.resize(first + (out.size() - first + step - 1) / step * step, 0);
        /* A texture set of a chain states its own size, which is where the next one starts. */
        if (kind == Kind::CardChain)
            put_u32(out.data() + starts.back() + 4, out.size() - starts.back());
    }
    out.insert(out.end(), original + last_end, original + size);
    if (out.size() > 0xFFFFFFFFu) {
        error = "the file grows past 4 GiB";
        return false;
    }
    if (kind == Kind::Stage) {
        put_u32(out.data() + 4, out.size());
        for (int k = 0; k < 3; k++)
            put_u32(out.data() + 8 + static_cast<size_t>(k) * 4, starts[static_cast<size_t>(k)]);
    } else if (kind == Kind::Link) {
        const size_t table = get_u32(original + 8);
        for (size_t k = 0; k < starts.size(); k++)
            put_u32(out.data() + table + k * 4, starts[k]);
        if (get_u32(original + 0x10) >= 2)
            put_u32(out.data() + table + starts.size() * 4, out.size() - (size - last_end));
    }
    return true;
}

bool join(Kind kind, const uint8_t *original, size_t size, const std::vector<zgc::MemberBytes> &members,
          std::vector<uint8_t> &out, std::string &error) {
    if (kind == Kind::SceneArchive)
        return zgc::archive_join(original, size, kSceneArchive, members, out, error);
    if (kind == Kind::Effect)
        return zgc::chunk_list_join(original, size, members, out, error);
    return join_spans(kind, original, size, members, out, error);
}

void copy_error(char *out, size_t size, const std::string &text) {
    if (out && size)
        std::snprintf(out, size, "%s", text.c_str());
}

bool hook_is_container(const char *path) {
    return path && container_kind(path) != Kind::None;
}

int hook_split(const char *path, const void *data, size_t size,
               void (*member)(void *user, int index, const void *data, size_t size), void *user, char *error,
               size_t error_size) {
    const Kind kind = path ? container_kind(path) : Kind::None;
    if (kind == Kind::None || !data) {
        copy_error(error, error_size, "not a container");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    std::vector<std::vector<uint8_t>> members;
    std::string why;
    if (!split(kind, static_cast<const uint8_t *>(data), size, members, why)) {
        copy_error(error, error_size, why);
        return Z_ERROR_FORMAT;
    }
    for (size_t k = 0; k < members.size(); k++)
        member(user, static_cast<int>(k), members[k].data(), members[k].size());
    return static_cast<int>(members.size());
}

int hook_join(const char *path, const void *original, size_t size, const ZGameBytes *members, int count,
              void (*out)(void *user, const void *data, size_t size), void *user, char *error, size_t error_size) {
    const Kind kind = path ? container_kind(path) : Kind::None;
    if (kind == Kind::None || !original || count < 0 || (count > 0 && !members)) {
        copy_error(error, error_size, "not a container");
        return Z_ERROR_INVALID_ARGUMENT;
    }
    std::vector<zgc::MemberBytes> list;
    for (int k = 0; k < count; k++)
        list.push_back({static_cast<const uint8_t *>(members[k].data), members[k].size});
    std::vector<uint8_t> bytes;
    std::string why;
    if (!join(kind, static_cast<const uint8_t *>(original), size, list, bytes, why)) {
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
    return container_kind(path) != Kind::None || ends_with(lower, ".lex") || ends_with(lower, ".xtx") ||
           ends_with(lower, ".bxx") || ends_with(lower, ".npr") || lower == "data\\font0.tex" ||
           lower == "data\\font1.tex";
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

bool load_volume(const void *data, size_t size, script::LoadedVolume &volume, char *error, size_t error_size) {
    const uint8_t *p = static_cast<const uint8_t *>(data);
    volume.volume.data.assign(p, p + size);
    std::string why;
    if (!data || !script::parse_loaded_volume(volume, why)) {
        copy_error(error, error_size, "not a script volume: " + why);
        return false;
    }
    return true;
}

/* The string literals of a script volume (".evt"): per class, the string constants by their index
 * in the constant pool. */
int hook_script_strings(const char *path, const void *data, size_t size,
                        void (*string)(void *user, const ZGameScriptString *s), void *user, char *error,
                        size_t error_size) {
    (void)path;
    script::LoadedVolume v;
    if (!string || !load_volume(data, size, v, error, error_size))
        return Z_ERROR_FORMAT;
    int count = 0;
    for (const script::ClassFile &cls : v.classes) {
        if (cls.stub())
            continue;
        const std::string name = cls.name();
        for (size_t i = 1; i < cls.constants.size(); i++) {
            if (cls.constants[i].tag != script::TAG_STRING)
                continue;
            const std::string &text = cls.utf8(cls.constants[i].a);
            ZGameScriptString s = {name.c_str(), static_cast<int>(i), script::literal_hash(text), text.data(),
                                   text.size()};
            string(user, &s);
            count++;
        }
    }
    return count;
}

int hook_script_replace(const char *path, const void *data, size_t size, const char *scope, int number,
                        const void *text, size_t text_size, const uint32_t *expect_hash,
                        void (*out)(void *user, const void *data, size_t size),
                        void (*note)(void *user, const char *text), void *user, char *error, size_t error_size) {
    (void)path;
    script::LoadedVolume v;
    if (!out || !scope || !text || number < 0)
        return Z_ERROR_INVALID_ARGUMENT;
    if (!load_volume(data, size, v, error, error_size))
        return Z_ERROR_FORMAT;
    std::vector<uint8_t> bytes;
    std::string why;
    if (!script::replace_literal(v, scope, static_cast<unsigned long>(number),
                                 std::string(static_cast<const char *>(text), text_size), expect_hash, bytes, why)) {
        copy_error(error, error_size, why);
        return Z_ERROR_FORMAT;
    }
    if (note && bytes.size() > script::kOriginalClassImage)
        note(user, ("the volume is larger than the original's class image of " +
                    std::to_string(script::kOriginalClassImage) + " bytes")
                       .c_str());
    out(user, bytes.data(), bytes.size());
    return Z_OK;
}

/* The width slot of an escape #xx: the slot row is the escape row turned over, with the rows 0 and
 * 1 swapped (xglFontCheckProportional). */
uint32_t escape_slot(uint32_t xx) {
    uint32_t row = ~(xx >> 5) & 7u;
    if (row < 2)
        row ^= 1;
    return row * 32 + (xx & 31);
}

const zgc::GlyphPatchRules kGlyphRules = {kFontLayout, "escape", 256, escape_slot};

/* A glyph patch of data\font0.tex or data\font1.tex: the font file, its twin under its content key
 * and the path entry twin:<font> that leads the game from the file to the twin. */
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

/* The editable forms: the script volumes as one listing per class (x1_script_forms.h), sound (x1_sound_forms.h), the
 * models as glTF (x1_model_forms.h) and the movies as Matroska (x1_movie_form.cpp), which the game plays itself and so
 * are never imported. A container's models are the forms of its members. */
int hook_export_forms(ZfsSystem *files, const char *path, const void *data, size_t size,
                      void (*form)(void *user, const char *name, const void *data, size_t size), void *user,
                      char *error, size_t error_size) {
    if (!path || !form)
        return Z_ERROR_INVALID_ARGUMENT;
    if (is_script_volume(path))
        return script_export_forms(files, path, data, size, form, user, error, error_size);
    std::string why;
    const int movie = export_movie_form(files, path, data, size, form, user, why);
    if (movie != 0) {
        if (movie < 0)
            copy_error(error, error_size, why);
        return movie;
    }
    const int count = sound_export_forms(
        path, static_cast<const uint8_t *>(data), size,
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
    if (is_script_volume(path))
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

} // namespace

} // namespace x1

extern "C" const ZGameModding x1_game_modding = {
    2,
    x1::hook_is_container,
    x1::hook_split,
    x1::hook_join,
    x1::hook_feeds_twins,
    x1::hook_build_twins,
    x1::hook_export_forms,
    x1::hook_import_forms,
    x1::hook_script_strings,
    x1::hook_script_replace,
    x1::hook_glyph_patch,
};
