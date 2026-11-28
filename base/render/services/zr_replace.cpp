/* Image replacement: the content key of a twin's picture, the lookup of the pictures that replace it
 * and the dump of the pictures. See zr_image_update_twin in zohar/zr.h and zr_replace.h. */
#include "zr_replace.h"

#include "zohar/zlog.h"
#include "zohar/zr.h"

#include <xxhash.h>

#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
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
const char kFolder[] = "textures";

int log_channel() {
    static const int channel = zlog_channel("render.textures");
    return channel;
}

/* A field of the dump's index: as it is, or quoted when it holds a comma, a quote or a line end. */
std::string csv_field(const char *text) {
    const std::string s = text ? text : "";
    if (s.find_first_of(",\"\r\n") == std::string::npos)
        return s;
    std::string quoted = "\"";
    for (char ch : s) {
        if (ch == '"')
            quoted += '"';
        quoted += ch == '\r' || ch == '\n' ? ' ' : ch;
    }
    return quoted + "\"";
}

} // namespace

namespace zr_replace {

struct State {
    std::mutex mutex;
    ZfsSystem *files = nullptr;
    bool lookups = false; /* a mount holds keys below textures\ */
    std::string dump;     /* the dump's textures folder with its separator, empty for none */
    std::FILE *index = nullptr;
    std::unordered_set<std::string> dumped;
    /* The replacements in use by key, and the keys that have none (missing or refused). */
    std::unordered_map<std::string, std::weak_ptr<const Picture>> found;
    std::unordered_set<std::string> none;
};

State *create() {
    return new State();
}

void destroy(State *s) {
    if (!s)
        return;
    if (s->index)
        std::fclose(s->index);
    delete s;
}

void set_files(State *s, ZfsSystem *files) {
    const bool lookups = files && zfs_has_folder(files, kFolder);
    std::lock_guard<std::mutex> lock(s->mutex);
    s->files = files;
    s->lookups = lookups;
    s->found.clear();
    s->none.clear();
    zlog_write(log_channel(), ZLOG_INFO,
               lookups ? "image replacements: looked up below textures\\" : "image replacements: none mounted");
}

void set_dump(State *s, const char *folder) {
    namespace stdfs = std::filesystem;
    std::lock_guard<std::mutex> lock(s->mutex);
    if (s->index)
        std::fclose(s->index);
    s->index = nullptr;
    s->dump.clear();
    s->dumped.clear();
    if (!folder || !*folder)
        return;
    const stdfs::path where = stdfs::path(folder) / kFolder;
    std::error_code ec;
    stdfs::create_directories(where, ec);
    const std::string index_path = (where / "index.csv").string();
    /* The keys an earlier run wrote are not written again. */
    bool fresh = true;
    if (std::FILE *old = std::fopen(index_path.c_str(), "rb")) {
        char line[1024];
        while (std::fgets(line, sizeof(line), old)) {
            fresh = false;
            if (std::strlen(line) > 32 && line[32] == ',')
                s->dumped.insert(std::string(line, 32));
        }
        std::fclose(old);
    }
    s->index = std::fopen(index_path.c_str(), "ab");
    if (!s->index) {
        zlog_write(log_channel(), ZLOG_ERROR, "the images cannot be dumped: %s cannot be written", index_path.c_str());
        return;
    }
    if (fresh)
        std::fputs("key,width,height,origin\n", s->index);
    s->dump = where.string() + "/";
    zlog_write(log_channel(), ZLOG_INFO, "the images of the twins are dumped to %s", where.string().c_str());
}

bool active(const State *s) {
    return s && (s->lookups || !s->dump.empty());
}

namespace {

/* The replacement of key, or null when no mount holds one or it is refused (with a log line). */
std::shared_ptr<const Picture> load(ZfsSystem *files, const char *key, int width, int height) {
    const std::string name = std::string(kFolder) + "\\" + key + ".png";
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
    char text[160];
    if (read != Z_OK || !stbi_info_from_memory(bytes.data(), length, &w, &h, &channels))
        why = "it is not a PNG picture";
    else if (stbi_is_16_bit_from_memory(bytes.data(), length))
        why = "it has 16 bits per channel, not 8";
    else if (channels != 4) {
        std::snprintf(text, sizeof(text), "it has %d channels, not the 4 of RGBA", channels);
        why = text;
    } else if (w % width != 0 || h % height != 0 || w / width != h / height) {
        std::snprintf(text, sizeof(text), "it is %d x %d, not %d x %d times one whole factor on both sides", w, h,
                      width, height);
        why = text;
    } else if (w > kMaxSide || h > kMaxSide) {
        std::snprintf(text, sizeof(text), "it is %d x %d, more than %d on a side", w, h, kMaxSide);
        why = text;
    }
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
        picture->rgba[i] = zr_image_alpha_from_png(picture->rgba[i]);
    return picture;
}

} // namespace

std::shared_ptr<const Picture> find(State *s, int width, int height, const uint8_t *rgba, const char *origin) {
    if (!active(s) || width <= 0 || height <= 0 || !rgba)
        return nullptr;
    char key[ZR_IMAGE_KEY_CHARS];
    zr_image_key(width, height, rgba, key);
    std::lock_guard<std::mutex> lock(s->mutex);
    if (!s->dump.empty() && s->dumped.insert(key).second) {
        const std::string path = s->dump + key + ".png";
        if (zr_image_write_png(path.c_str(), width, height, rgba) == Z_OK) {
            std::fprintf(s->index, "%s,%d,%d,%s\n", key, width, height, csv_field(origin).c_str());
            std::fflush(s->index);
        } else {
            zlog_write(log_channel(), ZLOG_WARN, "the image %s cannot be written", path.c_str());
        }
    }
    if (!s->lookups || s->none.count(key))
        return nullptr;
    auto at = s->found.find(key);
    if (at != s->found.end())
        if (std::shared_ptr<const Picture> kept = at->second.lock())
            return kept;
    std::shared_ptr<const Picture> picture = load(s->files, key, width, height);
    if (picture)
        s->found[key] = picture;
    else
        s->none.insert(key);
    return picture;
}

} // namespace zr_replace

void zr_image_key(int width, int height, const void *rgba, char key[ZR_IMAGE_KEY_CHARS]) {
    uint8_t head[13];
    for (int i = 0; i < 4; i++) {
        head[i] = static_cast<uint8_t>(static_cast<uint32_t>(width) >> (8 * i));
        head[4 + i] = static_cast<uint8_t>(static_cast<uint32_t>(height) >> (8 * i));
    }
    std::memcpy(head + 8, "RGBA8", 5);
    XXH3_state_t *state = XXH3_createState();
    XXH3_128bits_reset(state);
    XXH3_128bits_update(state, head, sizeof(head));
    if (width > 0 && height > 0 && rgba)
        XXH3_128bits_update(state, rgba, static_cast<size_t>(width) * static_cast<size_t>(height) * 4);
    XXH128_canonical_t canonical;
    XXH128_canonicalFromHash(&canonical, XXH3_128bits_digest(state));
    XXH3_freeState(state);
    static const char kHex[] = "0123456789abcdef";
    for (int i = 0; i < 16; i++) {
        key[2 * i] = kHex[canonical.digest[i] >> 4];
        key[2 * i + 1] = kHex[canonical.digest[i] & 15];
    }
    key[32] = 0;
}

uint8_t zr_image_alpha_from_png(uint8_t alpha) {
    return static_cast<uint8_t>((alpha * 128 + 127) / 255);
}

uint8_t zr_image_alpha_to_png(uint8_t alpha) {
    const int value = (alpha * 255 + 64) / 128;
    return static_cast<uint8_t>(value < 255 ? value : 255);
}

int zr_image_write_png(const char *path, int width, int height, const void *rgba) {
    if (!path || width <= 0 || height <= 0 || !rgba)
        return Z_ERROR_INVALID_ARGUMENT;
    std::vector<uint8_t> pixels(static_cast<const uint8_t *>(rgba),
                                static_cast<const uint8_t *>(rgba) + static_cast<size_t>(width) * height * 4);
    for (size_t i = 3; i < pixels.size(); i += 4)
        pixels[i] = zr_image_alpha_to_png(pixels[i]);
    return stbi_write_png(path, width, height, 4, pixels.data(), width * 4) ? Z_OK : Z_ERROR_IO;
}
