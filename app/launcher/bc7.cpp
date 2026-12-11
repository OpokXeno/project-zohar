#include "bc7.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <thread>
#include <vector>

namespace {

const int kWeights[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};

struct Block {
    int c[2][3];     /* the endpoints' 7-bit colours; both p-bits are 1 so that the alpha is 255 */
    uint8_t idx[16]; /* the weights' numbers */
};

int endpoint(int c7) {
    return (c7 << 1) | 1;
}

int quantise(float v) {
    return std::min(127, std::max(0, static_cast<int>(std::lround((v - 1.0f) / 2.0f))));
}

/* Chooses each pixel's weight for the block's endpoints; returns the summed squared error. */
int64_t choose(const int px[16][3], Block &b) {
    int pal[16][3];
    for (int i = 0; i < 16; i++)
        for (int k = 0; k < 3; k++) {
            const int e0 = endpoint(b.c[0][k]), e1 = endpoint(b.c[1][k]);
            pal[i][k] = ((64 - kWeights[i]) * e0 + kWeights[i] * e1 + 32) >> 6;
        }
    int64_t total = 0;
    for (int p = 0; p < 16; p++) {
        int best = 0, best_err = 1 << 30;
        for (int i = 0; i < 16; i++) {
            const int dr = px[p][0] - pal[i][0], dg = px[p][1] - pal[i][1], db = px[p][2] - pal[i][2];
            const int err = dr * dr + dg * dg + db * db;
            if (err < best_err) {
                best_err = err;
                best = i;
            }
        }
        b.idx[p] = static_cast<uint8_t>(best);
        total += best_err;
    }
    return total;
}

/* The endpoints that fit the chosen weights best, by least squares. */
bool refit(const int px[16][3], const Block &from, Block &to) {
    float aa = 0, ab = 0, bb = 0, ax[3] = {0, 0, 0}, bx[3] = {0, 0, 0};
    for (int p = 0; p < 16; p++) {
        const float w = kWeights[from.idx[p]] / 64.0f, a = 1.0f - w;
        aa += a * a;
        ab += a * w;
        bb += w * w;
        for (int k = 0; k < 3; k++) {
            ax[k] += a * px[p][k];
            bx[k] += w * px[p][k];
        }
    }
    const float det = aa * bb - ab * ab;
    if (std::fabs(det) < 1e-6f)
        return false;
    for (int k = 0; k < 3; k++) {
        to.c[0][k] = quantise((ax[k] * bb - bx[k] * ab) / det);
        to.c[1][k] = quantise((bx[k] * aa - ax[k] * ab) / det);
    }
    return true;
}

void encode_block(const int px[16][3], uint8_t out[16]) {
    /* The endpoints at the ends of the colours' main direction. */
    float mean[3] = {0, 0, 0};
    for (int p = 0; p < 16; p++)
        for (int k = 0; k < 3; k++)
            mean[k] += px[p][k] / 16.0f;
    float cov[6] = {0, 0, 0, 0, 0, 0};
    for (int p = 0; p < 16; p++) {
        const float r = px[p][0] - mean[0], g = px[p][1] - mean[1], b = px[p][2] - mean[2];
        cov[0] += r * r;
        cov[1] += r * g;
        cov[2] += r * b;
        cov[3] += g * g;
        cov[4] += g * b;
        cov[5] += b * b;
    }
    float axis[3] = {0.577f, 0.577f, 0.577f};
    for (int i = 0; i < 6; i++) {
        const float x = cov[0] * axis[0] + cov[1] * axis[1] + cov[2] * axis[2];
        const float y = cov[1] * axis[0] + cov[3] * axis[1] + cov[4] * axis[2];
        const float z = cov[2] * axis[0] + cov[4] * axis[1] + cov[5] * axis[2];
        const float len = std::sqrt(x * x + y * y + z * z);
        if (len < 1e-6f)
            break;
        axis[0] = x / len;
        axis[1] = y / len;
        axis[2] = z / len;
    }
    float lo = 0, hi = 0;
    for (int p = 0; p < 16; p++) {
        const float t = (px[p][0] - mean[0]) * axis[0] + (px[p][1] - mean[1]) * axis[1] + (px[p][2] - mean[2]) * axis[2];
        lo = std::min(lo, t);
        hi = std::max(hi, t);
    }
    Block best;
    for (int k = 0; k < 3; k++) {
        best.c[0][k] = quantise(mean[k] + axis[k] * lo);
        best.c[1][k] = quantise(mean[k] + axis[k] * hi);
    }
    int64_t best_err = choose(px, best);
    for (int round = 0; round < 2 && best_err > 0; round++) {
        Block next;
        if (!refit(px, best, next))
            break;
        const int64_t err = choose(px, next);
        if (err >= best_err)
            break;
        best = next;
        best_err = err;
    }
    /* The first pixel's weight has no top bit in the block: when it would, the endpoints change places. */
    if (best.idx[0] >= 8) {
        std::swap(best.c[0], best.c[1]);
        for (uint8_t &i : best.idx)
            i = static_cast<uint8_t>(15 - i);
    }
    std::memset(out, 0, 16);
    int bit = 0;
    auto put = [&](unsigned value, int bits) {
        for (int i = 0; i < bits; i++, bit++)
            if (value & (1u << i))
                out[bit >> 3] |= static_cast<uint8_t>(1u << (bit & 7));
    };
    put(1u << 6, 7); /* mode 6 */
    for (int k = 0; k < 3; k++) {
        put(static_cast<unsigned>(best.c[0][k]), 7);
        put(static_cast<unsigned>(best.c[1][k]), 7);
    }
    put(127, 7); /* alpha */
    put(127, 7);
    put(1, 1); /* p-bits */
    put(1, 1);
    put(best.idx[0], 3);
    for (int p = 1; p < 16; p++)
        put(best.idx[p], 4);
}

} // namespace

void bc7_encode_opaque(const uint8_t *rgba, int width, int height, std::vector<uint8_t> &out) {
    const int bw = width / 4, bh = height / 4;
    out.assign(static_cast<size_t>(bw) * static_cast<size_t>(bh) * 16, 0);
    auto encode_rows = [&](int y0, int y1) {
        for (int by = y0; by < y1; by++)
            for (int bx = 0; bx < bw; bx++) {
                int px[16][3];
                for (int y = 0; y < 4; y++)
                    for (int x = 0; x < 4; x++) {
                        const uint8_t *p = rgba + (static_cast<size_t>(by * 4 + y) * width + bx * 4 + x) * 4;
                        for (int k = 0; k < 3; k++)
                            px[y * 4 + x][k] = p[k];
                    }
                encode_block(px, out.data() + (static_cast<size_t>(by) * bw + bx) * 16);
            }
    };
    /* Cap to half the hardware threads so background/conversion encoding stays fast without starving the PC. */
    const unsigned hw = std::thread::hardware_concurrency();
    const int workers = std::min(bh, std::max(1, static_cast<int>(hw / 2)));
    if (workers <= 1) {
        encode_rows(0, bh);
        return;
    }
    std::vector<std::thread> threads;
    threads.reserve(static_cast<size_t>(workers - 1));
    for (int t = 1; t < workers; t++) {
        const int y0 = bh * t / workers;
        const int y1 = bh * (t + 1) / workers;
        threads.emplace_back(encode_rows, y0, y1);
    }
    encode_rows(0, bh / workers);
    for (std::thread &th : threads)
        th.join();
}
