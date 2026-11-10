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
    const char *mask_path = nullptr, *diff_path = nullptr;
    for (int i = 3; i < argc; i++) {
        if (i + 1 >= argc)
            return usage();
        if (!std::strcmp(argv[i], "--mask"))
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
    int aw, ah, bw, bh, n;
    stbi_uc *a = stbi_load(argv[1], &aw, &ah, &n, 3);
    stbi_uc *b = stbi_load(argv[2], &bw, &bh, &n, 3);
    if (!a || !b) {
        std::fprintf(stderr, "zimgcmp: cannot read '%s'\n", !a ? argv[1] : argv[2]);
        return 2;
    }
    if (aw != bw || ah != bh) {
        std::fprintf(stderr, "zimgcmp: sizes differ: %dx%d and %dx%d\n", aw, ah, bw, bh);
        return 2;
    }
    stbi_uc *mask = nullptr;
    if (mask_path) {
        int mw, mh;
        mask = stbi_load(mask_path, &mw, &mh, &n, 1);
        if (!mask || mw != aw || mh != ah) {
            std::fprintf(stderr, "zimgcmp: the mask cannot be read or has another size\n");
            return 2;
        }
    }
    std::vector<uint8_t> diff;
    imgcmp::Result r = imgcmp::compare(a, b, aw, ah, 3, mask, thresholds, diff_path ? &diff : nullptr);
    std::printf("compared pixels:  %llu\n", static_cast<unsigned long long>(r.compared_pixels));
    std::printf("differing pixels: %llu (%.4f%%, allowed %.4f%%)\n",
                static_cast<unsigned long long>(r.differing_pixels), r.differing_share * 100.0,
                thresholds.differing_share * 100.0);
    std::printf("largest cluster:  %d (allowed %d)\n", r.largest_cluster, thresholds.largest_cluster);
    std::printf("mean error:       %.4f (allowed %.4f)\n", r.mean_error, thresholds.mean_error);
    std::printf("result:           %s\n", r.pass ? "pass" : "fail");
    if (diff_path && !stbi_write_png(diff_path, aw, ah, 3, diff.data(), aw * 3)) {
        std::fprintf(stderr, "zimgcmp: cannot write '%s'\n", diff_path);
        return 2;
    }
    return r.pass ? 0 : 1;
}
