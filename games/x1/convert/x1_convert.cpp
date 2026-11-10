#include "x1_convert.h"

#include "x1_archive.h"
#include "x1_arx.h"
#include "x1_font_twin.h"
#include "x1_texture_twin.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"

#include <xxhash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <map>
#include <vector>

namespace x1 {

namespace {

struct KnownSet {
    const char *label;
    const char *boot_file;
    const char *boot_hash;
    const char *directory_hash[3];
    size_t file_count[3];
};

/* Data sets the project knows, by the hashes of the boot program and of the archive directories. */
const KnownSet kKnownSets[] = {
    {"SLUS-20469",
     "SLUS_204.69",
     "4cf904daa5b64946deb1cd13345ea0b6",
     {"8e4010aeac8a8367809f074963556b8f", "d98fa71defef55fb096cc5976d2206a7", "bb83649616dc7437140a2d116b6b5862"},
     {8573, 349, 266}},
};

bool ends_with(const std::string &text, const char *suffix) {
    size_t n = std::strlen(suffix);
    if (text.size() < n)
        return false;
    for (size_t i = 0; i < n; i++) {
        char a = text[text.size() - n + i], b = suffix[i];
        if (a >= 'A' && a <= 'Z')
            a = static_cast<char>(a - 'A' + 'a');
        if (a != b)
            return false;
    }
    return true;
}

std::string manifest_text(const DiscIdentity &id, uint64_t entry_count) {
    std::string text;
    text += "format = \"zohar main pack\"\n";
    text += "game = \"x1\"\n";
    text += "converter_version = " + std::to_string(kConverterVersion) + "\n";
    text += "container_version = " + std::to_string(ZPK_CONTAINER_VERSION) + "\n";
    text += "data_set = \"" + (id.known ? id.data_set : std::string("unknown")) + "\"\n";
    text += "boot_file = \"" + id.boot_file + "\"\n";
    text += "boot_hash = \"" + hash_text(id.boot_hash) + "\"\n";
    for (int g = 0; g < 3; g++) {
        text += "directory_hash_" + std::to_string(g) + " = \"" + hash_text(id.directory_hash[g]) + "\"\n";
        text += "file_count_" + std::to_string(g) + " = " + std::to_string(id.file_count[g]) + "\n";
    }
    text += "entry_count = " + std::to_string(entry_count) + "\n";
    return text;
}

} // namespace

std::string hash_text(const uint8_t hash[16]) {
    char text[33];
    for (int i = 0; i < 16; i++)
        std::snprintf(text + i * 2, 3, "%02x", hash[i]);
    return text;
}

int identify(ZdDisc *disc, DiscIdentity &out) {
    ZdDiscInfo info;
    zd_info(disc, &info);
    out.boot_file = info.boot_file;
    if (out.boot_file.empty())
        return Z_ERROR_FORMAT;
    int result = zd_hash_file(disc, info.boot_file, out.boot_hash);
    if (result != Z_OK)
        return result;
    for (int g = 0; g < 3; g++) {
        ArchiveGroup group;
        result = group.open(disc, g);
        if (result != Z_OK)
            return result;
        group.directory_hash(out.directory_hash[g]);
        out.file_count[g] = group.files().size();
    }
    out.known = false;
    out.difference.clear();
    for (const KnownSet &set : kKnownSets) {
        if (out.boot_file != set.boot_file)
            continue;
        std::string difference;
        if (hash_text(out.boot_hash) != set.boot_hash)
            difference += "boot program hash " + hash_text(out.boot_hash) + " (expected " + set.boot_hash + ")\n";
        for (int g = 0; g < 3; g++) {
            if (hash_text(out.directory_hash[g]) != set.directory_hash[g])
                difference += "archive directory " + std::to_string(g) + " hash " + hash_text(out.directory_hash[g]) +
                              " (expected " + set.directory_hash[g] + ")\n";
        }
        out.data_set = set.label;
        if (difference.empty()) {
            out.known = true;
            return Z_OK;
        }
        out.difference = difference;
    }
    if (out.difference.empty())
        out.difference = "boot file " + out.boot_file + " is not in the list of known data sets\n";
    return Z_OK;
}

int convert_main_pack(ZdDisc *disc, const ConvertOptions &options, ConvertReport &report) {
    DiscIdentity id;
    int result = identify(disc, id);
    if (result != Z_OK) {
        report.error = "the disc could not be identified";
        return result;
    }
    if (!id.known && !options.allow_unknown_disc) {
        report.error = "unknown disc:\n" + id.difference;
        return Z_ERROR_UNSUPPORTED;
    }
    ArchiveGroup groups[3];
    uint64_t total_files = 0, total_bytes = 0;
    for (int g = 0; g < 3; g++) {
        result = groups[g].open(disc, g);
        if (result != Z_OK)
            return result;
        total_files += groups[g].files().size();
        for (const ArchiveFile &f : groups[g].files())
            total_bytes += f.stored_size;
    }

    std::string identity_text = manifest_text(id, 0);
    XXH128_canonical_t identity;
    XXH128_canonicalFromHash(&identity, XXH3_128bits(identity_text.data(), identity_text.size()));
    report.pack_path = options.output_dir + "/main.zpk";
    ZpkWriter *writer =
        zpk_writer_open_resumable(report.pack_path.c_str(), ZPK_KIND_MAIN, identity.digest, options.compression_level);
    if (!writer) {
        report.error = "cannot write " + report.pack_path;
        return Z_ERROR_IO;
    }

    std::vector<uint8_t> stored, expanded;
    uint64_t files_done = 0, bytes_done = 0;
    for (int g = 0; g < 3; g++) {
        for (const ArchiveFile &f : groups[g].files()) {
            files_done++;
            bytes_done += f.stored_size;
            if (zpk_writer_has(writer, f.path.c_str(), 0)) {
                report.files_resumed++;
                continue;
            }
            if ((options.cancel && options.cancel->load()) ||
                (options.stop_after_files && report.files_written >= options.stop_after_files)) {
                /* Leave the part file and its journal for the next run. The writer object is dropped
                 * without finishing, as an interrupted process would. */
                report.error = "interrupted";
                return Z_ERROR_BUSY;
            }
            if (options.progress)
                options.progress({"convert", f.path.c_str(), files_done, total_files, bytes_done, total_bytes});

            /* Movies are stored as they are. Everything else is offered to the compressor. */
            bool movie = ends_with(f.path, ".pss") || ends_with(f.path, ".ipu");
            uint32_t flags = movie ? ZPK_ENTRY_RAW : 0;
            if (f.packed) {
                stored.resize(f.stored_size);
                result = groups[g].read(f, 0, stored.data(), stored.size());
                if (result == Z_OK &&
                    (!arx_expand(stored.data(), stored.size(), expanded) || expanded.size() != f.unpacked_size)) {
                    report.error = "packed file does not expand to its directory size: " + f.path;
                    result = Z_ERROR_CORRUPT;
                }
                if (result == Z_OK)
                    result = zpk_writer_add(writer, f.path.c_str(), expanded.data(), expanded.size(), 0, flags);
                report.files_expanded++;
                report.bytes_out += expanded.size();
            } else {
                /* Large files go through in pieces. */
                result = zpk_writer_begin(writer, f.path.c_str(), 0, flags);
                stored.resize(std::min<size_t>(f.stored_size, 4u << 20));
                for (uint64_t at = 0; result == Z_OK && at < f.stored_size;) {
                    size_t n = static_cast<size_t>(std::min<uint64_t>(stored.size(), f.stored_size - at));
                    result = groups[g].read(f, at, stored.data(), n);
                    if (result == Z_OK)
                        result = zpk_writer_append(writer, stored.data(), n);
                    at += n;
                }
                int end = zpk_writer_end(writer);
                if (result == Z_OK)
                    result = end;
                report.bytes_out += f.stored_size;
            }
            if (result != Z_OK) {
                if (report.error.empty())
                    report.error = "cannot convert " + f.path;
                /* The journal keeps what was complete. */
                return result;
            }
            report.files_written++;
            report.bytes_in += f.stored_size;
        }
    }
    std::string manifest = manifest_text(id, total_files);
    if (!zpk_writer_has(writer, ".manifest", 0)) {
        result = zpk_writer_add(writer, ".manifest", manifest.data(), manifest.size(), 0, 0);
        if (result != Z_OK)
            return result;
    }
    result = zpk_writer_finish(writer);
    if (result != Z_OK)
        report.error = "cannot finish " + report.pack_path;
    return result;
}

int verify_pack(const std::string &pack_path, const ConvertOptions &options, std::string &error) {
    int open_error = 0;
    ZpkPack *pack = zpk_open(pack_path.c_str(), &open_error);
    if (!pack) {
        error = "cannot open " + pack_path;
        return open_error;
    }
    uint64_t count = zpk_entry_count(pack), total_bytes = 0, bytes_done = 0;
    for (uint64_t i = 0; i < count; i++) {
        ZpkEntryInfo info;
        zpk_entry_info(pack, i, &info);
        total_bytes += info.size;
    }
    int result = Z_OK;
    for (uint64_t i = 0; i < count && result == Z_OK; i++) {
        ZpkEntryInfo info;
        zpk_entry_info(pack, i, &info);
        bytes_done += info.size;
        if (options.progress)
            options.progress({"verify", info.key, i + 1, count, bytes_done, total_bytes});
        if (options.cancel && options.cancel->load()) {
            result = Z_ERROR_BUSY;
            break;
        }
        result = zpk_verify_entry(pack, i);
        if (result != Z_OK)
            error = std::string("damaged entry: ") + info.key;
    }
    if (result == Z_OK) {
        /* The manifest's entry count against the pack: every file plus the manifest itself. */
        int64_t index = zpk_find(pack, ".manifest", 0);
        if (index < 0) {
            error = "the pack has no manifest";
            result = Z_ERROR_CORRUPT;
        } else {
            ZpkEntryInfo info;
            zpk_entry_info(pack, static_cast<uint64_t>(index), &info);
            std::string text(info.size, '\0');
            zpk_read(pack, static_cast<uint64_t>(index), 0, text.data(), text.size());
            size_t at = text.find("entry_count = ");
            uint64_t expected = at == std::string::npos ? 0 : std::strtoull(text.c_str() + at + 14, nullptr, 10);
            if (expected + 1 != count) {
                error = "the manifest lists " + std::to_string(expected) + " files, the pack holds " +
                        std::to_string(count - 1);
                result = Z_ERROR_CORRUPT;
            }
        }
    }
    zpk_close(pack);
    return result;
}

std::string twin_entry_name(const uint8_t key[16]) {
    return hash_text(key);
}

namespace {

/* The files that get a font twin. */
const char *const kFontPaths[] = {"data\\font0.tex", "data\\font1.tex"};

/* No texture set of the game comes near this size. */
const uint64_t kTextureSetSizeLimit = 64u << 20;

std::string render_manifest_text(const uint8_t main_identity[16], uint64_t twin_count, uint64_t entry_count) {
    std::string text;
    text += "format = \"zohar render pack\"\n";
    text += "game = \"x1\"\n";
    text += "converter_version = " + std::to_string(kConverterVersion) + "\n";
    text += "container_version = " + std::to_string(ZPK_CONTAINER_VERSION) + "\n";
    text += "font_twin_version = " + std::to_string(kFontTwinVersion) + "\n";
    text += "texture_twin_version = " + std::to_string(kTextureTwinVersion) + "\n";
    text += "main_pack_identity = \"" + hash_text(main_identity) + "\"\n";
    text += "twin_count = " + std::to_string(twin_count) + "\n";
    text += "entry_count = " + std::to_string(entry_count) + "\n";
    return text;
}

} // namespace

int build_render_pack(const std::string &main_pack_path, const ConvertOptions &options, RenderPackReport &report) {
    int open_error = 0;
    ZpkPack *main_pack = zpk_open(main_pack_path.c_str(), &open_error);
    if (!main_pack) {
        report.error = "cannot open " + main_pack_path;
        return open_error ? open_error : Z_ERROR_IO;
    }
    if (zpk_kind(main_pack) != ZPK_KIND_MAIN) {
        zpk_close(main_pack);
        report.error = main_pack_path + " is not a main pack";
        return Z_ERROR_FORMAT;
    }
    uint8_t main_identity[16];
    zpk_identity(main_pack, main_identity);

    /* The identity names what the pack was built from and by which formats, not what it holds. */
    std::string identity_text = render_manifest_text(main_identity, 0, 0);
    XXH128_canonical_t identity;
    XXH128_canonicalFromHash(&identity, XXH3_128bits(identity_text.data(), identity_text.size()));
    report.pack_path = options.output_dir + "/render.zpk";
    ZpkWriter *writer =
        zpk_writer_create(report.pack_path.c_str(), ZPK_KIND_RENDER, identity.digest, options.compression_level);
    if (!writer) {
        zpk_close(main_pack);
        report.error = "cannot write " + report.pack_path;
        return Z_ERROR_IO;
    }

    int result = Z_OK;
    uint64_t done = 0;
    const uint64_t total = sizeof(kFontPaths) / sizeof(kFontPaths[0]);
    std::map<std::string, bool> written; /* twin names in the pack */
    std::vector<uint8_t> source, twin;
    for (const char *path : kFontPaths) {
        if (result != Z_OK)
            break;
        done++;
        if (options.cancel && options.cancel->load()) {
            report.error = "interrupted";
            result = Z_ERROR_BUSY;
            break;
        }
        int64_t index = zpk_find(main_pack, path, 0);
        ZpkEntryInfo info;
        if (index < 0 || zpk_entry_info(main_pack, static_cast<uint64_t>(index), &info) != Z_OK) {
            report.sources_missing++;
            continue;
        }
        if (options.progress)
            options.progress({"twins", path, done, total, done, total});
        if (info.size != kFontFileSize) {
            report.notes.push_back(std::string(path) + ": the size is not that of a font file");
            continue;
        }
        source.resize(static_cast<size_t>(info.size));
        result = zpk_read(main_pack, static_cast<uint64_t>(index), 0, source.data(), source.size());
        if (result != Z_OK) {
            report.error = std::string("cannot read ") + path;
            break;
        }
        std::string why;
        if (!build_font_twin(source.data(), source.size(), twin, why)) {
            report.notes.push_back(std::string(path) + ": " + why);
            continue;
        }
        uint8_t key[16];
        content_key(source.data(), source.size(), key);
        std::string name = twin_entry_name(key);
        if (!written[name]) {
            result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
            written[name] = true;
            report.twins_written++;
        }
        if (result == Z_OK) {
            result = zpk_writer_add(writer, (std::string(kTwinPathPrefix) + path).c_str(), key, sizeof(key), 0, 0);
            report.paths_written++;
        }
        if (result != Z_OK)
            report.error = std::string("cannot write the twin of ") + path;
    }
    /* The standalone texture sets whose pictures the drawing code names (x1_texture_twin.cpp). */
    size_t spec_count = 0;
    const TextureSetSpec *specs = texture_set_specs(spec_count);
    for (size_t s = 0; s < spec_count && result == Z_OK; s++) {
        const char *path = specs[s].path;
        if (options.cancel && options.cancel->load()) {
            report.error = "interrupted";
            result = Z_ERROR_BUSY;
            break;
        }
        int64_t index = zpk_find(main_pack, path, 0);
        ZpkEntryInfo info;
        if (index < 0 || zpk_entry_info(main_pack, static_cast<uint64_t>(index), &info) != Z_OK) {
            report.texture_sets_missing++;
            continue;
        }
        if (options.progress)
            options.progress({"texture twins", path, s + 1, spec_count, s + 1, spec_count});
        if (info.size > kTextureSetSizeLimit) {
            report.notes.push_back(std::string(path) + ": too large for a texture set");
            continue;
        }
        source.resize(static_cast<size_t>(info.size));
        result = zpk_read(main_pack, static_cast<uint64_t>(index), 0, source.data(), source.size());
        if (result != Z_OK) {
            report.error = std::string("cannot read ") + path;
            break;
        }
        std::string why;
        if (!build_texture_twin(source.data(), source.size(), specs[s].windows, specs[s].window_count, twin, why)) {
            report.notes.push_back(std::string(path) + ": " + why);
            continue;
        }
        uint8_t key[16];
        content_key(source.data(), source.size(), key);
        std::string name = twin_entry_name(key);
        if (!written[name]) {
            result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
            written[name] = true;
            report.twins_written++;
        }
        if (result == Z_OK) {
            result = zpk_writer_add(writer, (std::string(kTwinPathPrefix) + path).c_str(), key, sizeof(key), 0, 0);
            report.paths_written++;
        }
        if (result != Z_OK)
            report.error = std::string("cannot write the twin of ") + path;
    }
    zpk_close(main_pack);
    if (result != Z_OK) {
        zpk_writer_abort(writer);
        return result;
    }
    std::string manifest =
        render_manifest_text(main_identity, report.twins_written, report.twins_written + report.paths_written);
    result = zpk_writer_add(writer, ".manifest", manifest.data(), manifest.size(), 0, 0);
    if (result != Z_OK) {
        zpk_writer_abort(writer);
        report.error = "cannot write " + report.pack_path;
        return result;
    }
    result = zpk_writer_finish(writer);
    if (result != Z_OK)
        report.error = "cannot finish " + report.pack_path;
    return result;
}

} // namespace x1
