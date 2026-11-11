/* Picture comparison for reference captures. */
#ifndef ZOHAR_IMGCMP_COMPARE_H
#define ZOHAR_IMGCMP_COMPARE_H

#include <cstdint>
#include <vector>

namespace imgcmp {

struct Thresholds {
    int channel_difference = 8;     /* a pixel differs when any channel differs by more than this */
    double differing_share = 0.005; /* at most this share of the compared pixels may differ */
    int largest_cluster = 64;       /* pixels in the largest connected group of differing pixels */
    double mean_error = 1.0;        /* mean absolute channel difference */
};

struct Result {
    uint64_t compared_pixels = 0;
    uint64_t differing_pixels = 0;
    double differing_share = 0;
    int largest_cluster = 0;
    double mean_error = 0;
    bool pass = false;
};

/* Compares two RGB or RGBA pictures of the same size (stride channels per pixel, first three compared).
 * mask may be null. A mask pixel of zero leaves that pixel out. diff_rgb, when not null, receives a
 * picture of width * height * 3 bytes: differing pixels in red over a dimmed copy of the first picture. */
Result compare(const uint8_t *a, const uint8_t *b, int width, int height, int channels, const uint8_t *mask,
               const Thresholds &thresholds, std::vector<uint8_t> *diff_rgb);

/* Moves a picture against the reference: out pixel (x, y) is the source pixel (x + dx, y + dy), so a
 * picture drawn dy lines lower than the reference lines up with it. valid receives width * height
 * bytes, 0 where the source pixel lies outside the picture (those pixels are left out like a mask). */
void align(const uint8_t *src, int width, int height, int channels, int dx, int dy, std::vector<uint8_t> &out,
           std::vector<uint8_t> &valid);

} // namespace imgcmp

#endif
