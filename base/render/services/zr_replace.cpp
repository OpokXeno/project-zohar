/* Image replacement: the lookup of the pictures that replace a twin's images by the game path of the
 * twin's file and the image's index, and the dump of the pictures. See zr_image_update_twin in
 * zohar/zr.h and zr_replace.h. */
#include "zr_replace.h"

#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zohar/zr.h"

#include <atomic>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <system_error>
#include <unordered_map>
#include <unordered_set>

/* The coder of the pictures: stb's, kept to this file (the program and the tools have their own copies). */
#define STB_IMAGE_WRITE_STATIC
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>
#define STB_IMAGE_STATIC
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace {

/* The longest side of a replacement, the side every card takes. */
const int kMaxSide = 8192;

int log_channel() {
    static const int channel = zlog_channel("render.textures");
    return channel;
}

/* The file system's name of a picture: the twin's path, a backslash and the picture's name. */
std::string picture_key(const ZrTwinImage &twin) {
    char name[ZR_TWIN_IMAGE_NAME_CHARS];
    zr_twin_image_name(twin.index, name);
    return std::string(twin.path) + ZMOD_FORMS_SUFFIX "\\" + name;
}

/* The key of a companion PNG beside base_key ("<path>.edit\NN.png" + "_n" -> "<path>.edit\NN_n.png"). */
std::string companion_key(const std::string &base_key, const char *suffix) {
    const size_t stem = base_key.size() >= 4 ? base_key.size() - 4 : base_key.size();
    return base_key.substr(0, stem) + suffix + ".png";
}

} // namespace

namespace zr_replace {

struct State {
    std::mutex mutex;
    ZfsSystem *files = nullptr;
    bool lookups = false;       /* a mount above the game's packs holds a .png file */
    bool has_n = false;         /* a mount holds a *_n.png normal map */
    bool has_r = false;         /* a mount holds a *_r.png roughness map */
    bool has_m = false;         /* a mount holds a *_m.png metallic map */
    bool has_orm = false;       /* a mount holds a *_orm.png packed ORM map */
    bool has_h = false;         /* a mount holds a *_h.png height map */
    std::atomic<bool> is_active{false};
    std::atomic<bool> has_pbr{false};
    std::filesystem::path dump; /* the dump's folder, empty for none */
    std::unordered_set<std::string> dumped;
    /* The replacements in use by name, the names that have none (whole picture or individual
     * companion keys missing or refused), and diffuse keys missing/refused where companions exist. */
    std::unordered_map<std::string, std::weak_ptr<const Picture>> found;
    std::unordered_set<std::string> none;
    std::unordered_set<std::string> base_none;
    bool unnamed_told = false; /* the log said once that an image without a path is left alone */
};

State *create() {
    return new State();
}

void destroy(State *s) {
    delete s;
}

void set_files(State *s, ZfsSystem *files) {
    const bool lookups = files && zfs_has_extension(files, ".png", ZFS_OVERRIDE_PRIORITY);
    const bool has_n = lookups && zfs_has_extension(files, "_n.png", ZFS_OVERRIDE_PRIORITY);
    const bool has_r = lookups && zfs_has_extension(files, "_r.png", ZFS_OVERRIDE_PRIORITY);
    const bool has_m = lookups && zfs_has_extension(files, "_m.png", ZFS_OVERRIDE_PRIORITY);
    const bool has_orm = lookups && zfs_has_extension(files, "_orm.png", ZFS_OVERRIDE_PRIORITY);
    const bool has_h = lookups && zfs_has_extension(files, "_h.png", ZFS_OVERRIDE_PRIORITY);
    std::lock_guard<std::mutex> lock(s->mutex);
    s->files = files;
    s->lookups = lookups;
    s->has_n = has_n;
    s->has_r = has_r;
    s->has_m = has_m;
    s->has_orm = has_orm;
    s->has_h = has_h;
    s->has_pbr.store(has_n || has_r || has_m || has_orm || has_h, std::memory_order_release);
    s->is_active.store(lookups || !s->dump.empty(), std::memory_order_release);
    s->found.clear();
    s->none.clear();
    s->base_none.clear();
    zlog_write(log_channel(), ZLOG_INFO,
               lookups ? "image replacements: looked up by path" : "image replacements: none mounted");
}

void set_dump(State *s, const char *folder) {
    std::lock_guard<std::mutex> lock(s->mutex);
    s->dump.clear();
    s->dumped.clear();
    if (folder && *folder) {
        s->dump = folder;
        zlog_write(log_channel(), ZLOG_INFO, "the images of the twins are dumped to %s", folder);
    }
    s->is_active.store(s->lookups || !s->dump.empty(), std::memory_order_release);
}

bool active(const State *s) {
    return s && s->is_active.load(std::memory_order_acquire);
}

bool has_pbr_maps(const State *s) {
    return s && s->has_pbr.load(std::memory_order_acquire);
}

namespace {

/* The replacement named name, or null when no mount holds one or it is refused (with a log line). */
std::shared_ptr<Picture> load(ZfsSystem *files, const std::string &name, int width, int height, bool keeps) {
    ZfsFile *file = zfs_open(files, name.c_str());
    if (!file)
        return nullptr;
    const int64_t size = zfs_size(file);
    std::vector<uint8_t> bytes(size > 0 && size < (int64_t(1) << 31) ? static_cast<size_t>(size) : 0);
    const int read = bytes.empty() ? Z_ERROR_FORMAT : zfs_read(file, 0, bytes.data(), size);
    zfs_close(file);
    const int length = static_cast<int>(bytes.size());
    int w = 0, h = 0, channels = 0;
    const char *why = nullptr;
    char text[160] = "it is not a PNG picture";
    if (read != Z_OK ||
        zr_image_check_replacement(bytes.data(), bytes.size(), width, height, nullptr, text, sizeof(text)) != Z_OK)
        why = text;
    uint8_t *pixels = why ? nullptr : stbi_load_from_memory(bytes.data(), length, &w, &h, &channels, 4);
    if (!why && !pixels)
        why = "it cannot be decoded";
    if (why) {
        zlog_write(log_channel(), ZLOG_WARN, "the image replacement %s is refused: %s", name.c_str(), why);
        return nullptr;
    }
    auto picture = std::make_shared<Picture>();
    picture->width = w;
    picture->height = h;
    picture->scale = w / width;
    picture->rgba.assign(pixels, pixels + static_cast<size_t>(w) * h * 4);
    stbi_image_free(pixels);
    for (size_t i = 3; i < picture->rgba.size(); i += 4)
        picture->rgba[i] = zr_image_alpha_from_png(picture->rgba[i], keeps);
    return picture;
}

/* A linear companion PBR data PNG named name (8-bit 1- to 4-channel, expanded to RGBA8 with
 * alpha preserved verbatim — no PS2 0..128 alpha remapping), or null when no mount holds one or
 * it is refused (with a log line). */
std::shared_ptr<Picture> load_data_png(ZfsSystem *files, const std::string &name, int width, int height) {
    ZfsFile *file = zfs_open(files, name.c_str());
    if (!file)
        return nullptr;
    const int64_t size = zfs_size(file);
    std::vector<uint8_t> bytes(size > 0 && size < (int64_t(1) << 31) ? static_cast<size_t>(size) : 0);
    const int read = bytes.empty() ? Z_ERROR_FORMAT : zfs_read(file, 0, bytes.data(), size);
    zfs_close(file);
    const int length = static_cast<int>(bytes.size());
    int w = 0, h = 0, channels = 0;
    char text[160] = "";
    if (read != Z_OK ||
        zr_image_check_companion(bytes.data(), bytes.size(), width, height, nullptr, text, sizeof(text)) != Z_OK) {
        if (!text[0])
            std::snprintf(text, sizeof(text), "it is not a PNG picture");
    }
    uint8_t *pixels = text[0] ? nullptr : stbi_load_from_memory(bytes.data(), length, &w, &h, &channels, 4);
    if (!text[0] && !pixels)
        std::snprintf(text, sizeof(text), "it cannot be decoded");
    if (text[0]) {
        zlog_write(log_channel(), ZLOG_WARN, "the companion map %s is refused: %s", name.c_str(), text);
        return nullptr;
    }
    auto picture = std::make_shared<Picture>();
    picture->width = w;
    picture->height = h;
    picture->scale = w / width;
    picture->rgba.assign(pixels, pixels + static_cast<size_t>(w) * h * 4);
    stbi_image_free(pixels);
    return picture;
}

/* Writes a picture into the dump's folder of its twin's path, with its line in the folder's index,
 * unless the folder has the picture already. */
void dump_picture(const std::filesystem::path &root, const ZrTwinImage &twin, int width, int height,
                  const uint8_t *rgba) {
    char name[ZR_TWIN_IMAGE_NAME_CHARS];
    zr_twin_image_name(twin.index, name);
    const std::filesystem::path folder = root / twin_folder(twin.path);
    const std::filesystem::path file = folder / name;
    std::error_code ec;
    if (std::filesystem::exists(file, ec))
        return;
    std::filesystem::create_directories(folder, ec);
    if (zr_image_write_png(file.string().c_str(), width, height, rgba) != Z_OK) {
        zlog_write(log_channel(), ZLOG_WARN, "the image %s cannot be written", file.string().c_str());
        return;
    }
    if (std::FILE *index = std::fopen((folder / "index.txt").string().c_str(), "ab")) {
        std::fprintf(index, "%s %d x %d%s%s%s\n", name, width, height, twin.window ? " " : "",
                     twin.window ? twin.window : "",
                     zr_image_png_keeps_alpha(rgba, width, height) ? " alpha 0-255 as the console's, 128 opaque" : "");
        std::fclose(index);
    }
}

} // namespace

std::shared_ptr<Picture> pack_pbr_rmh(const Picture *roughness, const Picture *metallic, const Picture *orm,
                                      const Picture *height) {
    auto valid = [](const Picture *p) {
        return p && p->width > 0 && p->height > 0 &&
               p->rgba.size() >= static_cast<size_t>(p->width) * static_cast<size_t>(p->height) * 4;
    };
    const Picture *r_src = valid(roughness) ? roughness : nullptr;
    const Picture *m_src = valid(metallic) ? metallic : nullptr;
    const Picture *orm_src = valid(orm) ? orm : nullptr;
    const Picture *h_src = valid(height) ? height : nullptr;

    const Picture *rough_map = r_src ? r_src : orm_src;
    const int rough_ch = r_src ? 0 : 1; /* _r uses R (0); _orm uses G (1) */
    const Picture *metal_map = m_src ? m_src : orm_src;
    const int metal_ch = m_src ? 0 : 2; /* _m uses R (0); _orm uses B (2) */

    uint8_t flags = ZR_PBR_RMH_NONE;
    if (rough_map)
        flags |= ZR_PBR_RMH_HAS_ROUGHNESS;
    if (metal_map)
        flags |= ZR_PBR_RMH_HAS_METALLIC;
    if (h_src)
        flags |= ZR_PBR_RMH_HAS_HEIGHT;
    if (flags == ZR_PBR_RMH_NONE)
        return nullptr;

    int dst_w = 0, dst_h = 0, dst_scale = 1;
    for (const Picture *src : {rough_map, metal_map, h_src}) {
        if (src && (src->width > dst_w || (src->width == dst_w && src->height > dst_h))) {
            dst_w = src->width;
            dst_h = src->height;
            dst_scale = src->scale > 0 ? src->scale : 1;
        }
    }
    if (dst_w <= 0 || dst_h <= 0)
        return nullptr;

    auto out = std::make_shared<Picture>();
    out->width = dst_w;
    out->height = dst_h;
    out->scale = dst_scale;
    out->rgba.resize(static_cast<size_t>(dst_w) * static_cast<size_t>(dst_h) * 4);

    const bool same_size = (!rough_map || (rough_map->width == dst_w && rough_map->height == dst_h)) &&
                           (!metal_map || (metal_map->width == dst_w && metal_map->height == dst_h)) &&
                           (!h_src || (h_src->width == dst_w && h_src->height == dst_h));

    if (same_size) {
        const size_t count = static_cast<size_t>(dst_w) * static_cast<size_t>(dst_h);
        uint8_t *dst = out->rgba.data();
        const uint8_t *rp = rough_map ? rough_map->rgba.data() : nullptr;
        const uint8_t *mp = metal_map ? metal_map->rgba.data() : nullptr;
        const uint8_t *hp = h_src ? h_src->rgba.data() : nullptr;
        for (size_t i = 0; i < count; i++) {
            const size_t off = i * 4;
            dst[off + 0] = rp ? rp[off + rough_ch] : 255u;
            dst[off + 1] = mp ? mp[off + metal_ch] : 0u;
            dst[off + 2] = hp ? hp[off + 0] : 255u;
            dst[off + 3] = flags;
        }
    } else {
        auto sample_channel = [dst_w, dst_h](const Picture *src, int ch, int x, int y, uint8_t fallback) -> uint8_t {
            if (!src)
                return fallback;
            const int sx = src->width == dst_w ? x : static_cast<int>((static_cast<int64_t>(x) * src->width) / dst_w);
            const int sy =
                src->height == dst_h ? y : static_cast<int>((static_cast<int64_t>(y) * src->height) / dst_h);
            return src->rgba[(static_cast<size_t>(sy) * static_cast<size_t>(src->width) + static_cast<size_t>(sx)) * 4 +
                             static_cast<size_t>(ch)];
        };
        uint8_t *dst = out->rgba.data();
        for (int y = 0; y < dst_h; y++) {
            for (int x = 0; x < dst_w; x++) {
                const size_t off = (static_cast<size_t>(y) * static_cast<size_t>(dst_w) + static_cast<size_t>(x)) * 4;
                dst[off + 0] = sample_channel(rough_map, rough_ch, x, y, 255u);
                dst[off + 1] = sample_channel(metal_map, metal_ch, x, y, 0u);
                dst[off + 2] = sample_channel(h_src, 0, x, y, 255u);
                dst[off + 3] = flags;
            }
        }
    }
    return out;
}

std::shared_ptr<const Picture> find(State *s, int width, int height, const uint8_t *rgba, const ZrTwinImage *twin) {
    if (!active(s) || width <= 0 || height <= 0 || !rgba)
        return nullptr;
    if (!twin || !twin->path || !*twin->path || twin->index < 0) {
        std::lock_guard<std::mutex> lock(s->mutex);
        if (!s->unnamed_told)
            zlog_write(log_channel(), ZLOG_INFO,
                       "an image of %d x %d (%s) comes from a twin whose game path is not known: such images are "
                       "neither replaced nor dumped",
                       width, height, twin && twin->window ? twin->window : "");
        s->unnamed_told = true;
        return nullptr;
    }
    const std::string name = picture_key(*twin);
    std::lock_guard<std::mutex> lock(s->mutex);
    if (!s->dump.empty() && s->dumped.insert(name).second)
        dump_picture(s->dump, *twin, width, height, rgba);
    if (!s->lookups || s->none.count(name))
        return nullptr;
    auto at = s->found.find(name);
    if (at != s->found.end())
        if (std::shared_ptr<const Picture> kept = at->second.lock())
            return kept;
    std::shared_ptr<Picture> picture =
        s->base_none.count(name)
            ? nullptr
            : load(s->files, name, width, height, zr_image_png_keeps_alpha(rgba, width, height));
    if (has_pbr_maps(s)) {
        auto load_companion = [&](bool enabled, const char *suffix) -> std::shared_ptr<Picture> {
            if (!enabled)
                return nullptr;
            const std::string key = companion_key(name, suffix);
            if (s->none.count(key))
                return nullptr;
            std::shared_ptr<Picture> map = load_data_png(s->files, key, width, height);
            if (!map)
                s->none.insert(key);
            return map;
        };
        std::shared_ptr<Picture> normal = load_companion(s->has_n, "_n");
        std::shared_ptr<Picture> roughness = load_companion(s->has_r, "_r");
        std::shared_ptr<Picture> metallic = load_companion(s->has_m, "_m");
        std::shared_ptr<Picture> orm = (!roughness || !metallic) ? load_companion(s->has_orm, "_orm") : nullptr;
        std::shared_ptr<Picture> height_map = load_companion(s->has_h, "_h");
        std::shared_ptr<Picture> pbr_rmh = pack_pbr_rmh(roughness.get(), metallic.get(), orm.get(), height_map.get());
        if (normal || pbr_rmh) {
            if (!picture) {
                s->base_none.insert(name);
                picture = std::make_shared<Picture>();
            }
            picture->normal = std::move(normal);
            picture->pbr_rmh = std::move(pbr_rmh);
        }
    }
    if (picture)
        s->found[name] = picture;
    else
        s->none.insert(name);
    return picture;
}

std::filesystem::path twin_folder(const char *path) {
    /* The place of a picture in the layout of a mod folder, without the picture's name. */
    char place[2048];
    const std::string key = std::string(path ? path : "") + ZMOD_FORMS_SUFFIX "\\00.png";
    zmod_path_of_key(key.c_str(), ZMOD_KIND_TEXTURES, place, sizeof(place));
    std::string relative = place;
    const size_t slash = relative.rfind('/');
    relative = slash == std::string::npos ? std::string() : relative.substr(0, slash);
    for (char &ch : relative)
        if (ch == ':')
            ch = '/';
    return std::filesystem::path(relative);
}

} // namespace zr_replace

void zr_twin_image_name(int index, char name[ZR_TWIN_IMAGE_NAME_CHARS]) {
    std::snprintf(name, ZR_TWIN_IMAGE_NAME_CHARS, "%02d.png", index < 0 ? 0 : index);
}

bool zr_image_png_keeps_alpha(const void *rgba, int width, int height) {
    const uint8_t *p = static_cast<const uint8_t *>(rgba);
    const size_t count = p && width > 0 && height > 0 ? static_cast<size_t>(width) * height : 0;
    for (size_t i = 0; i < count; i++)
        if (p[i * 4 + 3] > 128)
            return true;
    return false;
}

uint8_t zr_image_alpha_from_png(uint8_t alpha, bool keeps) {
    if (keeps)
        return alpha;
    return static_cast<uint8_t>((alpha * 128 + 127) / 255);
}

uint8_t zr_image_alpha_to_png(uint8_t alpha, bool keeps) {
    if (keeps)
        return alpha;
    const int value = (alpha * 255 + 64) / 128;
    return static_cast<uint8_t>(value < 255 ? value : 255);
}

int zr_image_write_png(const char *path, int width, int height, const void *rgba) {
    if (!path || width <= 0 || height <= 0 || !rgba)
        return Z_ERROR_INVALID_ARGUMENT;
    std::vector<uint8_t> pixels(static_cast<const uint8_t *>(rgba),
                                static_cast<const uint8_t *>(rgba) + static_cast<size_t>(width) * height * 4);
    const bool keeps = zr_image_png_keeps_alpha(rgba, width, height);
    for (size_t i = 3; i < pixels.size(); i += 4)
        pixels[i] = zr_image_alpha_to_png(pixels[i], keeps);
    return stbi_write_png(path, width, height, 4, pixels.data(), width * 4) ? Z_OK : Z_ERROR_IO;
}

int zr_image_write_png_as_is(const char *path, int width, int height, const void *rgba) {
    if (!path || width <= 0 || height <= 0 || !rgba)
        return Z_ERROR_INVALID_ARGUMENT;
    return stbi_write_png(path, width, height, 4, rgba, width * 4) ? Z_OK : Z_ERROR_IO;
}

int zr_image_read_png(const void *png, size_t size, int *width, int *height, int *channels, bool *sixteen,
                      uint8_t **rgba) {
    if (!png || !width || !height || !rgba || size == 0 || size > 0x7FFFFFFFu)
        return Z_ERROR_INVALID_ARGUMENT;
    const stbi_uc *bytes = static_cast<const stbi_uc *>(png);
    const int length = static_cast<int>(size);
    int w = 0, h = 0, n = 0;
    if (!stbi_info_from_memory(bytes, length, &w, &h, &n))
        return Z_ERROR_FORMAT;
    if (channels)
        *channels = n;
    if (sixteen)
        *sixteen = stbi_is_16_bit_from_memory(bytes, length) != 0;
    *rgba = stbi_load_from_memory(bytes, length, &w, &h, &n, 4);
    if (!*rgba)
        return Z_ERROR_FORMAT;
    *width = w;
    *height = h;
    return Z_OK;
}

void zr_image_free_png(uint8_t *rgba) {
    stbi_image_free(rgba);
}

int zr_image_check_replacement(const void *png, size_t size, int width, int height, int *scale, char *why,
                               size_t why_size) {
    char text[160] = "";
    int w = 0, h = 0, channels = 0;
    const stbi_uc *bytes = static_cast<const stbi_uc *>(png);
    const int length = size < 0x7FFFFFFFu ? static_cast<int>(size) : 0;
    if (!png || length == 0 || width <= 0 || height <= 0 || !stbi_info_from_memory(bytes, length, &w, &h, &channels))
        std::snprintf(text, sizeof(text), "it is not a PNG picture");
    else if (stbi_is_16_bit_from_memory(bytes, length))
        std::snprintf(text, sizeof(text), "it has 16 bits per channel, not 8");
    else if (channels != 4)
        std::snprintf(text, sizeof(text), "it has %d channels, not the 4 of RGBA", channels);
    else if (w % width != 0 || h % height != 0 || w / width != h / height)
        std::snprintf(text, sizeof(text), "it is %d x %d, not %d x %d times one whole factor on both sides", w, h,
                      width, height);
    else if (w > kMaxSide || h > kMaxSide)
        std::snprintf(text, sizeof(text), "it is %d x %d, more than %d on a side", w, h, kMaxSide);
    if (text[0]) {
        if (why && why_size)
            std::snprintf(why, why_size, "%s", text);
        return Z_ERROR_FORMAT;
    }
    if (scale)
        *scale = w / width;
    return Z_OK;
}

int zr_image_check_companion(const void *png, size_t size, int width, int height, int *scale, char *why,
                             size_t why_size) {
    char text[160] = "";
    int w = 0, h = 0, channels = 0;
    const stbi_uc *bytes = static_cast<const stbi_uc *>(png);
    const int length = size < 0x7FFFFFFFu ? static_cast<int>(size) : 0;
    if (!png || length == 0 || width <= 0 || height <= 0 || !stbi_info_from_memory(bytes, length, &w, &h, &channels))
        std::snprintf(text, sizeof(text), "it is not a PNG picture");
    else if (stbi_is_16_bit_from_memory(bytes, length))
        std::snprintf(text, sizeof(text), "it has 16 bits per channel, not 8");
    else if (channels < 1 || channels > 4)
        std::snprintf(text, sizeof(text), "it has %d channels, expected 1 to 4", channels);
    else if (w <= 0 || h <= 0 || w % width != 0 || h % height != 0 || w / width != h / height)
        std::snprintf(text, sizeof(text), "it is %d x %d, not %d x %d times one whole factor on both sides", w, h,
                      width, height);
    else if (w > kMaxSide || h > kMaxSide)
        std::snprintf(text, sizeof(text), "it is %d x %d, more than %d on a side", w, h, kMaxSide);
    if (text[0]) {
        if (why && why_size)
            std::snprintf(why, why_size, "%s", text);
        return Z_ERROR_FORMAT;
    }
    if (scale)
        *scale = w / width;
    return Z_OK;
}
