/* zpack: writes a project data pack from files on disk.
 *
 *   zpack <out.zpk> <root folder> <file>...
 *
 * Each file is stored under its path relative to the root, with '\' between the parts as the
 * game's paths have it (games/x1/text/main.en.txt under the root games/x1 becomes the key
 * text\main.en.txt). The pack is of the project kind. */
#include "zohar/zfs.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

int main(int argc, char **argv) {
    if (argc < 4) {
        std::fprintf(stderr, "usage: zpack <out.zpk> <root folder> <file>...\n");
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
