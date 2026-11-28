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

#include "engine/zgc_container.h"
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

} // namespace

} // namespace x2

extern "C" const ZGameModding x2_game_modding = {
    1,       x2::hook_is_container, x2::hook_split, x2::hook_join, x2::hook_feeds_twins, x2::hook_build_twins, nullptr,
    nullptr,
};
