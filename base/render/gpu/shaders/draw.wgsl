// Rasterisation of screen-space vertices with the original's texture functions,
// alpha test and fog. Alpha values are on the original scale: 128 is 1.0.

struct Draw {
    target_size: vec4f,   // width, height, pixel centre offset, point sampling bias in texels
    fog_color: vec4f,     // rgb, and FIX / 128 in a
    modes: vec4u,         // texture function, texture alpha flag, alpha test, alpha reference
    flags: vec4u,         // textured (2: a target, alpha 1.0 is 128), fog, invert alpha test, premultiply (1 by alpha, 2 by FIX; bit 4: whole levels rounded down)
    space: vec4f,         // target pixels per unit of the drawing space in x and y (1 when they are the same), point sampling bias in texels in x and y for such a target
    light: vec4u,         // the draw's lighting record in x (lighting.wgsl), read only by the programs that light each pixel; the blend's part in y (blend_part)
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

// The extra outputs' data of a vertex (ZrGpuSurface): its drawing position in the frame before
// and the perspective term there, q, which is 0 or less when it has none, its position in the
// world, its normal there with where that came from in w, its color before light (128 is 1.0 in
// 0 to 255 as the vertex colors) and the identity of its object.
struct SurfaceIn {
    @location(4) previous: vec3f,
    @location(5) world: vec3f,
    @location(6) normal: vec4f,
    @location(7) base: vec4f,
    @location(8) id: vec2u,
}

// VertexOut with the frame before's position in target pixels, as x w, y w and w with w = 1 / q,
// so that it is interpolated with the perspective of the frame before. Lane w is 1 where the
// vertex has a position of the frame before and 0 where it has none. The world position and the
// normal are interpolated with the perspective, the color before light in screen space as the
// color, the identity not at all.
struct VertexOutputs {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) @interpolate(linear) color: vec4f,
    @location(2) @interpolate(linear) fog: f32,
    @location(3) previous: vec4f,
    @location(4) world: vec3f,
    @location(5) normal: vec4f,
    @location(6) @interpolate(linear) base: vec4f,
    @location(7) @interpolate(flat) id: vec2u,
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
fn vs_outputs(in: VertexIn, surface: SurfaceIn) -> VertexOutputs {
    let placed = place(in);
    var out: VertexOutputs;
    out.position = placed.position;
    out.uv = placed.uv;
    out.color = placed.color;
    out.fog = placed.fog;
    out.previous = vec4f(0.0);
    if (surface.previous.z > 0.0) {
        let w = 1.0 / surface.previous.z;
        let px = surface.previous.x * draw.space.x + draw.target_size.z;
        let py = surface.previous.y * draw.space.y + draw.target_size.z;
        out.previous = vec4f(px * w, py * w, w, 1.0);
    }
    out.world = surface.world;
    out.normal = surface.normal;
    out.base = surface.base;
    out.id = surface.id;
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

// The surface's normal in the world: the vertices' normals interpolated and brought to length 1
// with their source (1 the surface's own, 0.5 a table's) in w, or where the vertices have none the
// plane of the triangle with 0.25: the cross product of the world position's change down and
// across the target, which faces the camera in every view that keeps the screen's handedness.
fn normal_of(in: VertexOutputs, facing: vec3f) -> vec4f {
    if (in.normal.w >= 0.25) {
        let square = dot(in.normal.xyz, in.normal.xyz);
        if (square > 1e-12) {
            return vec4f(in.normal.xyz * inverseSqrt(square), select(0.5, 1.0, in.normal.w >= 0.75));
        }
    }
    let square = dot(facing, facing);
    if (square > 0.0 && square < 3.0e38) {
        return vec4f(facing * inverseSqrt(square), 0.25);
    }
    return vec4f(0.0);
}

// The texel draw_color samples.
fn texel_of(uv: vec2f) -> vec4f {
    let bias = (vec2f(draw.target_size.w) + draw.space.zw) / vec2f(textureDimensions(tex));
    return textureSample(tex, samp, uv + bias);
}

// The surface's color before light: the texture function of draw_color with the vertices' color
// before light in place of their color, without the alpha the highlight functions add, the fog
// and the factors of the blend. Alpha 1 says that a surface wrote it.
fn base_color_of(in: VertexOutputs, texel: vec4f) -> vec4f {
    return base_color_from(in.base.rgb * 255.0, texel);
}

// base_color_of with the color before light given, cf on the scale 0 to 255.
fn base_color_from(cf: vec3f, texel: vec4f) -> vec4f {
    var rgb = cf;
    if (draw.flags.x != 0u) {
        let ct = texel.rgb * 255.0;
        if (draw.modes.x == 1u) {
            rgb = ct;
        } else {
            rgb = min(ct * cf / 128.0, vec3f(255.0));
        }
    }
    return vec4f(rgb / 255.0, 1.0);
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

// A coefficient of blend_part: four bits from bit at, signed, in halves.
fn part_half(word: u32, at: u32) -> f32 {
    return f32(bitcast<i32>(word << (28u - at)) >> 28u) * 0.5;
}

// The part of the blend a draw makes, from draw.light.y. The console's blend (A - B) * C + D takes
// C above 1.0 and clamps only the result; the device draws the pixels whose C is above 1.0 in
// draws of their own (above_plan of zr_gpu.cpp).
//   bits 0 and 1: the pixels drawn: 0 all, 1 those whose C is at most 1.0, 2 those above
//   bit 2: C is FIX / 128 (in draw.fog_color.a), else the pixel's alpha / 128 in whole levels
//   bit 3: the color written is S = clamp(p Cs + q) with p = p1 C + p0 and q = q1 C + q0, the
//          coefficients in halves in bits 8, 12, 16 and 20 (with Cs and S from 0 to 1)
//   bit 4: the alpha written is C - 1, a factor for the target, instead of the pixel's alpha
fn blend_part(rgb: vec3f, alpha: f32, alpha_whole: f32, shade: vec3f) -> vec4f {
    let part = draw.light.y;
    let factor = select(alpha_whole / 128.0, draw.fog_color.a, (part & 4u) != 0u);
    if ((part & 3u) != 0u && (factor > 1.0) != ((part & 3u) == 2u)) {
        discard;
    }
    if ((part & 8u) == 0u) {
        return vec4f(rgb * shade / 255.0, min(alpha / 128.0, 1.0));
    }
    let p = part_half(part, 8u) * factor + part_half(part, 12u);
    let q = part_half(part, 16u) * factor + part_half(part, 20u);
    let s = clamp(p * (rgb * shade / 255.0) + vec3f(q), vec3f(0.0), vec3f(1.0));
    return vec4f(s, select(min(alpha / 128.0, 1.0), factor - 1.0, (part & 16u) != 0u));
}

// The color of a pixel: the texture function, the alpha test and its discards, the fog, the
// factors above 1.0 and the part of the blend.
fn draw_color(in: VertexOut) -> vec4f {
    return shaded_color(in, vec3f(1.0));
}

// draw_color with the color multiplied by shade before the blend's factors take it (the shadow of
// a pixel lit here).
fn shaded_color(in: VertexOut, shade: vec3f) -> vec4f {
    // With point sampling the original takes the texel that contains the coordinate, and its
    // coordinates have sixteenth-of-a-texel steps. Drawing one texel per pixel puts every sample
    // exactly on a texel border here, so a bias of a thirty-second of a texel settles the choice.
    // A target of another size than its drawing space has a bias per direction in space.zw
    // (zr_gpu_tie_bias) and none in target_size.w.
    let bias = (vec2f(draw.target_size.w) + draw.space.zw) / vec2f(textureDimensions(tex));
    let texel = textureSample(tex, samp, in.uv + bias);
    // Vertex color and texel alpha as 0..255 values.
    let cf = in.color.rgb * 255.0;
    var af = in.color.a * 255.0;
    var ct = texel.rgb * 255.0;
    // A target stores the original's alpha 128 as 1.0, an image stores the byte itself.
    var at = select(texel.a * 255.0, texel.a * 128.0, draw.flags.x == 2u);
    // The original's integer arithmetic: whole levels in, products rounded down.
    let whole = (draw.flags.w & 4u) != 0u;
    var cv = cf;
    if (whole) {
        cv = floor(cv + 0.5);
        af = floor(af + 0.5);
        ct = floor(ct + 0.5);
        at = floor(at + 0.5);
    }
    var rgb = cv;
    var alpha = af;
    if (draw.flags.x != 0u) {
        let tcc = draw.modes.y != 0u;
        switch draw.modes.x {
            case 0u: { // modulate
                rgb = min(ct * cv / 128.0, vec3f(255.0));
                if (tcc) { alpha = min(at * af / 128.0, 255.0); }
                if (whole) {
                    rgb = floor(rgb);
                    alpha = floor(alpha);
                }
            }
            case 1u: { // decal
                rgb = ct;
                if (tcc) { alpha = at; }
            }
            case 2u: { // highlight
                rgb = min(ct * cv / 128.0 + vec3f(af), vec3f(255.0));
                if (tcc) { alpha = min(at + af, 255.0); }
            }
            default: { // highlight 2
                rgb = min(ct * cv / 128.0 + vec3f(af), vec3f(255.0));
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
    if ((draw.light.y & 8u) != 0u) {
        return blend_part(rgb, alpha, alpha_whole, shade);
    }
    // Factors above 1.0 are applied here, before the target clamps them.
    let premultiply = draw.flags.w & 3u;
    if (premultiply == 1u) {
        rgb = min(rgb * (alpha / 128.0), vec3f(255.0));
    } else if (premultiply == 2u) {
        rgb = min(rgb * draw.fog_color.a, vec3f(255.0));
    }
    if (whole && premultiply != 0u) {
        rgb = floor(rgb);
    }
    return blend_part(rgb, alpha, alpha_whole, shade);
}

@fragment
fn fs_main(in: VertexOut) -> @location(0) vec4f {
    return draw_color(in);
}
