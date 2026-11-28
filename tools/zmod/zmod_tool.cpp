/* zmod: extract the game's files with their editable forms, make, check, compare and pack mods, and
 * build translation mods from a recipe. See zmod_tool.h and docs/guide/modding.md.
 *
 * Inside the tool every file is a key, as the packs and the mounted mods hold it: a game path with
 * '\' between its parts, a member "<container>#<n>", a form "<path>.edit\<name>" (the pictures of a
 * twin as NN.png with an index.txt, and the forms the game's export_forms hook writes), a twin path
 * entry "twin:<path>". On disk, below an extracted tree or a mod folder, each key has its place in
 * the layout of zmod.h: one folder per kind (textures, models, sounds, text, movies, files) with
 * the game path inside it. */
#include "zmod_tool.h"

#include "engine/zgc_font_twin.h"
#include "engine/zgc_texture_twin.h"
#include "zohar/zcfg.h"
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zohar/zp.h"
#include "zohar/zr.h"

#include <xxhash.h>

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <map>
#include <set>
#include <string>
#include <system_error>
#include <vector>

namespace {

namespace fs = std::filesystem;

const char kStateName[] = ".zmod-extract"; /* what an extraction has written, for the next run */
const char kManifestName[] = "mod.toml";

/* ---- Text and bytes ---- */

std::string lower_text(std::string text) {
    for (char &c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return text;
}

bool ends_with(const std::string &text, const std::string &suffix) {
    return text.size() >= suffix.size() && text.compare(text.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::string hex_text(const uint8_t *bytes, size_t size) {
    static const char kDigits[] = "0123456789abcdef";
    std::string text;
    for (size_t i = 0; i < size; i++) {
        text += kDigits[bytes[i] >> 4];
        text += kDigits[bytes[i] & 15];
    }
    return text;
}

bool is_hex_key(const std::string &text) {
    return text.size() == 32 && text.find_first_not_of("0123456789abcdef") == std::string::npos;
}

void hash128(const void *data, size_t size, uint8_t out[16]) {
    zfs_content_key(data, size, out);
}

std::string size_text(uint64_t bytes) {
    char text[64];
    if (bytes >= (uint64_t(1) << 30))
        std::snprintf(text, sizeof(text), "%.2f GiB", static_cast<double>(bytes) / (1 << 30));
    else if (bytes >= (uint64_t(1) << 20))
        std::snprintf(text, sizeof(text), "%.1f MiB", static_cast<double>(bytes) / (1 << 20));
    else
        std::snprintf(text, sizeof(text), "%llu bytes", static_cast<unsigned long long>(bytes));
    return text;
}

/* A text written as the text tables write theirs: printable ASCII as it is, every other byte, the
 * quote and the backslash as an escape. */
std::string escaped(const std::string &text) {
    std::string out;
    for (unsigned char c : text) {
        if (c == '\n')
            out += "\\n";
        else if (c == '\t')
            out += "\\t";
        else if (c == '"' || c == '\\') {
            out += '\\';
            out += static_cast<char>(c);
        } else if (c < 0x20 || c >= 0x7f) {
            char buffer[8];
            std::snprintf(buffer, sizeof(buffer), "\\%03o", c);
            out += buffer;
        } else {
            out += static_cast<char>(c);
        }
    }
    return out;
}

/* The reverse of escaped, with the C escapes of the text tables (\n \t \r \\ \" \' \? \xhh \ooo).
 * Surrounding double quotes are taken off. False for a malformed escape. */
bool unescaped(const std::string &in, std::string &out) {
    std::string text = in;
    if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
        text = text.substr(1, text.size() - 2);
    out.clear();
    for (size_t i = 0; i < text.size(); i++) {
        char c = text[i];
        if (c != '\\') {
            out += c;
            continue;
        }
        if (++i >= text.size())
            return false;
        c = text[i];
        switch (c) {
        case 'n': out += '\n'; break;
        case 't': out += '\t'; break;
        case 'r': out += '\r'; break;
        case '\\':
        case '"':
        case '\'':
        case '?': out += c; break;
        case 'x': {
            int value = 0, digits = 0;
            while (i + 1 < text.size() && std::isxdigit(static_cast<unsigned char>(text[i + 1])) && digits < 2) {
                char d = text[++i];
                value = value * 16 + (d <= '9' ? d - '0' : (d | 0x20) - 'a' + 10);
                digits++;
            }
            if (!digits)
                return false;
            out += static_cast<char>(value);
            break;
        }
        default:
            if (c >= '0' && c <= '7') {
                int value = c - '0';
                for (int k = 0; k < 2 && i + 1 < text.size() && text[i + 1] >= '0' && text[i + 1] <= '7'; k++)
                    value = value * 8 + (text[++i] - '0');
                out += static_cast<char>(value & 0xFF);
                break;
            }
            return false;
        }
    }
    return true;
}

/* A game path from a path the user typed: '/' as '\', no leading or doubled separators. */
std::string game_path(const std::string &typed) {
    std::string path;
    for (char c : typed) {
        if (c == '/')
            c = '\\';
        if (c == '\\' && (path.empty() || path.back() == '\\'))
            continue;
        path += c;
    }
    while (!path.empty() && path.back() == '\\')
        path.pop_back();
    return path;
}

/* The place of a key in the layout of a mod folder ("textures/data/x.xtx/03.png"); kind is the kind
 * of an index.txt (zmod_path_of_key). */
std::string place_of(const std::string &key, int kind = 0) {
    char place[2048];
    zmod_path_of_key(key.c_str(), kind, place, sizeof(place));
    return place;
}

int kind_of(const std::string &key, int kind = 0) {
    char place[2048];
    return zmod_path_of_key(key.c_str(), kind, place, sizeof(place));
}

/* The file below a tree of a key. */
fs::path disk_path(const fs::path &root, const std::string &key, int kind = 0) {
    return root / fs::path(place_of(key, kind));
}

/* The key of a file below a tree by its path below it, empty when it is no file of the layout. */
std::string key_of(const fs::path &relative, int *kind = nullptr) {
    char key[2048];
    const int found = zmod_key_of_path(relative.generic_string().c_str(), key, sizeof(key));
    if (kind)
        *kind = found;
    return found == ZMOD_KIND_NONE ? std::string() : std::string(key);
}

bool read_disk(const fs::path &path, std::vector<uint8_t> &data) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        return false;
    data.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    return !in.bad();
}

bool write_disk(const fs::path &path, const void *data, size_t size) {
    std::error_code ec;
    fs::create_directories(path.parent_path(), ec);
    const fs::path part = path.string() + ".part";
    {
        std::ofstream out(part, std::ios::binary);
        out.write(static_cast<const char *>(data), static_cast<std::streamsize>(size));
        if (!out)
            return false;
    }
    fs::rename(part, path, ec);
    return !ec;
}

/* The XXH3-128 hash of a file on disk, as the packs store their entries' hashes. */
bool hash_disk(const fs::path &path, uint8_t out[16]) {
    std::FILE *f = std::fopen(path.string().c_str(), "rb");
    if (!f)
        return false;
    XXH3_state_t *state = XXH3_createState();
    XXH3_128bits_reset(state);
    std::vector<uint8_t> buffer(1 << 20);
    size_t n;
    while ((n = std::fread(buffer.data(), 1, buffer.size(), f)) > 0)
        XXH3_128bits_update(state, buffer.data(), n);
    const bool ok = !std::ferror(f);
    std::fclose(f);
    XXH128_canonical_t canonical;
    XXH128_canonicalFromHash(&canonical, XXH3_128bits_digest(state));
    XXH3_freeState(state);
    std::memcpy(out, canonical.digest, 16);
    return ok;
}

/* Whether the file on disk holds bytes of this size and hash. */
bool disk_has(const fs::path &path, uint64_t size, const uint8_t hash[16]) {
    std::error_code ec;
    if (!fs::is_regular_file(path, ec) || fs::file_size(path, ec) != size)
        return false;
    uint8_t got[16];
    return hash_disk(path, got) && std::memcmp(got, hash, 16) == 0;
}

/* ---- Patterns ----
 *
 * A pattern is a game path with '/' or '\' between its parts, '*' for any characters inside one
 * part, '**' for any characters across parts and '?' for one character, compared without case. A
 * path is chosen when the pattern matches it or one of the folders it lies in. */

bool glob(const char *p, const char *t) {
    for (; *p; p++, t++) {
        if (*p == '*') {
            const bool across = p[1] == '*';
            const char *rest = p + (across ? 2 : 1);
            for (const char *at = t;; at++) {
                if (glob(rest, at))
                    return true;
                if (!*at || (!across && *at == '\\'))
                    return false;
            }
        }
        if (!*t ||
            (*p != '?' && std::tolower(static_cast<unsigned char>(*p)) != std::tolower(static_cast<unsigned char>(*t))))
            return false;
        if (*p == '?' && *t == '\\')
            return false;
    }
    return *t == 0;
}

bool chosen(const std::vector<std::string> &patterns, const std::string &path) {
    if (patterns.empty())
        return true;
    for (const std::string &pattern : patterns) {
        if (glob(pattern.c_str(), path.c_str()))
            return true;
        for (size_t at = path.find('\\'); at != std::string::npos; at = path.find('\\', at + 1))
            if (glob(pattern.c_str(), path.substr(0, at).c_str()))
                return true;
    }
    return false;
}

/* ---- The command line ---- */

struct Options {
    std::vector<std::string> words; /* the command and its operands */
    std::string game, data_dir, pack, mods_folder;
    std::vector<std::string> mods; /* --mod */
    std::string id, name, version, author, description;
    std::string zpk;
    bool raw = false, with_mods = false, clean = false, quiet = false, verify = false;
};

/* ---- A game and its files ---- */

struct Context {
    const ZGameModule *game = nullptr;
    const ZGameModding *modding = nullptr;
    Options options;
    std::string main_pack; /* the game's main pack: the packs of the discs and render.zpk beside it */
};

std::string folder_of(const std::string &file) {
    return fs::path(file).parent_path().string();
}

std::string user_folder(int which, const std::string &id, const char *below) {
    char folder[1024];
    if (zp_path(which, folder, sizeof(folder)) != Z_OK)
        return std::string();
    return std::string(folder) + id + below;
}

std::string mods_folder(const Context &c) {
    if (!c.options.mods_folder.empty())
        return c.options.mods_folder;
    return user_folder(ZP_PATH_MODS, c.game->id, "/");
}

/* The game's packs: the main pack, the pack of each disc that has one and the render pack. */
std::vector<std::string> game_packs(const Context &c, bool with_render) {
    std::vector<std::string> packs = {c.main_pack};
    const fs::path folder = folder_of(c.main_pack);
    for (int d = 0; d < c.game->disc_count; d++)
        if (c.game->discs[d].pack)
            packs.push_back((folder / c.game->discs[d].pack).string());
    if (with_render)
        packs.push_back((folder / "render.zpk").string());
    return packs;
}

/* The setting files.mods.<id> of the user's settings file: the ids of the active mods. */
std::string active_setting(const Context &c) {
    char folder[1024];
    if (zp_path(ZP_PATH_CONFIG, folder, sizeof(folder)) != Z_OK)
        return std::string();
    ZcfgRegistry *settings = zcfg_registry_create();
    const std::string key = std::string("files.mods.") + c.game->id;
    ZcfgMeta meta = {nullptr, ZCFG_APPLY_RESTART};
    ZcfgOption *option = zcfg_register_string(settings, key.c_str(), "", &meta);
    zcfg_load(settings, (std::string(folder) + "settings.toml").c_str());
    std::string value = option ? zcfg_get_string(option) : "";
    zcfg_registry_destroy(settings);
    return value;
}

void print_problem(void *user, const char *text) {
    (void)user;
    std::fprintf(stderr, "zmod: %s\n", text);
}

/* The active mods, as a session mounts them: those of the setting found in the mods folder, then
 * those of --mod. The caller destroys the list. */
ZmodList *active_mods(const Context &c, bool quiet) {
    ZmodList *found = zmod_list_create();
    zmod_discover(found, mods_folder(c).c_str(), c.game->id);
    ZmodList *active = zmod_list_create();
    zmod_activate(found, active_setting(c).c_str(), active, quiet ? nullptr : print_problem, nullptr);
    zmod_list_destroy(found);
    for (const std::string &path : c.options.mods)
        zmod_list_add(active, path.c_str(), c.game->id);
    return active;
}

/* The game's files as a session reads them: the packs, every disc visible, and with mods the active
 * mods and their generated layer above them. */
struct View {
    ZfsSystem *files = nullptr;
    ZmodList *mods = nullptr;
    std::string layer;              /* the generated layer mounted, empty for none */
    std::vector<std::string> paths; /* the game's files: the main and disc packs' paths, and the mods' new files */
    std::map<std::string, uint64_t> sizes;
    /* The twins that have path entries, by the game path they belong to: "kosmos.xtx", "x.a#2", "x.lex#set". */
    std::map<std::string, std::vector<std::string>> twins;
    std::set<std::string> twin_names;
    std::vector<std::string> notes;
    View() = default;
    View(const View &) = delete;
    View &operator=(const View &) = delete;
    ~View() {
        if (files)
            zfs_destroy(files);
        if (mods)
            zmod_list_destroy(mods);
    }
};

/* The game path a twin's path entry belongs to: the name without "#set", "#<n>" and "@<n>" at its end. */
std::string twin_owner(std::string name) {
    for (;;) {
        if (ends_with(name, "#set")) {
            name.resize(name.size() - 4);
            continue;
        }
        const size_t mark = name.find_last_of("#@");
        if (mark != std::string::npos && mark + 1 < name.size() &&
            name.find_first_not_of("0123456789", mark + 1) == std::string::npos) {
            name.resize(mark);
            continue;
        }
        return name;
    }
}

void add_twin_names(View &view, const ZpkPack *pack) {
    for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
        ZpkEntryInfo entry;
        if (zpk_entry_info(pack, i, &entry) != Z_OK || std::strncmp(entry.key, "twin:", 5) != 0 || entry.size != 16)
            continue;
        const std::string name = entry.key + 5;
        /* Entries found by a key computed from the bytes, not by a path. */
        if (name.rfind("effect:", 0) == 0 || name.rfind("bxx:", 0) == 0)
            continue;
        if (view.twin_names.insert(name).second)
            view.twins[twin_owner(name)].push_back(name);
    }
}

void layer_progress(void *user, const ZGameConvertProgress *p) {
    (void)user;
    std::fprintf(stderr, "\rzmod: the mods' layer: %s %llu/%llu   ", p->stage,
                 static_cast<unsigned long long>(p->files_done), static_cast<unsigned long long>(p->files_total));
}

bool open_view(const Context &c, bool with_mods, View &view) {
    view.files = zfs_create(1);
    std::map<std::string, std::string> seen; /* path -> content hash */
    const std::vector<std::string> packs = game_packs(c, true);
    for (size_t k = 0; k < packs.size(); k++) {
        ZpkPack *pack = nullptr;
        const int result = zfs_mount_pack(view.files, packs[k].c_str(), 0, &pack);
        if (result != Z_OK) {
            if (k == 0) {
                std::fprintf(stderr, "zmod: cannot open the main pack %s (%d); give --pack or --data-dir\n",
                             packs[k].c_str(), result);
                return false;
            }
            continue;
        }
        const bool render = k + 1 == packs.size();
        if (render) {
            add_twin_names(view, pack);
            continue;
        }
        for (uint64_t i = 0, n = zpk_entry_count(pack); i < n; i++) {
            ZpkEntryInfo entry;
            /* ".manifest" describes the pack, it is no file of the game. */
            if (zpk_entry_info(pack, i, &entry) != Z_OK || std::strcmp(entry.key, ".manifest") == 0)
                continue;
            const std::string hash = hex_text(entry.content_hash, 16);
            auto known = seen.find(entry.key);
            if (known == seen.end()) {
                seen[entry.key] = hash;
                view.paths.push_back(entry.key);
                view.sizes[entry.key] = entry.size;
            } else if (known->second != hash) {
                view.notes.push_back(std::string(entry.key) + ": " + fs::path(packs[k]).filename().string() +
                                     " holds another file of this path than the pack before it, whose file is "
                                     "taken");
            }
        }
    }
    zfs_set_disc(view.files, ZFS_DISC_ALL);
    if (with_mods) {
        view.mods = active_mods(c, c.options.quiet);
        const int mounted = zmod_mount(view.files, view.mods, zlog_channel("zmod"));
        for (int i = 0; i < zmod_list_count(view.mods); i++) {
            const ZmodInfo *mod = zmod_list_at(view.mods, i);
            if (!mod->valid)
                continue;
            zmod_files(
                mod,
                [](void *user, const char *path, const char *, uint64_t size) {
                    View &v = *static_cast<View *>(user);
                    const std::string p = path;
                    if (p.empty() || p.find(ZMOD_FORMS_SUFFIX "\\") != std::string::npos || p.rfind("twin:", 0) == 0 ||
                        p.rfind(ZMOD_TEXT_PREFIX, 0) == 0 || is_hex_key(p) || v.sizes.count(p))
                        return;
                    v.paths.push_back(p);
                    v.sizes[p] = size;
                },
                &view);
        }
        if (mounted > 0) {
            const std::string cache = user_folder(ZP_PATH_USER_DATA, c.game->id, "/modcache/");
            ZmodLayerJob job = {};
            job.game = c.game;
            job.mods = view.mods;
            job.main_pack = c.main_pack.c_str();
            job.cache_folder = cache.c_str();
            job.progress = c.options.quiet ? nullptr : layer_progress;
            const int result = zmod_layer_prepare(&job);
            if (!c.options.quiet && job.built)
                std::fprintf(stderr, "\n");
            if (result != Z_OK) {
                std::fprintf(stderr, "zmod: the mods' layer cannot be built: %s\n", job.error);
                return false;
            }
            if (job.needed) {
                ZpkPack *layer = nullptr;
                if (zfs_mount_pack(view.files, job.path, ZMOD_LAYER_PRIORITY, &layer) == Z_OK) {
                    view.layer = job.path;
                    add_twin_names(view, layer);
                }
            }
        }
        std::sort(view.paths.begin(), view.paths.end());
    }
    return true;
}

bool view_has(const View &view, const std::string &path) {
    ZfsFile *f = zfs_open(view.files, path.c_str());
    zfs_close(f);
    return f != nullptr;
}

bool view_read(const View &view, const std::string &path, std::vector<uint8_t> &data) {
    ZfsFile *f = zfs_open(view.files, path.c_str());
    if (!f)
        return false;
    data.resize(static_cast<size_t>(zfs_size(f)));
    const bool ok = data.empty() || zfs_read(f, 0, data.data(), static_cast<int64_t>(data.size())) == Z_OK;
    zfs_close(f);
    return ok;
}

/* The content hash of a file of the view: the one its pack stores, or the hash of its bytes. */
bool view_hash(const View &view, const std::string &path, uint8_t hash[16]) {
    if (zfs_content_hash(view.files, path.c_str(), hash))
        return true;
    std::vector<uint8_t> data;
    if (!view_read(view, path, data))
        return false;
    hash128(data.data(), data.size(), hash);
    return true;
}

/* ---- Containers ---- */

/* A member path "<container>#<n>" of a container of the game: the container and n. */
bool member_of(const Context &c, const std::string &path, std::string &container, int &member) {
    const size_t mark = path.rfind('#');
    if (!c.modding || !c.modding->is_container || mark == std::string::npos || mark + 1 >= path.size() ||
        path.size() - mark > 10 || path.find_first_not_of("0123456789", mark + 1) != std::string::npos)
        return false;
    container = path.substr(0, mark);
    if (!c.modding->is_container(container.c_str()))
        return false;
    member = std::atoi(path.c_str() + mark + 1);
    return true;
}

bool split_members(const Context &c, const std::string &path, const std::vector<uint8_t> &data,
                   std::vector<std::vector<uint8_t>> &members, std::string &error) {
    members.clear();
    char why[512] = "";
    const int count = c.modding->split(
        path.c_str(), data.data(), data.size(),
        [](void *user, int index, const void *bytes, size_t size) {
            auto &list = *static_cast<std::vector<std::vector<uint8_t>> *>(user);
            if (index < 0)
                return;
            if (static_cast<size_t>(index) >= list.size())
                list.resize(static_cast<size_t>(index) + 1);
            const uint8_t *p = static_cast<const uint8_t *>(bytes);
            list[static_cast<size_t>(index)].assign(p, p + size);
        },
        &members, why, sizeof(why));
    if (count < 0) {
        error = why;
        return false;
    }
    return true;
}

/* ---- The pictures of a twin ---- */

struct Picture {
    std::string name; /* NN.png */
    int width = 0, height = 0;
    std::vector<uint8_t> rgba; /* alpha on the original's scale */
    std::string line;          /* its line of index.txt */
};

/* The key of the twin of a game path, a member or a set: the one its path entry "twin:<name>" holds,
 * or else the content key of its bytes (bytes, or the hash the pack stores for a file), by which the
 * games find the twins of files whose path their code does not know (the members of Episode I's
 * scene archives, Episode II's texture files). */
bool twin_key(const View &view, const std::string &name, const std::vector<uint8_t> *bytes, uint8_t key[16]) {
    std::vector<uint8_t> entry;
    if (view_read(view, "twin:" + name, entry) && entry.size() == 16) {
        std::memcpy(key, entry.data(), 16);
        return true;
    }
    if (bytes)
        hash128(bytes->data(), bytes->size(), key);
    else if (!zfs_content_hash(view.files, name.c_str(), key))
        return false;
    const void *data = nullptr;
    size_t size = 0;
    if (zfs_twin_open(view.files, key, &data, &size) != Z_OK)
        return false;
    zfs_twin_release(view.files, data);
    return true;
}

/* The bytes of the twin of a key. */
bool twin_bytes(const View &view, const uint8_t key_bytes[16], std::vector<uint8_t> &twin) {
    std::vector<uint8_t> key(key_bytes, key_bytes + 16);
    const void *data = nullptr;
    size_t size = 0;
    if (zfs_twin_open(view.files, key.data(), &data, &size) != Z_OK)
        return false;
    const uint8_t *p = static_cast<const uint8_t *>(data);
    twin.assign(p, p + size);
    zfs_twin_release(view.files, data);
    return true;
}

uint32_t get_u32(const uint8_t *p) {
    return static_cast<uint32_t>(p[0]) | static_cast<uint32_t>(p[1]) << 8 | static_cast<uint32_t>(p[2]) << 16 |
           static_cast<uint32_t>(p[3]) << 24;
}

/* The pictures of a twin as the games make images of them: the images of a texture set twin, the
 * sheets of a font twin (the coverage as the grey, the original's opaque alpha where it is not 0).
 * False for a twin of another kind (a model), which has no pictures. */
bool twin_pictures(const std::vector<uint8_t> &twin, std::vector<Picture> &pictures) {
    pictures.clear();
    if (twin.size() < 8)
        return false;
    std::string error;
    char name[ZR_TWIN_IMAGE_NAME_CHARS];
    if (get_u32(twin.data()) == zgc::kTextureTwinMagic) {
        zgc::TextureTwinView view;
        if (!zgc::parse_texture_twin(twin.data(), twin.size(), view, error))
            return false;
        for (size_t i = 0; i < view.images.size(); i++) {
            const zgc::TextureTwinImage &image = view.images[i];
            Picture p;
            zr_twin_image_name(static_cast<int>(i), name);
            p.name = name;
            p.width = static_cast<int>(image.width);
            p.height = static_cast<int>(image.height);
            p.rgba.assign(image.rgba, image.rgba + static_cast<size_t>(image.width) * image.height * 4);
            char line[192];
            std::snprintf(line, sizeof(line), "%s %u x %u base 0x%X width %u format 0x%02X x %u y %u palette 0x%X",
                          name, image.width, image.height, image.window.base_block, image.window.buffer_width,
                          image.window.pixel_format, image.window.x, image.window.y, image.window.palette_block);
            p.line = line;
            pictures.push_back(std::move(p));
        }
        return true;
    }
    if (get_u32(twin.data()) == zgc::kFontTwinMagic) {
        zgc::FontTwinView view;
        if (!zgc::parse_font_twin(twin.data(), twin.size(), view, error))
            return false;
        /* The opaque alpha of the font's palettes, on the original's scale (port/x1_font.c, x2_font.c). */
        const uint8_t kOpaque = 0x80;
        for (uint32_t s = 0; s < view.sheet_count; s++) {
            Picture p;
            zr_twin_image_name(static_cast<int>(s), name);
            p.name = name;
            p.width = static_cast<int>(view.sheet_width);
            p.height = static_cast<int>(view.sheet_height);
            const uint8_t *coverage = view.sheet(s);
            const size_t count = static_cast<size_t>(view.sheet_width) * view.sheet_height;
            p.rgba.resize(count * 4);
            for (size_t i = 0; i < count; i++) {
                const uint8_t level = coverage[i];
                p.rgba[i * 4 + 0] = level;
                p.rgba[i * 4 + 1] = level;
                p.rgba[i * 4 + 2] = level;
                p.rgba[i * 4 + 3] = level ? kOpaque : 0;
            }
            p.line =
                std::string(name) + " " + std::to_string(p.width) + " x " + std::to_string(p.height) + " font sheet";
            pictures.push_back(std::move(p));
        }
        return true;
    }
    return false;
}

/* Whether a PNG shows the picture: the same size and the same pixels once its alpha is on the
 * original's scale, as the program would load it. */
bool png_shows(const std::vector<uint8_t> &png, const Picture &picture) {
    int w = 0, h = 0;
    uint8_t *rgba = nullptr;
    if (png.empty() || zr_image_read_png(png.data(), png.size(), &w, &h, nullptr, nullptr, &rgba) != Z_OK)
        return false;
    bool same = w == picture.width && h == picture.height;
    const bool keeps = zr_image_png_keeps_alpha(picture.rgba.data(), picture.width, picture.height);
    for (size_t i = 0; same && i < picture.rgba.size(); i++) {
        const bool alpha = i % 4 == 3;
        const uint8_t got = alpha ? zr_image_alpha_from_png(rgba[i], keeps) : rgba[i];
        const uint8_t want = alpha ? picture.rgba[i] : picture.rgba[i];
        same = got == want;
    }
    zr_image_free_png(rgba);
    return same;
}

/* The editable forms a game's hook writes for a path. */
bool export_forms(const Context &c, const View &view, const std::string &path, const std::vector<uint8_t> &data,
                  std::map<std::string, std::vector<uint8_t>> &forms, std::string &error) {
    forms.clear();
    if (!c.modding || !c.modding->export_forms)
        return true;
    char why[512] = "";
    const int result = c.modding->export_forms(
        view.files, path.c_str(), data.data(), data.size(),
        [](void *user, const char *name, const void *bytes, size_t size) {
            auto &out = *static_cast<std::map<std::string, std::vector<uint8_t>> *>(user);
            const uint8_t *p = static_cast<const uint8_t *>(bytes);
            out[name].assign(p, p + size);
        },
        &forms, why, sizeof(why));
    if (result < 0) {
        error = why;
        return false;
    }
    return true;
}

/* ---- extract ---- */

/* What an extraction wrote that the files themselves do not show: the containers split and the
 * forms written, each with the hash of what they were made from. */
struct ExtractState {
    fs::path file;
    std::map<std::string, std::string> done; /* "members <path>", "forms <name>", "export <path>" -> hash */
    /* --verify: every picture already there is read back by the program's rule and compared with the
     * twin's picture, instead of being trusted from this record. */
    bool verify = false;
    void load() {
        std::ifstream in(file);
        std::string line;
        while (std::getline(in, line)) {
            const size_t tab = line.rfind('\t');
            if (tab != std::string::npos)
                done[line.substr(0, tab)] = line.substr(tab + 1);
        }
    }
    bool has(const std::string &what, const std::string &hash) const {
        auto at = done.find(what);
        return at != done.end() && at->second == hash;
    }
    void add(const std::string &what, const std::string &hash) {
        done[what] = hash;
        std::ofstream out(file, std::ios::app);
        out << what << '\t' << hash << '\n';
    }
};

struct ExtractCounts {
    uint64_t bytes = 0;                                                 /* written */
    uint64_t written[ZMOD_KIND_COUNT] = {}, kept[ZMOD_KIND_COUNT] = {}; /* files by kind */
    uint64_t picture_folders_kept = 0;                                  /* folders of pictures kept whole */
    uint64_t pictures_verified = 0, pictures_wrong = 0;                 /* --verify */
    std::vector<std::string> notes;
};

struct Progress {
    std::chrono::steady_clock::time_point start = std::chrono::steady_clock::now(), shown;
    bool quiet = false;
    void show(size_t done, size_t total, uint64_t bytes, const std::string &path, bool last = false) {
        const auto now = std::chrono::steady_clock::now();
        if (quiet || (!last && now - shown < std::chrono::milliseconds(500)))
            return;
        shown = now;
        std::string where = path.size() > 50 ? "..." + path.substr(path.size() - 47) : path;
        std::fprintf(stderr, "\rzmod: %zu/%zu files, %s, %s%-50s", done, total, size_text(bytes).c_str(),
                     where.empty() ? "" : "", where.c_str());
        if (last)
            std::fprintf(stderr, "\n");
    }
    double seconds() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); }
};

/* Copies a file of the view to disk in pieces, unless the disk holds it already. */
bool extract_file(const View &view, const std::string &path, const fs::path &target, int kind, ExtractCounts &counts) {
    uint8_t hash[16];
    const bool hashed = zfs_content_hash(view.files, path.c_str(), hash);
    ZfsFile *f = zfs_open(view.files, path.c_str());
    if (!f)
        return false;
    const int64_t size = zfs_size(f);
    if (hashed && disk_has(target, static_cast<uint64_t>(size), hash)) {
        zfs_close(f);
        counts.kept[kind]++;
        return true;
    }
    std::error_code ec;
    fs::create_directories(target.parent_path(), ec);
    const fs::path part = target.string() + ".part";
    std::ofstream out(part, std::ios::binary);
    std::vector<uint8_t> buffer(4 << 20);
    bool ok = static_cast<bool>(out);
    for (int64_t at = 0; ok && at < size;) {
        const int64_t n = std::min<int64_t>(static_cast<int64_t>(buffer.size()), size - at);
        ok = zfs_read(f, at, buffer.data(), n) == Z_OK;
        if (ok)
            out.write(reinterpret_cast<const char *>(buffer.data()), n);
        ok = ok && static_cast<bool>(out);
        at += n;
    }
    zfs_close(f);
    out.close();
    if (ok) {
        fs::rename(part, target, ec);
        ok = !ec;
    }
    if (!ok) {
        fs::remove(part, ec);
        return false;
    }
    counts.written[kind]++;
    counts.bytes += static_cast<uint64_t>(size);
    return true;
}

/* Writes the pictures of the twin of a twin path entry into its folder of textures/. A picture that a
 * mounted mod replaces is written as the mod has it. */
bool extract_pictures(const View &view, const std::string &name, const std::vector<uint8_t> *bytes,
                      const fs::path &root, ExtractState &state, ExtractCounts &counts) {
    std::vector<uint8_t> key(16);
    if (!twin_key(view, name, bytes, key.data()))
        return true;
    const std::string what = "forms " + name;
    const fs::path folder = disk_path(root, name + ZMOD_FORMS_SUFFIX "\\00.png", ZMOD_KIND_TEXTURES).parent_path();
    std::error_code ec;
    if (!state.verify && state.has(what, hex_text(key.data(), 16)) && fs::is_directory(folder, ec)) {
        counts.picture_folders_kept++;
        return true;
    }
    std::vector<uint8_t> twin;
    std::vector<Picture> pictures;
    if (!twin_bytes(view, key.data(), twin)) {
        counts.notes.push_back(name + ": its twin is not in the render pack");
        return true;
    }
    if (!twin_pictures(twin, pictures) || pictures.empty())
        return true;
    fs::create_directories(folder, ec);
    std::string index;
    for (const Picture &p : pictures) {
        const fs::path file = folder / p.name;
        std::vector<uint8_t> replaced;
        const std::string replacement = name + ZMOD_FORMS_SUFFIX "\\" + p.name;
        bool ok;
        if (state.verify && !view.mods && fs::is_regular_file(file, ec)) {
            std::ifstream in(file, std::ios::binary);
            const std::vector<uint8_t> png((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            if (png_shows(png, p)) {
                counts.pictures_verified++;
                counts.kept[ZMOD_KIND_TEXTURES]++;
                index += p.line;
                if (zr_image_png_keeps_alpha(p.rgba.data(), p.width, p.height))
                    index += " alpha 0-255 as the console's, 128 opaque";
                index += "\n";
                continue;
            }
            counts.pictures_wrong++;
            if (counts.pictures_wrong <= 20)
                counts.notes.push_back(file.string() + " did not give the twin's picture and is written again");
        }
        if (view.mods && view_read(view, replacement, replaced))
            ok = write_disk(file, replaced.data(), replaced.size());
        else
            ok = zr_image_write_png(file.string().c_str(), p.width, p.height, p.rgba.data()) == Z_OK;
        if (!ok) {
            std::fprintf(stderr, "\nzmod: cannot write %s\n", file.string().c_str());
            return false;
        }
        index += p.line;
        if (zr_image_png_keeps_alpha(p.rgba.data(), p.width, p.height))
            index += " alpha 0-255 as the console's, 128 opaque";
        index += "\n";
        counts.written[ZMOD_KIND_TEXTURES]++;
    }
    if (!write_disk(folder / "index.txt", index.data(), index.size()))
        return false;
    state.add(what, hex_text(key.data(), 16));
    return true;
}

/* The kind of the forms of one export: the kind of the first that has one, for its index.txt. */
int forms_kind(const std::map<std::string, std::vector<uint8_t>> &forms) {
    for (const auto &form : forms) {
        const int kind = zmod_form_kind(form.first.c_str());
        if (kind != ZMOD_KIND_NONE && kind != ZMOD_KIND_FILES)
            return kind;
    }
    return ZMOD_KIND_NONE;
}

/* Writes the forms the game's hook gives for a path (a file or a member) into their kind folders;
 * a form whose name says no kind only with --raw, below files/. */
bool extract_forms(const Context &c, const View &view, const std::string &path, const std::vector<uint8_t> &data,
                   const fs::path &root, ExtractState &state, ExtractCounts &counts) {
    /* The hooks are asked every time, without a record of earlier runs: a newer program can give a
     * path forms it did not have before (another kind of form, a changed layout). A form already on
     * disk with the same bytes is kept. */
    (void)state;
    std::map<std::string, std::vector<uint8_t>> forms;
    std::string error;
    if (!export_forms(c, view, path, data, forms, error)) {
        counts.notes.push_back(path + ": its forms cannot be written: " + error);
        return true;
    }
    /* An index.txt goes with the forms beside it; alone it describes nothing to edit (a bank of
     * placeholders only) and is not written. */
    const int folder_kind = forms_kind(forms);
    for (const auto &form : forms) {
        if (folder_kind == ZMOD_KIND_NONE && zmod_form_kind(form.first.c_str()) == ZMOD_KIND_NONE)
            continue;
        const std::string key = path + ZMOD_FORMS_SUFFIX "\\" + game_path(form.first);
        const int kind = kind_of(key, folder_kind);
        if (kind == ZMOD_KIND_FILES && !c.options.raw)
            continue;
        const fs::path target = disk_path(root, key, folder_kind);
        uint8_t want[16], have[16];
        hash128(form.second.data(), form.second.size(), want);
        std::error_code ec;
        if (fs::is_regular_file(target, ec) && fs::file_size(target, ec) == form.second.size() &&
            hash_disk(target, have) && std::memcmp(want, have, 16) == 0) {
            counts.kept[kind]++;
            continue;
        }
        if (!write_disk(target, form.second.data(), form.second.size()))
            return false;
        counts.written[kind]++;
        counts.bytes += form.second.size();
    }
    return true;
}

int command_extract(const Context &c) {
    if (c.options.words.size() < 2) {
        std::fprintf(stderr, "zmod: extract needs an output folder\n");
        return 2;
    }
    const fs::path root = c.options.words[1];
    std::vector<std::string> patterns;
    for (size_t i = 2; i < c.options.words.size(); i++)
        patterns.push_back(game_path(c.options.words[i]));
    View view;
    if (!open_view(c, c.options.with_mods, view))
        return 1;
    const bool raw = c.options.raw;
    std::error_code ec;
    fs::create_directories(root, ec);
    ExtractState state;
    state.file = root / kStateName;
    state.load();
    state.verify = c.options.verify;
    ExtractCounts counts;
    counts.notes = view.notes;
    Progress progress;
    progress.quiet = c.options.quiet;
    std::vector<std::string> chosen_paths;
    for (const std::string &path : view.paths)
        if (chosen(patterns, path))
            chosen_paths.push_back(path);
    const bool hook_forms = c.modding && c.modding->export_forms;
    for (size_t k = 0; k < chosen_paths.size(); k++) {
        const std::string &path = chosen_paths[k];
        progress.show(k, chosen_paths.size(), counts.bytes, path);
        /* A whole file: in its kind folder when it has one other than files/, else only with --raw. */
        const int file_kind = kind_of(path);
        if ((raw || file_kind != ZMOD_KIND_FILES) &&
            !extract_file(view, path, disk_path(root, path), file_kind, counts)) {
            std::fprintf(stderr, "\nzmod: cannot extract %s into %s\n", path.c_str(), root.string().c_str());
            return 1;
        }
        const bool container = c.modding && c.modding->is_container && c.modding->is_container(path.c_str());
        std::vector<uint8_t> data;
        if ((container || hook_forms) && !view_read(view, path, data)) {
            std::fprintf(stderr, "\nzmod: cannot read %s\n", path.c_str());
            return 1;
        }
        if (hook_forms && !extract_forms(c, view, path, data, root, state, counts))
            return 1;
        if (container) {
            uint8_t hash[16];
            hash128(data.data(), data.size(), hash);
            std::vector<std::vector<uint8_t>> members;
            std::string error;
            if (!split_members(c, path, data, members, error)) {
                counts.notes.push_back(path + ": its members cannot be read: " + error);
                members.clear();
            }
            const std::string what = "members " + path;
            const bool members_there = state.has(what, hex_text(hash, 16));
            for (size_t m = 0; raw && m < members.size(); m++) {
                const std::string member = path + "#" + std::to_string(m);
                uint8_t member_hash[16];
                hash128(members[m].data(), members[m].size(), member_hash);
                const fs::path target = disk_path(root, member);
                if ((members_there && fs::is_regular_file(target, ec)) ||
                    disk_has(target, members[m].size(), member_hash)) {
                    counts.kept[ZMOD_KIND_FILES]++;
                    continue;
                }
                if (!write_disk(target, members[m].data(), members[m].size())) {
                    std::fprintf(stderr, "\nzmod: cannot write %s\n", target.string().c_str());
                    return 1;
                }
                counts.written[ZMOD_KIND_FILES]++;
                counts.bytes += members[m].size();
            }
            if (raw && !members.empty() && !members_there)
                state.add(what, hex_text(hash, 16));
            for (size_t m = 0; m < members.size(); m++) {
                const std::string member = path + "#" + std::to_string(m);
                if (hook_forms && !extract_forms(c, view, member, members[m], root, state, counts))
                    return 1;
                if (!view.twin_names.count(member) && !extract_pictures(view, member, &members[m], root, state, counts))
                    return 1;
            }
        }
        auto twins = view.twins.find(path);
        if (twins != view.twins.end())
            for (const std::string &name : twins->second)
                if (!extract_pictures(view, name, nullptr, root, state, counts))
                    return 1;
        if (!view.twin_names.count(path) && c.modding && c.modding->feeds_twins &&
            c.modding->feeds_twins(path.c_str()) && !extract_pictures(view, path, nullptr, root, state, counts))
            return 1;
    }
    progress.show(chosen_paths.size(), chosen_paths.size(), counts.bytes, "", true);
    for (const std::string &note : counts.notes)
        std::printf("note: %s\n", note.c_str());
    std::printf("extracted %zu game files into %s in %.1f s, %s written:\n", chosen_paths.size(), root.string().c_str(),
                progress.seconds(), size_text(counts.bytes).c_str());
    for (int kind = ZMOD_KIND_NONE + 1; kind < ZMOD_KIND_COUNT; kind++) {
        const fs::path folder = root / zmod_kind_folder(kind);
        if (!fs::is_directory(folder, ec))
            continue;
        uint64_t files = 0, bytes = 0;
        for (fs::recursive_directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec))
            if (it->is_regular_file(ec)) {
                files++;
                bytes += it->file_size(ec);
            }
        std::printf("  %-9s %llu files written, %llu already there; the folder holds %llu files, %s\n",
                    zmod_kind_folder(kind), static_cast<unsigned long long>(counts.written[kind]),
                    static_cast<unsigned long long>(counts.kept[kind]), static_cast<unsigned long long>(files),
                    size_text(bytes).c_str());
    }
    if (counts.picture_folders_kept)
        std::printf("  %llu folders of pictures already there were kept as they are\n",
                    static_cast<unsigned long long>(counts.picture_folders_kept));
    if (c.options.verify)
        std::printf("verified: %llu pictures give the twin's picture exactly; %llu did not and were written again\n",
                    static_cast<unsigned long long>(counts.pictures_verified),
                    static_cast<unsigned long long>(counts.pictures_wrong));
    return 0;
}

/* ---- What a file of a tree or a mod is ---- */

enum class Kind { Whole, Member, Picture, Form, Index, TwinEntry, TwinData, Text, Unknown };

struct Item {
    Kind kind = Kind::Unknown;
    std::string key;
    std::string owner;     /* of a picture or a form: the path whose forms folder holds it */
    std::string name;      /* below the forms folder, '\' between folders */
    std::string container; /* of a member */
    int member = 0;
};

/* Whether a path may own a forms folder: a game file, a member of a container, a twin's path entry
 * (an embedded set, a set of a file) or a place in a file ("<file>@<offset>"). */
bool form_owner(const Context &c, const View &view, const std::string &owner) {
    if (view.twin_names.count(owner))
        return true;
    std::string container;
    int member = 0;
    if (member_of(c, owner, container, member))
        return view_has(view, container);
    const std::string base = twin_owner(owner);
    return view_has(view, base);
}

bool picture_name(const std::string &name) {
    const std::string lower = lower_text(name);
    return lower.size() > 4 && ends_with(lower, ".png") && lower.find_first_not_of("0123456789") == lower.size() - 4;
}

Item classify(const Context &c, const View &view, const std::string &key) {
    Item it;
    it.key = key;
    if (key.rfind("twin:", 0) == 0) {
        it.kind = Kind::TwinEntry;
        return it;
    }
    if (is_hex_key(key)) {
        it.kind = Kind::TwinData;
        return it;
    }
    const std::string mark = ZMOD_FORMS_SUFFIX "\\";
    for (size_t at = key.find(mark); at != std::string::npos; at = key.find(mark, at + 1)) {
        const std::string owner = key.substr(0, at);
        if (!form_owner(c, view, owner))
            continue;
        it.owner = owner;
        it.name = key.substr(at + mark.size());
        it.kind = it.name == "index.txt"                                             ? Kind::Index
                  : picture_name(it.name) && it.name.find('\\') == std::string::npos ? Kind::Picture
                                                                                     : Kind::Form;
        return it;
    }
    if (member_of(c, key, it.container, it.member)) {
        it.kind = Kind::Member;
        return it;
    }
    if (view_has(view, key))
        it.kind = Kind::Whole;
    else if (lower_text(key).rfind("text\\", 0) == 0)
        it.kind = Kind::Text;
    return it;
}

/* What the view gives for the owner of forms: the bytes of a file or a member. */
struct Owners {
    const Context &c;
    const View &view;
    std::map<std::string, std::vector<std::vector<uint8_t>>> members;
    std::map<std::string, std::vector<Picture>> pictures;
    std::map<std::string, bool> has_pictures;
    Owners(const Context &context, const View &v) : c(context), view(v) {}

    const std::vector<std::vector<uint8_t>> *members_of(const std::string &container) {
        auto at = members.find(container);
        if (at != members.end())
            return &at->second;
        std::vector<uint8_t> data;
        std::vector<std::vector<uint8_t>> list;
        std::string error;
        if (!view_read(view, container, data) || !split_members(c, container, data, list, error))
            list.clear();
        return &(members[container] = std::move(list));
    }
    bool bytes(const std::string &path, std::vector<uint8_t> &data) {
        std::string container;
        int member = 0;
        if (member_of(c, path, container, member)) {
            const auto *list = members_of(container);
            if (static_cast<size_t>(member) >= list->size())
                return false;
            data = (*list)[static_cast<size_t>(member)];
            return true;
        }
        return view_read(view, path, data);
    }
    const Picture *picture(const std::string &owner, const std::string &name, size_t *count) {
        if (!has_pictures.count(owner)) {
            std::vector<uint8_t> twin, data;
            uint8_t key[16];
            std::string container;
            int member = 0;
            const bool by_bytes =
                !view.twin_names.count(owner) && member_of(c, owner, container, member) && bytes(owner, data);
            has_pictures[owner] = twin_key(view, owner, by_bytes ? &data : nullptr, key) &&
                                  twin_bytes(view, key, twin) && twin_pictures(twin, pictures[owner]);
        }
        const std::vector<Picture> &list = pictures[owner];
        if (count)
            *count = list.size();
        for (const Picture &p : list)
            if (lower_text(p.name) == lower_text(name))
                return &p;
        return nullptr;
    }
};

/* ---- diff ---- */

void write_manifest(const Context &c, const fs::path &folder, const std::string &default_id) {
    std::string id = c.options.id;
    if (id.empty()) {
        for (char ch : lower_text(default_id))
            if ((ch >= 'a' && ch <= 'z') || (ch >= '0' && ch <= '9') || ch == '-' || ch == '_' || ch == '.')
                id += ch;
        if (id.empty())
            id = "mod";
    }
    auto quoted = [](const std::string &text) {
        std::string out = "\"";
        for (char ch : text) {
            if (ch == '"' || ch == '\\')
                out += '\\';
            out += ch;
        }
        return out + "\"";
    };
    std::string text = "id = " + quoted(id) + "\n";
    text += "name = " + quoted(c.options.name.empty() ? id : c.options.name) + "\n";
    text += "version = " + quoted(c.options.version.empty() ? "1" : c.options.version) + "\n";
    text += "game = " + quoted(c.game->id) + "\n";
    if (!c.options.author.empty())
        text += "author = " + quoted(c.options.author) + "\n";
    if (!c.options.description.empty())
        text += "description = " + quoted(c.options.description) + "\n";
    write_disk(folder / kManifestName, text.data(), text.size());
}

/* A file below a tree: its path below it and on disk. */
struct TreeFile {
    std::string place;
    fs::path disk;
};

/* The files below a tree by their keys, the manifest, the extraction's state and unfinished files
 * left out; the paths that are no file of the layout go to stray. An index.txt, which goes with its
 * folder's kind, is listed under its place. */
std::map<std::string, TreeFile> tree_files(const fs::path &root, std::vector<std::string> &stray) {
    std::map<std::string, TreeFile> files;
    std::error_code ec;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->is_regular_file(ec))
            continue;
        const fs::path relative = it->path().lexically_relative(root);
        const std::string text = relative.generic_string();
        if (text == kManifestName || text == kStateName || ends_with(text, ".part"))
            continue;
        const std::string key = key_of(relative);
        if (key.empty())
            stray.push_back(text);
        else if (lower_text(relative.filename().string()) == "index.txt")
            files["index " + text] = {text, it->path()};
        else
            files[key] = {text, it->path()};
    }
    return files;
}

int command_diff(const Context &c) {
    if (c.options.words.size() < 3) {
        std::fprintf(stderr, "zmod: diff needs the edited tree and the mod folder\n");
        return 2;
    }
    const fs::path tree = c.options.words[1], mod = c.options.words[2];
    std::error_code ec;
    if (!fs::is_directory(tree, ec)) {
        std::fprintf(stderr, "zmod: %s is not a folder\n", tree.string().c_str());
        return 1;
    }
    View view;
    if (!open_view(c, c.options.with_mods, view))
        return 1;
    Owners owners(c, view);
    std::map<std::string, std::map<std::string, std::vector<uint8_t>>> exported;
    std::vector<std::string> left_out;
    const std::map<std::string, TreeFile> files = tree_files(tree, left_out);
    uint64_t compared = 0, changed = 0, unchanged_removed = 0;
    std::map<Kind, uint64_t> by_kind;
    Progress progress;
    progress.quiet = c.options.quiet;
    size_t k = 0;
    for (const auto &entry : files) {
        const std::string &key = entry.first;
        const std::string &place = entry.second.place;
        progress.show(k++, files.size(), 0, place);
        if (key.rfind("index ", 0) == 0)
            continue; /* the program does not read index.txt */
        const Item it = classify(c, view, key);
        bool differs = false;
        std::vector<uint8_t> mine, theirs;
        switch (it.kind) {
        case Kind::Whole: {
            uint8_t a[16], b[16];
            differs = !hash_disk(entry.second.disk, a) || !view_hash(view, key, b) || std::memcmp(a, b, 16) != 0;
            break;
        }
        case Kind::Member: {
            const auto *list = owners.members_of(it.container);
            differs = static_cast<size_t>(it.member) >= list->size() || !read_disk(entry.second.disk, mine) ||
                      mine != (*list)[static_cast<size_t>(it.member)];
            break;
        }
        case Kind::Picture: {
            const Picture *p = owners.picture(it.owner, it.name, nullptr);
            differs = !p || !read_disk(entry.second.disk, mine) || !png_shows(mine, *p);
            break;
        }
        case Kind::Form: {
            if (!exported.count(it.owner)) {
                std::string error;
                if (!owners.bytes(it.owner, theirs) ||
                    !export_forms(c, view, it.owner, theirs, exported[it.owner], error))
                    exported[it.owner].clear();
            }
            const auto &forms = exported[it.owner];
            std::string name = it.name;
            std::replace(name.begin(), name.end(), '\\', '/');
            auto at = forms.find(name);
            differs = at == forms.end() || !read_disk(entry.second.disk, mine) || mine != at->second;
            break;
        }
        case Kind::Index: continue;
        case Kind::TwinEntry:
        case Kind::TwinData:
        case Kind::Text: differs = true; break;
        case Kind::Unknown: left_out.push_back(place); continue;
        }
        compared++;
        const fs::path target = mod / fs::path(place);
        if (!differs) {
            if (fs::is_regular_file(target, ec)) {
                fs::remove(target, ec);
                unchanged_removed++;
            }
            continue;
        }
        fs::create_directories(target.parent_path(), ec);
        fs::copy_file(entry.second.disk, target, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            std::fprintf(stderr, "\nzmod: cannot copy %s to %s\n", entry.second.disk.string().c_str(),
                         target.string().c_str());
            return 1;
        }
        if (!c.options.quiet)
            std::printf("%s\n", place.c_str());
        changed++;
        by_kind[it.kind]++;
    }
    progress.show(files.size(), files.size(), 0, "", true);
    if (!fs::exists(mod / kManifestName, ec))
        write_manifest(c, mod, fs::absolute(mod).filename().string());
    for (const std::string &place : left_out)
        std::printf("note: %s is not a file of the game, a member or a form of one in its kind folder: left out\n",
                    place.c_str());
    std::printf(
        "compared %llu files of %s with the game's: %llu changed (%llu whole files, %llu members, %llu "
        "pictures, %llu other forms, %llu entries and tables) copied into %s",
        static_cast<unsigned long long>(compared), tree.string().c_str(), static_cast<unsigned long long>(changed),
        static_cast<unsigned long long>(by_kind[Kind::Whole]), static_cast<unsigned long long>(by_kind[Kind::Member]),
        static_cast<unsigned long long>(by_kind[Kind::Picture]), static_cast<unsigned long long>(by_kind[Kind::Form]),
        static_cast<unsigned long long>(by_kind[Kind::TwinEntry] + by_kind[Kind::TwinData] + by_kind[Kind::Text]),
        mod.string().c_str());
    if (unchanged_removed)
        std::printf("; %llu files of the mod that are the game's again removed",
                    static_cast<unsigned long long>(unchanged_removed));
    std::printf("; %.1f s\n", progress.seconds());
    return 0;
}

/* ---- check ---- */

/* The bytes of a file of a mod: by its place below a folder, by its key in a pack. */
bool read_mod_entry(const ZmodInfo &mod, const std::string &key, const std::string &place, std::vector<uint8_t> &data) {
    if (!mod.pack)
        return read_disk(fs::path(mod.path) / fs::path(place), data);
    int error = 0;
    ZpkPack *pack = zpk_open(mod.path, &error);
    if (!pack)
        return false;
    const int64_t index = zpk_find(pack, key.c_str(), 0);
    ZpkEntryInfo info;
    bool ok = index >= 0 && zpk_entry_info(pack, static_cast<uint64_t>(index), &info) == Z_OK;
    if (ok) {
        data.resize(static_cast<size_t>(info.size));
        ok = data.empty() || zpk_read(pack, static_cast<uint64_t>(index), 0, data.data(), data.size()) == Z_OK;
    }
    zpk_close(pack);
    return ok;
}

const char *conflict_kind(int kind) {
    switch (kind) {
    case ZMOD_CONFLICT_FILE: return "the same file";
    case ZMOD_CONFLICT_MEMBER: return "the same member";
    case ZMOD_CONFLICT_IMAGE: return "the same picture";
    default: return "a whole container and a member of it";
    }
}

int command_check(const Context &c) {
    if (c.options.words.size() < 2) {
        std::fprintf(stderr, "zmod: check needs a mod folder or pack\n");
        return 2;
    }
    const std::string path = c.options.words[1];
    ZmodInfo info;
    if (zmod_read(path.c_str(), c.game->id, &info) != Z_OK || !info.valid) {
        std::printf("error: %s: %s\n", path.c_str(), info.error[0] ? info.error : "it cannot be read");
        return 1;
    }
    std::printf("mod %s %s (%s) for %s\n", info.manifest.id, info.manifest.version, info.manifest.name,
                info.manifest.game);
    View view;
    if (!open_view(c, false, view))
        return 1;
    Owners owners(c, view);
    struct ModEntry {
        std::string key, place;
        uint64_t size;
    };
    std::vector<ModEntry> files;
    zmod_files(
        &info,
        [](void *user, const char *key, const char *place, uint64_t size) {
            static_cast<std::vector<ModEntry> *>(user)->push_back({key, place, size});
        },
        &files);
    std::vector<std::string> errors, notes;
    std::map<std::string, std::map<std::string, std::vector<uint8_t>>> forms;
    std::map<std::string, std::string> form_places; /* the folder of the forms of a path, by the path */
    std::map<Kind, uint64_t> by_kind;
    for (const auto &f : files) {
        if (f.key.empty()) {
            by_kind[Kind::Unknown]++;
            errors.push_back(f.place + ": not in a kind folder of the layout of a mod (textures, models, sounds, "
                                       "text, movies, files), or not at the place its kind has");
            continue;
        }
        const Item it = classify(c, view, f.key);
        by_kind[it.kind]++;
        std::vector<uint8_t> data;
        switch (it.kind) {
        case Kind::Whole:
        case Kind::TwinData: break;
        case Kind::Member: {
            if (!view_has(view, it.container)) {
                errors.push_back(f.place + ": the game has no container " + it.container);
                break;
            }
            const size_t count = owners.members_of(it.container)->size();
            if (static_cast<size_t>(it.member) >= count)
                errors.push_back(f.place + ": " + it.container + " has " + std::to_string(count) + " members");
            break;
        }
        case Kind::Picture: {
            size_t count = 0;
            const Picture *p = owners.picture(it.owner, it.name, &count);
            if (!p) {
                errors.push_back(f.place + ": the twin of " + it.owner + " has " + std::to_string(count) +
                                 " pictures, 00.png to the last");
                break;
            }
            char why[256] = "";
            int scale = 1;
            if (!read_mod_entry(info, f.key, f.place, data) ||
                zr_image_check_replacement(data.data(), data.size(), p->width, p->height, &scale, why, sizeof(why)) !=
                    Z_OK)
                errors.push_back(f.place + ": the program would refuse it: " + why);
            else if (scale > 1)
                notes.push_back(f.place + ": " + std::to_string(scale) + " times the picture's size");
            break;
        }
        case Kind::Form: {
            std::string name = it.name;
            std::replace(name.begin(), name.end(), '\\', '/');
            if (read_mod_entry(info, f.key, f.place, data))
                forms[it.owner][name] = data;
            form_places.emplace(it.owner, fs::path(f.place).parent_path().generic_string());
            break;
        }
        case Kind::Index: notes.push_back(f.place + ": the program does not read index.txt; it may be left out"); break;
        case Kind::TwinEntry:
            if (f.size != 16)
                errors.push_back(f.place + ": a twin path entry holds the 16 bytes of a twin's key");
            break;
        case Kind::Text: notes.push_back(f.place + ": a text table"); break;
        case Kind::Unknown:
            errors.push_back(f.place + ": not a file of the game, a member of a container or a form of either");
            break;
        }
    }
    for (const auto &owner : forms) {
        if (!c.modding || !c.modding->import_forms) {
            for (const auto &form : owner.second)
                errors.push_back(form_places[owner.first] + "/" + form.first +
                                 ": the game takes no editable forms of its files other than pictures");
            continue;
        }
        std::vector<uint8_t> bytes;
        owners.bytes(owner.first, bytes);
        std::vector<ZGameFormFile> list;
        for (const auto &form : owner.second)
            list.push_back({form.first.c_str(), form.second.data(), form.second.size()});
        char why[1024] = "";
        const int result = c.modding->import_forms(
            view.files, owner.first.c_str(), bytes.data(), bytes.size(), list.data(), static_cast<int>(list.size()),
            [](void *, const void *, size_t) {}, [](void *, const char *, const void *, size_t) {}, nullptr, why,
            sizeof(why));
        if (result == Z_ERROR_UNSUPPORTED)
            errors.push_back(form_places[owner.first] + ": the game knows none of these forms");
        else if (result != Z_OK)
            errors.push_back(form_places[owner.first] + ": " + why);
    }
    std::printf(
        "%zu files: %llu not in the layout, %llu whole files, %llu members, %llu pictures, %llu other forms, %llu twin "
        "entries, "
        "%llu text tables\n",
        files.size(), static_cast<unsigned long long>(by_kind[Kind::Unknown]),
        static_cast<unsigned long long>(by_kind[Kind::Whole]), static_cast<unsigned long long>(by_kind[Kind::Member]),
        static_cast<unsigned long long>(by_kind[Kind::Picture]), static_cast<unsigned long long>(by_kind[Kind::Form]),
        static_cast<unsigned long long>(by_kind[Kind::TwinEntry] + by_kind[Kind::TwinData]),
        static_cast<unsigned long long>(by_kind[Kind::Text]));
    for (const std::string &n : notes)
        std::printf("note: %s\n", n.c_str());
    for (const std::string &e : errors)
        std::printf("error: %s\n", e.c_str());
    /* The conflicts with the active mods: the mod takes the place it has among them, or the top. */
    ZmodList *active = active_mods(c, true);
    ZmodList *list = zmod_list_create();
    int mine = -1;
    for (int i = 0; i < zmod_list_count(active); i++) {
        const ZmodInfo *m = zmod_list_at(active, i);
        if (std::strcmp(m->manifest.id, info.manifest.id) == 0) {
            if (mine < 0)
                mine = zmod_list_count(list);
            else
                continue;
            zmod_list_add(list, path.c_str(), c.game->id);
        } else {
            zmod_list_add(list, m->path, c.game->id);
        }
    }
    if (mine < 0) {
        mine = zmod_list_count(list);
        zmod_list_add(list, path.c_str(), c.game->id);
    }
    struct Found {
        const ZmodList *list;
        int mine;
        int count;
    } found = {list, mine, 0};
    zmod_conflicts(
        list, c.modding,
        [](void *user, const ZmodConflict *conflict) {
            Found &f = *static_cast<Found *>(user);
            if (conflict->winner != f.mine && conflict->loser != f.mine)
                return;
            const ZmodInfo *other =
                zmod_list_at(f.list, conflict->winner == f.mine ? conflict->loser : conflict->winner);
            std::printf("conflict: %s: %s as the mod %s; %s\n", conflict->path, conflict_kind(conflict->kind),
                        other->manifest.id,
                        conflict->winner == f.mine ? "this mod's is used" : "the other mod's is used");
            f.count++;
        },
        &found);
    std::printf("%zu errors, %d conflicts with the %d active mods\n", errors.size(), found.count,
                zmod_list_count(active));
    zmod_list_destroy(list);
    zmod_list_destroy(active);
    return errors.empty() ? 0 : 1;
}

/* ---- new, pack, list, info ---- */

bool valid_id(const std::string &id) {
    return !id.empty() && id.size() < 64 &&
           id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-_.") == std::string::npos;
}

int command_new(const Context &c) {
    if (c.options.words.size() < 2) {
        std::fprintf(stderr, "zmod: new needs the mod's id\n");
        return 2;
    }
    Context with_id = c;
    with_id.options.id = c.options.words[1];
    if (!valid_id(with_id.options.id)) {
        std::fprintf(stderr, "zmod: an id holds lowercase letters, digits and - _ . only, at most 63\n");
        return 2;
    }
    const fs::path folder =
        c.options.words.size() > 2 ? fs::path(c.options.words[2]) : fs::path(mods_folder(c)) / with_id.options.id;
    std::error_code ec;
    if (fs::exists(folder / kManifestName, ec)) {
        std::fprintf(stderr, "zmod: %s holds a mod.toml already\n", folder.string().c_str());
        return 1;
    }
    fs::create_directories(folder, ec);
    write_manifest(with_id, folder, with_id.options.id);
    ZmodInfo info;
    zmod_read(folder.string().c_str(), c.game->id, &info);
    if (!info.valid) {
        std::fprintf(stderr, "zmod: the manifest written is not sound: %s\n", info.error);
        return 1;
    }
    std::printf("mod %s created in %s\n", info.manifest.id, folder.string().c_str());
    return 0;
}

int command_pack(const Context &c) {
    if (c.options.words.size() < 2) {
        std::fprintf(stderr, "zmod: pack needs a mod folder\n");
        return 2;
    }
    const fs::path folder = fs::absolute(c.options.words[1]);
    ZmodInfo info;
    zmod_read(folder.string().c_str(), c.game->id, &info);
    if (!info.valid) {
        std::fprintf(stderr, "zmod: %s is not a sound mod: %s\n", folder.string().c_str(), info.error);
        return 1;
    }
    const std::string out = c.options.words.size() > 2
                                ? c.options.words[2]
                                : (folder.parent_path() / (std::string(info.manifest.id) + ".zpk")).string();
    char error[1024] = "";
    const int files = zmod_pack_folder(
        folder.string().c_str(), out.c_str(),
        [](void *, const char *place, const char *key) {
            if (!key)
                std::printf("note: %s is not in a kind folder of the layout of a mod: left out\n", place);
        },
        nullptr, error, sizeof(error));
    if (files < 0) {
        std::fprintf(stderr, "zmod: %s\n", error);
        return 1;
    }
    std::error_code ec;
    std::printf("%s: %d files, mod.toml included, %s\n", out.c_str(), files, size_text(fs::file_size(out, ec)).c_str());
    return 0;
}

int command_list(const Context &c) {
    const std::string folder = mods_folder(c);
    ZmodList *found = zmod_list_create();
    zmod_discover(found, folder.c_str(), c.game->id);
    const std::string setting = active_setting(c);
    ZmodList *active = zmod_list_create();
    zmod_activate(found, setting.c_str(), active, print_problem, nullptr);
    std::printf("mods of %s in %s: %d\n", c.game->id, folder.c_str(), zmod_list_count(found));
    for (int i = 0; i < zmod_list_count(found); i++) {
        const ZmodInfo *m = zmod_list_at(found, i);
        int place = -1;
        for (int k = 0; k < zmod_list_count(active); k++)
            if (std::strcmp(zmod_list_at(active, k)->path, m->path) == 0)
                place = k;
        if (m->valid)
            std::printf("  %-24s %-8s %s%s  (%s)\n", m->manifest.id, m->manifest.version, m->manifest.name,
                        place >= 0 ? ("  [active " + std::to_string(place + 1) + "]").c_str() : "", m->path);
        else
            std::printf("  %s: not valid: %s\n", m->path, m->error);
    }
    std::printf("active, the first lowest (files.mods.%s): %s\n", c.game->id,
                setting.empty() ? "none" : setting.c_str());
    zmod_list_destroy(active);
    zmod_list_destroy(found);
    return 0;
}

int command_info(const Context &c) {
    if (c.options.words.size() < 2) {
        std::fprintf(stderr, "zmod: info needs a game path\n");
        return 2;
    }
    const std::string path = game_path(c.options.words[1]);
    View view;
    if (!open_view(c, false, view))
        return 1;
    Owners owners(c, view);
    std::string container;
    int member = 0;
    const bool is_member = member_of(c, path, container, member);
    std::vector<uint8_t> data;
    if (!owners.bytes(path, data)) {
        std::printf("%s is not a file of the game%s\n", path.c_str(), is_member ? " nor a member of one" : "");
        return 1;
    }
    std::printf("%s: %s of %s, at %s with --raw\n", path.c_str(), is_member ? "a member" : "a file",
                size_text(data.size()).c_str(), place_of(path).c_str());
    for (const std::string &pack : game_packs(c, false)) {
        int error = 0;
        ZpkPack *p = zpk_open(pack.c_str(), &error);
        if (!p)
            continue;
        const int64_t index = zpk_find(p, (is_member ? container : path).c_str(), ZFS_DISC_ALL);
        if (index >= 0)
            std::printf("  in %s\n", fs::path(pack).filename().string().c_str());
        zpk_close(p);
    }
    if (!is_member && c.modding && c.modding->is_container && c.modding->is_container(path.c_str())) {
        const auto *list = owners.members_of(path);
        std::printf("  a container of %zu members, each a file %s#<n>:\n", list->size(), place_of(path).c_str());
        for (size_t k = 0; k < list->size() && k < 64; k++)
            std::printf("    #%zu  %s\n", k, size_text((*list)[k].size()).c_str());
        if (list->size() > 64)
            std::printf("    ...\n");
    }
    std::vector<std::string> names;
    auto twins = view.twins.find(is_member ? container : path);
    if (twins != view.twins.end())
        for (const std::string &name : twins->second)
            if (name == path || name.rfind(path + "#", 0) == 0 || name.rfind(path + "@", 0) == 0)
                names.push_back(name);
    for (const std::string &name : names) {
        size_t count = 0;
        owners.picture(name, "", &count);
        const std::string folder =
            fs::path(place_of(name + ZMOD_FORMS_SUFFIX "\\00.png")).parent_path().generic_string();
        if (count)
            std::printf("  pictures: %zu in %s/ (00.png to %02zu.png)\n", count, folder.c_str(), count - 1);
        else
            std::printf("  a twin without pictures: %s\n", name.c_str());
    }
    std::map<std::string, std::vector<uint8_t>> forms;
    std::string error;
    if (export_forms(c, view, path, data, forms, error)) {
        const int folder_kind = forms_kind(forms);
        for (const auto &form : forms) {
            const std::string key = path + ZMOD_FORMS_SUFFIX "\\" + game_path(form.first);
            std::printf("  form: %s%s\n", place_of(key, folder_kind).c_str(),
                        kind_of(key, folder_kind) == ZMOD_KIND_FILES ? " (with --raw)" : "");
        }
    }
    /* The mods that change it, of the mods folder and --mod. */
    ZmodList *found = zmod_list_create();
    zmod_discover(found, mods_folder(c).c_str(), c.game->id);
    for (const std::string &m : c.options.mods)
        zmod_list_add(found, m.c_str(), c.game->id);
    for (int i = 0; i < zmod_list_count(found); i++) {
        const ZmodInfo *m = zmod_list_at(found, i);
        if (!m->valid)
            continue;
        struct Match {
            const std::string &path;
            std::vector<std::string> keys;
        } match = {path, {}};
        zmod_files(
            m,
            [](void *user, const char *key, const char *place, uint64_t) {
                Match &mt = *static_cast<Match *>(user);
                const std::string k = key;
                if (k == mt.path || k.rfind(mt.path + "#", 0) == 0 || k.rfind(mt.path + "@", 0) == 0 ||
                    k.rfind(mt.path + ZMOD_FORMS_SUFFIX "\\", 0) == 0)
                    mt.keys.push_back(place);
            },
            &match);
        for (const std::string &k : match.keys)
            std::printf("  changed by the mod %s: %s\n", m->manifest.id, k.c_str());
    }
    zmod_list_destroy(found);
    return 0;
}

/* ---- Text tools: strings, recipe ---- */

int command_strings(const Context &c) {
    if (c.options.words.size() < 2) {
        std::fprintf(stderr, "zmod: strings needs a game path\n");
        return 2;
    }
    if (!c.modding || !c.modding->script_strings) {
        std::fprintf(stderr, "zmod: the tools cannot list the strings of the scripts of %s\n", c.game->id);
        return 1;
    }
    const std::string path = game_path(c.options.words[1]);
    const std::string scope = c.options.words.size() > 2 ? c.options.words[2] : "";
    View view;
    if (!open_view(c, c.options.with_mods, view))
        return 1;
    std::vector<uint8_t> data;
    if (!view_read(view, path, data)) {
        std::fprintf(stderr, "zmod: the game has no file %s\n", path.c_str());
        return 1;
    }
    std::printf("# strings of %s: scope, number, hash of the bytes, text\n", path.c_str());
    char error[512] = "";
    struct Filter {
        std::string scope;
    } filter = {scope};
    const int count = c.modding->script_strings(
        path.c_str(), data.data(), data.size(),
        [](void *user, const ZGameScriptString *s) {
            const Filter &f = *static_cast<Filter *>(user);
            if (!f.scope.empty() && f.scope != s->scope)
                return;
            std::printf("%s %d %08x \"%s\"\n", s->scope, s->number, s->hash,
                        escaped(std::string(s->text, s->size)).c_str());
        },
        &filter, error, sizeof(error));
    if (count < 0) {
        std::fprintf(stderr, "zmod: %s: %s\n", path.c_str(), error);
        return 1;
    }
    return 0;
}

/* The words of a recipe line: separated by blanks, a word in double quotes kept with its quotes and
 * its escapes, '#' outside quotes the start of a comment. */
bool recipe_words(const std::string &line, std::vector<std::string> &words) {
    words.clear();
    size_t i = 0;
    while (i < line.size()) {
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t' || line[i] == '\r'))
            i++;
        if (i >= line.size() || line[i] == '#')
            break;
        std::string word;
        bool quoted = false;
        while (i < line.size() && (quoted || (line[i] != ' ' && line[i] != '\t' && line[i] != '\r'))) {
            if (line[i] == '"')
                quoted = !quoted;
            else if (line[i] == '\\' && quoted && i + 1 < line.size())
                word += line[i++];
            word += line[i++];
        }
        if (quoted)
            return false;
        words.push_back(word);
    }
    return true;
}

void append_bytes(void *user, const void *data, size_t size) {
    auto &out = *static_cast<std::vector<uint8_t> *>(user);
    const uint8_t *p = static_cast<const uint8_t *>(data);
    out.insert(out.end(), p, p + size);
}

void print_note(void *user, const char *text) {
    (void)user;
    std::printf("  %s\n", text);
}

int command_recipe(const Context &c) {
    if (c.options.words.size() < 3) {
        std::fprintf(stderr, "zmod: recipe needs the recipe and the mod folder\n");
        return 2;
    }
    const fs::path recipe = c.options.words[1], out = c.options.words[2];
    if (!c.options.id.empty() && !valid_id(c.options.id)) {
        std::fprintf(stderr, "zmod: an id holds lowercase letters, digits and - _ . only\n");
        return 2;
    }
    std::ifstream in(recipe);
    if (!in) {
        std::fprintf(stderr, "zmod: cannot read %s\n", recipe.string().c_str());
        return 1;
    }
    View view;
    if (!open_view(c, false, view))
        return 77;
    std::error_code ec;
    if (fs::exists(out, ec) && !fs::is_empty(out, ec)) {
        if (!c.options.clean) {
            std::fprintf(stderr, "zmod: %s is not empty (give --clean to empty it)\n", out.string().c_str());
            return 1;
        }
        fs::remove_all(out, ec);
    }
    fs::create_directories(out, ec);
    const fs::path base = fs::absolute(recipe).parent_path();
    std::string line;
    int number = 0;
    std::vector<std::string> words;
    while (std::getline(in, line)) {
        number++;
        const std::string where = recipe.string() + " line " + std::to_string(number);
        if (!recipe_words(line, words)) {
            std::fprintf(stderr, "zmod: %s: a quote is not closed\n", where.c_str());
            return 1;
        }
        if (words.empty())
            continue;
        if (words[0] == "copy" && words.size() == 2) {
            const fs::path source = base / words[1];
            for (fs::recursive_directory_iterator it(source, ec), end; !ec && it != end; it.increment(ec)) {
                if (!it->is_regular_file(ec))
                    continue;
                const fs::path relative = it->path().lexically_relative(source);
                fs::create_directories((out / relative).parent_path(), ec);
                fs::copy_file(it->path(), out / relative, fs::copy_options::overwrite_existing, ec);
                if (ec) {
                    std::fprintf(stderr, "zmod: %s: cannot copy %s\n", where.c_str(), it->path().string().c_str());
                    return 1;
                }
                std::printf("copied %s\n", relative.generic_string().c_str());
            }
            if (ec) {
                std::fprintf(stderr, "zmod: %s: cannot read the folder %s\n", where.c_str(), source.string().c_str());
                return 1;
            }
        } else if (words[0] == "script" && words.size() == 6) {
            if (!c.modding || !c.modding->script_replace) {
                std::fprintf(stderr, "zmod: %s: the tools cannot change the strings of the scripts of %s\n",
                             where.c_str(), c.game->id);
                return 1;
            }
            const std::string path = game_path(words[1]);
            std::string text;
            if (words[5].size() < 2 || words[5].front() != '"' || words[5].back() != '"' ||
                !unescaped(words[5], text)) {
                std::fprintf(stderr,
                             "zmod: %s: the text is written in double quotes, with the escapes of the text "
                             "tables\n",
                             where.c_str());
                return 1;
            }
            char *end = nullptr;
            const long literal = std::strtol(words[3].c_str(), &end, 10);
            const uint32_t expect = static_cast<uint32_t>(std::strtoul(words[4].c_str(), nullptr, 16));
            if (*end || literal < 0) {
                std::fprintf(stderr, "zmod: %s: %s is not the number of a string\n", where.c_str(), words[3].c_str());
                return 1;
            }
            /* A file this recipe already changed is changed further. */
            const fs::path target = disk_path(out, path);
            std::vector<uint8_t> data, result;
            if (!(fs::is_regular_file(target, ec) ? read_disk(target, data) : view_read(view, path, data))) {
                std::fprintf(stderr, "zmod: %s: the game has no file %s\n", where.c_str(), path.c_str());
                return 1;
            }
            char error[1024] = "";
            if (c.modding->script_replace(path.c_str(), data.data(), data.size(), words[2].c_str(),
                                          static_cast<int>(literal), text.data(), text.size(), &expect, append_bytes,
                                          print_note, &result, error, sizeof(error)) != Z_OK) {
                std::fprintf(stderr, "zmod: %s: %s\n", where.c_str(), error);
                return 1;
            }
            if (!write_disk(target, result.data(), result.size()))
                return 1;
            std::printf("%s: string %s %ld replaced, %zu bytes (was %zu)\n", path.c_str(), words[2].c_str(), literal,
                        result.size(), data.size());
        } else if (words[0] == "glyphs" && words.size() == 2) {
            if (!c.modding || !c.modding->glyph_patch) {
                std::fprintf(stderr, "zmod: %s: the tools cannot patch the fonts of %s\n", where.c_str(), c.game->id);
                return 1;
            }
            struct Written {
                fs::path out;
                bool ok = true;
            } written = {out};
            char error[1024] = "";
            const std::string patch = (base / words[1]).string();
            if (c.modding->glyph_patch(
                    view.files, patch.c_str(),
                    [](void *user, const char *key, const void *data, size_t size) {
                        Written &w = *static_cast<Written *>(user);
                        w.ok = write_disk(disk_path(w.out, key), data, size) && w.ok;
                    },
                    print_note, &written, error, sizeof(error)) != Z_OK ||
                !written.ok) {
                std::fprintf(stderr, "zmod: %s: %s\n", where.c_str(), error[0] ? error : "cannot write the font");
                return 1;
            }
            std::printf("%s: glyphs drawn\n", words[1].c_str());
        } else {
            std::fprintf(stderr, "zmod: %s: not a line of a recipe\n", where.c_str());
            return 1;
        }
    }
    Context named = c;
    if (named.options.description.empty())
        named.options.description = "Made from the recipe " + recipe.filename().string();
    if (named.options.name.empty())
        named.options.name = recipe.stem().string();
    write_manifest(named, out, c.options.id.empty() ? "translation" : c.options.id);
    if (!c.options.zpk.empty()) {
        char error[1024] = "";
        if (zmod_pack_folder(out.string().c_str(), c.options.zpk.c_str(), nullptr, nullptr, error, sizeof(error)) < 0) {
            std::fprintf(stderr, "zmod: %s\n", error);
            return 1;
        }
        std::printf("%s is packed\n", c.options.zpk.c_str());
    }
    std::printf("%s is ready\n", out.string().c_str());
    return 0;
}

/* ---- The command line ---- */

const char kUsage[] =
    "usage: zmod <command> --game <id> [options]\n"
    "\n"
    "commands:\n"
    "  extract <folder> [pattern...]  write what can be edited of the game's files, one folder per kind with\n"
    "                                 the game path inside: textures/<path>/NN.png (with index.txt),\n"
    "                                 models/<path>/model.gltf, sounds/<path>/NN.wav, movies/<path>/movie.mkv.\n"
    "                                 A pattern chooses game paths: data/chara/*, **.xtx; * stays inside one\n"
    "                                 folder, ** does not. Files already there with the same bytes are kept,\n"
    "                                 so a stopped run goes on.\n"
    "  diff <edited folder> <mod>     copy what differs from the game into the mod folder at the same places:\n"
    "                                 single pictures, forms, whole files and members; mod.toml is written\n"
    "                                 when the folder has none\n"
    "  check <mod>                    validate a mod folder or pack and print its conflicts with the active mods\n"
    "  new <id> [folder]              a mod folder with its mod.toml, in the game's mods folder by default\n"
    "  pack <mod folder> [out.zpk]    the mod as one pack, mod.toml included (<id>.zpk beside the folder)\n"
    "  list                           the mods of the game's mods folder and the active order\n"
    "  info <game path>               what a path is: file or member, members, its pictures and forms with\n"
    "                                 their places in a mod folder, the mods that change it\n"
    "  strings <game path> [scope]    the strings of a script file, with the numbers and hashes a recipe names\n"
    "  recipe <recipe.txt> <mod>      build a mod from a translation recipe (copy, script and glyphs lines)\n"
    "\n"
    "options:\n"
    "  --game <id>                    the game: %s\n"
    "  --data-dir <folder>            the root of the user folders (settings, data, mods), as the program's\n"
    "  --pack <main.zpk>              the game's main pack (by default <data>/<id>/main.zpk); the disc packs\n"
    "                                 and render.zpk are beside it\n"
    "  --mods-folder <folder>         the game's mods folder (by default <user folder>/mods/<id>/)\n"
    "  --mod <path>                   a mod above the active ones, as the program's --mod (repeatable)\n"
    "  --with-mods                    extract, diff, strings: the files as the active mods make them\n"
    "  --raw                          extract: also write the game's files as they are, and the members of its\n"
    "                                 containers as <container>#<n>, into files/<path>\n"
    "  --verify                       extract: read every picture already there back as the program loads it,\n"
    "                                 compare it with the twin's picture and write again those that differ\n"
    "  --id, --name, --version, --author, --description <text>\n"
    "                                 the manifest that new, diff and recipe write\n"
    "  --zpk <out.zpk>                recipe: pack the mod too\n"
    "  --clean                        recipe: empty the mod folder first\n"
    "  --quiet                        no progress and no list of files\n";

int usage(const ZGameModule *const *games, int count) {
    std::string ids;
    for (int i = 0; i < count; i++)
        ids += (i ? ", " : "") + std::string(games[i]->id);
    std::fprintf(stderr, kUsage, ids.c_str());
    return 2;
}

} // namespace

int zmod_tool_run(int argc, char **argv, const ZGameModule *const *games, int count) {
    Context c;
    Options &o = c.options;
    for (int i = 1; i < argc; i++) {
        const std::string a = argv[i];
        auto value = [&](std::string &to) -> bool {
            if (i + 1 >= argc)
                return false;
            to = argv[++i];
            return true;
        };
        bool ok = true;
        if (a == "--game")
            ok = value(o.game);
        else if (a == "--data-dir")
            ok = value(o.data_dir);
        else if (a == "--pack")
            ok = value(o.pack);
        else if (a == "--mods-folder")
            ok = value(o.mods_folder);
        else if (a == "--mod") {
            std::string m;
            ok = value(m);
            o.mods.push_back(m);
        } else if (a == "--id")
            ok = value(o.id);
        else if (a == "--name")
            ok = value(o.name);
        else if (a == "--version")
            ok = value(o.version);
        else if (a == "--author")
            ok = value(o.author);
        else if (a == "--description")
            ok = value(o.description);
        else if (a == "--zpk")
            ok = value(o.zpk);
        else if (a == "--raw")
            o.raw = true;
        else if (a == "--with-mods")
            o.with_mods = true;
        else if (a == "--verify")
            o.verify = true;
        else if (a == "--clean")
            o.clean = true;
        else if (a == "--quiet")
            o.quiet = true;
        else if (a == "--help" || a == "-h")
            return usage(games, count);
        else if (a.rfind("--", 0) == 0) {
            std::fprintf(stderr, "zmod: unknown option %s\n", a.c_str());
            return usage(games, count);
        } else
            o.words.push_back(a);
        if (!ok) {
            std::fprintf(stderr, "zmod: %s needs a value\n", a.c_str());
            return 2;
        }
    }
    if (o.words.empty())
        return usage(games, count);
    if (o.game.empty() && count == 1)
        o.game = games[0]->id;
    for (int i = 0; i < count; i++)
        if (o.game == games[i]->id)
            c.game = games[i];
    if (!c.game) {
        std::fprintf(stderr, o.game.empty() ? "zmod: give the game with --game\n" : "zmod: no game '%s'\n",
                     o.game.c_str());
        return usage(games, count);
    }
    c.modding = c.game->modding;
    if (!o.data_dir.empty())
        zp_set_data_root(o.data_dir.c_str());
    else
        zp_init("zohar");
    c.main_pack = !o.pack.empty() ? o.pack : user_folder(ZP_PATH_USER_DATA, c.game->id, "/") + c.game->main_pack;
    const std::string &command = o.words[0];
    if (command == "extract")
        return command_extract(c);
    if (command == "diff")
        return command_diff(c);
    if (command == "check")
        return command_check(c);
    if (command == "new")
        return command_new(c);
    if (command == "pack")
        return command_pack(c);
    if (command == "list")
        return command_list(c);
    if (command == "info")
        return command_info(c);
    if (command == "strings")
        return command_strings(c);
    if (command == "recipe")
        return command_recipe(c);
    std::fprintf(stderr, "zmod: no command '%s'\n", command.c_str());
    return usage(games, count);
}
