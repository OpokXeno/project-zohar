/* The contact shadows (zr_contact.h) without a window: the receivers' table, and the trace of the
 * shadow on depths made here: the floor right in front of an object standing on it is in the object's
 * contact shadow, the floor away from it and the object's face turned from the light are not, and a
 * part of the place in the same spot casts nothing, since the places hold their own shadows. */
#include "zohar/zlog.h"
#include "zohar/zr_gpu.h"
#include "zr_contact.h"
#include "ztest.h"

#include <cmath>
#include <cstring>
#include <vector>

namespace {

ZrGpuDevice *dev;

/* A half float as a float. */
float from_half(uint16_t h) {
    const int sign = h >> 15, exponent = (h >> 10) & 31, mantissa = h & 1023;
    float v = exponent == 0 ? std::ldexp(static_cast<float>(mantissa), -24)
                            : std::ldexp(static_cast<float>(mantissa | 1024), exponent - 25);
    return sign ? -v : v;
}

/* A float as a half float, for values the tests use (normal, in range). */
uint16_t to_half(float f) {
    uint32_t bits;
    std::memcpy(&bits, &f, 4);
    const uint32_t sign = (bits >> 16) & 0x8000u;
    const int exponent = static_cast<int>((bits >> 23) & 255) - 127 + 15;
    const uint32_t mantissa = (bits >> 13) & 1023u;
    if (exponent <= 0)
        return static_cast<uint16_t>(sign);
    return static_cast<uint16_t>(sign | (static_cast<uint32_t>(exponent) << 10) | mantissa);
}

/* The table: sorted by key, one entry per key, key 0 left out, a key of two objects excluding none. */
void test_table() {
    const std::vector<uint32_t> words = {
        5, 0, 3, 1,  /* key 5 of object 3, losing the key light's share */
        2, 1, 0, 0,  /* key 2 + 2^32 of the place */
        0, 0, 9, 1,  /* key 0: no surface */
        5, 0, 3, 1,  /* key 5 again */
        7, 0, 4, 3,  /* key 7 of object 4 */
        7, 0, 6, 3}; /* key 7 of object 6 as well */
    const std::vector<zr_contact::Receiver> table = zr_contact::receiver_table(words);
    ZTEST_CHECK_EQ(static_cast<int>(table.size()), 3);
    if (table.size() != 3)
        return;
    ZTEST_CHECK(table[0].key == 5 && table[0].owner == 3 && table[0].flags == 1);
    ZTEST_CHECK(table[1].key == 7 && table[1].owner == 0 && table[1].flags == 3);
    ZTEST_CHECK(table[2].key == ((1ull << 32) | 2) && table[2].owner == 0 && table[2].flags == 0);
    int rows = 0;
    const std::vector<uint32_t> texels = zr_contact::table_texels(table, &rows);
    ZTEST_CHECK_EQ(rows, 1);
    ZTEST_CHECK_EQ(static_cast<int>(texels.size()), 1024 * 4);
    ZTEST_CHECK(texels[8] == 2 && texels[9] == 1 && texels[10] == 0 && texels[11] == 0);
    ZTEST_CHECK(texels[4] == 7 && texels[6] == 0 && texels[7] == 3);
    /* 1500 entries take two rows. */
    std::vector<uint32_t> many;
    for (uint32_t k = 1; k <= 1500; k++)
        many.insert(many.end(), {k, 0, k, 0});
    zr_contact::table_texels(zr_contact::receiver_table(many), &rows);
    ZTEST_CHECK_EQ(rows, 2);
    for (const char *name : {"contact_trace", "contact_apply"})
        ZTEST_CHECK(!zr_contact::program_source(name).empty());
    ZTEST_CHECK(zr_contact::program_source("contact_none").empty());
}

/* The trace on a floor one unit under the camera, seen looking along it, with a block standing on it
 * whose front faces the camera 3 units away, and the light behind the block and above it: the shadow
 * falls toward the camera. The depth is given as a distance k / (D - c) with c 0, so that half floats
 * can hold it. */
void test_trace() {
    const int w = 128, h = 128, hw = w / 2, hh = h / 2;
    const std::string source = zr_contact::program_source("contact_trace");
    const int inputs[3] = {ZR_GPU_IMAGE_UNFILTERED, ZR_GPU_IMAGE_UINT, ZR_GPU_IMAGE_UINT};
    ZrGpuImageProgram *program = zr_gpu_image_program_create(dev, source.c_str(), "contact_trace",
                                                             ZR_GPU_FORMAT_RGBA16F, ZR_GPU_IMAGE_REPLACE, inputs, 3,
                                                             ZR_GPU_TIMED_CONTACT);
    ZTEST_CHECK(program != nullptr);
    if (!program)
        return;
    const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
    ZrGpuTexture *depth = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RGBA16F, usage);
    ZrGpuTexture *ids = zr_gpu_texture_create(dev, w, h, ZR_GPU_FORMAT_RG32UI, usage);
    ZrGpuTexture *out = zr_gpu_texture_create(dev, hw, hh, ZR_GPU_FORMAT_RGBA16F, usage);
    const float k = 16777216.0f * 4.0f; /* a stored depth of s is at distance 4 / s */
    const float pixel = 0.01f, centre = 64.0f;
    /* The keys: 1 the floor (the place), 2 the block, an object or a part of the place. */
    for (int run = 0; run < 2; run++) {
        const bool object = run == 0;
        std::vector<uint32_t> words = {1, 0, 0, 0, 2, 0, 1, object ? 3u : 0u};
        const std::vector<zr_contact::Receiver> table = zr_contact::receiver_table(words);
        int rows = 0;
        const std::vector<uint32_t> table_words = zr_contact::table_texels(table, &rows);
        ZrGpuTexture *table_texture = zr_gpu_texture_create(dev, 2048, rows, ZR_GPU_FORMAT_RG32UI, usage);
        zr_gpu_texture_write_packed(dev, table_texture, 0, 0, 2048, rows, table_words.data());
        std::vector<uint16_t> texels(static_cast<size_t>(w) * h * 4, 0);
        std::vector<uint32_t> id_words(static_cast<size_t>(w) * h * 2, 0);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) {
                const float tx = x + 0.5f, ty = y + 0.5f;
                float z = 0.0f;
                uint32_t key = 0;
                /* The floor: y = -1 in the view. */
                if (ty > centre + 1.0f) {
                    z = 1.0f / ((ty - centre) * pixel);
                    key = 1;
                }
                /* The block's front: z = 3, x from -0.3 to 0.3, y from -1 to -0.4. */
                const float bx = (tx - centre) * pixel * 3.0f, by = -(ty - centre) * pixel * 3.0f;
                if (bx > -0.3f && bx < 0.3f && by > -1.0f && by < -0.4f && (z == 0.0f || z > 3.0f)) {
                    z = 3.0f;
                    key = 2;
                }
                if (z > 0.0f)
                    texels[(static_cast<size_t>(y) * w + x) * 4] = to_half(4.0f / z);
                id_words[(static_cast<size_t>(y) * w + x) * 2] = key;
            }
        zr_gpu_texture_write_packed(dev, depth, 0, 0, w, h, texels.data());
        zr_gpu_texture_write_packed(dev, ids, 0, 0, w, h, id_words.data());
        /* The parameters of contact_trace: the light toward (0, 1, -1), a ray of 1 unit on the places,
         * 0.6 on objects, a thickness of 1.5 rays, 12 steps, no limit on the screen. */
        float p[64] = {};
        p[0] = k;
        p[1] = 0.0f;
        p[2] = static_cast<float>(w);
        p[3] = static_cast<float>(h);
        p[4] = p[5] = centre;
        p[6] = p[7] = pixel;
        p[8] = 0.0f;
        p[9] = 0.70710678f;
        p[10] = -0.70710678f;
        p[11] = 1.0f;
        p[12] = 0.6f;
        p[13] = 1.5f;
        p[14] = 12.0f;
        p[15] = 1000.0f;
        p[18] = static_cast<float>(w);
        p[19] = static_cast<float>(h);
        p[20] = k;
        p[21] = static_cast<float>(table.size());
        ZrGpuTexture *in[3] = {depth, ids, table_texture};
        ZTEST_CHECK(zr_gpu_image_pass(dev, program, out, in, p, sizeof(p)));
        std::vector<uint16_t> result(static_cast<size_t>(hw) * hh * 4);
        ZTEST_CHECK_EQ(zr_gpu_read_raw(dev, out, 0, 0, hw, hh, result.data()), Z_OK);
        /* The mean share of the shadow over half-size texels x0..x1, y0..y1. */
        auto mean = [&](int x0, int x1, int y0, int y1) {
            double sum = 0;
            int n = 0;
            for (int y = y0; y <= y1; y++)
                for (int x = x0; x <= x1; x++, n++)
                    sum += from_half(result[(static_cast<size_t>(y) * hw + x) * 4]);
            return sum / n;
        };
        /* The block's foot is at full-size row 97: the floor 1 to 4 rows below it, under the block's
         * middle columns, the floor to the side, and the block's face. */
        const double front = mean(29, 34, 49, 50);
        const double side = mean(4, 14, 50, 52);
        const double face = mean(29, 34, 41, 46);
        std::printf("contact (%s): in front %.3f, to the side %.3f, the face %.3f\n", object ? "object" : "place",
                    front, side, face);
        if (object)
            ZTEST_CHECK(front > 0.5);
        else
            ZTEST_CHECK(front < 0.01);
        ZTEST_CHECK(side < 0.01);
        ZTEST_CHECK(face < 0.01);
        /* The distance of the floor's texels is kept for the filter and the last pass. */
        const float z = from_half(result[(static_cast<size_t>(60) * hw + 10) * 4 + 1]);
        ZTEST_CHECK(std::fabs(z - 1.0f / ((120.5f - centre) * pixel)) < 0.02f);
        zr_gpu_texture_destroy(dev, table_texture);
    }
    zr_gpu_image_program_destroy(dev, program);
    zr_gpu_texture_destroy(dev, depth);
    zr_gpu_texture_destroy(dev, ids);
    zr_gpu_texture_destroy(dev, out);
}

} // namespace

int main() {
    zlog_add_console_sink();
    test_table();
    dev = zr_gpu_create(nullptr, 0, 0, ZR_GPU_BACKEND_DEFAULT);
    if (!dev) {
        std::printf("no graphics device, the passes are skipped\n");
        ZTEST_END();
    }
    test_trace();
    zr_gpu_destroy(dev);
    ZTEST_END();
}
