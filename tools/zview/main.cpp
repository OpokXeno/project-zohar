/* zview: renders a model from the converted packs to a PNG file, without a window.
 *
 *   zview <main.zpk> <render.zpk> <model game path> <out.png> [--yaw deg] [--pitch deg]
 *         [--distance d] [--set <texture set path>] [--fov deg] [--block n]
 *         [--with <model game path>]... [--pose rest|bend] [--joint n] [--angle deg]
 *         [--axis x|y|z] [--root n] [--point x,y,z,r,g,b]... [--shape weight] [--family n]
 *         [--sides both|front|back] [--no-highlight] [--target x,y,z]
 *
 * --with draws further models in the same scene, each with the first texture set of its
 * twin. A character's face is a model of its own, so "char\pc\kosmos.lex" needs
 * --with "char\pc\kosmos_face.lex" to have one.
 * --pose bend turns one skin joint of the first model, and every joint below it, by --angle
 * about --axis through the joint's rest position. The twin has no skeleton, so "below" is
 * taken from the skin itself: two joints are neighbours when one vertex is weighted to both,
 * and the joints below --joint are those whose way to --root leads through it.
 * --point adds a point light at a world position with a color on the scale of vertex colors
 * and draws every block with its point light family. At most three.
 *
 * The model twin and its texture set twin are read through the scene renderer of the base.
 * The view is an orbit camera around the model's bounding sphere with the game's projection
 * conventions: a frustum eight times wider than the picture, so that clip space covers the
 * whole drawing area of 4096 units, the screen centred on 2048, and a depth of 24 bits with
 * the near plane at the largest value.
 * Every block is drawn in an opaque pass state: depth test greater-or-equal with depth
 * write, no blend, and an alpha test for the blocks whose material is marked transparent.
 * A block that asks for both sides in two passes is drawn as two items, back then front. */
#include "zohar/zfs.h"
#include "zohar/zlog.h"
#include "zohar/zr.h"
#include "zohar/zr_scene.h"
#include "zohar/zrt.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>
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
                         "             [--distance d] [--set <texture set path>] [--fov deg] [--block n]\n"
                         "             [--with <model game path>]... [--pose rest|bend] [--joint n] [--angle deg]\n"
                         "             [--axis x|y|z] [--root n] [--point x,y,z,r,g,b]... [--shape weight]\n"
                         "             [--family n] [--sides both|front|back] [--no-highlight]\n"
                         "             [--target x,y,z]\n");
    return 2;
}

/* The inverse of a placement matrix: rotation, scale and translation, no projection. False
 * when it has none. */
bool invert_placement(float out[16], const float m[16]) {
    float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (std::fabs(det) < 1e-20f)
        return false;
    float r = 1.0f / det;
    out[0] = (e * i - f * h) * r;
    out[1] = (c * h - b * i) * r;
    out[2] = (b * f - c * e) * r;
    out[4] = (f * g - d * i) * r;
    out[5] = (a * i - c * g) * r;
    out[6] = (c * d - a * f) * r;
    out[8] = (d * h - e * g) * r;
    out[9] = (b * g - a * h) * r;
    out[10] = (a * e - b * d) * r;
    out[3] = out[7] = out[11] = 0;
    for (int k = 0; k < 3; k++)
        out[12 + k] = -(m[12] * out[k] + m[13] * out[4 + k] + m[14] * out[8 + k]);
    out[15] = 1;
    return true;
}

/* A point as a row vector through a placement matrix. */
Vec3 transform_point(Vec3 p, const float m[16]) {
    return {p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12], p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13],
            p.x * m[2] + p.y * m[6] + p.z * m[10] + m[14]};
}

const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};

/* One model of the scene with what its items point to. */
struct Loaded {
    ZrModel *model = nullptr;
    ZrTextureSet *set = nullptr;
    ZrModelInfo info = {};
    std::vector<float> skin;               /* the posed skin matrices, 16 floats per joint */
    std::vector<std::vector<float>> bones; /* per block: the matrices of its index list */
    std::vector<ZrLightParams> lights;     /* per block */
};

/* The skin joints that move with a joint: those whose way to the root, over joints that
 * share a weighted vertex, leads through it. The joint itself is one of them. */
std::vector<char> joints_below(const Loaded &m, uint32_t joint, uint32_t root) {
    const uint32_t joints = m.info.joint_count, first = m.info.part_count * 2 + 1;
    std::vector<std::vector<uint32_t>> next(joints);
    for (uint32_t b = 0; b < m.info.block_count; b++) {
        ZrModelBlockInfo block;
        const uint8_t *indices = nullptr;
        const float *weights = nullptr;
        zr_model_block(m.model, b, &block);
        if (zr_model_block_skin(m.model, b, &indices, &weights) != Z_OK)
            continue;
        for (uint32_t v = 0; v < block.vertex_count; v++) {
            uint32_t used[4], count = 0;
            for (int k = 0; k < 4; k++) {
                uint32_t entry = indices[v * 4 + k];
                if (entry == 0xFF || entry >= block.matrix_index_count || weights[v * 4 + k] <= 0.0f)
                    continue;
                uint32_t index = block.matrix_indices[entry];
                if (index >= first && index - first < joints)
                    used[count++] = index - first;
            }
            for (uint32_t i = 0; i < count; i++)
                for (uint32_t j = 0; j < count; j++)
                    if (i != j)
                        next[used[i]].push_back(used[j]);
        }
    }
    /* Breadth first from the root, never through the joint. What the walk does not reach
     * from the joints that touch the bent one hangs below it. */
    std::vector<char> reached(joints, 0), below(joints, 0);
    std::vector<uint32_t> queue;
    if (root < joints && root != joint) {
        reached[root] = 1;
        queue.push_back(root);
    }
    for (size_t at = 0; at < queue.size(); at++)
        for (uint32_t n : next[queue[at]])
            if (!reached[n] && n != joint) {
                reached[n] = 1;
                queue.push_back(n);
            }
    queue.assign(1, joint);
    below[joint] = 1;
    for (size_t at = 0; at < queue.size(); at++)
        for (uint32_t n : next[queue[at]])
            if (!reached[n] && !below[n]) {
                below[n] = 1;
                queue.push_back(n);
            }
    return below;
}

} // namespace

int main(int argc, char **argv) {
    if (argc < 5)
        return usage();
    /* The scene renderer computes the vertices in the console's float mode, as the game does. */
    zrt_float_mode_enter();
    const char *main_pack = argv[1], *render_pack = argv[2], *model_path = argv[3], *out_path = argv[4];
    float yaw = 30, pitch = 20, distance = 0, fov = 40;
    int only_block = -1;
    const char *set_path = nullptr;
    std::vector<const char *> extra_paths;
    bool bend = false, highlights = true;
    int pose_joint = 0, pose_root = 0, pose_axis = 2, family_override = 0, sides_override = -1;
    float pose_angle = 60, shape_weight = 0, aim[3] = {};
    bool have_aim = false;
    struct Point {
        float v[6];
    };
    std::vector<Point> points;
    for (int i = 5; i < argc; i++) {
        std::string arg = argv[i];
        if (arg == "--no-highlight") {
            highlights = false;
            continue;
        }
        if (i + 1 >= argc)
            return usage();
        if (arg == "--with")
            extra_paths.push_back(argv[++i]);
        else if (arg == "--pose") {
            std::string pose = argv[++i];
            if (pose != "rest" && pose != "bend")
                return usage();
            bend = pose == "bend";
        } else if (arg == "--joint")
            pose_joint = std::atoi(argv[++i]);
        else if (arg == "--root")
            pose_root = std::atoi(argv[++i]);
        else if (arg == "--angle")
            pose_angle = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--axis") {
            std::string axis = argv[++i];
            if (axis != "x" && axis != "y" && axis != "z")
                return usage();
            pose_axis = axis[0] - 'x';
        } else if (arg == "--target") {
            if (std::sscanf(argv[++i], "%f,%f,%f", &aim[0], &aim[1], &aim[2]) != 3)
                return usage();
            have_aim = true;
        } else if (arg == "--shape")
            shape_weight = static_cast<float>(std::atof(argv[++i]));
        else if (arg == "--family")
            family_override = std::atoi(argv[++i]);
        else if (arg == "--sides") {
            std::string sides = argv[++i];
            sides_override = sides == "front" ? ZR_SIDES_FRONT : sides == "back" ? ZR_SIDES_BACK : ZR_SIDES_BOTH;
        } else if (arg == "--point") {
            Point point = {};
            if (std::sscanf(argv[++i], "%f,%f,%f,%f,%f,%f", &point.v[0], &point.v[1], &point.v[2], &point.v[3],
                            &point.v[4], &point.v[5]) != 6 ||
                points.size() == 3)
                return usage();
            points.push_back(point);
        } else if (arg == "--yaw")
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
    std::vector<Loaded> loaded;
    for (size_t m = 0; m <= extra_paths.size(); m++) {
        const char *path = m == 0 ? model_path : extra_paths[m - 1];
        Loaded entry;
        entry.model = zr_model_open_path(ctx, fs, path);
        if (!entry.model) {
            std::fprintf(stderr, "zview: no model twin for '%s'\n", path);
            return 1;
        }
        zr_model_info(entry.model, &entry.info);
        if (m == 0 && set_path) {
            entry.set = zr_texture_set_open_path(ctx, fs, set_path);
        } else if (entry.info.binding_count > 0) {
            uint8_t key[16];
            zr_model_binding(entry.model, 0, key, nullptr);
            entry.set = zr_texture_set_open(ctx, fs, key);
        }
        if (!entry.set)
            std::fprintf(stderr, "zview: no texture set, '%s' is drawn untextured\n", path);
        int missing = entry.set ? zr_model_bind(entry.model, entry.set) : 0;
        const ZrModelInfo &i = entry.info;
        std::printf("model '%s': %u blocks, %u runs, %u materials, %u vertices, %u parts, %u joints, %u bindings\n",
                    i.name, i.block_count, i.run_count, i.material_count, i.vertex_count, i.part_count, i.joint_count,
                    i.binding_count);
        if (entry.set)
            std::printf("texture set: %u images, %d material windows without an image\n",
                        zr_texture_set_image_count(entry.set), missing);
        /* The skin matrices of the file are the rest pose. */
        entry.skin.resize(entry.info.joint_count * 16ull);
        for (uint32_t j = 0; j < entry.info.joint_count; j++)
            std::memcpy(&entry.skin[j * 16ull], zr_model_matrix(entry.model, entry.info.part_count * 2 + j),
                        16 * sizeof(float));
        loaded.push_back(std::move(entry));
    }
    const ZrModelInfo &info = loaded[0].info;

    /* The test pose: a turn about the rest position of one joint, for it and the joints below. */
    if (bend) {
        Loaded &m = loaded[0];
        if (pose_joint < 0 || static_cast<uint32_t>(pose_joint) >= info.joint_count) {
            std::fprintf(stderr, "zview: the model has %u skin joints\n", info.joint_count);
            return 1;
        }
        /* The fourth matrix array holds the inverse of each joint's rest placement, so the
         * rest position is the translation of its inverse. */
        float rest[16];
        const float *inverse_rest =
            zr_model_matrix(m.model, info.part_count * 2 + info.joint_count + static_cast<uint32_t>(pose_joint));
        if (!invert_placement(rest, inverse_rest)) {
            std::fprintf(stderr, "zview: joint %d has no rest placement\n", pose_joint);
            return 1;
        }
        float angle = pose_angle * kPi / 180, c = std::cos(angle), sn = std::sin(angle);
        float turn[16];
        std::memcpy(turn, kIdentity, sizeof(turn));
        int u = (pose_axis + 1) % 3, v = (pose_axis + 2) % 3;
        turn[u * 4 + u] = c;
        turn[u * 4 + v] = sn;
        turn[v * 4 + u] = -sn;
        turn[v * 4 + v] = c;
        float to_origin[16], back[16], step[16], bent[16];
        std::memcpy(to_origin, kIdentity, sizeof(to_origin));
        std::memcpy(back, kIdentity, sizeof(back));
        for (int k = 0; k < 3; k++) {
            to_origin[12 + k] = -rest[12 + k];
            back[12 + k] = rest[12 + k];
        }
        multiply(step, to_origin, turn);
        multiply(bent, step, back);
        std::vector<char> below = joints_below(m, static_cast<uint32_t>(pose_joint), static_cast<uint32_t>(pose_root));
        int moved = 0;
        for (uint32_t j = 0; j < info.joint_count; j++) {
            if (!below[j])
                continue;
            float posed[16];
            multiply(posed, &m.skin[j * 16ull], bent);
            std::memcpy(&m.skin[j * 16ull], posed, sizeof(posed));
            moved++;
        }
        std::printf("pose: joint %d at (%.3f, %.3f, %.3f) turned %.1f degrees about %c, %d of %u joints move\n",
                    pose_joint, static_cast<double>(rest[12]), static_cast<double>(rest[13]),
                    static_cast<double>(rest[14]), static_cast<double>(pose_angle), 'x' + pose_axis, moved,
                    info.joint_count);
    }

    /* The camera orbits the bounding sphere. */
    Vec3 target = {info.sphere[0], info.sphere[1], info.sphere[2]};
    if (have_aim)
        target = Vec3{aim[0], aim[1], aim[2]};
    float radius = info.sphere[3] > 0 ? info.sphere[3] : 1.0f;
    if (distance <= 0)
        distance = radius * 2.6f;
    std::printf("bounding sphere: centre (%g, %g, %g), radius %g\n", info.sphere[0], info.sphere[1], info.sphere[2],
                info.sphere[3]);
    float yaw_r = yaw * kPi / 180, pitch_r = pitch * kPi / 180;
    Vec3 eye = {target.x + distance * std::sin(yaw_r) * std::cos(pitch_r), target.y + distance * std::sin(pitch_r),
                target.z + distance * std::cos(yaw_r) * std::cos(pitch_r)};

    ZrViewParams view = {};
    look_at(view.camera.view, eye, target);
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
    multiply(view.clip_matrix, view.camera.view, projection);
    view.camera.id = 1;
    view.camera.flags = ZR_VIEW_CAMERA_VALID;
    view.camera.position[0] = eye.x;
    view.camera.position[1] = eye.y;
    view.camera.position[2] = eye.z;
    view.camera.position[3] = 1.0f;
    view.camera.tan_half_fov = std::tan(fov * kPi / 360);
    view.camera.aspect = ZR_GAME_WIDTH * kPixelAspect / ZR_GAME_HEIGHT;
    view.camera.guard = kGuard;
    view.camera.near_z = near;
    view.camera.far_z = far;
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

    std::vector<ZrDrawItem> items;
    int skinned = 0;
    for (Loaded &m : loaded) {
        m.lights.resize(m.info.block_count);
        m.bones.resize(m.info.block_count);
    }
    for (int pass = 0; pass < 2; pass++) {
        for (size_t index = 0; index < loaded.size(); index++) {
            Loaded &m = loaded[index];
            for (uint32_t b = 0; b < m.info.block_count; b++) {
                if (index == 0 && only_block >= 0 && static_cast<uint32_t>(only_block) != b)
                    continue;
                ZrModelBlockInfo block;
                zr_model_block(m.model, b, &block);
                bool transparent = (block.material_flags & kMaterialTransparent) != 0;
                if (transparent != (pass == 1))
                    continue;
                ZrDrawItem item;
                zr_draw_item_default(&item, m.model, m.set, b);
                item.key = static_cast<uint64_t>(index) << 32 | b;
                item.pass = static_cast<uint16_t>(pass);
                item.state.depth_test = ZR_DEPTH_GEQUAL;
                item.state.depth_write = 1;
                item.state.blend = ZR_BLEND_NONE;
                item.shape_weight = shape_weight;
                if (transparent) {
                    item.state.alpha_test = ZR_ATEST_GEQUAL;
                    item.state.alpha_ref =
                        (block.material_flags & kMaterialMapLayout) ? kAlphaRefMap : kAlphaRefDefault;
                    item.state.alpha_fail = ZR_AFAIL_KEEP;
                }
                if (!highlights && item.variant > ZR_VARIANT_LIGHT)
                    item.variant = ZR_VARIANT_LIGHT;
                if (!points.empty())
                    item.family = static_cast<uint16_t>(block.point_light_family);
                if (family_override > 0)
                    item.family = static_cast<uint16_t>(family_override);
                /* The rest placement of the block's part. */
                const float *part = nullptr;
                if (block.matrix_index_count > 0 && block.matrix_indices[0] >= 1)
                    part = zr_model_matrix(m.model, block.matrix_indices[0] - 1u);
                else if (block.part_id >= 0 && static_cast<uint32_t>(block.part_id) < m.info.part_count)
                    part = zr_model_matrix(m.model, static_cast<uint32_t>(block.part_id));
                if (!part)
                    part = kIdentity;
                item.part_matrix = part;
                /* The matrices of the block's index list: the part's, then the posed skin
                 * matrices of its joints. */
                if (block.joint_mode != 0) {
                    std::vector<float> &bones = m.bones[b];
                    bones.resize(block.matrix_index_count * 16ull);
                    const uint32_t first_joint = m.info.part_count * 2 + 1;
                    for (uint32_t k = 0; k < block.matrix_index_count; k++) {
                        uint32_t entry = block.matrix_indices[k];
                        const float *matrix = kIdentity;
                        if (entry >= first_joint && entry - first_joint < m.info.joint_count)
                            matrix = &m.skin[(entry - first_joint) * 16ull];
                        else if (entry >= 1 && zr_model_matrix(m.model, entry - 1u))
                            matrix = zr_model_matrix(m.model, entry - 1u);
                        std::memcpy(&bones[k * 16ull], matrix, 16 * sizeof(float));
                    }
                    item.bone_matrices = bones.data();
                    item.bone_count = static_cast<int>(block.matrix_index_count);
                    skinned++;
                }
                /* The light direction in the part's space: the rows of the part matrix against
                 * it. The camera and the point lights go through the part's inverse. */
                ZrLightParams &light = m.lights[b];
                light = ZrLightParams{};
                for (int k = 0; k < 3; k++)
                    light.direction[0][k] = part[k * 4 + 0] * light_world.x + part[k * 4 + 1] * light_world.y +
                                            part[k * 4 + 2] * light_world.z;
                for (int k = 0; k < 3; k++) {
                    light.color[0][k] = 0.6f;
                    light.ambient[k] = 0.55f;
                }
                light.ambient[3] = 64.0f; /* the flat color of a drop shadow item */
                float inverse_part[16];
                if (!invert_placement(inverse_part, part))
                    std::memcpy(inverse_part, kIdentity, sizeof(inverse_part));
                Vec3 camera = transform_point(eye, inverse_part);
                light.camera[0] = camera.x;
                light.camera[1] = camera.y;
                light.camera[2] = camera.z;
                light.point_count = static_cast<int>(points.size());
                for (size_t k = 0; k < points.size(); k++) {
                    Vec3 position = transform_point(Vec3{points[k].v[0], points[k].v[1], points[k].v[2]}, inverse_part);
                    light.point_position[k][0] = position.x;
                    light.point_position[k][1] = position.y;
                    light.point_position[k][2] = position.z;
                    for (int lane = 0; lane < 3; lane++)
                        light.point_color[k][lane] = points[k].v[3 + lane];
                }
                item.lights = &light;
                if (sides_override >= 0) {
                    item.sides = static_cast<uint16_t>(sides_override);
                    items.push_back(item);
                } else if (block.sides == 3) {
                    item.sides = ZR_SIDES_BACK;
                    items.push_back(item);
                    item.sides = ZR_SIDES_FRONT;
                    items.push_back(item);
                } else {
                    item.sides = static_cast<uint16_t>(block.sides);
                    items.push_back(item);
                }
            }
        }
    }
    if (skinned)
        std::printf("%d skinned blocks are drawn through their joints, %s\n", skinned,
                    bend ? "in the test pose" : "in the rest pose of the file");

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
    std::printf("skinned vertices %u, blended vertices %u, triangles dropped by the face test %u, highlight strips %u, "
                "reflection strips %u\n",
                stats.vertices_skinned, stats.vertices_blended, stats.triangles_culled, stats.highlight_strips,
                stats.reflection_strips);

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

    for (Loaded &m : loaded) {
        zr_model_close(m.model);
        zr_texture_set_close(m.set);
    }
    zr_context_destroy(ctx);
    zfs_destroy(fs);
    return 0;
}
