/* The GPU device layer on wgpu-native. The only file that includes the graphics library's header. */
#include "zohar/zr_gpu.h"

#include "zohar/zlog.h"

#include <webgpu/webgpu.h>
#include <webgpu/wgpu.h>

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <vector>

extern const char zr_gpu_shader_draw[];
extern const char zr_gpu_shader_present[];

namespace {

const WGPUTextureFormat kColorFormat = WGPUTextureFormat_RGBA8Unorm;
const WGPUTextureFormat kDepthFormat = WGPUTextureFormat_Depth24PlusStencil8;
const uint32_t kUniformStride = 256; /* a multiple of every backend's uniform offset alignment */
const int kSamplerCount = 8;

struct DrawUniform {
    float target_size[4];
    float fog_color[4];
    uint32_t modes[4];
    uint32_t flags[4];
};

enum class CmdType { PassBegin, Draw, PassEnd, Copy };

struct Cmd {
    CmdType type;
    ZrGpuTexture *color = nullptr, *depth = nullptr; /* pass begin, or copy from and to */
    ZrGpuClear clear = {};
    ZrGpuPipeline *pipeline = nullptr;
    ZrGpuTexture *texture = nullptr;
    int sampler = 0;
    uint32_t first = 0, count = 0, uniform = 0;
    bool scissor = false;
    int sx = 0, sy = 0, sw = 0, sh = 0;
    float blend_constant = 0;
};

WGPUStringView sv(const char *text) {
    WGPUStringView view;
    view.data = text;
    view.length = WGPU_STRLEN;
    return view;
}

int log_channel() {
    static const int channel = zlog_channel("gpu");
    return channel;
}

} // namespace

struct ZrGpuTexture {
    WGPUTexture texture = nullptr;
    WGPUTextureView view = nullptr;
    int width = 0, height = 0, format = 0, usage = 0;
    WGPUBindGroup bind_groups[kSamplerCount] = {};
};

struct ZrGpuPipeline {
    WGPURenderPipeline pipeline = nullptr;
    ZrGpuPipelineDesc desc = {};
    uint32_t stencil_reference = 0;
    bool uses_constant = false;
};

struct ZrGpuDevice {
    WGPUInstance instance = nullptr;
    WGPUSurface surface = nullptr;
    WGPUAdapter adapter = nullptr;
    WGPUDevice device = nullptr;
    WGPUQueue queue = nullptr;
    WGPUTextureFormat surface_format = WGPUTextureFormat_Undefined;
    int surface_width = 0, surface_height = 0;
    bool vsync = true;
    bool surface_configured = false;
    ZrGpuInfo info = {};
    std::atomic<uint64_t> errors{0};

    WGPUShaderModule draw_shader = nullptr, present_shader = nullptr;
    WGPUBindGroupLayout uniform_layout = nullptr, texture_layout = nullptr, ui_uniform_layout = nullptr;
    WGPUPipelineLayout draw_layout = nullptr, blit_layout = nullptr, ui_layout = nullptr;
    WGPUSampler samplers[kSamplerCount] = {};
    ZrGpuTexture *white = nullptr;
    std::map<uint64_t, ZrGpuPipeline *> pipelines;
    WGPURenderPipeline blit_pipeline = nullptr, ui_pipeline = nullptr;

    WGPUBuffer vertex_buffer = nullptr, uniform_buffer = nullptr;
    uint64_t vertex_capacity = 0, uniform_capacity = 0;
    WGPUBindGroup uniform_group = nullptr;
    WGPUBuffer ui_vertex_buffer = nullptr, ui_index_buffer = nullptr, ui_uniform_buffer = nullptr;
    uint64_t ui_vertex_capacity = 0, ui_index_capacity = 0;
    WGPUBindGroup ui_uniform_group = nullptr;

    std::vector<ZrGpuVertex> vertices;
    std::vector<DrawUniform> uniforms;
    std::vector<Cmd> commands;
    bool in_pass = false;
    ZrGpuTexture *pass_color = nullptr;
    bool pass_has_depth = false;
};

namespace {

void on_log(WGPULogLevel level, WGPUStringView message, void *) {
    int zlevel = level == WGPULogLevel_Error ? ZLOG_ERROR : level == WGPULogLevel_Warn ? ZLOG_WARN : ZLOG_DEBUG;
    zlog_write(log_channel(), zlevel, "%.*s", static_cast<int>(message.length), message.data ? message.data : "");
}

void on_error(WGPUDevice const *, WGPUErrorType type, WGPUStringView message, void *user, void *) {
    ZrGpuDevice *d = static_cast<ZrGpuDevice *>(user);
    d->errors.fetch_add(1);
    zlog_write(log_channel(), ZLOG_ERROR, "graphics error %d: %.*s", static_cast<int>(type),
               static_cast<int>(message.length), message.data ? message.data : "");
}

void on_lost(WGPUDevice const *, WGPUDeviceLostReason reason, WGPUStringView message, void *, void *) {
    /* Reason 1 is the ordinary destruction at shutdown. */
    if (static_cast<int>(reason) != 1 && message.length > 0)
        zlog_write(log_channel(), ZLOG_WARN, "device lost: %.*s", static_cast<int>(message.length), message.data);
}

void on_adapter(WGPURequestAdapterStatus status, WGPUAdapter adapter, WGPUStringView message, void *user, void *) {
    if (status == WGPURequestAdapterStatus_Success)
        *static_cast<WGPUAdapter *>(user) = adapter;
    else
        zlog_write(log_channel(), ZLOG_ERROR, "no graphics adapter: %.*s", static_cast<int>(message.length),
                   message.data ? message.data : "");
}

void on_device(WGPURequestDeviceStatus status, WGPUDevice device, WGPUStringView message, void *user, void *) {
    if (status == WGPURequestDeviceStatus_Success)
        *static_cast<WGPUDevice *>(user) = device;
    else
        zlog_write(log_channel(), ZLOG_ERROR, "no graphics device: %.*s", static_cast<int>(message.length),
                   message.data ? message.data : "");
}

WGPUShaderModule make_shader(ZrGpuDevice *d, const char *source, const char *label) {
    WGPUShaderSourceWGSL wgsl = WGPU_SHADER_SOURCE_WGSL_INIT;
    wgsl.code = sv(source);
    WGPUShaderModuleDescriptor desc = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
    desc.nextInChain = &wgsl.chain;
    desc.label = sv(label);
    return wgpuDeviceCreateShaderModule(d->device, &desc);
}

WGPUBuffer make_buffer(ZrGpuDevice *d, uint64_t size, WGPUBufferUsage usage) {
    WGPUBufferDescriptor desc = WGPU_BUFFER_DESCRIPTOR_INIT;
    desc.size = size;
    desc.usage = usage;
    return wgpuDeviceCreateBuffer(d->device, &desc);
}

void grow_buffer(ZrGpuDevice *d, WGPUBuffer *buffer, uint64_t *capacity, uint64_t needed, WGPUBufferUsage usage) {
    if (needed <= *capacity)
        return;
    uint64_t size = std::max<uint64_t>(*capacity, 64 * 1024);
    while (size < needed)
        size *= 2;
    if (*buffer) {
        wgpuBufferDestroy(*buffer);
        wgpuBufferRelease(*buffer);
    }
    *buffer = make_buffer(d, size, usage | WGPUBufferUsage_CopyDst);
    *capacity = size;
}

WGPUBindGroup texture_group(ZrGpuDevice *d, ZrGpuTexture *t, int sampler) {
    sampler &= kSamplerCount - 1;
    if (!t->bind_groups[sampler]) {
        WGPUBindGroupEntry entries[2] = {WGPU_BIND_GROUP_ENTRY_INIT, WGPU_BIND_GROUP_ENTRY_INIT};
        entries[0].binding = 0;
        entries[0].textureView = t->view;
        entries[1].binding = 1;
        entries[1].sampler = d->samplers[sampler];
        WGPUBindGroupDescriptor desc = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
        desc.layout = d->texture_layout;
        desc.entryCount = 2;
        desc.entries = entries;
        t->bind_groups[sampler] = wgpuDeviceCreateBindGroup(d->device, &desc);
    }
    return t->bind_groups[sampler];
}

/* Maps the original's blend selectors to a blend state.
 * color = (A - B) * C + D gives each of Cs and Cd a coefficient of the form n * C + m. */
struct Coefficient {
    int by_c; /* -1, 0 or 1 */
    int one;  /* 0 or 1 */
};

bool factor_for(const Coefficient &k, int c, WGPUBlendFactor *factor, bool *negative) {
    static const WGPUBlendFactor kFactor[3] = {WGPUBlendFactor_SrcAlpha, WGPUBlendFactor_DstAlpha,
                                               WGPUBlendFactor_Constant};
    static const WGPUBlendFactor kOneMinus[3] = {WGPUBlendFactor_OneMinusSrcAlpha, WGPUBlendFactor_OneMinusDstAlpha,
                                                 WGPUBlendFactor_OneMinusConstant};
    *negative = false;
    if (c == ZR_SEL_ONE) {
        /* A factor of one: n + m is -1, 0, 1 or 2. Two has no blend factor. */
        int total = k.by_c + k.one;
        *factor = total == 0 ? WGPUBlendFactor_Zero : WGPUBlendFactor_One;
        *negative = total < 0;
        return total <= 1;
    }
    if (k.by_c == 0) {
        *factor = k.one ? WGPUBlendFactor_One : WGPUBlendFactor_Zero;
        return true;
    }
    if (k.by_c == 1 && k.one == 0) {
        *factor = kFactor[c];
        return true;
    }
    if (k.by_c == -1 && k.one == 1) {
        *factor = kOneMinus[c];
        return true;
    }
    if (k.by_c == -1 && k.one == 0) {
        *factor = kFactor[c];
        *negative = true;
        return true;
    }
    /* 1 + C has no blend factor. The nearest state is a factor of one. */
    *factor = WGPUBlendFactor_One;
    return false;
}

bool map_blend(const ZrGpuPipelineDesc &desc, WGPUBlendState *out) {
    int a = desc.blend_a % 3, b = desc.blend_b % 3, c = desc.blend_c % 4, dd = desc.blend_d % 3;
    Coefficient src = {(a == ZR_SEL_CS) - (b == ZR_SEL_CS), dd == ZR_SEL_CS};
    Coefficient dst = {(a == ZR_SEL_CD) - (b == ZR_SEL_CD), dd == ZR_SEL_CD};
    bool src_negative = false, dst_negative = false;
    WGPUBlendFactor src_factor, dst_factor;
    bool exact = factor_for(src, c, &src_factor, &src_negative);
    exact = factor_for(dst, c, &dst_factor, &dst_negative) && exact;
    out->color.operation = WGPUBlendOperation_Add;
    if (src_negative && dst_negative) {
        src_factor = WGPUBlendFactor_Zero;
        dst_factor = WGPUBlendFactor_Zero;
    } else if (src_negative) {
        out->color.operation = WGPUBlendOperation_ReverseSubtract;
    } else if (dst_negative) {
        out->color.operation = WGPUBlendOperation_Subtract;
    }
    out->color.srcFactor = src_factor;
    out->color.dstFactor = dst_factor;
    /* The alpha channel takes the source alpha as it is. */
    out->alpha.operation = WGPUBlendOperation_Add;
    out->alpha.srcFactor = WGPUBlendFactor_One;
    out->alpha.dstFactor = WGPUBlendFactor_Zero;
    return exact;
}

uint64_t pipeline_key(const ZrGpuPipelineDesc &desc) {
    uint64_t key = 0;
    key = key * 2 + (desc.blend_enable ? 1 : 0);
    key = key * 3 + (desc.blend_enable ? desc.blend_a % 3 : 0);
    key = key * 3 + (desc.blend_enable ? desc.blend_b % 3 : 0);
    key = key * 4 + (desc.blend_enable ? desc.blend_c % 4 : 0);
    key = key * 3 + (desc.blend_enable ? desc.blend_d % 3 : 0);
    key = key * 4 + (desc.has_depth ? desc.depth_test % 4 : 0);
    key = key * 2 + (desc.has_depth && desc.depth_write ? 1 : 0);
    key = key * 3 + (desc.has_depth ? desc.mask_test % 3 : 0);
    key = key * 3 + (desc.has_depth ? desc.mask_write % 3 : 0);
    key = key * 4 + (desc.color_mask & 3);
    key = key * 3 + desc.topology % 3;
    key = key * 2 + (desc.has_depth ? 1 : 0);
    return key;
}

ZrGpuPipeline *create_pipeline(ZrGpuDevice *d, const ZrGpuPipelineDesc &desc) {
    ZrGpuPipeline *p = new ZrGpuPipeline();
    p->desc = desc;

    WGPUVertexAttribute attributes[4] = {WGPU_VERTEX_ATTRIBUTE_INIT, WGPU_VERTEX_ATTRIBUTE_INIT,
                                         WGPU_VERTEX_ATTRIBUTE_INIT, WGPU_VERTEX_ATTRIBUTE_INIT};
    attributes[0].format = WGPUVertexFormat_Float32x4;
    attributes[0].offset = offsetof(ZrGpuVertex, x);
    attributes[0].shaderLocation = 0;
    attributes[1].format = WGPUVertexFormat_Float32x2;
    attributes[1].offset = offsetof(ZrGpuVertex, u);
    attributes[1].shaderLocation = 1;
    attributes[2].format = WGPUVertexFormat_Unorm8x4;
    attributes[2].offset = offsetof(ZrGpuVertex, r);
    attributes[2].shaderLocation = 2;
    attributes[3].format = WGPUVertexFormat_Float32;
    attributes[3].offset = offsetof(ZrGpuVertex, fog);
    attributes[3].shaderLocation = 3;
    WGPUVertexBufferLayout vertex_layout = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
    vertex_layout.stepMode = WGPUVertexStepMode_Vertex;
    vertex_layout.arrayStride = sizeof(ZrGpuVertex);
    vertex_layout.attributeCount = 4;
    vertex_layout.attributes = attributes;

    WGPUBlendState blend = {};
    WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
    target.format = kColorFormat;
    if (desc.blend_enable) {
        if (!map_blend(desc, &blend))
            zlog_write(log_channel(), ZLOG_WARN, "blend (%d - %d) * %d + %d has no exact state, approximated",
                       desc.blend_a, desc.blend_b, desc.blend_c, desc.blend_d);
        target.blend = &blend;
        p->uses_constant = desc.blend_c % 4 == ZR_SEL_FIX;
    }
    target.writeMask = WGPUColorWriteMask_None;
    if (desc.color_mask & ZR_COLOR_MASK_RGB)
        target.writeMask |= WGPUColorWriteMask_Red | WGPUColorWriteMask_Green | WGPUColorWriteMask_Blue;
    if (desc.color_mask & ZR_COLOR_MASK_ALPHA)
        target.writeMask |= WGPUColorWriteMask_Alpha;

    WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
    fragment.module = d->draw_shader;
    fragment.entryPoint = sv("fs_main");
    fragment.targetCount = 1;
    fragment.targets = &target;

    WGPUDepthStencilState depth = WGPU_DEPTH_STENCIL_STATE_INIT;
    if (desc.has_depth) {
        static const WGPUCompareFunction kCompare[4] = {WGPUCompareFunction_Always, WGPUCompareFunction_GreaterEqual,
                                                        WGPUCompareFunction_Greater, WGPUCompareFunction_Never};
        depth.format = kDepthFormat;
        depth.depthCompare = kCompare[desc.depth_test % 4];
        depth.depthWriteEnabled = desc.depth_write ? WGPUOptionalBool_True : WGPUOptionalBool_False;
        /* The mask bit is bit 0 of the stencil buffer. A test fixes the reference, so a
         * write of the opposite value flips the bit instead of replacing it. */
        WGPUStencilFaceState face = {};
        face.compare = WGPUCompareFunction_Always;
        face.failOp = WGPUStencilOperation_Keep;
        face.depthFailOp = WGPUStencilOperation_Keep;
        face.passOp = WGPUStencilOperation_Keep;
        int test = desc.mask_test % 3, write = desc.mask_write % 3;
        if (test != ZR_MASK_TEST_OFF) {
            face.compare = WGPUCompareFunction_Equal;
            p->stencil_reference = test == ZR_MASK_TEST_SET ? 1 : 0;
            bool writes_opposite = (test == ZR_MASK_TEST_SET && write == ZR_MASK_WRITE_CLEAR) ||
                                   (test == ZR_MASK_TEST_CLEAR && write == ZR_MASK_WRITE_SET);
            if (writes_opposite)
                face.passOp = WGPUStencilOperation_Invert;
        } else if (write != ZR_MASK_WRITE_KEEP) {
            face.passOp = WGPUStencilOperation_Replace;
            p->stencil_reference = write == ZR_MASK_WRITE_SET ? 1 : 0;
        }
        depth.stencilFront = face;
        depth.stencilBack = face;
        depth.stencilReadMask = 1;
        depth.stencilWriteMask = face.passOp != WGPUStencilOperation_Keep ? 1 : 0;
    }

    WGPURenderPipelineDescriptor pd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
    pd.layout = d->draw_layout;
    pd.vertex.module = d->draw_shader;
    pd.vertex.entryPoint = sv("vs_main");
    pd.vertex.bufferCount = 1;
    pd.vertex.buffers = &vertex_layout;
    static const WGPUPrimitiveTopology kTopology[3] = {WGPUPrimitiveTopology_TriangleList,
                                                       WGPUPrimitiveTopology_LineList, WGPUPrimitiveTopology_PointList};
    pd.primitive.topology = kTopology[desc.topology % 3];
    pd.primitive.frontFace = WGPUFrontFace_CCW;
    pd.primitive.cullMode = WGPUCullMode_None;
    pd.depthStencil = desc.has_depth ? &depth : nullptr;
    pd.multisample.count = 1;
    pd.multisample.mask = 0xFFFFFFFFu;
    pd.fragment = &fragment;
    p->pipeline = wgpuDeviceCreateRenderPipeline(d->device, &pd);
    return p;
}

void configure_surface(ZrGpuDevice *d) {
    if (!d->surface || d->surface_width <= 0 || d->surface_height <= 0)
        return;
    WGPUSurfaceCapabilities caps = WGPU_SURFACE_CAPABILITIES_INIT;
    wgpuSurfaceGetCapabilities(d->surface, d->adapter, &caps);
    /* The game target holds display-ready values, so a format without a transfer curve is wanted. */
    WGPUTextureFormat format = caps.formatCount > 0 ? caps.formats[0] : WGPUTextureFormat_BGRA8Unorm;
    for (size_t i = 0; i < caps.formatCount; i++) {
        if (caps.formats[i] == WGPUTextureFormat_BGRA8Unorm || caps.formats[i] == WGPUTextureFormat_RGBA8Unorm) {
            format = caps.formats[i];
            break;
        }
    }
    WGPUPresentMode mode = WGPUPresentMode_Fifo;
    if (!d->vsync) {
        for (size_t i = 0; i < caps.presentModeCount; i++) {
            if (caps.presentModes[i] == WGPUPresentMode_Immediate)
                mode = WGPUPresentMode_Immediate;
        }
        if (mode == WGPUPresentMode_Fifo) {
            for (size_t i = 0; i < caps.presentModeCount; i++) {
                if (caps.presentModes[i] == WGPUPresentMode_Mailbox)
                    mode = WGPUPresentMode_Mailbox;
            }
        }
    }
    wgpuSurfaceCapabilitiesFreeMembers(caps);

    bool format_changed = format != d->surface_format;
    d->surface_format = format;
    WGPUSurfaceConfiguration config = WGPU_SURFACE_CONFIGURATION_INIT;
    config.device = d->device;
    config.format = format;
    config.usage = WGPUTextureUsage_RenderAttachment;
    config.width = static_cast<uint32_t>(d->surface_width);
    config.height = static_cast<uint32_t>(d->surface_height);
    config.alphaMode = WGPUCompositeAlphaMode_Auto;
    config.presentMode = mode;
    wgpuSurfaceConfigure(d->surface, &config);
    d->surface_configured = true;

    if (format_changed || !d->blit_pipeline) {
        if (d->blit_pipeline)
            wgpuRenderPipelineRelease(d->blit_pipeline);
        if (d->ui_pipeline)
            wgpuRenderPipelineRelease(d->ui_pipeline);
        WGPUColorTargetState target = WGPU_COLOR_TARGET_STATE_INIT;
        target.format = format;
        target.writeMask = WGPUColorWriteMask_All;
        WGPUFragmentState fragment = WGPU_FRAGMENT_STATE_INIT;
        fragment.module = d->present_shader;
        fragment.entryPoint = sv("fs_blit");
        fragment.targetCount = 1;
        fragment.targets = &target;
        WGPURenderPipelineDescriptor pd = WGPU_RENDER_PIPELINE_DESCRIPTOR_INIT;
        pd.layout = d->blit_layout;
        pd.vertex.module = d->present_shader;
        pd.vertex.entryPoint = sv("vs_blit");
        pd.primitive.topology = WGPUPrimitiveTopology_TriangleList;
        pd.primitive.cullMode = WGPUCullMode_None;
        pd.multisample.count = 1;
        pd.multisample.mask = 0xFFFFFFFFu;
        pd.fragment = &fragment;
        d->blit_pipeline = wgpuDeviceCreateRenderPipeline(d->device, &pd);

        WGPUVertexAttribute attributes[3] = {WGPU_VERTEX_ATTRIBUTE_INIT, WGPU_VERTEX_ATTRIBUTE_INIT,
                                             WGPU_VERTEX_ATTRIBUTE_INIT};
        attributes[0].format = WGPUVertexFormat_Float32x2;
        attributes[0].offset = offsetof(ZrGpuUiVertex, x);
        attributes[0].shaderLocation = 0;
        attributes[1].format = WGPUVertexFormat_Float32x2;
        attributes[1].offset = offsetof(ZrGpuUiVertex, u);
        attributes[1].shaderLocation = 1;
        attributes[2].format = WGPUVertexFormat_Unorm8x4;
        attributes[2].offset = offsetof(ZrGpuUiVertex, color);
        attributes[2].shaderLocation = 2;
        WGPUVertexBufferLayout vertex_layout = WGPU_VERTEX_BUFFER_LAYOUT_INIT;
        vertex_layout.stepMode = WGPUVertexStepMode_Vertex;
        vertex_layout.arrayStride = sizeof(ZrGpuUiVertex);
        vertex_layout.attributeCount = 3;
        vertex_layout.attributes = attributes;
        WGPUBlendState blend = {};
        blend.color.operation = WGPUBlendOperation_Add;
        blend.color.srcFactor = WGPUBlendFactor_SrcAlpha;
        blend.color.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        blend.alpha.operation = WGPUBlendOperation_Add;
        blend.alpha.srcFactor = WGPUBlendFactor_One;
        blend.alpha.dstFactor = WGPUBlendFactor_OneMinusSrcAlpha;
        target.blend = &blend;
        fragment.entryPoint = sv("fs_ui");
        pd.layout = d->ui_layout;
        pd.vertex.entryPoint = sv("vs_ui");
        pd.vertex.bufferCount = 1;
        pd.vertex.buffers = &vertex_layout;
        d->ui_pipeline = wgpuDeviceCreateRenderPipeline(d->device, &pd);
    }
}

void create_shared_objects(ZrGpuDevice *d) {
    d->draw_shader = make_shader(d, zr_gpu_shader_draw, "draw");
    d->present_shader = make_shader(d, zr_gpu_shader_present, "present");

    WGPUBindGroupLayoutEntry uniform_entry = WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT;
    uniform_entry.binding = 0;
    uniform_entry.visibility = WGPUShaderStage_Vertex | WGPUShaderStage_Fragment;
    uniform_entry.buffer.type = WGPUBufferBindingType_Uniform;
    uniform_entry.buffer.hasDynamicOffset = true;
    uniform_entry.buffer.minBindingSize = sizeof(DrawUniform);
    WGPUBindGroupLayoutDescriptor layout_desc = WGPU_BIND_GROUP_LAYOUT_DESCRIPTOR_INIT;
    layout_desc.entryCount = 1;
    layout_desc.entries = &uniform_entry;
    d->uniform_layout = wgpuDeviceCreateBindGroupLayout(d->device, &layout_desc);

    uniform_entry.buffer.hasDynamicOffset = false;
    uniform_entry.buffer.minBindingSize = 16;
    d->ui_uniform_layout = wgpuDeviceCreateBindGroupLayout(d->device, &layout_desc);

    WGPUBindGroupLayoutEntry texture_entries[2] = {WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT,
                                                   WGPU_BIND_GROUP_LAYOUT_ENTRY_INIT};
    texture_entries[0].binding = 0;
    texture_entries[0].visibility = WGPUShaderStage_Fragment;
    texture_entries[0].texture.sampleType = WGPUTextureSampleType_Float;
    texture_entries[0].texture.viewDimension = WGPUTextureViewDimension_2D;
    texture_entries[1].binding = 1;
    texture_entries[1].visibility = WGPUShaderStage_Fragment;
    texture_entries[1].sampler.type = WGPUSamplerBindingType_Filtering;
    layout_desc.entryCount = 2;
    layout_desc.entries = texture_entries;
    d->texture_layout = wgpuDeviceCreateBindGroupLayout(d->device, &layout_desc);

    WGPUBindGroupLayout draw_groups[2] = {d->uniform_layout, d->texture_layout};
    WGPUPipelineLayoutDescriptor pl = WGPU_PIPELINE_LAYOUT_DESCRIPTOR_INIT;
    pl.bindGroupLayoutCount = 2;
    pl.bindGroupLayouts = draw_groups;
    d->draw_layout = wgpuDeviceCreatePipelineLayout(d->device, &pl);
    WGPUBindGroupLayout blit_groups[1] = {d->texture_layout};
    pl.bindGroupLayoutCount = 1;
    pl.bindGroupLayouts = blit_groups;
    d->blit_layout = wgpuDeviceCreatePipelineLayout(d->device, &pl);
    WGPUBindGroupLayout ui_groups[2] = {d->texture_layout, d->ui_uniform_layout};
    pl.bindGroupLayoutCount = 2;
    pl.bindGroupLayouts = ui_groups;
    d->ui_layout = wgpuDeviceCreatePipelineLayout(d->device, &pl);

    for (int i = 0; i < kSamplerCount; i++) {
        WGPUSamplerDescriptor sd = WGPU_SAMPLER_DESCRIPTOR_INIT;
        WGPUFilterMode filter = (i & ZR_SAMPLER_LINEAR) ? WGPUFilterMode_Linear : WGPUFilterMode_Nearest;
        sd.magFilter = filter;
        sd.minFilter = filter;
        sd.mipmapFilter = WGPUMipmapFilterMode_Nearest;
        sd.addressModeU = (i & ZR_SAMPLER_CLAMP_U) ? WGPUAddressMode_ClampToEdge : WGPUAddressMode_Repeat;
        sd.addressModeV = (i & ZR_SAMPLER_CLAMP_V) ? WGPUAddressMode_ClampToEdge : WGPUAddressMode_Repeat;
        sd.addressModeW = WGPUAddressMode_ClampToEdge;
        sd.maxAnisotropy = 1;
        d->samplers[i] = wgpuDeviceCreateSampler(d->device, &sd);
    }

    d->white = zr_gpu_texture_create(d, 1, 1, ZR_GPU_FORMAT_RGBA8, ZR_GPU_USAGE_SAMPLED | ZR_GPU_USAGE_COPY_DEST);
    const uint8_t white_pixel[4] = {255, 255, 255, 255};
    zr_gpu_texture_write(d, d->white, 0, 0, 1, 1, white_pixel);

    d->ui_uniform_buffer = make_buffer(d, 16, WGPUBufferUsage_Uniform | WGPUBufferUsage_CopyDst);
    WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
    entry.binding = 0;
    entry.buffer = d->ui_uniform_buffer;
    entry.size = 16;
    WGPUBindGroupDescriptor group_desc = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
    group_desc.layout = d->ui_uniform_layout;
    group_desc.entryCount = 1;
    group_desc.entries = &entry;
    d->ui_uniform_group = wgpuDeviceCreateBindGroup(d->device, &group_desc);
}

/* Encodes every recorded command. */
void encode_commands(ZrGpuDevice *d, WGPUCommandEncoder encoder) {
    if (!d->vertices.empty()) {
        uint64_t bytes = d->vertices.size() * sizeof(ZrGpuVertex);
        grow_buffer(d, &d->vertex_buffer, &d->vertex_capacity, bytes, WGPUBufferUsage_Vertex);
        wgpuQueueWriteBuffer(d->queue, d->vertex_buffer, 0, d->vertices.data(), bytes);
    }
    if (!d->uniforms.empty()) {
        uint64_t bytes = d->uniforms.size() * kUniformStride;
        uint64_t before = d->uniform_capacity;
        grow_buffer(d, &d->uniform_buffer, &d->uniform_capacity, bytes, WGPUBufferUsage_Uniform);
        if (d->uniform_capacity != before || !d->uniform_group) {
            if (d->uniform_group)
                wgpuBindGroupRelease(d->uniform_group);
            WGPUBindGroupEntry entry = WGPU_BIND_GROUP_ENTRY_INIT;
            entry.binding = 0;
            entry.buffer = d->uniform_buffer;
            entry.size = sizeof(DrawUniform);
            WGPUBindGroupDescriptor group_desc = WGPU_BIND_GROUP_DESCRIPTOR_INIT;
            group_desc.layout = d->uniform_layout;
            group_desc.entryCount = 1;
            group_desc.entries = &entry;
            d->uniform_group = wgpuDeviceCreateBindGroup(d->device, &group_desc);
        }
        std::vector<uint8_t> packed(bytes, 0);
        for (size_t i = 0; i < d->uniforms.size(); i++)
            std::memcpy(&packed[i * kUniformStride], &d->uniforms[i], sizeof(DrawUniform));
        wgpuQueueWriteBuffer(d->queue, d->uniform_buffer, 0, packed.data(), bytes);
    }

    WGPURenderPassEncoder pass = nullptr;
    ZrGpuPipeline *bound_pipeline = nullptr;
    int pass_width = 0, pass_height = 0;
    for (const Cmd &cmd : d->commands) {
        switch (cmd.type) {
        case CmdType::PassBegin: {
            WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
            color.view = cmd.color->view;
            color.loadOp = cmd.clear.clear_color ? WGPULoadOp_Clear : WGPULoadOp_Load;
            color.storeOp = WGPUStoreOp_Store;
            color.clearValue = {cmd.clear.r, cmd.clear.g, cmd.clear.b, cmd.clear.a};
            WGPURenderPassDepthStencilAttachment depth = WGPU_RENDER_PASS_DEPTH_STENCIL_ATTACHMENT_INIT;
            if (cmd.depth) {
                depth.view = cmd.depth->view;
                depth.depthLoadOp = cmd.clear.clear_depth ? WGPULoadOp_Clear : WGPULoadOp_Load;
                depth.depthStoreOp = WGPUStoreOp_Store;
                depth.depthClearValue = static_cast<float>(cmd.clear.z) / 16777216.0f;
                depth.stencilLoadOp = cmd.clear.clear_mask ? WGPULoadOp_Clear : WGPULoadOp_Load;
                depth.stencilStoreOp = WGPUStoreOp_Store;
                depth.stencilClearValue = cmd.clear.mask ? 1 : 0;
            }
            WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
            rp.colorAttachmentCount = 1;
            rp.colorAttachments = &color;
            rp.depthStencilAttachment = cmd.depth ? &depth : nullptr;
            pass = wgpuCommandEncoderBeginRenderPass(encoder, &rp);
            pass_width = cmd.color->width;
            pass_height = cmd.color->height;
            bound_pipeline = nullptr;
            if (d->vertex_buffer)
                wgpuRenderPassEncoderSetVertexBuffer(pass, 0, d->vertex_buffer, 0, WGPU_WHOLE_SIZE);
            break;
        }
        case CmdType::Draw: {
            if (cmd.pipeline != bound_pipeline) {
                wgpuRenderPassEncoderSetPipeline(pass, cmd.pipeline->pipeline);
                wgpuRenderPassEncoderSetStencilReference(pass, cmd.pipeline->stencil_reference);
                bound_pipeline = cmd.pipeline;
            }
            if (cmd.pipeline->uses_constant) {
                WGPUColor constant = {cmd.blend_constant, cmd.blend_constant, cmd.blend_constant, cmd.blend_constant};
                wgpuRenderPassEncoderSetBlendConstant(pass, &constant);
            }
            uint32_t offset = cmd.uniform * kUniformStride;
            wgpuRenderPassEncoderSetBindGroup(pass, 0, d->uniform_group, 1, &offset);
            ZrGpuTexture *texture = cmd.texture ? cmd.texture : d->white;
            wgpuRenderPassEncoderSetBindGroup(pass, 1, texture_group(d, texture, cmd.sampler), 0, nullptr);
            int sx = 0, sy = 0, sw = pass_width, sh = pass_height;
            if (cmd.scissor) {
                sx = std::clamp(cmd.sx, 0, pass_width);
                sy = std::clamp(cmd.sy, 0, pass_height);
                sw = std::clamp(cmd.sx + cmd.sw, sx, pass_width) - sx;
                sh = std::clamp(cmd.sy + cmd.sh, sy, pass_height) - sy;
            }
            if (sw <= 0 || sh <= 0)
                break;
            wgpuRenderPassEncoderSetScissorRect(pass, static_cast<uint32_t>(sx), static_cast<uint32_t>(sy),
                                                static_cast<uint32_t>(sw), static_cast<uint32_t>(sh));
            wgpuRenderPassEncoderDraw(pass, cmd.count, 1, cmd.first, 0);
            break;
        }
        case CmdType::PassEnd:
            wgpuRenderPassEncoderEnd(pass);
            wgpuRenderPassEncoderRelease(pass);
            pass = nullptr;
            break;
        case CmdType::Copy: {
            WGPUTexelCopyTextureInfo from = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
            from.texture = cmd.color->texture;
            WGPUTexelCopyTextureInfo to = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
            to.texture = cmd.depth->texture;
            WGPUExtent3D size = {static_cast<uint32_t>(cmd.color->width), static_cast<uint32_t>(cmd.color->height), 1};
            wgpuCommandEncoderCopyTextureToTexture(encoder, &from, &to, &size);
            break;
        }
        }
    }
    d->commands.clear();
    d->vertices.clear();
    d->uniforms.clear();
}

void submit(ZrGpuDevice *d, WGPUCommandEncoder encoder) {
    WGPUCommandBuffer buffer = wgpuCommandEncoderFinish(encoder, nullptr);
    wgpuQueueSubmit(d->queue, 1, &buffer);
    wgpuCommandBufferRelease(buffer);
    wgpuCommandEncoderRelease(encoder);
}

void end_open_pass(ZrGpuDevice *d) {
    if (d->in_pass)
        zr_gpu_pass_end(d);
}

} // namespace

ZrGpuDevice *zr_gpu_create(const ZpNativeHandle *native_window, int width, int height, int backend_preference) {
    ZrGpuDevice *d = new ZrGpuDevice();
    wgpuSetLogCallback(on_log, nullptr);
    wgpuSetLogLevel(WGPULogLevel_Warn);

    WGPUInstanceExtras extras = {};
    extras.chain.sType = static_cast<WGPUSType>(WGPUSType_InstanceExtras);
    switch (backend_preference) {
    case ZR_GPU_BACKEND_VULKAN: extras.backends = WGPUInstanceBackend_Vulkan; break;
    case ZR_GPU_BACKEND_GL: extras.backends = WGPUInstanceBackend_GL; break;
    case ZR_GPU_BACKEND_METAL: extras.backends = WGPUInstanceBackend_Metal; break;
    case ZR_GPU_BACKEND_DX12: extras.backends = WGPUInstanceBackend_DX12; break;
    default: extras.backends = WGPUInstanceBackend_All; break;
    }
    /* The library always checks the calls it receives. The system's own validation layers are
     * extra and only wanted while debugging the layer itself. Validation of indirect calls is
     * never asked for: it needs compute shaders, which the oldest OpenGL targets lack. */
    const char *validation = std::getenv("ZOHAR_GPU_VALIDATION");
    extras.flags = (validation && validation[0] == '1') ? WGPUInstanceFlag_Validation : WGPUInstanceFlag_Empty;
    /* The OpenGL backend needs the display connection to present on these systems. */
    if (native_window && native_window->kind == ZP_NATIVE_WAYLAND) {
        extras.displayHandle.type = WGPUNativeDisplayHandleType_Wayland;
        extras.displayHandle.data.wayland.display = native_window->a;
    } else if (native_window && native_window->kind == ZP_NATIVE_X11) {
        extras.displayHandle.type = WGPUNativeDisplayHandleType_Xlib;
        extras.displayHandle.data.xlib.display = native_window->a;
    }
    WGPUInstanceDescriptor instance_desc = WGPU_INSTANCE_DESCRIPTOR_INIT;
    instance_desc.nextInChain = &extras.chain;
    d->instance = wgpuCreateInstance(&instance_desc);
    if (!d->instance) {
        zlog_write(log_channel(), ZLOG_ERROR, "the graphics library did not start");
        delete d;
        return nullptr;
    }

    if (native_window && native_window->kind != ZP_NATIVE_NONE) {
        WGPUSurfaceDescriptor surface_desc = WGPU_SURFACE_DESCRIPTOR_INIT;
        WGPUSurfaceSourceWaylandSurface wayland = WGPU_SURFACE_SOURCE_WAYLAND_SURFACE_INIT;
        WGPUSurfaceSourceXlibWindow xlib = WGPU_SURFACE_SOURCE_XLIB_WINDOW_INIT;
        WGPUSurfaceSourceWindowsHWND win32 = WGPU_SURFACE_SOURCE_WINDOWS_HWND_INIT;
        WGPUSurfaceSourceMetalLayer metal = WGPU_SURFACE_SOURCE_METAL_LAYER_INIT;
        switch (native_window->kind) {
        case ZP_NATIVE_WAYLAND:
            wayland.display = native_window->a;
            wayland.surface = reinterpret_cast<void *>(native_window->b);
            surface_desc.nextInChain = &wayland.chain;
            break;
        case ZP_NATIVE_X11:
            xlib.display = native_window->a;
            xlib.window = native_window->b;
            surface_desc.nextInChain = &xlib.chain;
            break;
        case ZP_NATIVE_WIN32:
            win32.hwnd = native_window->a;
            win32.hinstance = reinterpret_cast<void *>(native_window->b);
            surface_desc.nextInChain = &win32.chain;
            break;
        case ZP_NATIVE_METAL:
            metal.layer = native_window->a;
            surface_desc.nextInChain = &metal.chain;
            break;
        default: break;
        }
        d->surface = wgpuInstanceCreateSurface(d->instance, &surface_desc);
        if (!d->surface) {
            zlog_write(log_channel(), ZLOG_ERROR, "the window surface could not be created");
            zr_gpu_destroy(d);
            return nullptr;
        }
    }

    WGPURequestAdapterOptions options = WGPU_REQUEST_ADAPTER_OPTIONS_INIT;
    options.compatibleSurface = d->surface;
    options.powerPreference = WGPUPowerPreference_HighPerformance;
    WGPURequestAdapterCallbackInfo adapter_callback = WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;
    adapter_callback.mode = WGPUCallbackMode_AllowSpontaneous;
    adapter_callback.callback = on_adapter;
    adapter_callback.userdata1 = &d->adapter;
    wgpuInstanceRequestAdapter(d->instance, &options, adapter_callback);
    if (!d->adapter)
        wgpuInstanceProcessEvents(d->instance);
    if (!d->adapter) {
        zr_gpu_destroy(d);
        return nullptr;
    }

    WGPUAdapterInfo adapter_info = WGPU_ADAPTER_INFO_INIT;
    if (wgpuAdapterGetInfo(d->adapter, &adapter_info) == WGPUStatus_Success) {
        std::snprintf(d->info.adapter, sizeof(d->info.adapter), "%.*s", static_cast<int>(adapter_info.device.length),
                      adapter_info.device.data ? adapter_info.device.data : "");
        const char *backend = "other";
        switch (adapter_info.backendType) {
        case WGPUBackendType_Vulkan: backend = "vulkan"; break;
        case WGPUBackendType_OpenGL: backend = "opengl"; break;
        case WGPUBackendType_OpenGLES: backend = "opengl-es"; break;
        case WGPUBackendType_Metal: backend = "metal"; break;
        case WGPUBackendType_D3D12: backend = "dx12"; break;
        case WGPUBackendType_D3D11: backend = "dx11"; break;
        default: break;
        }
        std::snprintf(d->info.backend, sizeof(d->info.backend), "%s", backend);
        wgpuAdapterInfoFreeMembers(adapter_info);
    }

    /* Ask for what the adapter has: the defaults of the full feature level can exceed an older adapter. */
    WGPULimits limits = WGPU_LIMITS_INIT;
    wgpuAdapterGetLimits(d->adapter, &limits);
    d->info.max_texture_size = limits.maxTextureDimension2D;
    WGPUDeviceDescriptor device_desc = WGPU_DEVICE_DESCRIPTOR_INIT;
    device_desc.requiredLimits = &limits;
    device_desc.uncapturedErrorCallbackInfo.callback = on_error;
    device_desc.uncapturedErrorCallbackInfo.userdata1 = d;
    device_desc.deviceLostCallbackInfo.mode = WGPUCallbackMode_AllowSpontaneous;
    device_desc.deviceLostCallbackInfo.callback = on_lost;
    WGPURequestDeviceCallbackInfo device_callback = WGPU_REQUEST_DEVICE_CALLBACK_INFO_INIT;
    device_callback.mode = WGPUCallbackMode_AllowSpontaneous;
    device_callback.callback = on_device;
    device_callback.userdata1 = &d->device;
    wgpuAdapterRequestDevice(d->adapter, &device_desc, device_callback);
    if (!d->device)
        wgpuInstanceProcessEvents(d->instance);
    if (!d->device) {
        zr_gpu_destroy(d);
        return nullptr;
    }
    d->queue = wgpuDeviceGetQueue(d->device);
    create_shared_objects(d);
    d->surface_width = width;
    d->surface_height = height;
    configure_surface(d);
    zlog_write(log_channel(), ZLOG_INFO, "adapter: %s (%s), largest texture %u", d->info.adapter, d->info.backend,
               d->info.max_texture_size);
    return d;
}

void zr_gpu_destroy(ZrGpuDevice *d) {
    if (!d)
        return;
    if (d->device) {
        d->commands.clear();
        for (auto &entry : d->pipelines) {
            wgpuRenderPipelineRelease(entry.second->pipeline);
            delete entry.second;
        }
        if (d->white)
            zr_gpu_texture_destroy(d, d->white);
        if (d->blit_pipeline)
            wgpuRenderPipelineRelease(d->blit_pipeline);
        if (d->ui_pipeline)
            wgpuRenderPipelineRelease(d->ui_pipeline);
        for (WGPUBuffer buffer :
             {d->vertex_buffer, d->uniform_buffer, d->ui_vertex_buffer, d->ui_index_buffer, d->ui_uniform_buffer}) {
            if (buffer)
                wgpuBufferRelease(buffer);
        }
        if (d->uniform_group)
            wgpuBindGroupRelease(d->uniform_group);
        if (d->ui_uniform_group)
            wgpuBindGroupRelease(d->ui_uniform_group);
        for (WGPUSampler sampler : d->samplers) {
            if (sampler)
                wgpuSamplerRelease(sampler);
        }
        for (WGPUPipelineLayout layout : {d->draw_layout, d->blit_layout, d->ui_layout}) {
            if (layout)
                wgpuPipelineLayoutRelease(layout);
        }
        for (WGPUBindGroupLayout layout : {d->uniform_layout, d->texture_layout, d->ui_uniform_layout}) {
            if (layout)
                wgpuBindGroupLayoutRelease(layout);
        }
        if (d->draw_shader)
            wgpuShaderModuleRelease(d->draw_shader);
        if (d->present_shader)
            wgpuShaderModuleRelease(d->present_shader);
        if (d->surface && d->surface_configured)
            wgpuSurfaceUnconfigure(d->surface);
        wgpuQueueRelease(d->queue);
        wgpuDeviceRelease(d->device);
    }
    if (d->adapter)
        wgpuAdapterRelease(d->adapter);
    if (d->surface)
        wgpuSurfaceRelease(d->surface);
    if (d->instance)
        wgpuInstanceRelease(d->instance);
    delete d;
}

void zr_gpu_get_info(ZrGpuDevice *d, ZrGpuInfo *out) {
    *out = d->info;
}

uint64_t zr_gpu_error_count(ZrGpuDevice *d) {
    return d->errors.load();
}

void zr_gpu_resize(ZrGpuDevice *d, int width, int height) {
    if (width == d->surface_width && height == d->surface_height)
        return;
    d->surface_width = width;
    d->surface_height = height;
    configure_surface(d);
}

void zr_gpu_set_vsync(ZrGpuDevice *d, bool enabled) {
    if (d->vsync == enabled)
        return;
    d->vsync = enabled;
    configure_surface(d);
}

ZrGpuTexture *zr_gpu_texture_create(ZrGpuDevice *d, int width, int height, int format, int usage) {
    WGPUTextureDescriptor desc = WGPU_TEXTURE_DESCRIPTOR_INIT;
    desc.dimension = WGPUTextureDimension_2D;
    desc.size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    desc.format = format == ZR_GPU_FORMAT_DEPTH24_STENCIL8 ? kDepthFormat : kColorFormat;
    desc.mipLevelCount = 1;
    desc.sampleCount = 1;
    desc.usage = WGPUTextureUsage_None;
    if (usage & ZR_GPU_USAGE_SAMPLED)
        desc.usage |= WGPUTextureUsage_TextureBinding;
    if (usage & ZR_GPU_USAGE_TARGET)
        desc.usage |= WGPUTextureUsage_RenderAttachment;
    if (usage & ZR_GPU_USAGE_COPY_SOURCE)
        desc.usage |= WGPUTextureUsage_CopySrc;
    if (usage & ZR_GPU_USAGE_COPY_DEST)
        desc.usage |= WGPUTextureUsage_CopyDst;
    WGPUTexture texture = wgpuDeviceCreateTexture(d->device, &desc);
    if (!texture)
        return nullptr;
    ZrGpuTexture *t = new ZrGpuTexture();
    t->texture = texture;
    t->view = wgpuTextureCreateView(texture, nullptr);
    t->width = width;
    t->height = height;
    t->format = format;
    t->usage = usage;
    return t;
}

void zr_gpu_texture_destroy(ZrGpuDevice *d, ZrGpuTexture *t) {
    if (!t)
        return;
    /* Recorded work may still name the texture. */
    if (!d->commands.empty()) {
        end_open_pass(d);
        zr_gpu_flush(d);
    }
    for (WGPUBindGroup group : t->bind_groups) {
        if (group)
            wgpuBindGroupRelease(group);
    }
    wgpuTextureViewRelease(t->view);
    wgpuTextureDestroy(t->texture);
    wgpuTextureRelease(t->texture);
    delete t;
}

void zr_gpu_texture_size(const ZrGpuTexture *t, int *width, int *height) {
    if (width)
        *width = t->width;
    if (height)
        *height = t->height;
}

void zr_gpu_texture_write(ZrGpuDevice *d, ZrGpuTexture *t, int x, int y, int width, int height, const void *pixels) {
    WGPUTexelCopyTextureInfo destination = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    destination.texture = t->texture;
    destination.origin = {static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0};
    WGPUTexelCopyBufferLayout layout = WGPU_TEXEL_COPY_BUFFER_LAYOUT_INIT;
    layout.bytesPerRow = static_cast<uint32_t>(width) * 4;
    layout.rowsPerImage = static_cast<uint32_t>(height);
    WGPUExtent3D size = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    wgpuQueueWriteTexture(d->queue, &destination, pixels, static_cast<size_t>(width) * static_cast<size_t>(height) * 4,
                          &layout, &size);
}

ZrGpuPipeline *zr_gpu_pipeline_get(ZrGpuDevice *d, const ZrGpuPipelineDesc *desc) {
    uint64_t key = pipeline_key(*desc);
    auto it = d->pipelines.find(key);
    if (it != d->pipelines.end())
        return it->second;
    ZrGpuPipeline *p = create_pipeline(d, *desc);
    d->pipelines[key] = p;
    return p;
}

int zr_gpu_pipeline_count(ZrGpuDevice *d) {
    return static_cast<int>(d->pipelines.size());
}

uint32_t zr_gpu_vertices(ZrGpuDevice *d, const ZrGpuVertex *vertices, uint32_t count) {
    uint32_t first = static_cast<uint32_t>(d->vertices.size());
    d->vertices.insert(d->vertices.end(), vertices, vertices + count);
    return first;
}

void zr_gpu_pass_begin(ZrGpuDevice *d, ZrGpuTexture *color, ZrGpuTexture *depth_mask, const ZrGpuClear *clear) {
    end_open_pass(d);
    Cmd cmd;
    cmd.type = CmdType::PassBegin;
    cmd.color = color;
    cmd.depth = depth_mask;
    if (clear)
        cmd.clear = *clear;
    d->commands.push_back(cmd);
    d->in_pass = true;
    d->pass_color = color;
    d->pass_has_depth = depth_mask != nullptr;
}

void zr_gpu_draw(ZrGpuDevice *d, ZrGpuPipeline *p, ZrGpuTexture *texture, int sampler, uint32_t first_vertex,
                 uint32_t count, const ZrGpuDrawParams *params) {
    if (!d->in_pass || count == 0)
        return;
    ZDBG_ASSERT((p->desc.has_depth != 0) == d->pass_has_depth);
    ZrGpuDrawParams defaults = {};
    defaults.tcc = 1;
    defaults.alpha_test = ZR_ATEST_ALWAYS;
    defaults.fix = 128;
    if (!params)
        params = &defaults;
    DrawUniform u = {};
    u.target_size[0] = static_cast<float>(d->pass_color->width);
    u.target_size[1] = static_cast<float>(d->pass_color->height);
    u.target_size[2] = 0.5f;
    u.target_size[3] = (texture && !(sampler & ZR_SAMPLER_LINEAR)) ? 1.0f / 32.0f : 0.0f;
    u.fog_color[0] = params->fog_r / 255.0f;
    u.fog_color[1] = params->fog_g / 255.0f;
    u.fog_color[2] = params->fog_b / 255.0f;
    u.modes[0] = params->tfx;
    u.modes[1] = params->tcc;
    u.modes[2] = params->alpha_test;
    u.modes[3] = params->alpha_ref;
    u.flags[0] = texture ? (params->texture_is_target ? 2 : 1) : 0;
    u.flags[1] = params->fog_enable;
    u.flags[2] = params->alpha_test_invert;
    u.flags[3] = params->premultiply;
    u.fog_color[3] = params->fix / 128.0f;
    /* Consecutive draws with the same parameters share one block. */
    if (d->uniforms.empty() || std::memcmp(&d->uniforms.back(), &u, sizeof(u)) != 0)
        d->uniforms.push_back(u);
    Cmd cmd;
    cmd.type = CmdType::Draw;
    cmd.pipeline = p;
    cmd.texture = texture;
    cmd.sampler = sampler;
    cmd.first = first_vertex;
    cmd.count = count;
    cmd.uniform = static_cast<uint32_t>(d->uniforms.size() - 1);
    cmd.scissor = params->scissor_enable != 0;
    cmd.sx = params->scissor_x;
    cmd.sy = params->scissor_y;
    cmd.sw = params->scissor_w;
    cmd.sh = params->scissor_h;
    cmd.blend_constant = std::min(params->fix / 128.0f, 1.0f);
    d->commands.push_back(cmd);
}

void zr_gpu_pass_end(ZrGpuDevice *d) {
    if (!d->in_pass)
        return;
    Cmd cmd;
    cmd.type = CmdType::PassEnd;
    d->commands.push_back(cmd);
    d->in_pass = false;
}

void zr_gpu_copy(ZrGpuDevice *d, ZrGpuTexture *from, ZrGpuTexture *to) {
    end_open_pass(d);
    ZDBG_ASSERT(from->width == to->width && from->height == to->height && from->format == to->format);
    Cmd cmd;
    cmd.type = CmdType::Copy;
    cmd.color = from;
    cmd.depth = to;
    d->commands.push_back(cmd);
}

void zr_gpu_flush(ZrGpuDevice *d) {
    end_open_pass(d);
    if (d->commands.empty())
        return;
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(d->device, nullptr);
    encode_commands(d, encoder);
    submit(d, encoder);
}

namespace {
void on_map(WGPUMapAsyncStatus status, WGPUStringView, void *user, void *) {
    *static_cast<int *>(user) = status == WGPUMapAsyncStatus_Success ? 1 : -1;
}
} // namespace

int zr_gpu_read(ZrGpuDevice *d, ZrGpuTexture *from, int x, int y, int width, int height, void *rgba_out) {
    if (x < 0 || y < 0 || width <= 0 || height <= 0 || x + width > from->width || y + height > from->height ||
        from->format != ZR_GPU_FORMAT_RGBA8)
        return Z_ERROR_RANGE;
    end_open_pass(d);
    const uint32_t row_bytes = (static_cast<uint32_t>(width) * 4 + 255) & ~255u;
    const uint64_t size = static_cast<uint64_t>(row_bytes) * static_cast<uint32_t>(height);
    WGPUBuffer staging = make_buffer(d, size, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(d->device, nullptr);
    encode_commands(d, encoder);
    WGPUTexelCopyTextureInfo source = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    source.texture = from->texture;
    source.origin = {static_cast<uint32_t>(x), static_cast<uint32_t>(y), 0};
    WGPUTexelCopyBufferInfo destination = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    destination.buffer = staging;
    destination.layout.bytesPerRow = row_bytes;
    destination.layout.rowsPerImage = static_cast<uint32_t>(height);
    WGPUExtent3D extent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1};
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &source, &destination, &extent);
    submit(d, encoder);

    int mapped = 0;
    WGPUBufferMapCallbackInfo callback = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    callback.mode = WGPUCallbackMode_AllowSpontaneous;
    callback.callback = on_map;
    callback.userdata1 = &mapped;
    wgpuBufferMapAsync(staging, WGPUMapMode_Read, 0, size, callback);
    for (int tries = 0; mapped == 0 && tries < 10000; tries++)
        wgpuDevicePoll(d->device, true, nullptr);
    int result = Z_ERROR_IO;
    if (mapped == 1) {
        const uint8_t *data = static_cast<const uint8_t *>(wgpuBufferGetConstMappedRange(staging, 0, size));
        if (data) {
            for (int row = 0; row < height; row++)
                std::memcpy(static_cast<uint8_t *>(rgba_out) +
                                static_cast<size_t>(row) * static_cast<size_t>(width) * 4,
                            data + static_cast<size_t>(row) * row_bytes, static_cast<size_t>(width) * 4);
            result = Z_OK;
        }
        wgpuBufferUnmap(staging);
    }
    wgpuBufferDestroy(staging);
    wgpuBufferRelease(staging);
    return result;
}

namespace {

/* Records the pass that draws the game target and the overlay into a view of the window's size. */
void record_present(ZrGpuDevice *d, WGPUCommandEncoder encoder, WGPUTextureView view, ZrGpuTexture *game_target,
                    const ZrGpuPresentDesc *desc) {
    const ZrGpuUiList *ui = desc ? desc->ui : nullptr;
    if (ui && ui->command_count > 0) {
        grow_buffer(d, &d->ui_vertex_buffer, &d->ui_vertex_capacity, ui->vertex_count * sizeof(ZrGpuUiVertex),
                    WGPUBufferUsage_Vertex);
        grow_buffer(d, &d->ui_index_buffer, &d->ui_index_capacity, ui->index_count * sizeof(uint32_t),
                    WGPUBufferUsage_Index);
        wgpuQueueWriteBuffer(d->queue, d->ui_vertex_buffer, 0, ui->vertices, ui->vertex_count * sizeof(ZrGpuUiVertex));
        wgpuQueueWriteBuffer(d->queue, d->ui_index_buffer, 0, ui->indices, ui->index_count * sizeof(uint32_t));
        const float window[4] = {static_cast<float>(d->surface_width), static_cast<float>(d->surface_height), 0, 0};
        wgpuQueueWriteBuffer(d->queue, d->ui_uniform_buffer, 0, window, sizeof(window));
    }

    WGPURenderPassColorAttachment color = WGPU_RENDER_PASS_COLOR_ATTACHMENT_INIT;
    color.view = view;
    color.loadOp = WGPULoadOp_Clear;
    color.storeOp = WGPUStoreOp_Store;
    color.clearValue = {0, 0, 0, 1};
    WGPURenderPassDescriptor rp = WGPU_RENDER_PASS_DESCRIPTOR_INIT;
    rp.colorAttachmentCount = 1;
    rp.colorAttachments = &color;
    WGPURenderPassEncoder pass = wgpuCommandEncoderBeginRenderPass(encoder, &rp);
    if (game_target) {
        int x = 0, y = 0, w = d->surface_width, h = d->surface_height;
        if (desc && desc->dest_w > 0 && desc->dest_h > 0) {
            x = std::clamp(desc->dest_x, 0, d->surface_width - 1);
            y = std::clamp(desc->dest_y, 0, d->surface_height - 1);
            w = std::clamp(desc->dest_w, 1, d->surface_width - x);
            h = std::clamp(desc->dest_h, 1, d->surface_height - y);
        }
        int sampler = ZR_SAMPLER_CLAMP_U | ZR_SAMPLER_CLAMP_V |
                      ((desc && desc->filter == ZR_PRESENT_LINEAR) ? ZR_SAMPLER_LINEAR : 0);
        wgpuRenderPassEncoderSetPipeline(pass, d->blit_pipeline);
        wgpuRenderPassEncoderSetBindGroup(pass, 0, texture_group(d, game_target, sampler), 0, nullptr);
        wgpuRenderPassEncoderSetViewport(pass, static_cast<float>(x), static_cast<float>(y), static_cast<float>(w),
                                         static_cast<float>(h), 0.0f, 1.0f);
        wgpuRenderPassEncoderDraw(pass, 3, 1, 0, 0);
    }
    if (ui && ui->command_count > 0) {
        wgpuRenderPassEncoderSetViewport(pass, 0, 0, static_cast<float>(d->surface_width),
                                         static_cast<float>(d->surface_height), 0.0f, 1.0f);
        wgpuRenderPassEncoderSetPipeline(pass, d->ui_pipeline);
        wgpuRenderPassEncoderSetBindGroup(pass, 1, d->ui_uniform_group, 0, nullptr);
        wgpuRenderPassEncoderSetVertexBuffer(pass, 0, d->ui_vertex_buffer, 0, WGPU_WHOLE_SIZE);
        wgpuRenderPassEncoderSetIndexBuffer(pass, d->ui_index_buffer, WGPUIndexFormat_Uint32, 0, WGPU_WHOLE_SIZE);
        for (uint32_t i = 0; i < ui->command_count; i++) {
            const ZrGpuUiCommand &c = ui->commands[i];
            int cx = std::clamp(c.clip_x, 0, d->surface_width), cy = std::clamp(c.clip_y, 0, d->surface_height);
            int cw = std::clamp(c.clip_x + c.clip_w, cx, d->surface_width) - cx;
            int ch = std::clamp(c.clip_y + c.clip_h, cy, d->surface_height) - cy;
            if (cw <= 0 || ch <= 0 || c.index_count == 0)
                continue;
            ZrGpuTexture *texture = c.texture ? c.texture : d->white;
            wgpuRenderPassEncoderSetBindGroup(
                pass, 0, texture_group(d, texture, ZR_SAMPLER_LINEAR | ZR_SAMPLER_CLAMP_U | ZR_SAMPLER_CLAMP_V), 0,
                nullptr);
            wgpuRenderPassEncoderSetScissorRect(pass, static_cast<uint32_t>(cx), static_cast<uint32_t>(cy),
                                                static_cast<uint32_t>(cw), static_cast<uint32_t>(ch));
            wgpuRenderPassEncoderDrawIndexed(pass, c.index_count, 1, c.first_index, c.base_vertex, 0);
        }
    }
    wgpuRenderPassEncoderEnd(pass);
    wgpuRenderPassEncoderRelease(pass);
}

} // namespace

int zr_gpu_present(ZrGpuDevice *d, ZrGpuTexture *game_target, const ZrGpuPresentDesc *desc) {
    end_open_pass(d);
    if (!d->surface || !d->surface_configured) {
        zr_gpu_flush(d);
        return Z_ERROR_UNSUPPORTED;
    }
    WGPUSurfaceTexture frame = WGPU_SURFACE_TEXTURE_INIT;
    wgpuSurfaceGetCurrentTexture(d->surface, &frame);
    if (frame.status != WGPUSurfaceGetCurrentTextureStatus_SuccessOptimal &&
        frame.status != WGPUSurfaceGetCurrentTextureStatus_SuccessSuboptimal) {
        /* The surface changed under the device. Set it up again and skip this picture. */
        if (frame.texture)
            wgpuTextureRelease(frame.texture);
        zr_gpu_flush(d);
        configure_surface(d);
        return Z_ERROR_BUSY;
    }
    WGPUTextureView view = wgpuTextureCreateView(frame.texture, nullptr);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(d->device, nullptr);
    encode_commands(d, encoder);

    record_present(d, encoder, view, game_target, desc);
    submit(d, encoder);
    wgpuSurfacePresent(d->surface);
    wgpuTextureViewRelease(view);
    wgpuTextureRelease(frame.texture);
    return Z_OK;
}

int zr_gpu_present_read(ZrGpuDevice *d, ZrGpuTexture *game_target, const ZrGpuPresentDesc *desc, int *width,
                        int *height, void *rgba_out) {
    end_open_pass(d);
    if (!d->surface || !d->surface_configured || d->surface_width <= 0 || d->surface_height <= 0)
        return Z_ERROR_UNSUPPORTED;
    const int w = d->surface_width, h = d->surface_height;
    if (width)
        *width = w;
    if (height)
        *height = h;
    if (!rgba_out)
        return Z_OK;
    /* The pass is drawn into a texture of the window's format, which the pipelines are made for. */
    WGPUTextureDescriptor texture_desc = WGPU_TEXTURE_DESCRIPTOR_INIT;
    texture_desc.usage = WGPUTextureUsage_RenderAttachment | WGPUTextureUsage_CopySrc;
    texture_desc.dimension = WGPUTextureDimension_2D;
    texture_desc.size = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    texture_desc.format = d->surface_format;
    texture_desc.mipLevelCount = 1;
    texture_desc.sampleCount = 1;
    WGPUTexture texture = wgpuDeviceCreateTexture(d->device, &texture_desc);
    WGPUTextureView view = wgpuTextureCreateView(texture, nullptr);
    const uint32_t row_bytes = (static_cast<uint32_t>(w) * 4 + 255) & ~255u;
    const uint64_t size = static_cast<uint64_t>(row_bytes) * static_cast<uint32_t>(h);
    WGPUBuffer staging = make_buffer(d, size, WGPUBufferUsage_MapRead | WGPUBufferUsage_CopyDst);
    WGPUCommandEncoder encoder = wgpuDeviceCreateCommandEncoder(d->device, nullptr);
    encode_commands(d, encoder);
    record_present(d, encoder, view, game_target, desc);
    WGPUTexelCopyTextureInfo source = WGPU_TEXEL_COPY_TEXTURE_INFO_INIT;
    source.texture = texture;
    WGPUTexelCopyBufferInfo destination = WGPU_TEXEL_COPY_BUFFER_INFO_INIT;
    destination.buffer = staging;
    destination.layout.bytesPerRow = row_bytes;
    destination.layout.rowsPerImage = static_cast<uint32_t>(h);
    WGPUExtent3D extent = {static_cast<uint32_t>(w), static_cast<uint32_t>(h), 1};
    wgpuCommandEncoderCopyTextureToBuffer(encoder, &source, &destination, &extent);
    submit(d, encoder);

    int mapped = 0;
    WGPUBufferMapCallbackInfo callback = WGPU_BUFFER_MAP_CALLBACK_INFO_INIT;
    callback.mode = WGPUCallbackMode_AllowSpontaneous;
    callback.callback = on_map;
    callback.userdata1 = &mapped;
    wgpuBufferMapAsync(staging, WGPUMapMode_Read, 0, size, callback);
    for (int tries = 0; mapped == 0 && tries < 10000; tries++)
        wgpuDevicePoll(d->device, true, nullptr);
    int result = Z_ERROR_IO;
    if (mapped == 1) {
        const uint8_t *data = static_cast<const uint8_t *>(wgpuBufferGetConstMappedRange(staging, 0, size));
        if (data) {
            const bool swap = d->surface_format == WGPUTextureFormat_BGRA8Unorm;
            for (int row = 0; row < h; row++) {
                const uint8_t *from = data + static_cast<size_t>(row) * row_bytes;
                uint8_t *to = static_cast<uint8_t *>(rgba_out) + static_cast<size_t>(row) * static_cast<size_t>(w) * 4;
                for (int x = 0; x < w; x++) {
                    to[x * 4 + 0] = from[x * 4 + (swap ? 2 : 0)];
                    to[x * 4 + 1] = from[x * 4 + 1];
                    to[x * 4 + 2] = from[x * 4 + (swap ? 0 : 2)];
                    to[x * 4 + 3] = from[x * 4 + 3];
                }
            }
            result = Z_OK;
        }
        wgpuBufferUnmap(staging);
    }
    wgpuBufferDestroy(staging);
    wgpuBufferRelease(staging);
    wgpuTextureViewRelease(view);
    wgpuTextureDestroy(texture);
    wgpuTextureRelease(texture);
    return result;
}
