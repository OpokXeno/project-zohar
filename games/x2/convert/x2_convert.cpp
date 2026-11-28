#include "x2_convert.h"

#include "engine/zgc_arx.h"
#include "engine/zgc_texture_twin.h"
#include "engine/zgc_twin_source.h"
#include "x2_effect_twin.h"
#include "x2_model_twin.h"
#include "x2_texture_windows.h"
#include "x2_txy.h"
#include "zohar/zfs.h"
#include "zohar/zgame.h"
#include "zohar/zlog.h"

#include <xxhash.h>

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <set>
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
        if ((options.stop_requested && options.stop_requested()) ||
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
            if (expand &&
                (!zgc::arx_expand(stored.data(), stored.size(), expanded) || expanded.size() != f.unpacked_size)) {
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

namespace {

/* The files that get a font twin. */
const char *const kFontPaths[] = {"font0.us", "font1.us"};
const char kTwinPathPrefix[] = "twin:";

bool has_suffix(const char *text, const char *suffix) {
    size_t length = std::strlen(text), tail = std::strlen(suffix);
    if (length < tail)
        return false;
    for (size_t i = 0; i < tail; i++)
        if (std::tolower(static_cast<unsigned char>(text[length - tail + i])) != suffix[i])
            return false;
    return true;
}

std::string lower_text(const std::string &text) {
    std::string lower;
    for (char ch : text)
        lower += static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return lower;
}

/* Adds the levels the mipmapped materials of a model ask of its textures (TxyLevelRequest) to
 * requests, once per base window. Returns the number of materials that ask other levels of a
 * window than a material before them, which keep the first's. */
uint64_t model_level_requests(const PxyFile &model, std::vector<TxyLevelRequest> &requests) {
    uint64_t conflicts = 0;
    for (const PxyMesh &mesh : model.meshes) {
        for (const PxyMaterial &m : mesh.materials) {
            if (!(m.flags & kPxyMaterialMipmaps) || !(m.flags & kPxyMaterialTextured) || m.tex0 == 0)
                continue;
            zgc::ModelTwinTexture texture;
            zgc::TextureWindow base;
            std::string why;
            if (!zgc::model_twin_texture(texture, m.tex0, m.tex1, m.clamp, kPxyTextureAreaBlock, why) ||
                !zgc::model_texture_window(texture, base))
                continue;
            TxyLevelRequest request;
            request.base = base;
            const uint32_t levels = std::min<uint32_t>((m.tex1 >> 2) & 7u, zgc::kTextureTwinMaxLevels);
            for (uint32_t level = 1; level <= levels; level++) {
                const uint64_t registers = level <= 3 ? m.miptbp1 : m.miptbp2;
                const uint32_t shift = ((level - 1) % 3) * 20;
                const uint32_t block = static_cast<uint32_t>((registers >> shift) & 0x3FFF);
                if (block < kPxyTextureAreaBlock)
                    break;
                zgc::TextureWindow w = base;
                w.base_block = block - kPxyTextureAreaBlock;
                w.buffer_width = static_cast<uint32_t>((registers >> (shift + 14)) & 0x3F);
                w.x = w.y = 0;
                zgc::texture_twin_level_size(base.width, base.height, level, w.width, w.height);
                request.levels.push_back(w);
            }
            if (request.levels.empty())
                continue;
            bool known = false;
            for (const TxyLevelRequest &before : requests) {
                if (!zgc::texture_window_equal(before.base, base))
                    continue;
                known = true;
                bool same = before.levels.size() == request.levels.size();
                for (size_t n = 0; same && n < request.levels.size(); n++)
                    same = zgc::texture_window_equal(before.levels[n], request.levels[n]);
                conflicts += same ? 0 : 1;
                break;
            }
            if (!known)
                requests.push_back(std::move(request));
        }
    }
    return conflicts;
}

std::string render_manifest_text(const uint8_t main_identity[16], uint64_t twin_count, uint64_t entry_count) {
    std::string text;
    text += "format = \"zohar render pack\"\n";
    text += "game = \"x2\"\n";
    text += "converter_version = " + std::to_string(kConverterVersion) + "\n";
    text += "container_version = " + std::to_string(ZPK_CONTAINER_VERSION) + "\n";
    text += "font_twin_version = " + std::to_string(zgc::kFontTwinVersion) + "\n";
    text += "texture_twin_version = " + std::to_string(zgc::kTextureTwinVersionLevels) + "\n";
    text += "model_twin_version = " + std::to_string(zgc::kModelTwinVersionLevels) + "\n";
    text += "main_pack_identity = \"" + hash_text(main_identity) + "\"\n";
    text += "twin_count = " + std::to_string(twin_count) + "\n";
    text += "entry_count = " + std::to_string(entry_count) + "\n";
    return text;
}

} // namespace

void render_pack_identity(const uint8_t main_identity[16], uint8_t out[16]) {
    /* The identity names what the pack was built from and by which formats, not what it holds. */
    std::string text = render_manifest_text(main_identity, 0, 0);
    XXH128_canonical_t identity;
    XXH128_canonicalFromHash(&identity, XXH3_128bits(text.data(), text.size()));
    std::memcpy(out, identity.digest, 16);
}

namespace {

/* Every kind of twin, in the order of the render pack: of every file, or of those a changed file
 * feeds (a texture file takes levels from the model file of its name, the common packages of the
 * effects take pairs from the scripts of every effect file). */
int build_twins(const zgc::TwinSource &source, const zgc::TwinScope &scope, ZpkWriter *writer,
                const ConvertOptions &options, RenderPackReport &report) {
    int result = Z_OK;
    std::vector<uint8_t> bytes, twin;
    std::vector<std::string> written;
    auto read = [&](uint64_t index, uint64_t size, const std::string &path) {
        bytes.resize(static_cast<size_t>(size));
        int r = source.read(index, bytes.data(), bytes.size());
        if (r != Z_OK)
            report.error = "cannot read " + path;
        return r;
    };
    auto stopped = [&]() {
        if (!options.stop_requested || !options.stop_requested())
            return false;
        report.error = "interrupted";
        result = Z_ERROR_BUSY;
        return true;
    };
    for (const char *path : kFontPaths) {
        if (result != Z_OK || stopped())
            break;
        int64_t index = source.find(path);
        std::string found;
        uint64_t size = 0;
        if (index < 0 || !source.info(static_cast<uint64_t>(index), found, size)) {
            report.sources_missing++;
            continue;
        }
        if (!scope.has(path))
            continue;
        if (size != kFontLayout.file_size()) {
            report.notes.push_back(std::string(path) + ": the size is not that of a font file");
            continue;
        }
        result = read(static_cast<uint64_t>(index), size, path);
        if (result != Z_OK)
            break;
        std::string why;
        if (!zgc::build_font_twin(kFontLayout, bytes.data(), bytes.size(), twin, why)) {
            report.notes.push_back(std::string(path) + ": " + why);
            continue;
        }
        uint8_t key[16];
        zgc::content_key(bytes.data(), bytes.size(), key);
        std::string name = hash_text(key);
        if (std::find(written.begin(), written.end(), name) == written.end()) {
            result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
            written.push_back(name);
            report.twins_written++;
        }
        if (result == Z_OK) {
            result = zpk_writer_add(writer, (std::string(kTwinPathPrefix) + path).c_str(), key, sizeof(key), 0, 0);
            report.paths_written++;
        }
        if (result != Z_OK)
            report.error = std::string("cannot write the twin of ") + path;
    }
    uint64_t entry_count = source.count();
    /* The progress: four passes, over the texture set files, the texture files, the effect files
     * and the models, each a quarter of the whole. */
    auto progress = [&](uint64_t pass, uint64_t done, uint64_t count, const char *path) {
        if (!options.progress || count == 0)
            return;
        uint64_t total = 4 * entry_count, at = pass * entry_count + done * entry_count / count;
        options.progress({"twins", path, at, total, at, total});
    };
    /* The texture set files: every one gets the default windows, the whole rectangle of each
     * upload as 32-bit pixels and the indexed readings its palette uploads allow. */
    for (uint64_t index = 0; index < entry_count && result == Z_OK; index++) {
        std::string path;
        uint64_t size = 0;
        if (!source.info(index, path, size) || !has_suffix(path.c_str(), ".xtx") || !scope.has(path))
            continue;
        if (stopped())
            break;
        progress(0, index, entry_count, path.c_str());
        result = read(index, size, path);
        if (result != Z_OK)
            break;
        std::string why;
        zgc::TextureSetSource set;
        std::vector<zgc::TextureWindow> windows;
        std::vector<uint32_t> flags;
        if (!set.load_xtx(bytes.data(), bytes.size(), why)) {
            report.notes.push_back(path + ": " + why);
            continue;
        }
        set.default_windows(windows, flags);
        /* And the windows that the drawing code reads from this file (x2_texture_windows.h). */
        texture_set_windows(path, windows);
        flags.resize(windows.size(), zgc::kTextureImageFromTable);
        if (!zgc::build_texture_twin(set, windows.data(), flags.data(), windows.size(), twin, why)) {
            report.notes.push_back(path + ": " + why);
            continue;
        }
        std::string name = hash_text(set.content_key());
        if (std::find(written.begin(), written.end(), name) == written.end()) {
            result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
            written.push_back(name);
            report.twins_written++;
            report.texture_sets++;
        }
        if (result == Z_OK) {
            result = zpk_writer_add(writer, (kTwinPathPrefix + path).c_str(), set.content_key(), 16, 0, 0);
            report.paths_written++;
        }
        if (result != Z_OK)
            report.error = "cannot write the twin of " + path;
    }
    /* The texture files whose twins are built: a texture file that changed, or whose model file
     * (the .pxy of its name) changed. */
    auto texture_file_of = [](const std::string &model_path) {
        std::string texture_path = lower_text(model_path);
        texture_path.replace(texture_path.size() - 4, 4, ".txy");
        return texture_path;
    };
    std::set<std::string> texture_files;
    for (uint64_t index = 0; index < entry_count && !scope.all(); index++) {
        std::string path;
        uint64_t size = 0;
        if (!source.info(index, path, size) || !scope.has(path))
            continue;
        if (has_suffix(path.c_str(), ".txy"))
            texture_files.insert(lower_text(path));
        else if (has_suffix(path.c_str(), ".pxy"))
            texture_files.insert(texture_file_of(path));
    }
    auto texture_file_affected = [&](const std::string &path) {
        return scope.all() || texture_files.count(lower_text(path)) != 0;
    };
    /* The levels the mipmapped materials of each model file ask of the texture file of its name. */
    std::map<std::string, std::vector<TxyLevelRequest>> level_requests;
    for (uint64_t index = 0; index < entry_count && result == Z_OK; index++) {
        std::string path;
        uint64_t size = 0;
        if (!source.info(index, path, size) || !has_suffix(path.c_str(), ".pxy"))
            continue;
        const std::string texture_path = texture_file_of(path);
        if (!texture_file_affected(texture_path))
            continue;
        bytes.resize(static_cast<size_t>(size));
        if (source.read(index, bytes.data(), bytes.size()) != Z_OK)
            continue;
        PxyFile model;
        if (!model.parse(bytes.data(), bytes.size()))
            continue;
        report.mipmap_conflicts += model_level_requests(model, level_requests[texture_path]);
    }
    /* The texture files of the models: one twin per set, with a window for every texture the
     * file's records name in it, and the levels of mipmapped textures. */
    for (uint64_t index = 0; index < entry_count && result == Z_OK; index++) {
        std::string path;
        uint64_t size = 0;
        if (!source.info(index, path, size) || !has_suffix(path.c_str(), ".txy") || !texture_file_affected(path))
            continue;
        if (stopped())
            break;
        progress(1, index, entry_count, path.c_str());
        result = read(index, size, path);
        if (result != Z_OK)
            break;
        TxyFile file;
        if (!file.parse(bytes.data(), bytes.size())) {
            report.notes.push_back(path + ": " + file.error());
            continue;
        }
        report.texture_files++;
        for (uint32_t set_index = 0; set_index < file.sets().size() && result == Z_OK; set_index++) {
            std::string why, set_path = path + "#" + std::to_string(set_index);
            TxySetSource set;
            std::vector<zgc::TextureWindow> windows;
            std::vector<std::vector<zgc::TextureWindow>> levels;
            if (!set.load(file, bytes.data(), bytes.size(), set_index, why)) {
                report.notes.push_back(set_path + ": " + why);
                continue;
            }
            auto requests = level_requests.find(lower_text(path));
            txy_windows(file, set, set_index, windows, &levels,
                        requests != level_requests.end() ? &requests->second : nullptr);
            if (!zgc::build_texture_twin_levels(set, windows.data(), nullptr, levels.data(), windows.size(), twin,
                                                why)) {
                report.notes.push_back(set_path + ": " + why);
                continue;
            }
            std::string name = hash_text(set.content_key());
            if (std::find(written.begin(), written.end(), name) == written.end()) {
                result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
                written.push_back(name);
                report.twins_written++;
                report.texture_file_sets++;
                report.texture_file_images += windows.size();
                for (const std::vector<zgc::TextureWindow> &image_levels : levels) {
                    report.texture_file_mipmapped += image_levels.empty() ? 0 : 1;
                    report.texture_file_levels += image_levels.size();
                }
            }
            if (result == Z_OK) {
                result = zpk_writer_add(writer, (kTwinPathPrefix + set_path).c_str(), set.content_key(), 16, 0, 0);
                report.paths_written++;
            }
            if (result != Z_OK)
                report.error = "cannot write the twin of " + set_path;
        }
    }
    /* The effect files (.esd, .esp): one twin each, with the pictures of the image and palette pairs
     * the game draws (x2_effect_twin.h), named for the run time by the lookup key of the file's
     * bytes. The pairs that a reference with the bit 0x100 names belong to the common package
     * (default.esp, or cfdef.esp), so the scripts of every file are read first. */
    {
        struct EffectFile {
            std::string path;
            uint64_t index = 0, size = 0;
            bool affected = false;
        };
        std::vector<EffectFile> effect_files;
        std::vector<x2::EffectPair> common_pairs;
        bool any_changed = false;
        auto is_common = [](const std::string &path) {
            const std::string lower = lower_text(path);
            return ends_with(lower, "\\esp\\default.esp") || ends_with(lower, "\\esp\\cfdef.esp");
        };
        for (uint64_t index = 0; index < entry_count; index++) {
            std::string path;
            uint64_t size = 0;
            if (!source.info(index, path, size) ||
                (!has_suffix(path.c_str(), ".esd") && !has_suffix(path.c_str(), ".esp")))
                continue;
            effect_files.push_back({path, index, size, scope.has(path)});
            any_changed = any_changed || scope.has(path);
        }
        for (EffectFile &f : effect_files)
            f.affected = f.affected || (any_changed && is_common(f.path));
        std::sort(effect_files.begin(), effect_files.end(),
                  [](const EffectFile &a, const EffectFile &b) { return a.path < b.path; });
        for (size_t n = 0; n < effect_files.size() && result == Z_OK && any_changed; n++) {
            if (stopped())
                break;
            result = read(effect_files[n].index, effect_files[n].size, effect_files[n].path);
            if (result != Z_OK)
                break;
            std::vector<x2::EffectPair> own, common;
            effect_script_pairs(bytes.data(), bytes.size(), own, common);
            common_pairs.insert(common_pairs.end(), common.begin(), common.end());
        }
        std::sort(common_pairs.begin(), common_pairs.end());
        common_pairs.erase(std::unique(common_pairs.begin(), common_pairs.end()), common_pairs.end());
        static const std::vector<x2::EffectPair> no_pairs;
        for (size_t n = 0; n < effect_files.size() && result == Z_OK; n++) {
            if (!effect_files[n].affected)
                continue;
            if (stopped())
                break;
            progress(2, n, effect_files.size(), effect_files[n].path.c_str());
            const std::string &path = effect_files[n].path;
            result = read(effect_files[n].index, effect_files[n].size, path);
            if (result != Z_OK)
                break;
            report.effect_files++;
            if (!is_effect_file(bytes.data(), bytes.size())) {
                report.notes.push_back(path + ": not an effect file");
                continue;
            }
            /* The common package is the list 0 of the mapper, which starts apart from the others. */
            const bool common_package = is_common(path);
            EffectTwinReport twin_report;
            std::string why;
            if (!build_effect_twin(bytes.data(), bytes.size(), common_package ? common_pairs : no_pairs,
                                   common_package ? kEffectCommonAreaBlock : kEffectListAreaBlock, twin, twin_report,
                                   why)) {
                report.notes.push_back(path + ": " + why);
                continue;
            }
            report.effect_images += twin_report.images;
            report.effect_palettes += twin_report.palettes;
            report.effect_images_from_scripts += twin_report.images_from_scripts;
            report.effect_images_from_names += twin_report.images_from_names;
            report.effect_images_guessed += twin_report.images_guessed;
            report.effect_pairs_refused += twin_report.pairs_refused;
            report.effect_unreachable += twin_report.unreachable;
            for (const std::string &failure : twin_report.failed) {
                report.effect_images_failed++;
                report.notes.push_back(path + ": image " + failure);
            }
            if (twin.empty())
                continue;
            uint8_t key[16];
            zgc::content_key(bytes.data(), bytes.size(), key);
            std::string name = hash_text(key);
            if (std::find(written.begin(), written.end(), name) == written.end()) {
                result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
                written.push_back(name);
                report.twins_written++;
                report.effect_twins++;
                report.effect_pictures += twin_report.pictures;
                report.effect_bytes += twin.size();
            }
            /* By path, for the study tools, and by lookup key, for the run time. */
            std::string lookup = kTwinPathPrefix + effect_lookup_name(effect_lookup_key(bytes.data(), bytes.size()));
            if (result == Z_OK) {
                result = zpk_writer_add(writer, (kTwinPathPrefix + path).c_str(), key, sizeof(key), 0, 0);
                report.paths_written++;
            }
            if (result == Z_OK && std::find(written.begin(), written.end(), lookup) == written.end()) {
                result = zpk_writer_add(writer, lookup.c_str(), key, sizeof(key), 0, 0);
                written.push_back(lookup);
                report.paths_written++;
            }
            if (result != Z_OK)
                report.error = "cannot write the twin of " + path;
        }
    }
    /* The models: every model file, the second model a file can hold, and the models inside
     * the container files (.bin, and the effect files .esd and .esp), which the game reaches by
     * address and not by path. A twin is
     * named by the content key of the model's bytes. */
    for (uint64_t index = 0; index < entry_count && result == Z_OK; index++) {
        std::string path;
        uint64_t size = 0;
        if (!source.info(index, path, size) || !scope.has(path))
            continue;
        bool model_file = has_suffix(path.c_str(), ".pxy");
        /* Containers: the .bin files, and the effect files, whose chunks hold models and texture files. */
        bool container =
            has_suffix(path.c_str(), ".bin") || has_suffix(path.c_str(), ".esd") || has_suffix(path.c_str(), ".esp");
        if (!model_file && !container)
            continue;
        if (stopped())
            break;
        progress(3, index, entry_count, path.c_str());
        result = read(index, size, path);
        if (result != Z_OK)
            break;
        /* The places a model can start at: the start of a model file, or any multiple of 16
         * bytes of a container. A second model follows where its first model says. */
        uint32_t ordinal = 0;
        for (size_t offset = 0; offset + 16 <= bytes.size() && result == Z_OK;) {
            size_t length = 0;
            const uint8_t *at = bytes.data() + offset;
            if (!is_pxy(at, bytes.size() - offset, length)) {
                if (model_file)
                    break;
                /* A texture file inside a container gets its twins like a file of its own. */
                TxyFile textures;
                if (is_txy(at, bytes.size() - offset, length) && textures.parse(at, length)) {
                    for (uint32_t set_index = 0; set_index < textures.sets().size() && result == Z_OK; set_index++) {
                        std::string why;
                        TxySetSource set;
                        std::vector<zgc::TextureWindow> windows;
                        std::vector<std::vector<zgc::TextureWindow>> levels;
                        if (!set.load(textures, at, length, set_index, why))
                            continue;
                        txy_windows(textures, set, set_index, windows, &levels);
                        if (!zgc::build_texture_twin_levels(set, windows.data(), nullptr, levels.data(), windows.size(),
                                                            twin, why))
                            continue;
                        std::string name = hash_text(set.content_key());
                        if (std::find(written.begin(), written.end(), name) != written.end())
                            continue;
                        result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
                        written.push_back(name);
                        report.twins_written++;
                        report.texture_file_sets++;
                        report.texture_file_images += windows.size();
                        for (const std::vector<zgc::TextureWindow> &image_levels : levels) {
                            report.texture_file_mipmapped += image_levels.empty() ? 0 : 1;
                            report.texture_file_levels += image_levels.size();
                        }
                    }
                    report.embedded_texture_files++;
                    offset += (length + 15) & ~static_cast<size_t>(15);
                    continue;
                }
                offset += 16;
                continue;
            }
            PxyFile model;
            zgc::ModelTwin model_twin;
            std::string why, model_path = ordinal ? path + "#" + std::to_string(ordinal) : path;
            if (container)
                model_path = path + "@" + std::to_string(offset);
            if (!model.parse(at, bytes.size() - offset) || !build_model_twin(model, at, model_twin, why) ||
                !zgc::write_model_twin(model_twin, twin, why)) {
                report.notes.push_back(model_path + ": " + (why.empty() ? model.error() : why));
                if (model_file)
                    break;
                offset += 16;
                continue;
            }
            std::string name = hash_text(model_twin.content_key);
            if (std::find(written.begin(), written.end(), name) == written.end()) {
                result = zpk_writer_add(writer, name.c_str(), twin.data(), twin.size(), 0, 0);
                written.push_back(name);
                report.twins_written++;
                report.models++;
                report.model_bytes += twin.size();
            }
            if (result == Z_OK && model_file) {
                result =
                    zpk_writer_add(writer, (kTwinPathPrefix + model_path).c_str(), model_twin.content_key, 16, 0, 0);
                report.paths_written++;
            }
            if (result != Z_OK)
                report.error = "cannot write the twin of " + model_path;
            if (container)
                report.embedded_models++;
            ordinal++;
            if (model.second_model_offset) {
                offset += model.second_model_offset;
            } else if (model_file) {
                break;
            } else {
                offset += (static_cast<size_t>(model.file_size) + 15) & ~static_cast<size_t>(15);
            }
        }
    }
    return result;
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

    int result = build_twins(zgc::PackTwinSource(main_pack), zgc::TwinScope(), writer, options, report);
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
        report.error = "cannot write the manifest of " + report.pack_path;
        return result;
    }
    result = zpk_writer_finish(writer);
    if (result != Z_OK)
        report.error = "cannot finish " + report.pack_path;
    return result;
}

int build_mod_twins(ZfsSystem *files, const std::string &main_pack_path, const std::vector<std::string> &changed,
                    ZpkWriter *writer, const ConvertOptions &options, RenderPackReport &report) {
    int open_error = 0;
    ZpkPack *main_pack = zpk_open(main_pack_path.c_str(), &open_error);
    if (!main_pack) {
        report.error = "cannot open " + main_pack_path;
        return open_error ? open_error : Z_ERROR_IO;
    }
    const std::set<std::string> changed_set(changed.begin(), changed.end());
    zgc::TwinScope scope;
    scope.changed = &changed_set;
    int result = build_twins(zgc::ViewTwinSource(files, main_pack, changed_set), scope, writer, options, report);
    zpk_close(main_pack);
    return result;
}

/* ---- The game's converter for the program (zgame.h) ---- */

namespace {

void copy_text(char *out, size_t size, const std::string &text) {
    std::snprintf(out, size, "%s", text.c_str());
}

void job_options(ZGameConvertJob *job, ConvertOptions &options, const char *stage) {
    options.output_dir = job->folder;
    options.allow_unknown_disc = job->allow_unknown_disc;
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
    for (const KnownDisc &known : kKnownDiscs) {
        if (std::strcmp(info.boot_file, known.boot_file) == 0) {
            out->disc = known.story_group - 1;
            copy_text(out->data_set, sizeof(out->data_set), known.label);
        }
    }
    if (out->disc < 0)
        return Z_OK;
    DiscIdentity id;
    result = identify(disc, id);
    if (result != Z_OK) {
        copy_text(out->difference, sizeof(out->difference), "the archive files of the disc cannot be read\n");
        return Z_OK;
    }
    out->known = id.known;
    copy_text(out->difference, sizeof(out->difference), id.difference);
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

} // namespace

} // namespace x2

extern "C" const ZGameConverter x2_game_converter = {
    x2::game_identify,
    x2::game_convert_disc,
    x2::game_build_render_pack,
    x2::game_render_pack_current,
};
