// Rasterisation of screen-space vertices with the original's texture functions,
// alpha test and fog. Alpha values are on the original scale: 128 is 1.0.

struct Draw {
    target_size: vec4f,   // width, height, pixel centre offset, point sampling bias in texels
    fog_color: vec4f,     // rgb, and FIX / 128 in a
    modes: vec4u,         // texture function, texture alpha flag, alpha test, alpha reference
    flags: vec4u,         // textured (2: a target, alpha 1.0 is 128), fog, invert alpha test, premultiply (1 by alpha, 2 by FIX)
    space: vec4f,         // target pixels per unit of the drawing space in x and y (1 when they are the same), point sampling bias in texels in x and y for such a target
}

@group(0) @binding(0) var<uniform> draw: Draw;
@group(1) @binding(0) var tex: texture_2d<f32>;
@group(1) @binding(1) var samp: sampler;

struct VertexIn {
    @location(0) position: vec4f,   // x, y, z, q
    @location(1) uv: vec2f,
    @location(2) color: vec4f,
    @location(3) fog: f32,
}

struct VertexOut {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(linear) color: vec4f,
    @location(2) @interpolate(linear) fog: f32,
}

// The extra outputs' data of a vertex (ZrGpuMotion): its drawing position in the frame before
// and the perspective term there, q, which is 0 or less when it has none.
struct MotionIn {
    @location(4) previous: vec3f,
}

// VertexOut with the frame before's position in target pixels, as x w, y w and w with w = 1 / q,
// so that it is interpolated with the perspective of the frame before. Lane w is 1 where the
// vertex has a position of the frame before and 0 where it has none.
struct VertexOutputs {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(linear) color: vec4f,
    @location(2) @interpolate(linear) fog: f32,
    @location(3) previous: vec4f,
}

fn place(in: VertexIn) -> VertexOut {
    var out: VertexOut;
    // The drawing space's point x lands on target pixel x * scale: a target pixel k samples the
    // drawing space at k / scale, so at one pixel per unit the samples lie on whole units as the
    // original's did, and a larger target samples between them.
    let px = in.position.x * draw.space.x + draw.target_size.z;
    let py = in.position.y * draw.space.y + draw.target_size.z;
    let ndc = vec2f(px / draw.target_size.x * 2.0 - 1.0, 1.0 - py / draw.target_size.y * 2.0);
    // Dividing by a power of two keeps every 24-bit depth value exact.
    let depth = in.position.z / 16777216.0;
    let w = 1.0 / in.position.w;
    out.position = vec4f(ndc * w, depth * w, w);
    out.uv = in.uv;
    out.color = in.color;
    out.fog = in.fog;
    return out;
}

@vertex
fn vs_main(in: VertexIn) -> VertexOut {
    return place(in);
}

@vertex
fn vs_outputs(in: VertexIn, motion: MotionIn) -> VertexOutputs {
    let placed = place(in);
    var out: VertexOutputs;
    out.position = placed.position;
    out.uv = placed.uv;
    out.color = placed.color;
    out.fog = placed.fog;
    out.previous = vec4f(0.0);
    if (motion.previous.z > 0.0) {
        let w = 1.0 / motion.previous.z;
        let px = motion.previous.x * draw.space.x + draw.target_size.z;
        let py = motion.previous.y * draw.space.y + draw.target_size.z;
        out.previous = vec4f(px * w, py * w, w, 1.0);
    }
    return out;
}

// The motion of a pixel: where its surface was in the frame before, less where it is, in target
// pixels. 0 where a vertex of the triangle has no position of the frame before.
fn motion_of(in: VertexOutputs) -> vec2f {
    if (in.previous.w < 0.999 || in.previous.z <= 0.0) {
        return vec2f(0.0);
    }
    return in.previous.xy / in.previous.z - in.position.xy;
}

fn alpha_passes(mode: u32, alpha: f32, reference: f32) -> bool {
    switch mode {
        case 0u: { return false; }
        case 1u: { return true; }
        case 2u: { return alpha < reference; }
        case 3u: { return alpha <= reference; }
        case 4u: { return alpha == reference; }
        case 5u: { return alpha >= reference; }
        case 6u: { return alpha > reference; }
        default: { return alpha != reference; }
    }
}

// The color of a pixel: the texture function, the alpha test and its discards, the fog and the
// factors above 1.0.
fn draw_color(in: VertexOut) -> vec4f {
    // With point sampling the original takes the texel that contains the coordinate, and its
    // coordinates have sixteenth-of-a-texel steps. Drawing one texel per pixel puts every sample
    // exactly on a texel border here, so a bias of a thirty-second of a texel settles the choice.
    // A target of another size than its drawing space has a bias per direction in space.zw
    // (zr_gpu_tie_bias) and none in target_size.w.
    let bias = (vec2f(draw.target_size.w) + draw.space.zw) / vec2f(textureDimensions(tex));
    let texel = textureSample(tex, samp, in.uv + bias);
    // Vertex color and texel alpha as 0..255 values.
    let cf = in.color.rgb * 255.0;
    let af = in.color.a * 255.0;
    let ct = texel.rgb * 255.0;
    // A target stores the original's alpha 128 as 1.0, an image stores the byte itself.
    let at = select(texel.a * 255.0, texel.a * 128.0, draw.flags.x == 2u);
    var rgb = cf;
    var alpha = af;
    if (draw.flags.x != 0u) {
        let tcc = draw.modes.y != 0u;
        switch draw.modes.x {
            case 0u: { // modulate
                rgb = min(ct * cf / 128.0, vec3f(255.0));
                if (tcc) { alpha = min(at * af / 128.0, 255.0); }
            }
            case 1u: { // decal
                rgb = ct;
                if (tcc) { alpha = at; }
            }
            case 2u: { // highlight
                rgb = min(ct * cf / 128.0 + vec3f(af), vec3f(255.0));
                if (tcc) { alpha = min(at + af, 255.0); }
            }
            default: { // highlight 2
                rgb = min(ct * cf / 128.0 + vec3f(af), vec3f(255.0));
                if (tcc) { alpha = at; }
            }
        }
    }
    let alpha_whole = floor(alpha + 0.5);
    let passes = alpha_passes(draw.modes.z, alpha_whole, f32(draw.modes.w));
    if (passes == (draw.flags.z != 0u)) {
        discard;
    }
    if (draw.flags.y != 0u) {
        rgb = mix(draw.fog_color.rgb * 255.0, rgb, clamp(in.fog, 0.0, 1.0));
    }
    // Factors above 1.0 are applied here, before the target clamps them.
    if (draw.flags.w == 1u) {
        rgb = min(rgb * (alpha / 128.0), vec3f(255.0));
    } else if (draw.flags.w == 2u) {
        rgb = min(rgb * draw.fog_color.a, vec3f(255.0));
    }
    return vec4f(rgb / 255.0, min(alpha / 128.0, 1.0));
}

@fragment
fn fs_main(in: VertexOut) -> @location(0) vec4f {
    return draw_color(in);
}
