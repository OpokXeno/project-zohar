#include "x3_convert.h"

#include "engine/zgc_font_twin.h"
#include "engine/zgc_texture_twin.h"
#include "engine/zgc_twin_source.h"
#include "x2_txy.h"
#include "x3_font_twin.h"
#include "x3_xc.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zlog.h"

#include <xxhash.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <set>
#include <vector>

namespace x3 {

namespace {

/* The releases of the game, two discs each, both with the program of the first disc's code.
 * Sources:
 *   SLUS-21389, SLUS-21417  the North American discs, whose program the module's code follows.
 *                           The two boot programs are the same file.
 *   SLPS-25640, SLPS-25641  the Japanese release, from the public disc and serial databases.
 *   SCAJ-20179, SCAJ-20180  the Asian release of the Japanese program, from the same databases.
 * The game had no European release. */
const zgc::Release kReleases[] = {
    {"SLUS_213.89", "SLUS-21389", "SLUS-21389", "North America", 0},
    {"SLUS_214.17", "SLUS-21417", "SLUS-21389", "North America", 1},
    {"SLPS_256.40", "SLPS-25640", "SLPS-25640", "Japan", 0},
    {"SLPS_256.41", "SLPS-25641", "SLPS-25640", "Japan", 1},
    {"SCAJ_201.79", "SCAJ-20179", "SCAJ-20179", "Asia", 0},
    {"SCAJ_201.80", "SCAJ-20180", "SCAJ-20179", "Asia", 1},
};

/* The catalog of known variants (Variant in x3_convert.h). */
const Variant kVariants[] = {
    {"SLUS-21389",
     "SLUS_213.89",
     "ef0908dd554e43f29c895ea49b15d22a",
     1,
     {"510139d830c904627ccfb4959d8be5b5", "6ea3443f23b3828f7bf9deb18ce76c37"},
     {9867, 3649}},
    {"SLUS-21417",
     "SLUS_214.17",
     "ef0908dd554e43f29c895ea49b15d22a",
     2,
     {"510139d830c904627ccfb4959d8be5b5", "efce968939f9e4ac30189412ed335af1"},
     {9867, 1709}},
};

/* The files of the common group that the module's code reads on its way to the title screen,
 * which it cannot start without: the font, the system texts, the sound bank list, the credits and
 * the title. Checked for the program the code follows; another program reads files of its own. */
const char *const kNeededFiles[] = {
    "mnu\\us\\font1.bin",    "mnu\\us\\menutext.txd", "mnu\\us\\devchk.txd", "snd\\dat\\Master.dap",
    "mnu\\credit.bin",       "mnu\\us\\titleobj.xtx", "mnu\\us\\title1.png",  "mov\\titlebg1.sfd",
};

bool same_path(const std::string &a, const char *b) {
    if (a.size() != std::strlen(b))
        return false;
    for (size_t i = 0; i < a.size(); i++)
        if (std::tolower(static_cast<unsigned char>(a[i])) != std::tolower(static_cast<unsigned char>(b[i])))
            return false;
    return true;
}

const zgc::Release *find_release(const char *boot_file) {
    return zgc::find_release(kReleases, sizeof(kReleases) / sizeof(kReleases[0]), boot_file);
}

/* The program a pack of the folder was converted from, from its manifest. */
std::string pack_program(const std::string &manifest) {
    std::string program = zgc::manifest_value(manifest, "program");
    if (program.empty()) {
        const zgc::Release *release = find_release(zgc::manifest_value(manifest, "boot_file").c_str());
        program = release ? release->program : "";
    }
    return program;
}

bool has_suffix(const std::string &text, const char *suffix) {
    size_t n = std::strlen(suffix);
    if (text.size() < n)
        return false;
    for (size_t i = 0; i < n; i++)
        if (std::tolower(static_cast<unsigned char>(text[text.size() - n + i])) != suffix[i])
            return false;
    return true;
}

std::string manifest_text(const DiscIdentity &id, int group, uint64_t entry_count) {
    int slot = group == 0 ? 0 : 1;
    std::string text;
    text += "format = \"zohar main pack\"\n";
    text += "game = \"x3\"\n";
    text += "group = " + std::to_string(group) + "\n";
    text += "converter_version = " + std::to_string(kConverterVersion) + "\n";
    text += "container_version = " + std::to_string(ZPK_CONTAINER_VERSION) + "\n";
    /* The common group is the same on both discs, so its pack names the program, not the disc it
     * came from. */
    text += "program = \"" + std::string(id.release ? id.release->program : "") + "\"\n";
    if (group != 0) {
        text += "data_set = \"" + (id.variant.empty() ? std::string("unknown") : id.variant) + "\"\n";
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
    std::vector<uint8_t> stored;
    int result = Z_OK;
    for (const zgc::ArchiveFile &f : archive.files()) {
        files_done++;
        bytes_done += f.stored_size;
        if (zpk_writer_has(writer, f.path.c_str(), tag)) {
            report.files_resumed++;
            continue;
        }
        if ((options.stop_requested && options.stop_requested()) ||
            (options.stop_after_files && report.files_written >= options.stop_after_files)) {
            /* Leave the part file and its journal for the next run. */
            zpk_writer_suspend(writer);
            report.error = "interrupted";
            return Z_ERROR_BUSY;
        }
        if (options.progress)
            options.progress({"convert", f.path.c_str(), files_done, total_files, bytes_done, total_bytes});
        /* The packed bit of the earlier games' archives: no record of the game's discs has it, and
         * the game has no decoder for whole packed files, so the bytes are kept as they are. */
        if (f.packed)
            report.notes.push_back(f.path + ": the directory record has the packed bit, kept as stored");
        /* Movies, sound streams, the event packs (already packed) and the pictures are stored as
         * they are: their coding leaves nothing to gain. Everything else is offered to the
         * compressor. */
        bool stream = has_suffix(f.path, ".sfd") || has_suffix(f.path, ".adx") || has_suffix(f.path, ".xep") ||
                      has_suffix(f.path, ".jpg") || has_suffix(f.path, ".png");
        uint32_t flags = stream ? ZPK_ENTRY_RAW : 0;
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
        if (result != Z_OK) {
            report.error = "cannot convert " + f.path;
            return result; /* the journal keeps what was complete */
        }
        report.bytes_out += f.stored_size;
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

const char kProgram[] = "SLUS-21389";

int identify(ZdDisc *disc, DiscIdentity &out) {
    return identify(disc, out, kVariants, sizeof(kVariants) / sizeof(kVariants[0]));
}

int identify(ZdDisc *disc, DiscIdentity &out, const Variant *catalog, size_t count) {
    out = DiscIdentity{};
    ZdDiscInfo info;
    zd_info(disc, &info);
    out.boot_file = info.boot_file;
    if (out.boot_file.empty())
        return Z_ERROR_FORMAT;
    int result = zd_hash_file(disc, info.boot_file, out.boot_hash);
    if (result != Z_OK)
        return result;
    out.release = find_release(info.boot_file);
    out.supported = out.release && std::strcmp(out.release->program, kProgram) == 0;
    if (!out.release)
        out.missing += "the boot program " + out.boot_file + " is not one of the game's releases\n";
    /* The structure: the common group and one story group open and parse, the story group is that
     * of the disc the boot program names, and the files the code needs are in the common group. */
    zgc::ArchiveGroup common, story;
    result = open_group(disc, 0, common);
    if (result != Z_OK)
        out.missing += "archive group 00 cannot be read (" +
                       (result == Z_ERROR_NOT_FOUND ? std::string("not on the disc")
                                                    : "damaged, error " + std::to_string(result)) +
                       ")\n";
    for (int group = 1; group <= 2 && out.story_group == 0; group++) {
        if (open_group(disc, group, story) == Z_OK)
            out.story_group = group;
    }
    if (out.story_group == 0)
        out.missing += "neither story group (archive group 10 or 20) can be read\n";
    else if (out.release && out.story_group != out.release->disc + 1)
        out.missing += "the boot program is that of disc " + std::to_string(out.release->disc + 1) +
                       ", but the disc holds the story of disc " + std::to_string(out.story_group) +
                       " (archive group " + std::to_string(out.story_group) + "0)\n";
    if (result == Z_OK) {
        common.directory_hash(out.directory_hash[0]);
        out.file_count[0] = common.files().size();
        if (out.supported) {
            for (const char *needed : kNeededFiles) {
                bool found = false;
                for (const zgc::ArchiveFile &f : common.files())
                    if ((found = same_path(f.path, needed)))
                        break;
                if (!found)
                    out.missing += std::string("the file ") + needed + " is missing\n";
            }
        }
    }
    if (out.story_group != 0) {
        story.directory_hash(out.directory_hash[1]);
        out.file_count[1] = story.files().size();
    }
    out.complete = out.missing.empty();
    /* The catalog names the data; data it does not name stay convertible. */
    for (size_t i = 0; i < count; i++) {
        const Variant &known = catalog[i];
        if (out.boot_file != known.boot_file)
            continue;
        std::string difference;
        if (hash_text(out.boot_hash) != known.boot_hash)
            difference += "boot program hash " + hash_text(out.boot_hash) + " (" + known.boot_hash + ")\n";
        if (out.story_group != known.story_group)
            difference += "the disc holds archive group " + std::to_string(out.story_group) + "0 (" +
                          std::to_string(known.story_group) + "0)\n";
        for (int slot = 0; slot < 2; slot++) {
            if (hash_text(out.directory_hash[slot]) != known.directory_hash[slot])
                difference += std::string("archive directory of the ") + (slot == 0 ? "common" : "story") +
                              " group has hash " + hash_text(out.directory_hash[slot]) + " (" +
                              known.directory_hash[slot] + ")\n";
        }
        if (difference.empty()) {
            out.variant = known.name;
            out.difference.clear();
            return Z_OK;
        }
        out.difference += "against " + std::string(known.name) + ":\n" + difference;
    }
    if (out.difference.empty())
        out.difference = "the catalog holds no variant of " + out.boot_file + "\n";
    return Z_OK;
}

int convert_disc(ZdDisc *disc, const ConvertOptions &options, ConvertReport &report) {
    DiscIdentity id;
    int result = identify(disc, id);
    if (result != Z_OK) {
        report.error = "the disc could not be identified";
        return result;
    }
    if (!id.complete && !options.skip_checks) {
        report.error = "the disc is not complete:\n" + id.missing;
        return Z_ERROR_UNSUPPORTED;
    }
    zgc::ArchiveGroup common, story;
    if (id.story_group == 0)
        return Z_ERROR_FORMAT;
    if ((result = open_group(disc, 0, common)) != Z_OK || (result = open_group(disc, id.story_group, story)) != Z_OK)
        return result;
    /* The folder holds the data of one program. The packs of the discs of another program cannot be
     * played with the common pack of this one, which replaces theirs, so they are removed. */
    const std::string program = id.release ? id.release->program : "";
    for (int group = 1; group <= 2; group++) {
        const std::string path = options.output_dir + "/" + pack_name(group);
        const std::string manifest = zgc::pack_manifest(path);
        if (!manifest.empty() && pack_program(manifest) != program) {
            std::remove(path.c_str());
            zlog_write(zlog_channel("convert"), ZLOG_INFO, "removed %s, converted from the program %s", path.c_str(),
                       pack_program(manifest).c_str());
        }
    }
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

namespace {

/* The files that get a font twin. */
const char *const kFontPaths[] = {"mnu\\us\\font0.bin", "mnu\\us\\font1.bin"};
const char kTwinPathPrefix[] = "twin:";

std::string render_manifest_text(const uint8_t main_identity[16], uint64_t twin_count, uint64_t entry_count) {
    std::string text;
    text += "format = \"zohar render pack\"\n";
    text += "game = \"x3\"\n";
    text += "converter_version = " + std::to_string(kConverterVersion) + "\n";
    text += "container_version = " + std::to_string(ZPK_CONTAINER_VERSION) + "\n";
    text += "font_twin_version = " + std::to_string(zgc::kFontTwinVersion) + "\n";
    text += "texture_twin_version = " + std::to_string(zgc::kTextureTwinVersionLevels) + "\n";
    text += "main_pack_identity = \"" + hash_text(main_identity) + "\"\n";
    text += "twin_count = " + std::to_string(twin_count) + "\n";
    text += "entry_count = " + std::to_string(entry_count) + "\n";
    return text;
}

/* The render pack's writer and what it has written. */
struct TwinWriter {
    ZpkWriter *writer;
    RenderPackReport &report;
    std::set<std::string> written;
    int result = Z_OK;

    /* A twin under its key, once. True when it was new. */
    bool twin(const uint8_t key[16], const std::vector<uint8_t> &bytes) {
        const std::string name = hash_text(key);
        if (result != Z_OK || !written.insert(name).second)
            return false;
        result = zpk_writer_add(writer, name.c_str(), bytes.data(), bytes.size(), 0, 0);
        if (result != Z_OK)
            report.error = "cannot write the twin " + name;
        report.twins_written++;
        return true;
    }
    void path(const std::string &game_path, const uint8_t key[16]) {
        const std::string name = kTwinPathPrefix + game_path;
        if (result != Z_OK || !written.insert(name).second)
            return;
        result = zpk_writer_add(writer, name.c_str(), key, 16, 0, 0);
        if (result != Z_OK)
            report.error = "cannot write " + name;
        report.paths_written++;
    }
};

/* The twins of every set of a texture set at data. label names it in the path entries, or is
 * empty for a texture set that gets none. */
void texture_set_twins(TwinWriter &out, const uint8_t *data, size_t size, const std::string &label,
                       const std::string &where) {
    RenderPackReport &report = out.report;
    x2::TxyFile file;
    if (!file.parse(data, size)) {
        report.notes.push_back(where + ": " + file.error());
        report.failed++;
        return;
    }
    std::vector<uint8_t> twin;
    for (uint32_t set_index = 0; set_index < file.sets().size() && out.result == Z_OK; set_index++) {
        std::string why, set_name = where + "#" + std::to_string(set_index);
        x2::TxySetSource set;
        std::vector<zgc::TextureWindow> windows;
        std::vector<std::vector<zgc::TextureWindow>> levels;
        if (!set.load(file, data, size, set_index, why)) {
            report.notes.push_back(set_name + ": " + why);
            report.failed++;
            continue;
        }
        /* The levels of mipmapped textures from the records alone: the models' own requests
         * (MIPTBP) come with the model twins. */
        x2::txy_windows(file, set, set_index, windows, &levels);
        if (!zgc::build_texture_twin_levels(set, windows.data(), nullptr, levels.data(), windows.size(), twin, why)) {
            report.notes.push_back(set_name + ": " + why);
            report.failed++;
            continue;
        }
        report.texture_sets_read++;
        if (out.twin(set.content_key(), twin)) {
            report.texture_sets++;
            report.texture_images += windows.size();
            for (const std::vector<zgc::TextureWindow> &image_levels : levels) {
                report.texture_mipmapped += image_levels.empty() ? 0 : 1;
                report.texture_levels += image_levels.size();
            }
        }
        if (!label.empty())
            out.path(label + "#" + std::to_string(set_index), set.content_key());
    }
}

/* The txy section of a container at data, unpacked first when it is packed. */
bool container_texture_sets(TwinWriter &out, const uint8_t *data, size_t size, const std::string &label,
                            const std::string &where) {
    std::vector<uint8_t> payload;
    std::string why;
    XcHeader header;
    if (!xc_unpack(data, size, payload, why, &header)) {
        out.report.notes.push_back(where + ": " + why);
        out.report.failed++;
        return false;
    }
    std::vector<XcSection> sections;
    if (!xc_sections(header, payload.data(), payload.size(), sections, why)) {
        out.report.notes.push_back(where + ": " + why);
        out.report.failed++;
        return false;
    }
    bool found = false;
    for (const XcSection &s : sections) {
        if (s.name != "txy" || s.size == 0)
            continue;
        found = true;
        texture_set_twins(out, payload.data() + s.offset, s.size, label.empty() ? label : label + "|txy",
                          where + "|txy");
    }
    return found;
}

} // namespace

void render_pack_identity(const uint8_t main_identity[16], uint8_t out[16]) {
    /* The identity names what the pack was built from and by which formats, not what it holds. */
    std::string text = render_manifest_text(main_identity, 0, 0);
    XXH128_canonical_t identity;
    XXH128_canonicalFromHash(&identity, XXH3_128bits(text.data(), text.size()));
    std::memcpy(out, identity.digest, 16);
}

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
    uint8_t identity[16];
    render_pack_identity(main_identity, identity);
    report.pack_path = options.output_dir + "/render.zpk";
    ZpkWriter *writer =
        zpk_writer_create(report.pack_path.c_str(), ZPK_KIND_RENDER, identity, options.compression_level);
    if (!writer) {
        zpk_close(main_pack);
        report.error = "cannot write " + report.pack_path;
        return Z_ERROR_IO;
    }
    const zgc::PackTwinSource source(main_pack);
    TwinWriter out{writer, report, {}};
    std::vector<uint8_t> bytes, twin;
    auto read = [&](uint64_t index, uint64_t size, const std::string &path) {
        bytes.resize(static_cast<size_t>(size));
        int r = source.read(index, bytes.data(), bytes.size());
        if (r != Z_OK) {
            report.error = "cannot read " + path;
            out.result = r;
        }
        return r == Z_OK;
    };
    auto stopped = [&]() {
        if (!options.stop_requested || !options.stop_requested())
            return false;
        report.error = "interrupted";
        out.result = Z_ERROR_BUSY;
        return true;
    };
    /* The fonts. */
    for (const char *path : kFontPaths) {
        int64_t index = source.find(path);
        std::string found;
        uint64_t size = 0;
        if (index < 0 || !source.info(static_cast<uint64_t>(index), found, size)) {
            report.sources_missing++;
            continue;
        }
        if (!read(static_cast<uint64_t>(index), size, path))
            break;
        std::string why;
        if (!build_font_twin(bytes.data(), bytes.size(), twin, why)) {
            report.notes.push_back(std::string(path) + ": " + why);
            report.failed++;
            continue;
        }
        uint8_t key[16];
        zgc::content_key(bytes.data(), bytes.size(), key);
        if (out.twin(key, twin))
            report.fonts++;
        out.path(path, key);
    }
    /* Every file in turn: the picture sheets, the texture sets and the containers. */
    const uint64_t entry_count = source.count();
    for (uint64_t index = 0; index < entry_count && out.result == Z_OK; index++) {
        std::string path;
        uint64_t size = 0;
        if (!source.info(index, path, size))
            continue;
        const bool sheet = has_suffix(path, ".xtx"), textures = has_suffix(path, ".txy");
        const bool container = has_suffix(path, ".chr") || has_suffix(path, ".wpn") || has_suffix(path, ".map") ||
                               has_suffix(path, ".bin");
        const bool pack = has_suffix(path, ".chp");
        if (!sheet && !textures && !container && !pack)
            continue;
        if (stopped())
            break;
        if (options.progress)
            options.progress({"twins", path.c_str(), index, entry_count, index, entry_count});
        if (!read(index, size, path))
            break;
        if (sheet) {
            /* Every picture sheet gets the default windows: the whole rectangle of each upload as
             * 32-bit pixels and the indexed readings its palette uploads allow. */
            report.sheet_files++;
            std::string why;
            zgc::TextureSetSource set;
            std::vector<zgc::TextureWindow> windows;
            std::vector<uint32_t> flags;
            if (!set.load_xtx(bytes.data(), bytes.size(), why)) {
                report.notes.push_back(path + ": " + why);
                report.failed++;
                continue;
            }
            set.default_windows(windows, flags);
            if (!zgc::build_texture_twin(set, windows.data(), flags.data(), windows.size(), twin, why)) {
                report.notes.push_back(path + ": " + why);
                report.failed++;
                continue;
            }
            if (out.twin(set.content_key(), twin))
                report.sheet_twins++;
            out.path(path, set.content_key());
        } else if (textures) {
            report.texture_files++;
            texture_set_twins(out, bytes.data(), bytes.size(), path, path);
        } else if (container) {
            /* The .bin files that are no container (the fonts, tables) have no texture set. */
            if (!is_xc(bytes.data(), bytes.size()))
                continue;
            if (container_texture_sets(out, bytes.data(), bytes.size(), path, path))
                report.texture_containers++;
        } else {
            /* A file of containers one after the other: each found at a multiple of 16 bytes. */
            for (size_t at = 0; at + kXcNamedHeaderSize <= bytes.size() && out.result == Z_OK;) {
                const size_t length = xc_length(bytes.data() + at, bytes.size() - at);
                if (length == 0) {
                    at += 16;
                    continue;
                }
                if (container_texture_sets(out, bytes.data() + at, length, std::string(),
                                           path + "@" + std::to_string(at)))
                    report.texture_embedded++;
                at += (length + 15) & ~static_cast<size_t>(15);
            }
        }
    }
    zpk_close(main_pack);
    int result = out.result;
    if (result != Z_OK) {
        zpk_writer_abort(writer);
        return result;
    }
    std::string manifest =
        render_manifest_text(main_identity, report.twins_written, report.twins_written + report.paths_written);
    result = zpk_writer_add(writer, ".manifest", manifest.data(), manifest.size(), 0, 0);
    if (result != Z_OK) {
        zpk_writer_abort(writer);
        report.error = "cannot write the manifest of " + report.pack_path;
        return result;
    }
    result = zpk_writer_finish(writer);
    if (result != Z_OK)
        report.error = "cannot finish " + report.pack_path;
    return result;
}

/* ---- The game's converter for the program (zgame.h) ---- */

namespace {

void copy_text(char *out, size_t size, const std::string &text) {
    std::snprintf(out, size, "%s", text.c_str());
}

void job_options(ZGameConvertJob *job, ConvertOptions &options, const char *stage) {
    options.output_dir = job->folder;
    options.skip_checks = job->skip_checks;
    if (job->stop_requested)
        options.stop_requested = [job]() { return job->stop_requested(job->user); };
    if (job->progress) {
        options.progress = [job, stage](const ConvertProgress &p) {
            ZGameConvertProgress out = {
                stage, p.current ? p.current : "", p.files_done, p.files_total, p.bytes_done, p.bytes_total};
            job->progress(job->user, &out);
        };
    }
}

int game_identify(ZdDisc *disc, ZGameDiscIdentity *out) {
    *out = ZGameDiscIdentity{};
    out->disc = -1;
    ZdDiscInfo info;
    int result = zd_info(disc, &info);
    if (result != Z_OK)
        return result;
    /* The boot program's name tells the two discs apart, and from the discs of other games: both
     * discs hold the same program under the names of their product codes. */
    const zgc::Release *release = find_release(info.boot_file);
    if (!release)
        return Z_OK;
    out->disc = release->disc;
    copy_text(out->release, sizeof(out->release), release->code);
    copy_text(out->program, sizeof(out->program), release->program);
    out->supported = std::strcmp(release->program, kProgram) == 0;
    DiscIdentity id;
    result = identify(disc, id);
    if (result != Z_OK) {
        copy_text(out->notes, sizeof(out->notes), "the boot program of the disc cannot be read\n");
        return Z_OK;
    }
    out->complete = id.complete;
    copy_text(out->variant, sizeof(out->variant), id.variant);
    copy_text(out->notes, sizeof(out->notes), id.complete ? (id.variant.empty() ? id.difference : "") : id.missing);
    return Z_OK;
}

int game_convert_disc(ZdDisc *disc, ZGameConvertJob *job) {
    ZGameDiscIdentity identity;
    int result = game_identify(disc, &identity);
    if (result == Z_OK && identity.disc < 0) {
        copy_text(job->error, sizeof(job->error), "not a disc of this game");
        return Z_ERROR_NOT_FOUND;
    }
    ConvertOptions options;
    job_options(job, options, "convert");
    ConvertReport report;
    result = convert_disc(disc, options, report);
    for (const std::string &note : report.notes)
        zlog_write(zlog_channel("convert"), ZLOG_WARN, "%s", note.c_str());
    job->files_written = report.files_written;
    job->files_resumed = report.files_resumed;
    job->pack_count = 0;
    if (result != Z_OK) {
        copy_text(job->error, sizeof(job->error), report.error);
        return result;
    }
    if (!report.common_kept)
        copy_text(job->packs[job->pack_count++], sizeof(job->packs[0]), report.common_pack_path);
    copy_text(job->packs[job->pack_count++], sizeof(job->packs[0]), report.story_pack_path);
    return result;
}

int game_build_render_pack(ZGameConvertJob *job) {
    ConvertOptions options;
    job_options(job, options, "render");
    RenderPackReport report;
    /* The twins come from the common pack alone: the packs of the discs hold no file that has one. */
    int result = build_render_pack(std::string(job->folder) + "/" + pack_name(0), options, report);
    for (const std::string &note : report.notes)
        zlog_write(zlog_channel("convert"), ZLOG_DEBUG, "no twin: %s", note.c_str());
    job->pack_count = 0;
    if (result == Z_OK)
        copy_text(job->packs[job->pack_count++], sizeof(job->packs[0]), report.pack_path);
    else
        copy_text(job->error, sizeof(job->error), report.error);
    return result;
}

bool game_render_pack_current(const char *folder) {
    int error = 0;
    ZpkPack *main_pack = zpk_open((std::string(folder) + "/" + pack_name(0)).c_str(), &error);
    if (!main_pack)
        return false;
    uint8_t main_identity[16], expected[16], have[16];
    zpk_identity(main_pack, main_identity);
    zpk_close(main_pack);
    render_pack_identity(main_identity, expected);
    ZpkPack *render_pack = zpk_open((std::string(folder) + "/render.zpk").c_str(), &error);
    if (!render_pack)
        return false;
    zpk_identity(render_pack, have);
    bool current = zpk_kind(render_pack) == ZPK_KIND_RENDER && std::memcmp(have, expected, 16) == 0;
    zpk_close(render_pack);
    return current;
}

int game_data_identity(const char *folder, ZGameDataIdentity *out) {
    *out = ZGameDataIdentity{};
    const std::string common = zgc::pack_manifest(std::string(folder) + "/" + pack_name(0));
    if (common.empty())
        return Z_ERROR_NOT_FOUND;
    std::string program = zgc::manifest_value(common, "program"), variants;
    for (int group = 1; group <= 2; group++) {
        const std::string manifest = zgc::pack_manifest(std::string(folder) + "/" + pack_name(group));
        if (manifest.empty())
            continue;
        if (program.empty())
            program = pack_program(manifest);
        std::string variant = zgc::manifest_value(manifest, "data_set");
        if (!variant.empty() && variant != "unknown")
            variants += (variants.empty() ? "" : ", ") + variant;
    }
    copy_text(out->program, sizeof(out->program), program);
    copy_text(out->variant, sizeof(out->variant), variants);
    out->supported = program == kProgram;
    return Z_OK;
}

} // namespace

} // namespace x3

extern "C" const ZGameConverter x3_game_converter = {
    x3::game_identify,      x3::game_convert_disc, x3::game_build_render_pack, x3::game_render_pack_current,
    x3::game_data_identity,
};
