/* Image replacement: the lookup of the pictures that replace a twin's images by the game path of the
 * twin's file and the image's index, and the dump of the pictures. See zr_image_update_twin in
 * zohar/zr.h and zr_replace.h. */
#include "zr_replace.h"

#include "zohar/zlog.h"
#include "zohar/zmod.h"
#include "zohar/zr.h"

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

} // namespace

namespace zr_replace {

struct State {
    std::mutex mutex;
    ZfsSystem *files = nullptr;
    bool lookups = false;       /* a mount above the game's packs holds a .png file */
    std::filesystem::path dump; /* the dump's folder, empty for none */
    std::unordered_set<std::string> dumped;
    /* The replacements in use by name, and the names that have none (missing or refused). */
    std::unordered_map<std::string, std::weak_ptr<const Picture>> found;
    std::unordered_set<std::string> none;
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
    std::lock_guard<std::mutex> lock(s->mutex);
    s->files = files;
    s->lookups = lookups;
    s->found.clear();
    s->none.clear();
    zlog_write(log_channel(), ZLOG_INFO,
               lookups ? "image replacements: looked up by path" : "image replacements: none mounted");
}

void set_dump(State *s, const char *folder) {
    std::lock_guard<std::mutex> lock(s->mutex);
    s->dump.clear();
    s->dumped.clear();
    if (!folder || !*folder)
        return;
    s->dump = folder;
    zlog_write(log_channel(), ZLOG_INFO, "the images of the twins are dumped to %s", folder);
}

bool active(const State *s) {
    return s && (s->lookups || !s->dump.empty());
}

namespace {

/* The replacement named name, or null when no mount holds one or it is refused (with a log line). */
std::shared_ptr<const Picture> load(ZfsSystem *files, const std::string &name, int width, int height, bool keeps) {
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
    std::shared_ptr<const Picture> picture =
        load(s->files, name, width, height, zr_image_png_keeps_alpha(rgba, width, height));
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
