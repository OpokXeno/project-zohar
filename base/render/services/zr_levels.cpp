/* The smaller levels the renderer makes for video.mipmaps "all", see zr_texture_levels_generate in
 * zohar/zr_scene.h. Integer arithmetic after two tables, so that every machine makes the same levels. */
#include "zohar/zr_scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <vector>

namespace {

/* The light of each stored level, sRGB decoded, on a scale of 0 to 65535. */
const std::array<uint32_t, 256> &linear_table() {
    static const std::array<uint32_t, 256> table = [] {
        std::array<uint32_t, 256> t = {};
        for (int i = 0; i < 256; i++) {
            const double c = i / 255.0;
            const double l = c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4);
            t[i] = static_cast<uint32_t>(std::lround(l * 65535.0));
        }
        return t;
    }();
    return table;
}

/* The stored level whose light is nearest to l. */
uint8_t encode(uint32_t l) {
    const std::array<uint32_t, 256> &t = linear_table();
    const auto at = std::lower_bound(t.begin(), t.end(), l);
    if (at == t.begin())
        return 0;
    if (at == t.end())
        return 255;
    const size_t i = static_cast<size_t>(at - t.begin());
    return static_cast<uint8_t>(l - t[i - 1] <= t[i] - l ? i - 1 : i);
}

/* One level from the level above: each texel the average of the 2 x 2 texels it covers (3 along a
 * side of odd length at the last texel), the light averaged in linear light, weighted by alpha so
 * that the color of clear texels does not bleed in, and the alpha averaged as it is. */
void reduce(const uint8_t *src, int sw, int sh, uint8_t *dst, int dw, int dh) {
    const std::array<uint32_t, 256> &lin = linear_table();
    for (int y = 0; y < dh; y++) {
        const int y0 = std::min(2 * y, sh - 1), y1 = (y == dh - 1) ? sh : std::min(2 * y + 2, sh);
        for (int x = 0; x < dw; x++) {
            const int x0 = std::min(2 * x, sw - 1), x1 = (x == dw - 1) ? sw : std::min(2 * x + 2, sw);
            uint64_t weighted[3] = {}, plain[3] = {}, alpha = 0, count = 0;
            for (int sy = y0; sy < std::max(y1, y0 + 1); sy++) {
                for (int sx = x0; sx < std::max(x1, x0 + 1); sx++) {
                    const uint8_t *p = src + (static_cast<size_t>(sy) * sw + sx) * 4;
                    for (int c = 0; c < 3; c++) {
                        weighted[c] += static_cast<uint64_t>(lin[p[c]]) * p[3];
                        plain[c] += lin[p[c]];
                    }
                    alpha += p[3];
                    count++;
                }
            }
            uint8_t *d = dst + (static_cast<size_t>(y) * dw + x) * 4;
            for (int c = 0; c < 3; c++)
                d[c] = encode(static_cast<uint32_t>(alpha ? (weighted[c] + alpha / 2) / alpha : (plain[c] + count / 2) / count));
            d[3] = static_cast<uint8_t>((alpha + count / 2) / count);
        }
    }
}

/* The share of texels whose alpha times scale / 256 passes reference, in texels. */
size_t covered(const uint8_t *rgba, size_t texels, uint32_t scale, int reference) {
    size_t n = 0;
    for (size_t i = 0; i < texels; i++)
        n += std::min<uint32_t>((rgba[i * 4 + 3] * scale + 128) / 256, 255) >= static_cast<uint32_t>(reference);
    return n;
}

} // namespace

int zr_texture_levels_count(int width, int height) {
    int levels = 1;
    while ((width >> levels) > 0 || (height >> levels) > 0)
        levels++;
    return levels;
}

size_t zr_texture_levels_bytes(int width, int height, int levels) {
    size_t bytes = 0;
    for (int level = 0; level < levels; level++)
        bytes += static_cast<size_t>(std::max(width >> level, 1)) * static_cast<size_t>(std::max(height >> level, 1)) * 4;
    return bytes;
}

int zr_texture_levels_generate(const uint8_t *rgba, int width, int height, int alpha_reference, uint8_t *out) {
    if (!rgba || !out || width <= 0 || height <= 0)
        return 0;
    const int levels = zr_texture_levels_count(width, height);
    const size_t base = static_cast<size_t>(width) * height;
    std::memcpy(out, rgba, base * 4);
    /* A cut-out picture: nine texels in ten clear or opaque. Its levels keep the share of texels that
     * pass the alpha test at the reference, which an average would lower level by level, so that
     * leaves and grilles do not thin out with distance. */
    size_t clear = 0, opaque = 0;
    uint32_t highest = 0; /* no level gets an alpha above the picture's own */
    for (size_t i = 0; i < base; i++) {
        highest = std::max<uint32_t>(highest, rgba[i * 4 + 3]);
        clear += rgba[i * 4 + 3] <= 8;
        opaque += rgba[i * 4 + 3] >= 120;
    }
    const bool cut_out = clear > 0 && (clear + opaque) * 10 >= base * 9 && alpha_reference > 0;
    const double coverage = cut_out ? static_cast<double>(covered(rgba, base, 256, alpha_reference)) / base : 0.0;
    /* Each level from the level above as it was reduced, before its alpha was scaled. */
    std::vector<uint8_t> above(rgba, rgba + base * 4), below;
    int aw = width, ah = height;
    uint8_t *at = out + base * 4;
    for (int level = 1; level < levels; level++) {
        const int w = std::max(width >> level, 1), h = std::max(height >> level, 1);
        below.resize(static_cast<size_t>(w) * h * 4);
        reduce(above.data(), aw, ah, below.data(), w, h);
        std::memcpy(at, below.data(), below.size());
        if (cut_out) {
            /* The alpha scale (in 256ths) whose coverage is nearest the base's, by bisection. */
            const size_t texels = static_cast<size_t>(w) * h;
            uint32_t low = 0, high = 256 * 16;
            for (int step = 0; step < 16 && low < high; step++) {
                const uint32_t mid = (low + high) / 2;
                if (static_cast<double>(covered(below.data(), texels, mid, alpha_reference)) / texels < coverage)
                    low = mid + 1;
                else
                    high = mid;
            }
            for (size_t i = 0; i < texels; i++)
                at[i * 4 + 3] = static_cast<uint8_t>(std::min<uint32_t>((below[i * 4 + 3] * low + 128) / 256, highest));
        }
        at += below.size();
        above.swap(below);
        aw = w;
        ah = h;
    }
    return levels;
}
