/* zpack: writes a project data pack or an override pack from files on disk.
 *
 *   zpack <out.zpk> <root folder> <file>...
 *   zpack override <out.zpk> <override folder>
 *
 * Each file is stored under its path relative to the root, with '\' between the parts as the
 * game's paths have it (games/x1/text/main.en.txt under the root games/x1 becomes the key
 * text\main.en.txt). The first form writes a pack of the project kind.
 *
 * The second form packs every file below an override folder (a mod or a translation, see
 * tests/data/x1_translation_sample/README.txt) into one pack of the override kind, which the
 * program mounts like the folder. A file below the top folder "twin" is the path entry of a
 * twin: twin/data/font1.tex becomes the key twin:data\font1.tex. The twins are the only keys
 * with a ':' that the program reads from an override, and every game path begins with the
 * folder data, so no other top folder needs to map back. */
#include "zohar/zfs.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace {

int pack_override(const char *out, const char *folder) {
    namespace fs = std::filesystem;
    const fs::path root = fs::absolute(folder);
    std::error_code ec;
    if (!fs::is_directory(root, ec)) {
        std::fprintf(stderr, "zpack: '%s' is not a folder\n", folder);
        return 1;
    }
    std::vector<fs::path> files;
    for (fs::recursive_directory_iterator it(root, ec), end; !ec && it != end; it.increment(ec))
        if (it->is_regular_file(ec))
            files.push_back(it->path());
    std::sort(files.begin(), files.end());
    const std::string part = std::string(out) + ".tmp";
    ZpkWriter *w = zpk_writer_create(part.c_str(), ZPK_KIND_OVERRIDE, nullptr, 3);
    if (!w) {
        std::fprintf(stderr, "zpack: cannot write '%s'\n", part.c_str());
        return 1;
    }
    for (const fs::path &file : files) {
        std::string key;
        bool first = true, twin = false;
        for (const fs::path &piece : file.lexically_relative(root)) {
            if (first && piece == "twin") {
                twin = true;
                key = "twin:";
            } else {
                if (!first && !(twin && key == "twin:"))
                    key += '\\';
                key += piece.string();
            }
            first = false;
        }
        std::ifstream in(file, std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        if (!in.good() && !in.eof()) {
            std::fprintf(stderr, "zpack: cannot read '%s'\n", file.string().c_str());
            zpk_writer_abort(w);
            return 1;
        }
        if (zpk_writer_add(w, key.c_str(), data.data(), data.size(), 0, 0) != Z_OK) {
            std::fprintf(stderr, "zpack: cannot add '%s'\n", key.c_str());
            zpk_writer_abort(w);
            return 1;
        }
        std::printf("%s\n", key.c_str());
    }
    if (zpk_writer_finish(w) != Z_OK) {
        std::fprintf(stderr, "zpack: cannot finish '%s'\n", part.c_str());
        return 1;
    }
    fs::rename(part, out, ec);
    if (ec) {
        std::fprintf(stderr, "zpack: cannot rename '%s' to '%s'\n", part.c_str(), out);
        return 1;
    }
    std::printf("%s: %zu files\n", out, files.size());
    return 0;
}

} // namespace

int main(int argc, char **argv) {
    if (argc == 4 && !std::strcmp(argv[1], "override"))
        return pack_override(argv[2], argv[3]);
    if (argc < 4) {
        std::fprintf(stderr, "usage: zpack <out.zpk> <root folder> <file>...\n"
                             "       zpack override <out.zpk> <override folder>\n");
        return 2;
    }
    namespace fs = std::filesystem;
    const fs::path root = fs::absolute(argv[2]);
    const std::string out = argv[1];
    const std::string part = out + ".tmp";
    ZpkWriter *w = zpk_writer_create(part.c_str(), ZPK_KIND_PROJECT, nullptr, 3);
    if (!w) {
        std::fprintf(stderr, "zpack: cannot write '%s'\n", part.c_str());
        return 1;
    }
    for (int i = 3; i < argc; i++) {
        const fs::path file = fs::absolute(argv[i]);
        std::ifstream in(file, std::ios::binary);
        if (!in) {
            std::fprintf(stderr, "zpack: cannot read '%s'\n", argv[i]);
            zpk_writer_abort(w);
            return 1;
        }
        std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::string key;
        for (const fs::path &piece : file.lexically_relative(root)) {
            if (!key.empty())
                key += '\\';
            key += piece.string();
        }
        if (key.empty() || key.rfind("..", 0) == 0) {
            std::fprintf(stderr, "zpack: '%s' is not under '%s'\n", argv[i], argv[2]);
            zpk_writer_abort(w);
            return 1;
        }
        if (zpk_writer_add(w, key.c_str(), data.data(), data.size(), 0, 0) != Z_OK) {
            std::fprintf(stderr, "zpack: cannot add '%s'\n", key.c_str());
            zpk_writer_abort(w);
            return 1;
        }
    }
    if (zpk_writer_finish(w) != Z_OK) {
        std::fprintf(stderr, "zpack: cannot finish '%s'\n", part.c_str());
        return 1;
    }
    std::error_code ec;
    fs::rename(part, out, ec);
    if (ec) {
        std::fprintf(stderr, "zpack: cannot rename '%s' to '%s'\n", part.c_str(), out.c_str());
        return 1;
    }
    return 0;
}
