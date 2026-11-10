/* zview: renders a model from the converted packs to a PNG file, without a window.
 *
 *   zview <main.zpk> <render.zpk> <model game path> <out.png> [--yaw deg] [--pitch deg]
 *         [--distance d] [--set <texture set path>] [--fov deg] [--block n]
 *
 * The model twin and its texture set twin are read through the scene renderer of the base.
 * The view is an orbit camera around the model's bounding sphere with the game's projection
 * conventions: a frustum eight times wider than the picture, so that clip space covers the
 * whole drawing area of 4096 units, the screen centred on 2048, and a depth of 24 bits with
 * the near plane at the largest value.
 * Every block is drawn in an opaque pass state: depth test greater-or-equal with depth
 * write, no blend, and an alpha test for the blocks whose material is marked transparent. */
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_scene.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

const float kPi = 3.14159265358979f;
/* Material flags of the original: the transparent kinds and the map vertex layout. */
const uint32_t kMaterialTransparent = 0x2 | 0x4, kMaterialMapLayout = 0x10;
/* Alpha references of the original's cutout test: map blocks and the default of the others. */
const uint8_t kAlphaRefMap = 0x7F, kAlphaRefDefault = 117;

struct Vec3 {
    float x, y, z;
};
Vec3 sub(Vec3 a, Vec3 b) {
    return {a.x - b.x, a.y - b.y, a.z - b.z};
}
float dot(Vec3 a, Vec3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
Vec3 cross(Vec3 a, Vec3 b) {
    return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Vec3 normalize(Vec3 a) {
    float length = std::sqrt(dot(a, a));
    return length > 0 ? Vec3{a.x / length, a.y / length, a.z / length} : a;
}

/* a * b for row vectors: a is applied first. */
void multiply(float out[16], const float a[16], const float b[16]) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            float sum = 0;
            for (int k = 0; k < 4; k++)
                sum += a[i * 4 + k] * b[k * 4 + j];
            out[i * 4 + j] = sum;
        }
}

/* World to camera for a camera at eye that looks at target, with y up. The camera looks
 * along its negative z axis. */
void look_at(float out[16], Vec3 eye, Vec3 target) {
    Vec3 forward = normalize(sub(target, eye));
    Vec3 right = normalize(cross(forward, Vec3{0, 1, 0}));
    Vec3 up = cross(right, forward);
    const Vec3 axes[3] = {right, up, Vec3{-forward.x, -forward.y, -forward.z}};
    std::memset(out, 0, 16 * sizeof(float));
    for (int j = 0; j < 3; j++) {
        out[0 * 4 + j] = axes[j].x;
        out[1 * 4 + j] = axes[j].y;
        out[2 * 4 + j] = axes[j].z;
        out[3 * 4 + j] = -dot(eye, axes[j]);
    }
    out[15] = 1;
}

/* The frustum matrix of the game's cameras, for row vectors. */
void frustum(float out[16], float right, float top, float near, float far) {
    std::memset(out, 0, 16 * sizeof(float));
    out[0] = near / right;
    out[5] = near / top;
    out[10] = -(far + near) / (far - near);
    out[11] = -1;
    out[14] = -2 * far * near / (far - near);
}

int usage() {
    std::fprintf(stderr, "usage: zview <main.zpk> <render.zpk> <model game path> <out.png> [--yaw deg] [--pitch deg]\n"
                         "             [--distance d] [--set <texture set path>] [--fov deg] [--block n]\n");
    return 2;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 5)
        return usage();
    const char *main_pack = argv[1], *render_pack = argv[2], *model_path = argv[3], *out_path = argv[4];
    float yaw = 30, pitch = 20, distance = 0, fov = 40;
    int only_block = -1;
    const char *set_path = nullptr;
    for (int i = 5; i < argc; i++) {
        std::string arg = argv[i];
        if (i + 1 >= argc)
            return usage();
        if (arg == "--yaw")
            yaw = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--pitch")
            pitch = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--distance")
            distance = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--fov")
            fov = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--block")
            only_block = std::atoi(argv[++i]);
        else if (arg == "--set")
            set_path = argv[++i];
        else
            return usage();
    }
    zlog_add_console_sink();

    ZfsSystem *fs = zfs_create(0);
    if (zfs_mount_pack(fs, main_pack, 0, nullptr) != Z_OK || zfs_mount_pack(fs, render_pack, 1, nullptr) != Z_OK) {
        std::fprintf(stderr, "zview: the packs cannot be mounted\n");
        return 1;
    }
    ZrContextDesc desc = {};
    desc.window_width = ZR_GAME_WIDTH;
    desc.window_height = ZR_GAME_HEIGHT;
    ZrContext *ctx = zr_context_create(&desc);
    if (!ctx) {
        std::fprintf(stderr, "zview: no graphics device\n");
        return 1;
    }
    ZrModel *model = zr_model_open_path(ctx, fs, model_path);
    if (!model) {
        std::fprintf(stderr, "zview: no model twin for '%s'\n", model_path);
        return 1;
    }
    ZrModelInfo info;
    zr_model_info(model, &info);
    ZrTextureSet *set = nullptr;
    if (set_path) {
        set = zr_texture_set_open_path(ctx, fs, set_path);
    } else if (info.binding_count > 0) {
        uint8_t key[16];
        zr_model_binding(model, 0, key, nullptr);
        set = zr_texture_set_open(ctx, fs, key);
    }
    if (!set)
        std::fprintf(stderr, "zview: no texture set, the model is drawn untextured\n");
    int missing = set ? zr_model_bind(model, set) : 0;
    std::printf("model '%s': %u blocks, %u runs, %u materials, %u vertices, %u parts, %u joints, %u bindings\n",
                info.name, info.block_count, info.run_count, info.material_count, info.vertex_count, info.part_count,
                info.joint_count, info.binding_count);
    if (set)
        std::printf("texture set: %u images, %d material windows without an image\n", zr_texture_set_image_count(set),
                    missing);

    /* The camera orbits the bounding sphere. */
    Vec3 target = {info.sphere[0], info.sphere[1], info.sphere[2]};
    float radius = info.sphere[3] > 0 ? info.sphere[3] : 1.0f;
    if (distance <= 0)
        distance = radius * 2.6f;
    float yaw_r = yaw * kPi / 180, pitch_r = pitch * kPi / 180;
    Vec3 eye = {target.x + distance * std::sin(yaw_r) * std::cos(pitch_r), target.y + distance * std::sin(pitch_r),
                target.z + distance * std::cos(yaw_r) * std::cos(pitch_r)};

    ZrViewParams view = {};
    look_at(view.view_matrix, eye, target);
    /* The picture's top edge lies at tan(fov / 2) and clip space reaches 8 times as far
     * (4096 units of drawing area for 512 pixels). The width follows from the pixel shape of
     * the 512 pixel mode: 12.272727 / 10.8 wider than tall. */
    const float kGuard = 4096.0f / 512.0f;
    const float kPixelAspect = 12.272727f / 10.8f;
    float near = std::max(0.01f, distance * 0.01f), far = 99000.0f;
    float top = near * std::tan(fov * kPi / 360) * kGuard;
    float right = top * (ZR_GAME_WIDTH * kPixelAspect / ZR_GAME_HEIGHT);
    float projection[16];
    frustum(projection, right, top, near, far);
    multiply(view.clip_matrix, view.view_matrix, projection);
    view.screen_scale[0] = 2048.0f;
    view.screen_scale[1] = -(4096.0f * ZR_GAME_HEIGHT / ZR_GAME_WIDTH) * 0.5f;
    view.screen_scale[2] = -(16777215.0f * 0.5f);
    view.screen_offset[0] = 2048.0f;
    view.screen_offset[1] = 2048.0f;
    view.screen_offset[2] = 16777215.0f * 0.5f;
    view.draw_origin[0] = 2048.0f - ZR_GAME_WIDTH / 2;
    view.draw_origin[1] = 2048.0f - ZR_GAME_HEIGHT / 2;
    view.fog_params[0] = 0;
    view.fog_params[1] = 255;
    view.fog_params[2] = 255;

    /* One light from the upper front of the camera's side and an ambient term. */
    Vec3 light_world =
        normalize(Vec3{eye.x - target.x + 0.4f * distance, eye.y - target.y + 0.8f * distance, eye.z - target.z});
    static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

    std::vector<ZrDrawItem> items;
    std::vector<ZrLightParams> lights(info.block_count);
    int skinned = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (uint32_t b = 0; b < info.block_count; b++) {
            if (only_block >= 0 && static_cast<uint32_t>(only_block) != b)
                continue;
            ZrModelBlockInfo block;
            zr_model_block(model, b, &block);
            bool transparent = (block.material_flags & kMaterialTransparent) != 0;
            if (transparent != (pass == 1))
                continue;
            ZrDrawItem item;
            zr_draw_item_default(&item, model, set, b);
            item.pass = static_cast<uint16_t>(pass);
            item.state.depth_test = ZR_DEPTH_GEQUAL;
            item.state.depth_write = 1;
            item.state.blend = ZR_BLEND_NONE;
            if (transparent) {
                item.state.alpha_test = ZR_ATEST_GEQUAL;
                item.state.alpha_ref = (block.material_flags & kMaterialMapLayout) ? kAlphaRefMap : kAlphaRefDefault;
                item.state.alpha_fail = ZR_AFAIL_KEEP;
            }
            /* The rest placement of the block's part. */
            const float *part = nullptr;
            if (block.matrix_index_count > 0 && block.matrix_indices[0] >= 1)
                part = zr_model_matrix(model, block.matrix_indices[0] - 1u);
            else if (block.part_id >= 0 && static_cast<uint32_t>(block.part_id) < info.part_count)
                part = zr_model_matrix(model, static_cast<uint32_t>(block.part_id));
            if (!part)
                part = kIdentity;
            item.part_matrix = part;
            /* The light direction in the part's space: the rows of the part matrix against it. */
            ZrLightParams &light = lights[b];
            light = ZrLightParams{};
            for (int k = 0; k < 3; k++)
                light.direction[0][k] =
                    part[k * 4 + 0] * light_world.x + part[k * 4 + 1] * light_world.y + part[k * 4 + 2] * light_world.z;
            for (int k = 0; k < 3; k++) {
                light.color[0][k] = 0.6f;
                light.ambient[k] = 0.55f;
            }
            light.ambient[3] = 1.0f;
            item.lights = &light;
            if (block.joint_mode != 0)
                skinned++;
            items.push_back(item);
        }
    }
    if (skinned)
        std::printf("%d skinned blocks are drawn without joints, in the rest pose of the file\n", skinned);

    /* Two frames: the first also creates the images, the second gives the time of the stage alone. */
    ZrSceneStats stats = {};
    for (int round = 0; round < 2; round++) {
        ZrFrame *frame = zr_frame_begin(ctx);
        zr_clear(frame, 1, 1, 0x00604030u);
        zr_scene_begin_view(frame, &view);
        zr_scene_draw(frame, items.data(), static_cast<int>(items.size()));
        zr_scene_end_view(frame);
        zr_scene_stats(frame, &stats);
        zr_frame_submit(frame);
    }
    std::printf("items %u (skipped %u), runs %u, vertices %u, triangles %u, drawn %u, rejected by the clip rule %u, "
                "draws %u, untextured runs %u, vertex stage %.3f ms\n",
                stats.items, stats.items_skipped, stats.runs, stats.vertices_in, stats.triangles_in,
                stats.triangles_out, stats.triangles_rejected, stats.draws, stats.untextured_runs,
                static_cast<double>(stats.cpu_microseconds) / 1000.0);

    std::vector<uint8_t> pixels(ZR_GAME_WIDTH * ZR_GAME_HEIGHT * 4);
    if (zr_target_read(ctx, 0, 0, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, pixels.data()) != Z_OK) {
        std::fprintf(stderr, "zview: the target cannot be read\n");
        return 1;
    }
    for (size_t i = 3; i < pixels.size(); i += 4)
        pixels[i] = 255;
    if (!stbi_write_png(out_path, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, 4, pixels.data(), ZR_GAME_WIDTH * 4)) {
        std::fprintf(stderr, "zview: '%s' cannot be written\n", out_path);
        return 1;
    }
    std::printf("wrote %s\n", out_path);

    zr_model_close(model);
    zr_texture_set_close(set);
    zr_context_destroy(ctx);
    zfs_destroy(fs);
    return 0;
}
