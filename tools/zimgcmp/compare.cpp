#include "compare.h"

#include <cstdlib>

namespace imgcmp {

Result compare(const uint8_t *a, const uint8_t *b, int width, int height, int channels, const uint8_t *mask,
               const Thresholds &thresholds, std::vector<uint8_t> *diff_rgb) {
    Result result;
    const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
    std::vector<uint8_t> differs(count, 0);
    uint64_t error_sum = 0;
    for (size_t i = 0; i < count; i++) {
        if (mask && mask[i] == 0)
            continue;
        result.compared_pixels++;
        const uint8_t *pa = a + i * static_cast<size_t>(channels);
        const uint8_t *pb = b + i * static_cast<size_t>(channels);
        bool differ = false;
        for (int c = 0; c < 3; c++) {
            int d = std::abs(static_cast<int>(pa[c]) - static_cast<int>(pb[c]));
            error_sum += static_cast<uint64_t>(d);
            differ = differ || d > thresholds.channel_difference;
        }
        if (differ) {
            differs[i] = 1;
            result.differing_pixels++;
        }
    }
    if (result.compared_pixels > 0) {
        result.differing_share =
            static_cast<double>(result.differing_pixels) / static_cast<double>(result.compared_pixels);
        result.mean_error = static_cast<double>(error_sum) / (static_cast<double>(result.compared_pixels) * 3.0);
    }

    /* Largest group of differing pixels connected by their four neighbours. */
    std::vector<uint8_t> seen(count, 0);
    std::vector<size_t> stack;
    for (size_t start = 0; start < count; start++) {
        if (!differs[start] || seen[start])
            continue;
        int size = 0;
        stack.push_back(start);
        seen[start] = 1;
        while (!stack.empty()) {
            size_t at = stack.back();
            stack.pop_back();
            size++;
            int x = static_cast<int>(at % static_cast<size_t>(width)),
                y = static_cast<int>(at / static_cast<size_t>(width));
            const int nx[4] = {x - 1, x + 1, x, x}, ny[4] = {y, y, y - 1, y + 1};
            for (int k = 0; k < 4; k++) {
                if (nx[k] < 0 || ny[k] < 0 || nx[k] >= width || ny[k] >= height)
                    continue;
                size_t n = static_cast<size_t>(ny[k]) * static_cast<size_t>(width) + static_cast<size_t>(nx[k]);
                if (differs[n] && !seen[n]) {
                    seen[n] = 1;
                    stack.push_back(n);
                }
            }
        }
        if (size > result.largest_cluster)
            result.largest_cluster = size;
    }

    result.pass = result.differing_share <= thresholds.differing_share &&
                  result.largest_cluster <= thresholds.largest_cluster && result.mean_error <= thresholds.mean_error;

    if (diff_rgb) {
        diff_rgb->resize(count * 3);
        for (size_t i = 0; i < count; i++) {
            const uint8_t *pa = a + i * static_cast<size_t>(channels);
            uint8_t *out = &(*diff_rgb)[i * 3];
            if (differs[i]) {
                out[0] = 255;
                out[1] = 0;
                out[2] = 0;
            } else {
                for (int c = 0; c < 3; c++)
                    out[c] = static_cast<uint8_t>(pa[c] / 3);
            }
        }
    }
    return result;
}

void align(const uint8_t *src, int width, int height, int channels, int dx, int dy, std::vector<uint8_t> &out,
           std::vector<uint8_t> &valid) {
    const size_t count = static_cast<size_t>(width) * static_cast<size_t>(height);
    out.assign(count * static_cast<size_t>(channels), 0);
    valid.assign(count, 0);
    for (int y = 0; y < height; y++) {
        const int sy = y + dy;
        if (sy < 0 || sy >= height)
            continue;
        for (int x = 0; x < width; x++) {
            const int sx = x + dx;
            if (sx < 0 || sx >= width)
                continue;
            const size_t at = static_cast<size_t>(y) * static_cast<size_t>(width) + static_cast<size_t>(x);
            const size_t from = static_cast<size_t>(sy) * static_cast<size_t>(width) + static_cast<size_t>(sx);
            for (int c = 0; c < channels; c++)
                out[at * static_cast<size_t>(channels) + static_cast<size_t>(c)] =
                    src[from * static_cast<size_t>(channels) + static_cast<size_t>(c)];
            valid[at] = 255;
        }
    }
}

} // namespace imgcmp
