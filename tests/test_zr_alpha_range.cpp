/* The alpha range of the strips drawn from the card's vertex stage (zr_scene.cpp,
 * card_alpha_range). The frame service leaves out the variants of an alpha-tested state that the
 * range proves empty, so a range that misses an alpha the stage writes would lose a draw.
 *
 * First the arithmetic of zr_scene_alpha_product at its edges, and against every alpha byte times
 * a set of factors, with the products rounded by the processor in each rounding mode and in the
 * console's float mode.
 *
 * Then, with the user's render pack and a device that runs the stage on the card, every model of
 * the pack (fields, characters, battle and effect models) is drawn with families, programs,
 * sides, multiply and material alphas, transparencies, reflection alphas, shape weights, lights
 * and joints swept per item, the stage on the card ("fast", then "very_fast") and the check of
 * the ranges on: each strip drawn from the card's output also goes through the processor's stage,
 * and every alpha it writes must lie in the range its draw gave. Last, the comparison with the
 * card's own floats measures how far their alphas move from the processor's: at most the margin
 * of one step that "very_fast" adds to a product.
 *
 * Exit code 77 when there is no device that runs the stage on the card. Without the pack only
 * the arithmetic is checked. */
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"
#include "render/services/zr_vstage.h"
#include "x1_test_data.h"
#include "ztest.h"

#include <cfenv>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <vector>

namespace {

/* color_byte of zr_scene.cpp. */
int color_byte(float value, float limit) {
    if (!(value < limit))
        value = limit;
    if (value < -2147483520.0f)
        value = -2147483520.0f;
    return static_cast<int>(static_cast<uint32_t>(static_cast<int32_t>(value)) & 0xFFu);
}

bool range_is(double k, double c_low, double c_high, double limit, int margin, bool known, int low, int high) {
    int l = -1, h = -1;
    const bool got = zr_scene_alpha_product(k, c_low, c_high, limit, margin, &l, &h);
    if (got != known || l != low || h != high) {
        std::fprintf(stderr, "  %g x [%g, %g] to %g, margin %d: %s %d to %d, expected %s %d to %d\n", k, c_low, c_high,
                     limit, margin, got ? "known" : "unknown", l, h, known ? "known" : "unknown", low, high);
        return false;
    }
    return true;
}

void check_edges() {
    const float below_one = std::nextafter(1.0f, 0.0f), above_one = std::nextafter(1.0f, 2.0f);
    ZTEST_CHECK(range_is(1.0, 128, 128, 128, 0, true, 128, 128));
    ZTEST_CHECK(range_is(1.0, 0, 0, 128, 0, true, 0, 0));
    ZTEST_CHECK(range_is(1.0, 0, 255, 255, 0, true, 0, 255));
    ZTEST_CHECK(range_is(1.0, 0, 255, 128, 0, true, 0, 128));
    ZTEST_CHECK(range_is(1.0, 0, 255, 110, 0, true, 0, 110));
    ZTEST_CHECK(range_is(0.5, 0, 255, 128, 0, true, 0, 128));
    ZTEST_CHECK(range_is(0.5, 255, 255, 255, 0, true, 127, 128));
    /* Just below and just above a step: the product of 128 and the float next to 1. */
    ZTEST_CHECK(range_is(below_one, 128, 128, 255, 0, true, 127, 128));
    ZTEST_CHECK(range_is(above_one, 128, 128, 255, 0, true, 128, 129));
    ZTEST_CHECK(range_is(above_one, 128, 128, 128, 0, true, 128, 128));
    ZTEST_CHECK(range_is(1.0f / 3.0f, 3, 3, 255, 0, true, 1, 2));
    /* Over the limit: the limit itself. */
    ZTEST_CHECK(range_is(3.0, 100, 120, 128, 0, true, 128, 128));
    ZTEST_CHECK(range_is(2.0, 64, 200, 128, 0, true, 128, 128));
    ZTEST_CHECK(range_is(INFINITY, 1, 2, 128, 0, true, 128, 128));
    /* Negative and zero factors. A product below 0 can wrap: no range. -0 is 0. */
    ZTEST_CHECK(range_is(-0.5, 0, 255, 128, 0, false, 0, 255));
    ZTEST_CHECK(range_is(-0.0, 0, 128, 128, 0, true, 0, 0));
    ZTEST_CHECK(range_is(0.0, 0, 255, 128, 0, true, 0, 0));
    ZTEST_CHECK(range_is(1.0, -1, 127, 128, 0, false, 0, 255));
    ZTEST_CHECK(range_is(1.0, -128, -1, 128, 0, false, 0, 255));
    /* Not a number, and an infinity times 0. */
    ZTEST_CHECK(range_is(NAN, 0, 255, 128, 0, false, 0, 255));
    ZTEST_CHECK(range_is(INFINITY, 0, 255, 128, 0, false, 0, 255));
    ZTEST_CHECK(range_is(1.0, 0, 255, 300, 0, false, 0, 255));
    /* The margin, held inside 0 and the limit. */
    ZTEST_CHECK(range_is(1.0, 128, 128, 128, 1, true, 127, 128));
    ZTEST_CHECK(range_is(1.0, 0, 0, 255, 1, true, 0, 1));
    ZTEST_CHECK(range_is(1.0, 64, 64, 255, 1, true, 63, 65));
}

/* Every alpha byte c, alone and as part of the range 0 to 255 and of a few ranges around it,
 * times every factor, rounded in the current mode, must give a byte in the range. */
int sweep_products(const char *mode) {
    static const float kLimits[3] = {255.0f, 128.0f, 110.0f};
    std::vector<float> factors = {0.0f, 1.0f,          0.5f,   0.25f,  2.0f, 1.0f / 3.0f,     0.7f,       0.9999f,
                                  1.5f, 1.0f / 128.0f, 1e-38f, 1e-40f, 3.0f, 127.5f / 128.0f, 0.99609375f};
    for (float f = 1.0f / 1024.0f; f < 4.0f; f *= 1.0371f) {
        factors.push_back(f);
        factors.push_back(std::nextafter(f, 0.0f));
        factors.push_back(std::nextafter(f, 8.0f));
    }
    /* Factors that put a product just beside each whole number. */
    for (int c = 1; c < 256; c++)
        for (int target = 1; target <= 255; target += 7) {
            const float k = static_cast<float>(target) / static_cast<float>(c);
            factors.push_back(k);
            factors.push_back(std::nextafter(k, 0.0f));
            factors.push_back(std::nextafter(k, 8.0f));
        }
    int failures = 0;
    uint64_t products = 0;
    for (float limit : kLimits)
        for (float k : factors) {
            int all_low, all_high;
            const bool all = zr_scene_alpha_product(k, 0, 255, limit, 0, &all_low, &all_high);
            for (int c = 0; c < 256; c++) {
                volatile float a = k, b = static_cast<float>(c);
                const float product = a * b;
                const int byte = color_byte(product, limit);
                int low, high;
                const bool one = zr_scene_alpha_product(k, c, c, limit, 0, &low, &high);
                int near_low = 0, near_high = 255;
                zr_scene_alpha_product(k, std::max(0, c - 3), std::min(255, c + 5), limit, 0, &near_low, &near_high);
                products++;
                if (!one || !all || byte < low || byte > high || byte < all_low || byte > all_high || byte < near_low ||
                    byte > near_high) {
                    if (failures++ < 10)
                        std::fprintf(stderr, "  %s: %.9g x %d = %.9g gives %d, ranges %d to %d, %d to %d, %d to %d\n",
                                     mode, k, c, product, byte, low, high, all_low, all_high, near_low, near_high);
                }
            }
        }
    std::printf("%s: %llu products in their ranges, %d outside\n", mode, static_cast<unsigned long long>(products),
                failures);
    return failures;
}

void check_products() {
    static const int kModes[4] = {FE_TONEAREST, FE_TOWARDZERO, FE_UPWARD, FE_DOWNWARD};
    static const char *const kNames[4] = {"to nearest", "toward zero", "upward", "downward"};
    const int saved = std::fegetround();
    for (int m = 0; m < 4; m++) {
        std::fesetround(kModes[m]);
        ZTEST_CHECK_EQ(sweep_products(kNames[m]), 0);
    }
    std::fesetround(saved);
    zrt_float_mode_enter();
    ZTEST_CHECK_EQ(sweep_products("console float mode"), 0);
}

/* ---- Real models ---- */

ZrContext *ctx;

struct Pack {
    ZpkPack *pack = nullptr;
    ZfsSystem *fs = nullptr;
    std::vector<uint64_t> models; /* entries that hold a model twin */
};

uint32_t seed = 12345;
uint32_t next_random() {
    seed = seed * 1664525u + 1013904223u;
    return seed >> 8;
}
template <typename T, size_t N> T pick(const T (&values)[N]) {
    return values[next_random() % N];
}
float uniform(float low, float high) {
    return low + (high - low) * static_cast<float>(next_random() & 0xFFFF) / 65535.0f;
}

void identity(float *m) {
    std::memset(m, 0, 16 * sizeof(float));
    m[0] = m[5] = m[10] = m[15] = 1;
}

/* Draws every block of every model with swept items, a frame per model. Without flat_seconds
 * the drop shadow family gets no program with a second strip: the processor leaves the second
 * strips of flat colors unwritten, so they cannot be compared. */
void draw_models(Pack &pack, uint64_t *items_out, bool flat_seconds) {
    static const float kAlphas[] = {1.0f,        1.0f,       0.5f, 0.25f, 0.0f,  2.0f,        1.5f,
                                    0.99999994f, 1.0000001f, 0.7f, 3.7f,  -0.5f, 1.0f / 3.0f, 127.0f / 128.0f};
    static const float kTransparency[] = {1.0f, 1.0f, 0.5f, 0.333f, 0.0f, 1.25f};
    static const float kReflectionAlpha[] = {0.5f, 1.0f, 0.25f, 0.0f, 2.5f, -0.5f, 0.75f};
    static const uint16_t kFamilies[] = {ZR_FAMILY_PLAIN,   ZR_FAMILY_ENV,  ZR_FAMILY_ADD,    ZR_FAMILY_ADD_ENV,
                                         ZR_FAMILY_TEX_ENV, ZR_FAMILY_DROP, ZR_FAMILY_PROREAL};
    ZrViewParams view = {};
    float bones[32 * 16];
    for (int k = 0; k < 32; k++)
        identity(bones + k * 16);
    ZrLightParams lights = {};
    for (int k = 0; k < 3; k++) {
        lights.direction[k][k] = k == 1 ? -1.0f : 1.0f;
        for (int j = 0; j < 3; j++)
            lights.color[k][j] = 0.4f + 0.2f * static_cast<float>(j);
    }
    lights.ambient[0] = lights.ambient[1] = lights.ambient[2] = 0.3f;
    lights.ambient[3] = 0.5f;
    lights.camera[2] = 50.0f;
    lights.point_count = 2;
    lights.point_position[0][1] = 10.0f;
    lights.point_position[1][0] = -10.0f;
    for (int j = 0; j < 3; j++)
        lights.point_color[0][j] = lights.point_color[1][j] = 60.0f;
    ZrProjectionParams projection = {};
    identity(projection.matrix);
    projection.uv_window[1] = projection.uv_window[3] = 1.0f;
    ZrHighlightParams highlight = {};
    highlight.reflection_window[1] = highlight.reflection_window[3] = 1.0f;
    for (int k = 0; k < 3; k++)
        highlight.reflection_rotation[k * 5] = 1.0f;

    std::vector<uint8_t> bytes;
    for (uint64_t index : pack.models) {
        ZpkEntryInfo info;
        zpk_entry_info(pack.pack, index, &info);
        bytes.resize(info.size);
        if (zpk_read(pack.pack, index, 0, bytes.data(), bytes.size()) != 0)
            continue;
        ZrModel *model = zr_model_open_memory(ctx, bytes.data(), bytes.size());
        if (!model)
            continue;
        ZrModelInfo mi;
        zr_model_info(model, &mi);
        ZrTextureSet *set = nullptr;
        uint8_t key[16];
        uint32_t pairing = 0;
        if (mi.binding_count > 0 && zr_model_binding(model, 0, key, &pairing) == Z_OK)
            set = zr_texture_set_open(ctx, pack.fs, key);
        /* A view that holds the model's box: a scale of the largest extent, centred. */
        float extent = 1.0f, centre[3] = {0, 0, 0};
        for (int k = 0; k < 3; k++) {
            const float a = mi.box_min[k], b = mi.box_max[k];
            if (std::isfinite(a) && std::isfinite(b) && b >= a) {
                extent = std::max(extent, b - a);
                centre[k] = (a + b) * 0.5f;
            }
        }
        view = ZrViewParams{};
        const float scale = 0.5f / extent;
        view.clip_matrix[0] = view.clip_matrix[5] = view.clip_matrix[10] = scale;
        view.clip_matrix[12] = -centre[0] * scale;
        view.clip_matrix[13] = -centre[1] * scale;
        view.clip_matrix[14] = -centre[2] * scale;
        view.clip_matrix[15] = 1.0f;
        for (int i = 0; i < 4; i++)
            view.view_matrix[i * 5] = 1;
        view.screen_scale[0] = view.screen_scale[1] = 256;
        view.screen_scale[2] = -8000000;
        view.screen_offset[0] = view.screen_offset[1] = 2048;
        view.screen_offset[2] = 8000000;
        view.draw_origin[0] = 1792;
        view.draw_origin[1] = 1824;
        view.fog_params[0] = 0;
        view.fog_params[1] = 255;
        view.fog_params[2] = 128;
        view.fog_params[3] = 10;

        ZrFrame *f = zr_frame_begin(ctx);
        zr_clear(f, 1, 1, 0);
        zr_scene_begin_view(f, &view);
        for (uint32_t b = 0; b < mi.block_count; b++) {
            for (int round = 0; round < 4; round++) {
                ZrDrawItem it;
                zr_draw_item_default(&it, model, set, b);
                /* The first round keeps the file's family and program. */
                if (round > 0) {
                    it.family = pick(kFamilies);
                    it.variant = static_cast<uint16_t>(next_random() % 5);
                }
                if (!flat_seconds && it.family == ZR_FAMILY_DROP && it.variant >= ZR_VARIANT_SPECULAR)
                    it.variant = ZR_VARIANT_LIGHT;
                it.sides = static_cast<uint16_t>(next_random() % 3);
                it.multiply_color[3] = pick(kAlphas);
                it.transparency = pick(kTransparency);
                if (next_random() % 3 == 0) {
                    it.flags |= ZR_ITEM_MATERIAL_COLOR;
                    for (int k = 0; k < 3; k++)
                        it.material_color[k] = uniform(0.0f, 1.5f);
                    it.material_color[3] = pick(kAlphas);
                }
                if (next_random() % 2)
                    it.flags |= ZR_ITEM_NORMALIZE;
                if (next_random() % 4 == 0)
                    it.flags |= ZR_ITEM_MIRROR_Y;
                it.state.alpha_test = static_cast<uint8_t>(next_random() % 8);
                it.state.alpha_ref = static_cast<uint8_t>(next_random() % 256);
                it.state.alpha_fail = static_cast<uint8_t>(next_random() % 4);
                it.state.fog = static_cast<uint8_t>(next_random() % 2);
                it.lights = next_random() % 5 ? &lights : nullptr;
                it.bone_matrices = bones;
                it.bone_count = 32;
                it.shape_weight = uniform(0.0f, 1.0f);
                it.uv_scroll[0] = uniform(0.0f, 1.0f);
                highlight.scale = uniform(0.0f, 2.0f);
                highlight.reflection_alpha = pick(kReflectionAlpha);
                it.highlight = next_random() % 3 ? &highlight : nullptr;
                projection.kind = static_cast<int>(next_random() % 2);
                it.projection = &projection;
                zr_scene_draw(f, &it, 1);
                (*items_out)++;
            }
        }
        zr_scene_end_view(f);
        zr_frame_submit(f);
        if (set)
            zr_texture_set_close(set);
        zr_model_close(model);
    }
    zr_scene_settle(ctx);
}

/* The check of the ranges over every model with the stage on the card in one stage. */
void check_stage(Pack &pack, int stage, const char *name) {
    if (zr_scene_set_vertex_stage(ctx, stage, 0) != stage) {
        std::printf("%s: the card does not run the stage, not checked\n", name);
        return;
    }
    ZrAlphaCheck before, after;
    zr_scene_alpha_check_totals(&before);
    uint64_t items = 0;
    seed = 12345;
    draw_models(pack, &items, true);
    zr_scene_alpha_check_totals(&after);
    const uint64_t strips = after.strips - before.strips, vertices = after.vertices - before.vertices;
    const uint64_t outside = after.outside - before.outside, left_out = after.left_out - before.left_out;
    std::printf("%s: %llu models, %llu items, %llu strips with %llu vertices checked, %llu outside their range, %llu "
                "variants left out\n",
                name, static_cast<unsigned long long>(pack.models.size()), static_cast<unsigned long long>(items),
                static_cast<unsigned long long>(strips), static_cast<unsigned long long>(vertices),
                static_cast<unsigned long long>(outside), static_cast<unsigned long long>(left_out));
    ZTEST_CHECK(strips > 100000);
    ZTEST_CHECK(vertices > 1000000);
    ZTEST_CHECK(left_out > 0);
    ZTEST_CHECK_EQ(outside, 0);
    ZTEST_CHECK_EQ(after.left_out_outside - before.left_out_outside, 0);
}

/* How far the alphas of the card's own floats move from the processor's. */
void check_native_alphas(Pack &pack) {
    if (zr_scene_set_vertex_stage(ctx, ZR_VERTEX_STAGE_COMPARE, 1) != ZR_VERTEX_STAGE_COMPARE) {
        std::printf("comparison: not available\n");
        return;
    }
    static ZrVertexStageCompare compare;
    uint64_t items = 0;
    seed = 12345;
    draw_models(pack, &items, false);
    zr_scene_vertex_stage_compare(&compare);
    uint64_t vertices = 0, alpha_differ = 0, alpha_max = 0, integer_differ = 0;
    for (int family = 0; family < ZR_FAMILY_COUNT; family++)
        for (int variant = 0; variant < ZR_VSTAGE_VARIANTS; variant++) {
            const ZrVertexStageDiff &d = compare.native[family][variant];
            vertices += d.vertices;
            alpha_differ += d.field_differ[ZR_VSTAGE_A];
            alpha_max = std::max(alpha_max, d.field_max[ZR_VSTAGE_A]);
            integer_differ += compare.integer[family][variant].differ;
        }
    std::printf("comparison: %llu vertices of the card's own floats, %llu with another alpha, largest difference %llu; "
                "%llu vertices of the integer stage differ\n",
                static_cast<unsigned long long>(vertices), static_cast<unsigned long long>(alpha_differ),
                static_cast<unsigned long long>(alpha_max), static_cast<unsigned long long>(integer_differ));
    ZTEST_CHECK(vertices > 1000000);
    ZTEST_CHECK(alpha_max <= 1);
    ZTEST_CHECK_EQ(integer_differ, 0);
}

} // namespace

int main(int argc, char **argv) {
    zlog_add_console_sink();
    check_edges();
    check_products();

    Pack pack;
    int error = 0;
    pack.pack = zpk_open(X1_TEST_RENDER_PACK, &error);
    if (!pack.pack) {
        std::printf("no render pack at %s: the models are not checked\n", X1_TEST_RENDER_PACK);
        return ztest_failures == 0 ? X1_TEST_SKIP : 1;
    }
    for (uint64_t i = 0, n = zpk_entry_count(pack.pack); i < n; i++) {
        ZpkEntryInfo info;
        char magic[4];
        if (zpk_entry_info(pack.pack, i, &info) == 0 && info.size > 64 && zpk_read(pack.pack, i, 0, magic, 4) == 0 &&
            std::memcmp(magic, "ZMD1", 4) == 0)
            pack.models.push_back(i);
    }
    pack.fs = zfs_create(0);
    zfs_mount_pack(pack.fs, X1_TEST_RENDER_PACK, 0, nullptr);

    ZrContextDesc desc = {};
    desc.backend = argc > 2 && std::strcmp(argv[2], "gl") == 0 ? ZR_GPU_BACKEND_GL : ZR_GPU_BACKEND_DEFAULT;
    desc.window_width = 1920;
    desc.window_height = 1080;
    ctx = zr_context_create(&desc);
    if (!ctx) {
        std::printf("no device, the models are not checked\n");
        zfs_destroy(pack.fs);
        zpk_close(pack.pack);
        return ztest_failures == 0 ? X1_TEST_SKIP : 1;
    }
    if (zr_scene_set_vertex_stage(ctx, ZR_VERTEX_STAGE_FAST, 0) != ZR_VERTEX_STAGE_FAST) {
        std::printf("the card does not run the vertex stage, the models are not checked\n");
        zr_context_destroy(ctx);
        zfs_destroy(pack.fs);
        zpk_close(pack.pack);
        return ztest_failures == 0 ? X1_TEST_SKIP : 1;
    }
    zr_scene_alpha_check_enable(true);
    check_stage(pack, ZR_VERTEX_STAGE_FAST, "fast");
    check_stage(pack, ZR_VERTEX_STAGE_VERY_FAST, "very_fast");
    zr_scene_alpha_check_enable(false);
    check_native_alphas(pack);
    zr_context_destroy(ctx);
    zfs_destroy(pack.fs);
    zpk_close(pack.pack);
    ZTEST_END();
}
