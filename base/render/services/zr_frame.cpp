/* Frames, the 2D interface, runtime images, captures and presentation on the device layer. */
#include "zohar/zr.h"

#include "zohar/zlog.h"

#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

namespace {

enum class CmdType { Clear, Draw, Capture, AuxBegin, AuxEnd };

struct Cmd {
    CmdType type = CmdType::Draw;
    /* Clear */
    bool clear_color = false, clear_depth = false;
    uint32_t rgba = 0;
    /* Draw */
    ZrGpuPipelineDesc desc = {};
    ZrGpuDrawParams params = {};
    ZrTextureRef texture = {};
    int sampler = 0;
    uint32_t first = 0, count = 0;
    /* Capture */
    int slot = 0;
    /* AuxBegin */
    int aux_width = 0, aux_height = 0;
};

/* An auxiliary target with its own depth and mask. */
struct AuxTarget {
    int width = 0, height = 0;
    ZrGpuTexture *color = nullptr, *depth = nullptr;
};

const int kAuxMaxSize = 4096;
const size_t kAuxMaxTargets = 8;

struct ImageOp {
    enum Kind { Update, Destroy } kind;
    ZrImage *image;
    std::vector<uint8_t> pixels;
};

/* One GPU draw that a state expands to. */
struct Variant {
    ZrGpuPipelineDesc desc;
    ZrGpuDrawParams params;
};

struct BlendMap {
    uint8_t enable, a, b, c, d, premultiply;
};

const BlendMap kBlend[ZR_BLEND_COUNT] = {
    {0, 0, 0, 0, 0, ZR_PREMULTIPLY_NONE},                                 /* none */
    {1, ZR_SEL_CS, ZR_SEL_CD, ZR_SEL_AS, ZR_SEL_CD, ZR_PREMULTIPLY_NONE}, /* normal */
    /* The additive and subtractive forms scale the source in the fragment stage, which also
     * serves factors above 1.0. */
    {1, ZR_SEL_CS, ZR_SEL_ZERO, ZR_SEL_ONE, ZR_SEL_CD, ZR_PREMULTIPLY_ALPHA},   /* add */
    {1, ZR_SEL_ZERO, ZR_SEL_CS, ZR_SEL_ONE, ZR_SEL_CD, ZR_PREMULTIPLY_ALPHA},   /* subtract */
    {1, ZR_SEL_CS, ZR_SEL_CD, ZR_SEL_FIX, ZR_SEL_CD, ZR_PREMULTIPLY_NONE},      /* fixed */
    {1, ZR_SEL_CS, ZR_SEL_ZERO, ZR_SEL_ONE, ZR_SEL_CD, ZR_PREMULTIPLY_FIX},     /* fixed add */
    {1, ZR_SEL_ZERO, ZR_SEL_CS, ZR_SEL_ONE, ZR_SEL_CD, ZR_PREMULTIPLY_FIX},     /* fixed subtract */
    {1, ZR_SEL_CD, ZR_SEL_ZERO, ZR_SEL_AS, ZR_SEL_ZERO, ZR_PREMULTIPLY_NONE},   /* darken */
    {1, ZR_SEL_CD, ZR_SEL_ZERO, ZR_SEL_FIX, ZR_SEL_ZERO, ZR_PREMULTIPLY_NONE},  /* darken fixed */
    {1, ZR_SEL_CD, ZR_SEL_ZERO, ZR_SEL_FIX, ZR_SEL_CS, ZR_PREMULTIPLY_NONE},    /* darken fixed add */
    {1, ZR_SEL_CS, ZR_SEL_CD, ZR_SEL_AS, ZR_SEL_ZERO, ZR_PREMULTIPLY_NONE},     /* difference */
    {1, ZR_SEL_ZERO, ZR_SEL_ZERO, ZR_SEL_AS, ZR_SEL_CD, ZR_PREMULTIPLY_NONE},   /* keep */
    {1, ZR_SEL_ZERO, ZR_SEL_ZERO, ZR_SEL_AS, ZR_SEL_ZERO, ZR_PREMULTIPLY_NONE}, /* zero */
    {1, ZR_SEL_CD, ZR_SEL_CS, ZR_SEL_AD, ZR_SEL_CS, ZR_PREMULTIPLY_NONE},       /* destination alpha */
};

int log_channel() {
    static const int channel = zlog_channel("render");
    return channel;
}

} // namespace

struct ZrImage {
    ZrContext *context = nullptr;
    int width = 0, height = 0;
    ZrGpuTexture *texture = nullptr; /* owned by the render side */
};

struct ZrFrame {
    ZrContext *context = nullptr;
    std::vector<ZrGpuVertex> vertices;
    std::vector<Cmd> commands;
    std::vector<ImageOp> image_ops;
    ZrState state = {};
    std::vector<Variant> variants; /* what the current state expands to, per topology */
    int variants_topology = -1;
    bool hold = false;     /* the hold switch as it was at submit */
    bool aux_open = false; /* draws go to the auxiliary target */
    int aux_width = 0, aux_height = 0;
    /* What the scene service keeps with the frame (zr_scene.h). */
    void *scene = nullptr;
    void (*scene_destroy)(void *) = nullptr;
    ~ZrFrame() {
        if (scene && scene_destroy)
            scene_destroy(scene);
    }
};

struct ZrContext {
    ZrGpuDevice *gpu = nullptr;
    bool has_window = false;
    int window_width = 0, window_height = 0;
    ZrGpuTexture *targets[2] = {};
    ZrGpuTexture *depth = nullptr;
    ZrGpuTexture *captures[ZR_CAPTURE_SLOTS] = {};
    int current_target = 0; /* the target of the last executed frame */
    int shown_target = 0;   /* the target of the last frame that was shown */
    std::vector<AuxTarget> aux;
    int aux_current = -1; /* the auxiliary target of the last zr_target_aux_begin */
    bool first_frame = true;
    std::atomic<bool> hold{false};
    std::atomic<uint64_t> frames{0};

    std::mutex options_mutex;
    ZrPresentOptions present = {ZR_SCALE_FIT, true, true};
    bool present_dirty = true;
    std::vector<ZrGpuUiVertex> overlay_vertices;
    std::vector<uint32_t> overlay_indices;
    std::vector<ZrGpuUiCommand> overlay_commands;
    bool overlay_set = false;

    std::mutex ops_mutex;
    std::vector<ImageOp> pending_ops; /* image work recorded since the last submitted frame */

    bool threaded = false;
    std::thread thread;
    std::mutex queue_mutex;
    std::condition_variable queue_changed;
    std::deque<ZrFrame *> queue;
    bool busy = false, stopping = false;

    void execute(ZrFrame *frame);
    int aux_get(int width, int height);
    void run();
};

namespace {

void picture_rect(const ZrContext *c, const ZrPresentOptions &options, int *x, int *y, int *w, int *h) {
    int ww = std::max(c->window_width, 1), wh = std::max(c->window_height, 1);
    int pw, ph;
    if (options.scale_mode == ZR_SCALE_SQUARE_PIXELS) {
        int factor = std::max(1, std::min(ww / ZR_GAME_WIDTH, wh / ZR_GAME_HEIGHT));
        pw = ZR_GAME_WIDTH * factor;
        ph = ZR_GAME_HEIGHT * factor;
    } else if (options.scale_mode == ZR_SCALE_INTEGER) {
        /* The largest whole vertical factor whose 4:3 picture fits. */
        int factor = std::max(1, wh / ZR_GAME_HEIGHT);
        while (factor > 1 && ZR_GAME_HEIGHT * factor * 4 / 3 > ww)
            factor--;
        ph = ZR_GAME_HEIGHT * factor;
        pw = ph * 4 / 3;
    } else {
        pw = ww;
        ph = ww * 3 / 4;
        if (ph > wh) {
            ph = wh;
            pw = wh * 4 / 3;
        }
    }
    *w = pw;
    *h = ph;
    *x = (ww - pw) / 2;
    *y = (wh - ph) / 2;
}

/* Expands a state into the GPU draws that give the original's result. */
void expand_state(const ZrState &s, int topology, std::vector<Variant> &out) {
    out.clear();
    const BlendMap &blend = kBlend[s.blend < ZR_BLEND_COUNT ? s.blend : 0];
    Variant base = {};
    base.desc.blend_enable = blend.enable;
    base.desc.blend_a = blend.a;
    base.desc.blend_b = blend.b;
    base.desc.blend_c = blend.c;
    base.desc.blend_d = blend.d;
    base.desc.depth_test = s.depth_test;
    base.desc.depth_write = s.depth_write;
    base.desc.mask_test = s.mask_test == ZR_MASKTEST_WHERE_SET     ? ZR_MASK_TEST_SET
                          : s.mask_test == ZR_MASKTEST_WHERE_CLEAR ? ZR_MASK_TEST_CLEAR
                                                                   : ZR_MASK_TEST_OFF;
    base.desc.mask_write = s.mask_write == ZR_MASK_SET     ? ZR_MASK_WRITE_SET
                           : s.mask_write == ZR_MASK_CLEAR ? ZR_MASK_WRITE_CLEAR
                                                           : ZR_MASK_WRITE_KEEP;
    base.desc.color_mask = static_cast<uint8_t>(((s.color_mask & ZR_WRITE_RGB) ? ZR_COLOR_MASK_RGB : 0) |
                                                ((s.color_mask & ZR_WRITE_A) ? ZR_COLOR_MASK_ALPHA : 0));
    base.desc.topology = static_cast<uint8_t>(topology);
    base.desc.has_depth = 1;
    base.params.tfx = s.texture_function;
    base.params.tcc = s.texture_alpha;
    base.params.alpha_test = ZR_ATEST_ALWAYS;
    base.params.fix = s.fixed_alpha;
    base.params.premultiply = blend.premultiply;
    base.params.fog_enable = s.fog;
    base.params.fog_r = s.fog_color[0];
    base.params.fog_g = s.fog_color[1];
    base.params.fog_b = s.fog_color[2];
    base.params.scissor_enable = s.scissor_enable;
    base.params.scissor_x = s.scissor[0];
    base.params.scissor_y = s.scissor[1];
    base.params.scissor_w = s.scissor[2];
    base.params.scissor_h = s.scissor[3];

    /* The draw for pixels that fail the alpha test and still write something. */
    Variant fail = base;
    bool has_fail = s.alpha_fail != ZR_AFAIL_KEEP;
    switch (s.alpha_fail) {
    case ZR_AFAIL_COLOR_ONLY: fail.desc.depth_write = 0; break;
    case ZR_AFAIL_DEPTH_ONLY:
        fail.desc.color_mask = 0;
        fail.desc.mask_write = ZR_MASK_WRITE_KEEP;
        break;
    case ZR_AFAIL_RGB_ONLY:
        fail.desc.color_mask &= ZR_COLOR_MASK_RGB;
        fail.desc.depth_write = 0;
        fail.desc.mask_write = ZR_MASK_WRITE_KEEP;
        break;
    default: break;
    }

    /* The mask takes the top bit of the source alpha: one draw per value of that bit, for a
     * variant that draws without an alpha test of its own. */
    auto push_from_alpha = [&out](const Variant &v) {
        Variant set = v, clear = v;
        set.params.alpha_test = ZR_ATEST_GEQUAL;
        set.params.alpha_ref = 128;
        set.desc.mask_write = ZR_MASK_WRITE_SET;
        clear.params.alpha_test = ZR_ATEST_GEQUAL;
        clear.params.alpha_ref = 128;
        clear.params.alpha_test_invert = 1;
        clear.desc.mask_write = ZR_MASK_WRITE_CLEAR;
        out.push_back(set);
        out.push_back(clear);
    };
    if (s.alpha_test == ZR_ATEST_ALWAYS) {
        if (s.mask_write == ZR_MASK_FROM_ALPHA)
            push_from_alpha(base);
        else
            out.push_back(base);
        return;
    }
    if (s.alpha_test == ZR_ATEST_NEVER) {
        /* Every pixel fails. A failing pixel that writes the frame's alpha writes the mask
         * from it too. */
        if (has_fail) {
            if (s.mask_write == ZR_MASK_FROM_ALPHA && s.alpha_fail == ZR_AFAIL_COLOR_ONLY)
                push_from_alpha(fail);
            else
                out.push_back(fail);
        }
        return;
    }
    if (s.mask_write == ZR_MASK_FROM_ALPHA) {
        static bool reported = false;
        if (!reported) {
            reported = true;
            zlog_write(log_channel(), ZLOG_WARN,
                       "mask from alpha together with an alpha test is not mapped, the mask is kept");
        }
    }
    Variant pass = base;
    pass.params.alpha_test = s.alpha_test;
    pass.params.alpha_ref = s.alpha_ref;
    out.push_back(pass);
    if (has_fail) {
        fail.params.alpha_test = s.alpha_test;
        fail.params.alpha_ref = s.alpha_ref;
        fail.params.alpha_test_invert = 1;
        out.push_back(fail);
    }
}

ZrGpuVertex convert(const Zr2dVertex &v) {
    ZrGpuVertex out;
    out.x = static_cast<float>(v.x) / 16.0f;
    out.y = static_cast<float>(v.y) / 16.0f;
    out.z = static_cast<float>(v.z & 0xFFFFFFu);
    out.q = v.q;
    out.u = v.s;
    out.v = v.t;
    out.r = static_cast<uint8_t>(v.rgba);
    out.g = static_cast<uint8_t>(v.rgba >> 8);
    out.b = static_cast<uint8_t>(v.rgba >> 16);
    out.a = static_cast<uint8_t>(v.rgba >> 24);
    out.fog = static_cast<float>(v.fog) / 255.0f;
    return out;
}

void emit(ZrFrame *f, int topology, uint32_t first, uint32_t count) {
    if (f->variants_topology != topology) {
        expand_state(f->state, topology, f->variants);
        f->variants_topology = topology;
    }
    int sampler = (f->state.filter_linear ? ZR_SAMPLER_LINEAR : 0) | (f->state.clamp_u ? ZR_SAMPLER_CLAMP_U : 0) |
                  (f->state.clamp_v ? ZR_SAMPLER_CLAMP_V : 0);
    for (const Variant &variant : f->variants) {
        /* A draw that continues the previous one with the same state extends it. */
        if (f->variants.size() == 1 && !f->commands.empty()) {
            Cmd &last = f->commands.back();
            if (last.type == CmdType::Draw && last.first + last.count == first && last.sampler == sampler &&
                last.texture.kind == f->state.texture.kind && last.texture.slot == f->state.texture.slot &&
                last.texture.image == f->state.texture.image &&
                std::memcmp(&last.desc, &variant.desc, sizeof(variant.desc)) == 0 &&
                std::memcmp(&last.params, &variant.params, sizeof(variant.params)) == 0) {
                last.count += count;
                continue;
            }
        }
        Cmd cmd;
        cmd.type = CmdType::Draw;
        cmd.desc = variant.desc;
        cmd.params = variant.params;
        cmd.texture = f->state.texture;
        cmd.sampler = sampler;
        cmd.first = first;
        cmd.count = count;
        f->commands.push_back(cmd);
    }
}

} // namespace

/* The auxiliary target of a size, created on first use. Returns its index or -1. */
int ZrContext::aux_get(int width, int height) {
    for (size_t i = 0; i < aux.size(); i++) {
        if (aux[i].width == width && aux[i].height == height)
            return static_cast<int>(i);
    }
    if (aux.size() >= kAuxMaxTargets) {
        zlog_write(log_channel(), ZLOG_WARN, "too many auxiliary target sizes in one frame");
        return -1;
    }
    AuxTarget t;
    t.width = width;
    t.height = height;
    t.color = zr_gpu_texture_create(gpu, width, height, ZR_GPU_FORMAT_RGBA8,
                                    ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE);
    t.depth = zr_gpu_texture_create(gpu, width, height, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET);
    if (!t.color || !t.depth) {
        zr_gpu_texture_destroy(gpu, t.color);
        zr_gpu_texture_destroy(gpu, t.depth);
        zlog_write(log_channel(), ZLOG_WARN, "no auxiliary target of %d x %d", width, height);
        return -1;
    }
    aux.push_back(t);
    return static_cast<int>(aux.size() - 1);
}

void ZrContext::execute(ZrFrame *frame) {
    /* Image work recorded before this frame was submitted. */
    std::vector<ZrImage *> to_destroy;
    for (ImageOp &op : frame->image_ops) {
        if (op.kind == ImageOp::Update) {
            if (!op.image->texture)
                op.image->texture = zr_gpu_texture_create(gpu, op.image->width, op.image->height, ZR_GPU_FORMAT_RGBA8,
                                                          ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
            zr_gpu_texture_write(gpu, op.image->texture, 0, 0, op.image->width, op.image->height, op.pixels.data());
        } else {
            to_destroy.push_back(op.image);
        }
    }

    /* Auxiliary targets of sizes that went out of use are released between frames, oldest
     * first, when the list is full. */
    while (aux.size() >= kAuxMaxTargets) {
        size_t victim = aux_current == 0 ? 1 : 0;
        zr_gpu_texture_destroy(gpu, aux[victim].color);
        zr_gpu_texture_destroy(gpu, aux[victim].depth);
        aux.erase(aux.begin() + static_cast<std::ptrdiff_t>(victim));
        if (aux_current > static_cast<int>(victim))
            aux_current--;
    }

    /* While held, the shown target stays as it is and the frames after the first held one
     * draw in place into the other target, which already has the picture before them. */
    const bool held = frame->hold;
    const bool in_place = held && current_target != shown_target;
    int target_index = in_place ? current_target : current_target ^ 1;
    ZrGpuTexture *target = targets[target_index];
    /* A frame starts from the picture of the frame before it, as drawing into the same
     * buffer did. The very first frame starts from black. */
    ZrGpuClear clear = {};
    if (first_frame) {
        clear.clear_color = clear.clear_depth = clear.clear_mask = true;
        first_frame = false;
    } else if (!in_place) {
        zr_gpu_copy(gpu, targets[current_target], target);
    }
    /* The pass that draws take part in: the game target or an auxiliary target. */
    ZrGpuTexture *pass_color = target, *pass_depth = depth;
    bool aux_failed = false; /* inside an auxiliary target that could not be created */
    uint32_t base = frame->vertices.empty()
                        ? 0
                        : zr_gpu_vertices(gpu, frame->vertices.data(), static_cast<uint32_t>(frame->vertices.size()));
    zr_gpu_pass_begin(gpu, target, depth, &clear);
    for (const Cmd &cmd : frame->commands) {
        switch (cmd.type) {
        case CmdType::Clear: {
            ZrGpuClear c = {};
            c.clear_color = cmd.clear_color;
            c.clear_depth = cmd.clear_depth;
            c.clear_mask = cmd.clear_color;
            uint8_t alpha = static_cast<uint8_t>(cmd.rgba >> 24);
            c.r = static_cast<float>(cmd.rgba & 0xFF) / 255.0f;
            c.g = static_cast<float>((cmd.rgba >> 8) & 0xFF) / 255.0f;
            c.b = static_cast<float>((cmd.rgba >> 16) & 0xFF) / 255.0f;
            c.a = static_cast<float>(std::min<int>(alpha, 128)) / 128.0f;
            c.mask = alpha >= 128 ? 1 : 0;
            c.z = 0;
            if (!aux_failed)
                zr_gpu_pass_begin(gpu, pass_color, pass_depth, &c);
            break;
        }
        case CmdType::Draw: {
            if (aux_failed)
                break;
            ZrGpuTexture *texture = nullptr;
            if (cmd.texture.kind == ZR_TEXTURE_IMAGE && cmd.texture.image)
                texture = cmd.texture.image->texture;
            else if (cmd.texture.kind == ZR_TEXTURE_CAPTURE && cmd.texture.slot < ZR_CAPTURE_SLOTS)
                texture = captures[cmd.texture.slot];
            else if (cmd.texture.kind == ZR_TEXTURE_AUX && aux_current >= 0)
                texture = aux[static_cast<size_t>(aux_current)].color;
            if (cmd.texture.kind != ZR_TEXTURE_NONE && !texture)
                break; /* an image that never received pixels draws nothing */
            if (texture && texture == pass_color)
                break; /* a target is not its own texture */
            ZrGpuDrawParams params = cmd.params;
            params.texture_is_target = cmd.texture.kind == ZR_TEXTURE_CAPTURE || cmd.texture.kind == ZR_TEXTURE_AUX;
            zr_gpu_draw(gpu, zr_gpu_pipeline_get(gpu, &cmd.desc), texture, cmd.sampler, base + cmd.first, cmd.count,
                        &params);
            break;
        }
        case CmdType::Capture:
            zr_gpu_copy(gpu, target, captures[cmd.slot]);
            zr_gpu_pass_begin(gpu, pass_color, pass_depth, nullptr);
            break;
        case CmdType::AuxBegin: {
            int index = aux_get(cmd.aux_width, cmd.aux_height);
            aux_failed = index < 0;
            if (aux_failed)
                break;
            aux_current = index;
            pass_color = aux[static_cast<size_t>(index)].color;
            pass_depth = aux[static_cast<size_t>(index)].depth;
            /* The target starts empty: color and alpha 0, farthest depth, mask clear. */
            ZrGpuClear c = {};
            c.clear_color = c.clear_depth = c.clear_mask = true;
            zr_gpu_pass_begin(gpu, pass_color, pass_depth, &c);
            break;
        }
        case CmdType::AuxEnd:
            aux_failed = false;
            pass_color = target;
            pass_depth = depth;
            zr_gpu_pass_begin(gpu, pass_color, pass_depth, nullptr);
            break;
        }
    }
    zr_gpu_pass_end(gpu);
    current_target = target_index;
    if (!held)
        shown_target = target_index;

    if (has_window) {
        ZrPresentOptions options;
        ZrGpuUiList overlay = {};
        bool use_overlay;
        {
            std::lock_guard<std::mutex> lock(options_mutex);
            options = present;
            if (present_dirty) {
                zr_gpu_set_vsync(gpu, options.vsync);
                present_dirty = false;
            }
            use_overlay = overlay_set;
            overlay.vertices = overlay_vertices.data();
            overlay.vertex_count = static_cast<uint32_t>(overlay_vertices.size());
            overlay.indices = overlay_indices.data();
            overlay.index_count = static_cast<uint32_t>(overlay_indices.size());
            overlay.commands = overlay_commands.data();
            overlay.command_count = static_cast<uint32_t>(overlay_commands.size());
        }
        ZrGpuPresentDesc desc = {};
        desc.filter = options.linear_filter ? ZR_PRESENT_LINEAR : ZR_PRESENT_NEAREST;
        picture_rect(this, options, &desc.dest_x, &desc.dest_y, &desc.dest_w, &desc.dest_h);
        desc.ui = use_overlay ? &overlay : nullptr;
        /* A held frame presents the picture shown before it again. */
        zr_gpu_present(gpu, targets[shown_target], &desc);
    } else {
        zr_gpu_flush(gpu);
    }
    for (ZrImage *image : to_destroy) {
        if (image->texture)
            zr_gpu_texture_destroy(gpu, image->texture);
        delete image;
    }
    frames.fetch_add(1);
    delete frame;
}

void ZrContext::run() {
    for (;;) {
        ZrFrame *frame;
        {
            std::unique_lock<std::mutex> lock(queue_mutex);
            queue_changed.wait(lock, [&] { return stopping || !queue.empty(); });
            if (queue.empty())
                return;
            frame = queue.front();
            queue.pop_front();
            busy = true;
        }
        queue_changed.notify_all();
        execute(frame);
        {
            std::lock_guard<std::mutex> lock(queue_mutex);
            busy = false;
        }
        queue_changed.notify_all();
    }
}

void zr_state_default(ZrState *state) {
    std::memset(state, 0, sizeof(*state));
    state->blend = ZR_BLEND_NONE;
    state->fixed_alpha = 128;
    state->depth_test = ZR_DEPTH_ALWAYS;
    state->alpha_test = ZR_ATEST_ALWAYS;
    state->color_mask = ZR_WRITE_ALL;
    state->texture_function = ZR_TFX_MODULATE;
    state->texture_alpha = 1;
    state->clamp_u = state->clamp_v = 1;
}

ZrContext *zr_context_create(const ZrContextDesc *desc) {
    ZrGpuDevice *gpu = zr_gpu_create(desc->window, desc->window_width, desc->window_height, desc->backend);
    if (!gpu)
        return nullptr;
    ZrContext *c = new ZrContext();
    c->gpu = gpu;
    c->has_window = desc->window != nullptr && desc->window->kind != ZP_NATIVE_NONE;
    c->window_width = desc->window_width;
    c->window_height = desc->window_height;
    const int usage = ZR_GPU_USAGE_TARGET | ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_SOURCE | ZR_GPU_USAGE_COPY_DEST;
    for (ZrGpuTexture *&target : c->targets)
        target = zr_gpu_texture_create(gpu, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, ZR_GPU_FORMAT_RGBA8, usage);
    c->depth =
        zr_gpu_texture_create(gpu, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, ZR_GPU_FORMAT_DEPTH24_STENCIL8, ZR_GPU_USAGE_TARGET);
    for (ZrGpuTexture *&capture : c->captures)
        capture = zr_gpu_texture_create(gpu, ZR_GAME_WIDTH, ZR_GAME_HEIGHT, ZR_GPU_FORMAT_RGBA8,
                                        ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST | ZR_GPU_USAGE_COPY_SOURCE);
    c->threaded = desc->threaded;
    if (c->threaded)
        c->thread = std::thread([c] { c->run(); });
    return c;
}

void zr_context_destroy(ZrContext *c) {
    if (!c)
        return;
    if (c->threaded) {
        zr_context_finish(c);
        {
            std::lock_guard<std::mutex> lock(c->queue_mutex);
            c->stopping = true;
        }
        c->queue_changed.notify_all();
        c->thread.join();
    }
    for (ImageOp &op : c->pending_ops) {
        if (op.kind == ImageOp::Destroy) {
            if (op.image->texture)
                zr_gpu_texture_destroy(c->gpu, op.image->texture);
            delete op.image;
        }
    }
    for (ZrGpuTexture *t : c->targets)
        zr_gpu_texture_destroy(c->gpu, t);
    for (ZrGpuTexture *t : c->captures)
        zr_gpu_texture_destroy(c->gpu, t);
    for (const AuxTarget &t : c->aux) {
        zr_gpu_texture_destroy(c->gpu, t.color);
        zr_gpu_texture_destroy(c->gpu, t.depth);
    }
    zr_gpu_texture_destroy(c->gpu, c->depth);
    zr_gpu_destroy(c->gpu);
    delete c;
}

ZrGpuDevice *zr_context_gpu(ZrContext *c) {
    return c->gpu;
}

void zr_context_resize(ZrContext *c, int window_width, int window_height) {
    zr_context_finish(c);
    c->window_width = window_width;
    c->window_height = window_height;
    zr_gpu_resize(c->gpu, window_width, window_height);
}

void zr_context_set_present(ZrContext *c, const ZrPresentOptions *options) {
    std::lock_guard<std::mutex> lock(c->options_mutex);
    c->present = *options;
    c->present_dirty = true;
}

void zr_context_picture_rect(ZrContext *c, int *x, int *y, int *width, int *height) {
    ZrPresentOptions options;
    {
        std::lock_guard<std::mutex> lock(c->options_mutex);
        options = c->present;
    }
    int px, py, pw, ph;
    picture_rect(c, options, &px, &py, &pw, &ph);
    if (x)
        *x = px;
    if (y)
        *y = py;
    if (width)
        *width = pw;
    if (height)
        *height = ph;
}

void zr_context_set_overlay(ZrContext *c, const ZrGpuUiList *list) {
    ZDBG_ASSERT(!c->threaded || list == nullptr);
    std::lock_guard<std::mutex> lock(c->options_mutex);
    c->overlay_set = list != nullptr && list->command_count > 0;
    if (!c->overlay_set)
        return;
    c->overlay_vertices.assign(list->vertices, list->vertices + list->vertex_count);
    c->overlay_indices.assign(list->indices, list->indices + list->index_count);
    c->overlay_commands.assign(list->commands, list->commands + list->command_count);
}

int zr_context_read_window(ZrContext *c, int *width, int *height, void *rgba_out) {
    zr_context_finish(c);
    ZrPresentOptions options;
    ZrGpuUiList overlay = {};
    bool use_overlay;
    {
        std::lock_guard<std::mutex> lock(c->options_mutex);
        options = c->present;
        use_overlay = c->overlay_set;
        overlay.vertices = c->overlay_vertices.data();
        overlay.vertex_count = static_cast<uint32_t>(c->overlay_vertices.size());
        overlay.indices = c->overlay_indices.data();
        overlay.index_count = static_cast<uint32_t>(c->overlay_indices.size());
        overlay.commands = c->overlay_commands.data();
        overlay.command_count = static_cast<uint32_t>(c->overlay_commands.size());
    }
    ZrGpuPresentDesc desc = {};
    desc.filter = options.linear_filter ? ZR_PRESENT_LINEAR : ZR_PRESENT_NEAREST;
    picture_rect(c, options, &desc.dest_x, &desc.dest_y, &desc.dest_w, &desc.dest_h);
    desc.ui = use_overlay ? &overlay : nullptr;
    return zr_gpu_present_read(c->gpu, c->targets[c->shown_target], &desc, width, height, rgba_out);
}

uint64_t zr_context_frames(ZrContext *c) {
    return c->frames.load();
}

ZrFrame *zr_frame_begin(ZrContext *c) {
    ZrFrame *f = new ZrFrame();
    f->context = c;
    zr_state_default(&f->state);
    return f;
}

ZrContext *zr_frame_context(ZrFrame *f) {
    return f->context;
}

void *zr_frame_scene_slot(ZrFrame *f) {
    return f->scene;
}

void zr_frame_set_scene_slot(ZrFrame *f, void *data, void (*destroy)(void *)) {
    if (f->scene && f->scene_destroy && f->scene != data)
        f->scene_destroy(f->scene);
    f->scene = data;
    f->scene_destroy = destroy;
}

void zr_frame_submit(ZrFrame *frame) {
    ZrContext *c = frame->context;
    zr_target_aux_end(frame);
    frame->hold = c->hold.load();
    {
        std::lock_guard<std::mutex> lock(c->ops_mutex);
        frame->image_ops = std::move(c->pending_ops);
        c->pending_ops.clear();
    }
    if (!c->threaded) {
        c->execute(frame);
        return;
    }
    std::unique_lock<std::mutex> lock(c->queue_mutex);
    /* At most one frame waits behind the one being drawn. */
    c->queue_changed.wait(lock, [&] { return c->queue.size() < 1; });
    c->queue.push_back(frame);
    lock.unlock();
    c->queue_changed.notify_all();
}

void zr_context_finish(ZrContext *c) {
    if (!c->threaded)
        return;
    std::unique_lock<std::mutex> lock(c->queue_mutex);
    c->queue_changed.wait(lock, [&] { return c->queue.empty() && !c->busy; });
}

void zr_frame_hold(ZrContext *c, int enabled) {
    c->hold.store(enabled != 0);
}

void zr_clear(ZrFrame *f, int color, int depth, uint32_t rgba) {
    if (!color && !depth)
        return;
    Cmd cmd;
    cmd.type = CmdType::Clear;
    cmd.clear_color = color != 0;
    cmd.clear_depth = depth != 0;
    cmd.rgba = rgba;
    f->commands.push_back(cmd);
}

void zr_2d_set_state(ZrFrame *f, const ZrState *state) {
    f->state = *state;
    f->variants_topology = -1;
}

void zr_2d_sprite(ZrFrame *f, const Zr2dVertex corners[2]) {
    /* The second corner gives color, depth and fog to the whole rectangle. */
    Zr2dVertex a = corners[0], d = corners[1];
    a.rgba = d.rgba;
    a.z = d.z;
    a.fog = d.fog;
    a.q = d.q = 1.0f;
    Zr2dVertex b = d, c = d;
    b.y = a.y;
    b.t = a.t;
    c.x = a.x;
    c.s = a.s;
    uint32_t first = static_cast<uint32_t>(f->vertices.size());
    for (const Zr2dVertex *v : {&a, &b, &c, &c, &b, &d})
        f->vertices.push_back(convert(*v));
    emit(f, ZR_TOPOLOGY_TRIANGLES, first, 6);
}

void zr_2d_triangles(ZrFrame *f, const Zr2dVertex *vertices, int count) {
    count -= count % 3;
    if (count <= 0)
        return;
    uint32_t first = static_cast<uint32_t>(f->vertices.size());
    for (int i = 0; i < count; i++)
        f->vertices.push_back(convert(vertices[i]));
    emit(f, ZR_TOPOLOGY_TRIANGLES, first, static_cast<uint32_t>(count));
}

void zr_2d_strip(ZrFrame *f, const Zr2dVertex *vertices, int count) {
    if (count < 3)
        return;
    uint32_t first = static_cast<uint32_t>(f->vertices.size());
    for (int i = 0; i + 2 < count; i++)
        for (int k = 0; k < 3; k++)
            f->vertices.push_back(convert(vertices[i + k]));
    emit(f, ZR_TOPOLOGY_TRIANGLES, first, static_cast<uint32_t>((count - 2) * 3));
}

void zr_2d_fan(ZrFrame *f, const Zr2dVertex *vertices, int count) {
    if (count < 3)
        return;
    uint32_t first = static_cast<uint32_t>(f->vertices.size());
    for (int i = 1; i + 1 < count; i++) {
        f->vertices.push_back(convert(vertices[0]));
        f->vertices.push_back(convert(vertices[i]));
        f->vertices.push_back(convert(vertices[i + 1]));
    }
    emit(f, ZR_TOPOLOGY_TRIANGLES, first, static_cast<uint32_t>((count - 2) * 3));
}

void zr_2d_lines(ZrFrame *f, const Zr2dVertex *vertices, int count) {
    count -= count % 2;
    if (count <= 0)
        return;
    uint32_t first = static_cast<uint32_t>(f->vertices.size());
    for (int i = 0; i < count; i++)
        f->vertices.push_back(convert(vertices[i]));
    emit(f, ZR_TOPOLOGY_LINES, first, static_cast<uint32_t>(count));
}

void zr_target_capture(ZrFrame *f, int slot) {
    if (slot < 0 || slot >= ZR_CAPTURE_SLOTS)
        return;
    Cmd cmd;
    cmd.type = CmdType::Capture;
    cmd.slot = slot;
    f->commands.push_back(cmd);
}

int zr_target_read(ZrContext *c, int x, int y, int width, int height, void *rgba_out) {
    zr_context_finish(c);
    return zr_gpu_read(c->gpu, c->targets[c->current_target], x, y, width, height, rgba_out);
}

namespace {

/* The texture behind a read source, or null. Call with the render thread idle. */
ZrGpuTexture *source_texture(ZrContext *c, int source, int index) {
    switch (source) {
    case ZR_SOURCE_FRAME: return c->targets[c->current_target];
    case ZR_SOURCE_SHOWN: return c->targets[c->shown_target];
    case ZR_SOURCE_CAPTURE: return index >= 0 && index < ZR_CAPTURE_SLOTS ? c->captures[index] : nullptr;
    case ZR_SOURCE_AUX: return c->aux_current >= 0 ? c->aux[static_cast<size_t>(c->aux_current)].color : nullptr;
    default: return nullptr;
    }
}

/* A sprite on the frame's stream that takes its color and depth from the arguments. */
void fx_sprite(ZrFrame *f, int32_t x0, int32_t y0, int32_t x1, int32_t y1, float u0, float v0, float u1, float v1,
               uint32_t z, uint32_t rgba) {
    Zr2dVertex corners[2] = {{x0, y0, z, rgba, u0, v0, 1.0f, 255}, {x1, y1, z, rgba, u1, v1, 1.0f, 255}};
    zr_2d_sprite(f, corners);
}

/* Sets the state a capture is drawn with and returns the state to restore afterwards. */
ZrState fx_capture_state(ZrFrame *f, int slot, const ZrState *state) {
    ZrState saved = f->state;
    ZrState s;
    if (state) {
        s = *state;
    } else {
        zr_state_default(&s);
        s.texture_alpha = 0;
    }
    s.texture.kind = ZR_TEXTURE_CAPTURE;
    s.texture.slot = static_cast<uint8_t>(slot);
    s.texture.image = nullptr;
    zr_2d_set_state(f, &s);
    return saved;
}

} // namespace

int zr_target_size(ZrContext *c, int source, int index, int *width, int *height) {
    zr_context_finish(c);
    ZrGpuTexture *texture = source_texture(c, source, index);
    if (!texture)
        return Z_ERROR_RANGE;
    zr_gpu_texture_size(texture, width, height);
    return Z_OK;
}

int zr_target_read_from(ZrContext *c, int source, int index, int x, int y, int width, int height, void *rgba_out) {
    zr_context_finish(c);
    ZrGpuTexture *texture = source_texture(c, source, index);
    if (!texture)
        return Z_ERROR_RANGE;
    return zr_gpu_read(c->gpu, texture, x, y, width, height, rgba_out);
}

void zr_target_aux_begin(ZrFrame *f, int width, int height) {
    if (f->aux_open) {
        static bool reported = false;
        if (!reported) {
            reported = true;
            zlog_write(log_channel(), ZLOG_WARN, "auxiliary targets do not nest, the inner begin is ignored");
        }
        return;
    }
    Cmd cmd;
    cmd.type = CmdType::AuxBegin;
    cmd.aux_width = std::clamp(width, 1, kAuxMaxSize);
    cmd.aux_height = std::clamp(height, 1, kAuxMaxSize);
    f->commands.push_back(cmd);
    f->aux_open = true;
    f->aux_width = cmd.aux_width;
    f->aux_height = cmd.aux_height;
}

void zr_target_aux_end(ZrFrame *f) {
    if (!f->aux_open)
        return;
    Cmd cmd;
    cmd.type = CmdType::AuxEnd;
    f->commands.push_back(cmd);
    f->aux_open = false;
}

void zr_fx_draw_capture(ZrFrame *f, int slot, const ZrState *state, const float uv_rect[4], uint32_t rgba) {
    if (slot < 0 || slot >= ZR_CAPTURE_SLOTS)
        return;
    const int width = f->aux_open ? f->aux_width : ZR_GAME_WIDTH;
    const int height = f->aux_open ? f->aux_height : ZR_GAME_HEIGHT;
    const float whole[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    const float *uv = uv_rect ? uv_rect : whole;
    ZrState saved = fx_capture_state(f, slot, state);
    fx_sprite(f, 0, 0, width * 16, height * 16, uv[0], uv[1], uv[2], uv[3], 0, rgba);
    zr_2d_set_state(f, &saved);
}

void zr_fx_draw_capture_rects(ZrFrame *f, int slot, const ZrState *state, const ZrFxRect *rects, int count) {
    if (slot < 0 || slot >= ZR_CAPTURE_SLOTS || count <= 0)
        return;
    ZrState saved = fx_capture_state(f, slot, state);
    for (int i = 0; i < count; i++) {
        const ZrFxRect &r = rects[i];
        fx_sprite(f, r.x0, r.y0, r.x1, r.y1, r.u0, r.v0, r.u1, r.v1, r.z, r.rgba);
    }
    zr_2d_set_state(f, &saved);
}

ZrImage *zr_image_create(ZrContext *c, int width, int height) {
    if (width <= 0 || height <= 0)
        return nullptr;
    ZrImage *image = new ZrImage();
    image->context = c;
    image->width = width;
    image->height = height;
    return image;
}

void zr_image_update(ZrImage *image, const void *rgba_pixels) {
    ImageOp op;
    op.kind = ImageOp::Update;
    op.image = image;
    const uint8_t *bytes = static_cast<const uint8_t *>(rgba_pixels);
    op.pixels.assign(bytes, bytes + static_cast<size_t>(image->width) * static_cast<size_t>(image->height) * 4);
    std::lock_guard<std::mutex> lock(image->context->ops_mutex);
    image->context->pending_ops.push_back(std::move(op));
}

void zr_image_destroy(ZrImage *image) {
    if (!image)
        return;
    ImageOp op;
    op.kind = ImageOp::Destroy;
    op.image = image;
    std::lock_guard<std::mutex> lock(image->context->ops_mutex);
    image->context->pending_ops.push_back(std::move(op));
}

void zr_image_size(const ZrImage *image, int *width, int *height) {
    if (width)
        *width = image->width;
    if (height)
        *height = image->height;
}
