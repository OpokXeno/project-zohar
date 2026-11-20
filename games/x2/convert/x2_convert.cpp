#include "x2_convert.h"

#include "engine/zgc_arx.h"
#include "zohar/zfs.h"

#include <xxhash.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <vector>

namespace x2 {

namespace {

struct KnownDisc {
    const char *label;
    const char *boot_file;
    const char *boot_hash;
    int story_group;
    const char *directory_hash[2];
    size_t file_count[2];
};

/* The discs the project knows, by the hashes of the boot program and of the archive directories. */
const KnownDisc kKnownDiscs[] = {
    {"SLUS-20892",
     "SLUS_208.92",
     "ad89bff3dff415281c9d2dbe9683ad66",
     1,
     {"8bbe5bfdbb3b70bc5840b0b63f795322", "7d0ddfafe40a1a14738a8cdb620bb93f"},
     {8605, 233}},
    {"SLUS-21133",
     "SLUS_211.33",
     "ad89bff3dff415281c9d2dbe9683ad66",
     2,
     {"8bbe5bfdbb3b70bc5840b0b63f795322", "cf66bd2999b6988eaa98f35d37513d7d"},
     {8605, 192}},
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

std::string manifest_text(const DiscIdentity &id, int group, uint64_t entry_count) {
    int slot = group == 0 ? 0 : 1;
    std::string text;
    text += "format = \"zohar main pack\"\n";
    text += "game = \"x2\"\n";
    text += "group = " + std::to_string(group) + "\n";
    text += "converter_version = " + std::to_string(kConverterVersion) + "\n";
    text += "container_version = " + std::to_string(ZPK_CONTAINER_VERSION) + "\n";
    /* The common group is the same on both discs, so its pack does not name the disc it came from. */
    if (group != 0) {
        text += "data_set = \"" + (id.known ? id.data_set : std::string("unknown")) + "\"\n";
        text += "boot_file = \"" + id.boot_file + "\"\n";
    }
    text += "boot_hash = \"" + hash_text(id.boot_hash) + "\"\n";
    text += "directory_hash = \"" + hash_text(id.directory_hash[slot]) + "\"\n";
    text += "file_count = " + std::to_string(id.file_count[slot]) + "\n";
    text += "entry_count = " + std::to_string(entry_count) + "\n";
    return text;
}

/* True when the folder holds a finished pack of the group with this identity. */
bool pack_complete(const std::string &path, const uint8_t identity[16]) {
    int error = 0;
    ZpkPack *pack = zpk_open(path.c_str(), &error);
    if (!pack)
        return false;
    uint8_t have[16];
    zpk_identity(pack, have);
    bool same = std::memcmp(have, identity, 16) == 0 && zpk_find(pack, ".manifest", 0) >= 0;
    zpk_close(pack);
    return same;
}

int write_group(const zgc::ArchiveGroup &archive, const DiscIdentity &id, int group, const std::string &pack_path,
                const ConvertOptions &options, ConvertReport &report, uint64_t &files_done, uint64_t &bytes_done,
                uint64_t total_files, uint64_t total_bytes) {
    std::string identity_text = manifest_text(id, group, 0);
    XXH128_canonical_t identity;
    XXH128_canonicalFromHash(&identity, XXH3_128bits(identity_text.data(), identity_text.size()));
    if (group == 0 && pack_complete(pack_path, identity.digest)) {
        report.common_kept = true;
        return Z_OK;
    }
    ZpkWriter *writer =
        zpk_writer_open_resumable(pack_path.c_str(), ZPK_KIND_MAIN, identity.digest, options.compression_level);
    if (!writer) {
        report.error = "cannot write " + pack_path;
        return Z_ERROR_IO;
    }
    uint32_t tag = static_cast<uint32_t>(group);
    std::vector<uint8_t> stored, expanded;
    int result = Z_OK;
    for (const zgc::ArchiveFile &f : archive.files()) {
        files_done++;
        bytes_done += f.stored_size;
        if (zpk_writer_has(writer, f.path.c_str(), tag)) {
            report.files_resumed++;
            continue;
        }
        if ((options.cancel && options.cancel->load()) ||
            (options.stop_after_files && report.files_written >= options.stop_after_files)) {
            /* Leave the part file and its journal for the next run. */
            report.error = "interrupted";
            return Z_ERROR_BUSY;
        }
        if (options.progress)
            options.progress({"convert", f.path.c_str(), files_done, total_files, bytes_done, total_bytes});

        /* Movies and sound streams are stored as they are: their coding leaves nothing to gain.
         * Everything else is offered to the compressor. */
        bool stream = ends_with(f.path, ".sfd") || ends_with(f.path, ".adx") || ends_with(f.path, ".afs");
        uint32_t flags = stream ? ZPK_ENTRY_RAW : 0;
        bool expand = false;
        if (f.packed) {
            /* The packed bit of a record says that the data may be packed. The data says whether it is. */
            stored.resize(f.stored_size);
            result = archive.read(f, 0, stored.data(), stored.size());
            expand = result == Z_OK && zgc::arx_is_packed(stored.data(), stored.size());
            if (expand && (!zgc::arx_expand(stored.data(), stored.size(), expanded) ||
                           expanded.size() != f.unpacked_size)) {
                report.error = "packed file does not expand to its directory size: " + f.path;
                result = Z_ERROR_CORRUPT;
            }
            if (result == Z_OK && expand) {
                result = zpk_writer_add(writer, f.path.c_str(), expanded.data(), expanded.size(), tag, flags);
                report.files_expanded++;
                report.bytes_out += expanded.size();
            } else if (result == Z_OK) {
                result = zpk_writer_add(writer, f.path.c_str(), stored.data(), stored.size(), tag, flags);
                report.bytes_out += stored.size();
            }
        } else {
            /* Large files go through in pieces. */
            result = zpk_writer_begin(writer, f.path.c_str(), tag, flags);
            stored.resize(std::min<size_t>(f.stored_size, 4u << 20));
            for (uint64_t at = 0; result == Z_OK && at < f.stored_size;) {
                size_t n = static_cast<size_t>(std::min<uint64_t>(stored.size(), f.stored_size - at));
                result = archive.read(f, at, stored.data(), n);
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
            return result; /* the journal keeps what was complete */
        }
        report.files_written++;
        report.bytes_in += f.stored_size;
    }
    /* The directory piece of the group, as the mark of the disc it came from: ".disc0" in the
     * common pack, ".disc1" and ".disc2" in the packs of the discs. The game looked for the
     * directory pieces to learn which disc it had, and the port's file layer looks for these. */
    std::string piece_name = std::string(".disc") + static_cast<char>('0' + group);
    if (!zpk_writer_has(writer, piece_name.c_str(), tag)) {
        std::vector<uint8_t> directory;
        result = archive.read_directory(directory);
        if (result == Z_OK)
            result = zpk_writer_add(writer, piece_name.c_str(), directory.data(), directory.size(), tag, 0);
        if (result != Z_OK) {
            report.error = "cannot convert " + piece_name;
            return result;
        }
    }
    std::string manifest = manifest_text(id, group, archive.files().size() + 1);
    if (!zpk_writer_has(writer, ".manifest", 0)) {
        result = zpk_writer_add(writer, ".manifest", manifest.data(), manifest.size(), 0, 0);
        if (result != Z_OK)
            return result;
    }
    result = zpk_writer_finish(writer);
    if (result != Z_OK)
        report.error = "cannot finish " + pack_path;
    return result;
}

} // namespace

std::string hash_text(const uint8_t hash[16]) {
    char text[33];
    for (int i = 0; i < 16; i++)
        std::snprintf(text + i * 2, 3, "%02x", hash[i]);
    return text;
}

int open_group(ZdDisc *disc, int group, zgc::ArchiveGroup &out) {
    return out.open(disc, group, zgc::ArchiveNames::Changes, "");
}

const char *pack_name(int group) {
    return group == 0 ? "main.zpk" : group == 1 ? "disc1.zpk" : "disc2.zpk";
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
    zgc::ArchiveGroup common, story;
    result = open_group(disc, 0, common);
    if (result != Z_OK)
        return result;
    out.story_group = 0;
    for (int group = 1; group <= 2 && out.story_group == 0; group++) {
        if (open_group(disc, group, story) == Z_OK)
            out.story_group = group;
    }
    if (out.story_group == 0)
        return Z_ERROR_FORMAT;
    common.directory_hash(out.directory_hash[0]);
    story.directory_hash(out.directory_hash[1]);
    out.file_count[0] = common.files().size();
    out.file_count[1] = story.files().size();
    out.known = false;
    out.difference.clear();
    for (const KnownDisc &known : kKnownDiscs) {
        if (out.boot_file != known.boot_file)
            continue;
        std::string difference;
        if (hash_text(out.boot_hash) != known.boot_hash)
            difference += "boot program hash " + hash_text(out.boot_hash) + " (expected " + known.boot_hash + ")\n";
        if (out.story_group != known.story_group)
            difference += "the disc holds archive group " + std::to_string(out.story_group) + "0 (expected " +
                          std::to_string(known.story_group) + "0)\n";
        for (int slot = 0; slot < 2; slot++) {
            if (hash_text(out.directory_hash[slot]) != known.directory_hash[slot])
                difference += std::string("archive directory of the ") + (slot == 0 ? "common" : "story") +
                              " group has hash " + hash_text(out.directory_hash[slot]) + " (expected " +
                              known.directory_hash[slot] + ")\n";
        }
        out.data_set = known.label;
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

int convert_disc(ZdDisc *disc, const ConvertOptions &options, ConvertReport &report) {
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
    zgc::ArchiveGroup common, story;
    if ((result = open_group(disc, 0, common)) != Z_OK || (result = open_group(disc, id.story_group, story)) != Z_OK)
        return result;
    uint64_t total_files = common.files().size() + story.files().size(), total_bytes = 0;
    for (const zgc::ArchiveFile &f : common.files())
        total_bytes += f.stored_size;
    for (const zgc::ArchiveFile &f : story.files())
        total_bytes += f.stored_size;
    report.common_pack_path = options.output_dir + "/" + pack_name(0);
    report.story_pack_path = options.output_dir + "/" + pack_name(id.story_group);
    uint64_t files_done = 0, bytes_done = 0;
    result = write_group(common, id, 0, report.common_pack_path, options, report, files_done, bytes_done, total_files,
                         total_bytes);
    if (result != Z_OK)
        return result;
    if (report.common_kept) {
        files_done = common.files().size();
        bytes_done = 0;
        for (const zgc::ArchiveFile &f : common.files())
            bytes_done += f.stored_size;
    }
    return write_group(story, id, id.story_group, report.story_pack_path, options, report, files_done, bytes_done,
                       total_files, total_bytes);
}

} // namespace x2
