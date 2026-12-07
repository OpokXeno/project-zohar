/* zimgcmp: compares a port picture with a reference picture and reports the picture metric. */
#include "compare.h"

#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_ONLY_BMP
#include <stb_image.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

static int usage() {
    std::fprintf(stderr, "usage: zimgcmp <picture> <reference> [options]\n"
                         "  --mask <file>       leave out the pixels that are black in this picture\n"
                         "  --diff <file.png>   write a picture that marks the differing pixels\n"
                         "  --side <file.png>   write the reference, the picture and the difference side by side\n"
                         "  --offset <dx,dy>    compare the picture's pixel (x+dx, y+dy) with the reference's (x, y):\n"
                         "                      a picture drawn one line lower than the reference takes 0,1.\n"
                         "                      Pixels whose partner lies outside the picture are left out\n"
                         "  --json              print the result as one JSON object\n"
                         "  --channel <n>       channel difference that makes a pixel differ (default 8)\n"
                         "  --share <percent>   allowed share of differing pixels (default 0.5)\n"
                         "  --cluster <n>       allowed size of the largest group (default 64)\n"
                         "  --mean <x>          allowed mean error (default 1.0)\n"
                         "exit status: 0 pass, 1 fail, 2 bad input\n");
    return 2;
}

int main(int argc, char **argv) {
    if (argc < 3)
        return usage();
    imgcmp::Thresholds thresholds;
    const char *mask_path = nullptr, *diff_path = nullptr, *side_path = nullptr;
    int dx = 0, dy = 0;
    bool json = false;
    for (int i = 3; i < argc; i++) {
        if (!std::strcmp(argv[i], "--json")) {
            json = true;
            continue;
        }
        if (i + 1 >= argc)
            return usage();
        if (!std::strcmp(argv[i], "--offset")) {
            if (std::sscanf(argv[++i], "%d,%d", &dx, &dy) != 2)
                return usage();
        } else if (!std::strcmp(argv[i], "--side"))
            side_path = argv[++i];
        else if (!std::strcmp(argv[i], "--mask"))
            mask_path = argv[++i];
        else if (!std::strcmp(argv[i], "--diff"))
            diff_path = argv[++i];
        else if (!std::strcmp(argv[i], "--channel"))
            thresholds.channel_difference = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--share"))
            thresholds.differing_share = std::atof(argv[++i]) / 100.0;
        else if (!std::strcmp(argv[i], "--cluster"))
            thresholds.largest_cluster = std::atoi(argv[++i]);
        else if (!std::strcmp(argv[i], "--mean"))
            thresholds.mean_error = std::atof(argv[++i]);
        else
            return usage();
    }
    struct StbiImage {
        stbi_uc *data = nullptr;
        ~StbiImage() { stbi_image_free(data); }
    };
    int aw, ah, bw, bh, n;
    StbiImage a{stbi_load(argv[1], &aw, &ah, &n, 3)};
    StbiImage b{stbi_load(argv[2], &bw, &bh, &n, 3)};
    if (!a.data || !b.data) {
        std::fprintf(stderr, "zimgcmp: cannot read '%s'\n", !a.data ? argv[1] : argv[2]);
        return 2;
    }
    if (aw != bw || ah != bh) {
        std::fprintf(stderr, "zimgcmp: sizes differ: %dx%d and %dx%d\n", aw, ah, bw, bh);
        return 2;
    }
    StbiImage mask;
    if (mask_path) {
        int mw, mh;
        mask.data = stbi_load(mask_path, &mw, &mh, &n, 1);
        if (!mask.data || mw != aw || mh != ah) {
            std::fprintf(stderr, "zimgcmp: the mask cannot be read or has another size\n");
            return 2;
        }
    }
    /* The picture moved onto the reference, and the pixels it cannot cover left out. */
    std::vector<uint8_t> moved, valid;
    imgcmp::align(a.data, aw, ah, 3, dx, dy, moved, valid);
    if (mask.data)
        for (size_t i = 0; i < valid.size(); i++)
            valid[i] = mask.data[i] ? valid[i] : 0;
    std::vector<uint8_t> diff;
    const bool want_diff = diff_path || side_path;
    imgcmp::Result r =
        imgcmp::compare(moved.data(), b.data, aw, ah, 3, valid.data(), thresholds, want_diff ? &diff : nullptr);
    if (json) {
        std::printf("{\"compared_pixels\": %llu, \"differing_pixels\": %llu, \"differing_share\": %.6f, "
                    "\"largest_cluster\": %d, \"mean_error\": %.4f, \"pass\": %s, \"offset\": [%d, %d], "
                    "\"allowed\": {\"channel\": %d, \"share\": %.6f, \"cluster\": %d, \"mean\": %.4f}}\n",
                    static_cast<unsigned long long>(r.compared_pixels),
                    static_cast<unsigned long long>(r.differing_pixels), r.differing_share, r.largest_cluster,
                    r.mean_error, r.pass ? "true" : "false", dx, dy, thresholds.channel_difference,
                    thresholds.differing_share, thresholds.largest_cluster, thresholds.mean_error);
    } else {
        std::printf("compared pixels:  %llu\n", static_cast<unsigned long long>(r.compared_pixels));
        std::printf("differing pixels: %llu (%.4f%%, allowed %.4f%%)\n",
                    static_cast<unsigned long long>(r.differing_pixels), r.differing_share * 100.0,
                    thresholds.differing_share * 100.0);
        std::printf("largest cluster:  %d (allowed %d)\n", r.largest_cluster, thresholds.largest_cluster);
        std::printf("mean error:       %.4f (allowed %.4f)\n", r.mean_error, thresholds.mean_error);
        std::printf("result:           %s\n", r.pass ? "pass" : "fail");
    }
    if (diff_path && !stbi_write_png(diff_path, aw, ah, 3, diff.data(), aw * 3)) {
        std::fprintf(stderr, "zimgcmp: cannot write '%s'\n", diff_path);
        return 2;
    }
    if (side_path) {
        /* Reference, picture (moved), difference: three pictures in one row. */
        const size_t row = static_cast<size_t>(aw) * 3;
        std::vector<uint8_t> side(row * 3 * static_cast<size_t>(ah));
        for (int y = 0; y < ah; y++) {
            uint8_t *out = &side[static_cast<size_t>(y) * row * 3];
            std::memcpy(out, b.data + static_cast<size_t>(y) * row, row);
            std::memcpy(out + row, &moved[static_cast<size_t>(y) * row], row);
            std::memcpy(out + row * 2, &diff[static_cast<size_t>(y) * row], row);
        }
        if (!stbi_write_png(side_path, aw * 3, ah, 3, side.data(), aw * 9)) {
            std::fprintf(stderr, "zimgcmp: cannot write '%s'\n", side_path);
            return 2;
        }
    }
    return r.pass ? 0 : 1;
}
