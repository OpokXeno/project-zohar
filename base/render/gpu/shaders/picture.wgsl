// The picture's improvements beyond the original (zr_picture.cpp): ambient occlusion and the light of
// the glowing parts with their bloom. Each program is a section of this file, from the line that
// names it (four dashes, the word program and its name, in a comment) to the next such line, placed
// after the part before the first of them, which every program shares. The device draws each as an image pass (zr_gpu_image_pass): a full-screen triangle,
// the parameters at binding 0, a linear sampler at 1 and the inputs from binding 2 on.

struct Params {
    p: array<vec4f, 16>,
}
@group(0) @binding(0) var<uniform> u: Params;
@group(0) @binding(1) var linear_clamp: sampler;

struct ImageOut {
    @builtin(position) position: vec4f,
}

@vertex
fn vs_image(@builtin(vertex_index) index: u32) -> ImageOut {
    var out: ImageOut;
    let x = f32((index << 1u) & 2u);
    let y = f32(index & 2u);
    out.position = vec4f(x * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0);
    return out;
}

const PI: f32 = 3.14159265;

// Interleaved gradient noise (Jimenez 2014): 0 to 1, different from the neighbours' in every
// direction.
fn gradient_noise(p: vec2f) -> f32 {
    return fract(52.9829189 * fract(dot(floor(p), vec2f(0.06711056, 0.00583715))));
}

fn luma(c: vec3f) -> f32 {
    return dot(c, vec3f(0.299, 0.587, 0.114));
}

// The distance of a stored depth (0 to 1 as the depth texture holds D / 2^24) along the view: k / (D - c),
// 0 for none (the far plane or nearer than the camera).
fn view_distance(stored: f32, k: f32, c: f32) -> f32 {
    let d = stored * 16777216.0 - c;
    if (abs(d) < 1e-3) {
        return 0.0;
    }
    let z = k / d;
    return select(0.0, z, z > 0.0);
}

// The dead zone of the original glow's 8-bit steps: each of its copies was (C * alpha) >> 7 of
// 8-bit colours, which loses on average half a level and drops what falls under one. Smooth here,
// in levels of 255: nothing under a quarter of a level, the square of the excess up to one and a
// quarter, and three quarters of a level less above it.
fn dead_zone(c: vec3f) -> vec3f {
    let y = c * 255.0;
    let knee = (y - vec3f(0.25)) * (y - vec3f(0.25));
    let r = select(select(y - vec3f(0.75), knee * 0.5, y < vec3f(1.25)), vec3f(0.0), y < vec3f(0.25));
    return r / 255.0;
}

// A texture at uv through a cubic B-spline, from four bilinear taps (Sigg and Hadwiger 2005): smooth
// where a bilinear filter of a small level shows its texels as kinks.
fn bspline(t: texture_2d<f32>, uv: vec2f) -> vec3f {
    let size = vec2f(textureDimensions(t));
    let p = uv * size - 0.5;
    let i = floor(p);
    let f = p - i;
    let f2 = f * f;
    let f3 = f2 * f;
    let w0 = (1.0 - 3.0 * f + 3.0 * f2 - f3) / 6.0;
    let w1 = (4.0 - 6.0 * f2 + 3.0 * f3) / 6.0;
    let w2 = (1.0 + 3.0 * f + 3.0 * f2 - 3.0 * f3) / 6.0;
    let w3 = f3 / 6.0;
    let g0 = w0 + w1;
    let g1 = w2 + w3;
    let h0 = (i - 1.0 + w1 / g0 + 0.5) / size;
    let h1 = (i + 1.0 + w3 / g1 + 0.5) / size;
    let a = textureSampleLevel(t, linear_clamp, vec2f(h0.x, h0.y), 0.0).rgb;
    let b = textureSampleLevel(t, linear_clamp, vec2f(h1.x, h0.y), 0.0).rgb;
    let c = textureSampleLevel(t, linear_clamp, vec2f(h0.x, h1.y), 0.0).rgb;
    let d = textureSampleLevel(t, linear_clamp, vec2f(h1.x, h1.y), 0.0).rgb;
    return (a * g0.x + b * g1.x) * g0.y + (c * g0.x + d * g1.x) * g1.y;
}

// ---- program occlusion_depth
// The half-size depth of the occlusion: of each 2 x 2 pixels of the target, the distance of the
// nearest surface and its class (the base color output's alpha: 0.8 to 1 lit, 0.3 to 0.5 painted,
// 0 none, the fog lowering each range). The distance is kept in two half floats, red and blue, the
// second what the first leaves of it: one half float holds a distance of 20 to a hundredth, which
// would make a far surface a stair that hides itself.
// p[0]: k, c of the view's depth, the target's size.
@group(0) @binding(2) var depth_full: texture_2d<f32>;
@group(0) @binding(3) var base_full: texture_2d<f32>;

@fragment
fn occlusion_depth(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let size = vec2i(u.p[0].zw);
    var best = vec2f(0.0, 0.0);
    for (var i = 0; i < 4; i = i + 1) {
        let p = min(q * 2 + vec2i(i & 1, i >> 1), size - vec2i(1));
        let kind = textureLoad(base_full, p, 0).a;
        if (kind < 0.25) {
            continue;
        }
        let z = view_distance(textureLoad(depth_full, p, 0).r, u.p[0].x, u.p[0].y);
        if (z > 0.0 && (best.x == 0.0 || z < best.x)) {
            best = vec2f(z, kind);
        }
    }
    let high = unpack2x16float(pack2x16float(vec2f(best.x, 0.0))).x;
    return vec4f(high, best.y, best.x - high, 0.0);
}

// ---- program occlusion_reduce
// A smaller level of the half-size depth: of each 2 x 2 texels the nearest surface.
@group(0) @binding(2) var depth_level: texture_2d<f32>;

@fragment
fn occlusion_reduce(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let size = vec2i(textureDimensions(depth_level));
    var best = vec4f(0.0);
    for (var i = 0; i < 4; i = i + 1) {
        let s = textureLoad(depth_level, min(q * 2 + vec2i(i & 1, i >> 1), size - vec2i(1)), 0);
        if (s.x > 0.0 && (best.x == 0.0 || s.x + s.z < best.x + best.z)) {
            best = s;
        }
    }
    return best;
}

// ---- program occlusion_main
// The occlusion at half size by visibility bitmasks (Therrien, Levesque, Gilet 2023): along a few
// directions across the screen, the samples within the radius mark the sectors of the half circle
// above the surface that they hide, each sample from its front to its back, a constant thickness
// behind it, and the share of open sectors is the visibility. Two scales: a small radius for the
// contacts and creases, and a large one for the shapes of the scene (corners of rooms, the ground
// under ledges and vehicles, walls meeting floors), whose samples reach the smaller levels of the
// depth. The large scale's sectors are added to the small one's, and its share of the result is the
// weight of the large scale.
// p[0]: x, y of the view's centre and the size of a pixel of the target at distance 1 along x and
//   y (the projection per axis, so that the footprint is round in the world at any shape).
// p[1]: the small radius in the world, the thickness as a share of it, the largest small radius in
//   half-size pixels, the frame's number for the noise.
// p[2]: the region of the view in half-size pixels (x0, y0, x1, y1).
// p[3]: slices, small steps on each side, the share of the small radius within which a character
//   darkens the place under it, the weight of the large scale.
// p[4]: the large radius in the world (0: none), the thickness as a share of it, the largest large
//   radius in half-size pixels, large steps on each side.
// p[5].x: k of the view's depth, as a magnitude: a step of the stored depth at distance z is z^2 / k
//   (0: none).
@group(0) @binding(2) var level0: texture_2d<f32>;
@group(0) @binding(3) var level1: texture_2d<f32>;
@group(0) @binding(4) var level2: texture_2d<f32>;

// The point of the view at a half-size position and distance: x right, y up, the camera looking
// along -z.
fn view_point(h: vec2f, z: f32) -> vec3f {
    let t = h * 2.0;
    return vec3f((t.x - u.p[0].x) * u.p[0].z * z, -(t.y - u.p[0].y) * u.p[0].w * z, -z);
}

// The distance and class of a texel of a level: its two halves of the distance added.
fn level_texel(t: vec4f) -> vec2f {
    return vec2f(t.x + t.z, t.y);
}

// The depth and class at a half-size position, from the level the distance calls for, and the size
// of that level's texel in half-size pixels.
fn level_sample(h: vec2f, distance: f32) -> vec3f {
    if (distance < 8.0) {
        return vec3f(level_texel(textureLoad(level0, vec2i(h), 0)), 1.0);
    }
    if (distance < 20.0) {
        return vec3f(level_texel(textureLoad(level1, vec2i(h * 0.5), 0)), 2.0);
    }
    return vec3f(level_texel(textureLoad(level2, vec2i(h * 0.25), 0)), 4.0);
}

// The sectors from a to b (0 to 1 across the half circle) of 32. The ends are taken a tenth of a
// sector inward, so that a sample in the surface's own plane, whose angles the rounding leaves a
// hair inside the half circle, marks nothing.
fn sectors(a: f32, b: f32) -> u32 {
    let first = u32(clamp(floor(a * 32.0 + 0.1), 0.0, 32.0));
    let last = u32(clamp(ceil(b * 32.0 - 0.1), 0.0, 32.0));
    if (last <= first) {
        return 0u;
    }
    let count = last - first;
    let bits = select((1u << count) - 1u, 0xFFFFFFFFu, count >= 32u);
    return bits << first;
}

// The surface at a point of the search and what it is to hide: the view and normal of the point
// searched from, its angle in the slice and the side of the slice.
struct Search {
    h: vec2f,
    p: vec3f,
    v: vec3f,
    n: vec3f,
    n_angle: f32,
    sign_side: f32,
    texel_size: f32,
}

// The sectors that the surface at an offset in half-size pixels hides: none outside the picture,
// where nothing was drawn, on the surface's own plane, or farther than the reach in the world (for
// a character's surface, the reach of characters). Each is taken from its front to its back, the
// thickness behind it.
fn hidden(s: Search, offset: vec2f, reach: f32, reach_lit: f32, thickness: f32) -> u32 {
    let at = s.h + offset;
    let size = vec2f(textureDimensions(level0));
    if (at.x < 0.0 || at.y < 0.0 || at.x >= size.x || at.y >= size.y) {
        return 0u;
    }
    let found = level_sample(at, length(offset));
    if (found.x <= 0.0) {
        return 0u;
    }
    let delta = view_point(at, found.x) - s.p;
    let distance = length(delta);
    // Each level keeps the nearest of the pixels under its texel, which on a surface seen at a
    // grazing angle lies up to a texel's size above the surface's plane: a sample no higher than
    // that above the plane is the surface itself and hides nothing.
    // The stored depth steps by a distance that grows with its square: a surface far from the
    // camera, as under a long lens, is a stair of such steps, whose edges are no higher than a step
    // or two.
    let depth_step = select(0.0, found.x * found.x / u.p[5].x, u.p[5].x > 0.0);
    if (dot(delta, s.n) < found.x * s.texel_size * (found.z + 1.0) + 2.0 * depth_step) {
        return 0u;
    }
    if (distance < 1e-5 || distance > select(reach, reach_lit, found.y > 0.75)) {
        return 0u;
    }
    let front = acos(clamp(dot(delta / distance, s.v), -1.0, 1.0));
    let back = acos(clamp(dot(normalize(delta - s.v * thickness), s.v), -1.0, 1.0));
    let a = s.sign_side * front;
    let b = s.sign_side * back;
    let low = (min(a, b) - (s.n_angle - PI * 0.5)) / PI;
    let high = (max(a, b) - (s.n_angle - PI * 0.5)) / PI;
    return sectors(clamp(low, 0.0, 1.0), clamp(high, 0.0, 1.0));
}

// The radius on the screen along each axis for a radius in the world at distance z, in half-size
// pixels, held to the largest: the radii on the screen and in the world.
fn screen_radius(radius: f32, z: f32, largest: f32) -> vec3f {
    var r = vec2f(radius / (u.p[0].z * z), radius / (u.p[0].w * z)) * 0.5;
    var world = radius;
    let longest = max(r.x, r.y);
    if (longest > largest) {
        r = r * (largest / longest);
        world = world * (largest / longest);
    }
    return vec3f(r, world);
}

@fragment
fn occlusion_main(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let here = level_texel(textureLoad(level0, q, 0));
    let h = vec2f(q) + 0.5;
    if (here.x <= 0.0 || h.x < u.p[2].x || h.y < u.p[2].y || h.x > u.p[2].z || h.y > u.p[2].w) {
        return vec4f(1.0, here.x, 0.0, 0.0);
    }
    let z = here.x;
    let p = view_point(h, z);
    // The plane of the surface from the depth around it: on each axis the side nearer in depth.
    let size = vec2i(textureDimensions(level0)) - vec2i(1);
    let zl = level_texel(textureLoad(level0, clamp(q - vec2i(1, 0), vec2i(0), size), 0)).x;
    let zr = level_texel(textureLoad(level0, clamp(q + vec2i(1, 0), vec2i(0), size), 0)).x;
    let zu = level_texel(textureLoad(level0, clamp(q - vec2i(0, 1), vec2i(0), size), 0)).x;
    let zd = level_texel(textureLoad(level0, clamp(q + vec2i(0, 1), vec2i(0), size), 0)).x;
    var dx = view_point(h + vec2f(1.0, 0.0), zr) - p;
    if (zr <= 0.0 || (zl > 0.0 && abs(zl - z) < abs(zr - z))) {
        dx = p - view_point(h - vec2f(1.0, 0.0), zl);
    }
    var dy = view_point(h + vec2f(0.0, 1.0), zd) - p;
    if (zd <= 0.0 || (zu > 0.0 && abs(zu - z) < abs(zd - z))) {
        dy = p - view_point(h - vec2f(0.0, 1.0), zu);
    }
    let v = normalize(-p);
    var n = normalize(cross(dy, dx));
    if (dot(n, v) < 0.0) {
        n = -n;
    }
    // The two radii on the screen, each held to its largest.
    let small = screen_radius(u.p[1].x, z, u.p[1].z);
    let small_longest = max(small.x, small.y);
    if (small_longest < 1.0) {
        return vec4f(1.0, z, 0.0, 0.0);
    }
    let large = screen_radius(u.p[4].x, z, u.p[4].z);
    let large_longest = max(large.x, large.y);
    let large_steps = select(0u, u32(u.p[4].w), u.p[4].x > 0.0 && large_longest > small_longest * 1.25);
    let receiver_painted = here.y < 0.75;
    // On a character's surface, where the screen's limit shrinks the reach to a small part of the
    // radius in the world, as on a face close to the camera, the occlusion would find only the small
    // creases of the surface: it fades out from a quarter of the radius down to a twelfth (a
    // character's face from about 3 to 1 units away at the usual field of view). The places keep it.
    let fade = select(smoothstep(1.0 / 12.0, 0.25, small.z / u.p[1].x), 1.0, receiver_painted);
    // A character darkens the place under it only within its share of the small radius: its own
    // shadow does the rest. The large scale is the shapes of the places alone: characters and objects
    // hide nothing at it, so that a mech or a crowd does not darken itself or the ground as a whole.
    let small_lit = select(small.z, small.z * u.p[3].z, receiver_painted);
    let large_lit = 0.0;
    // The share of the large radius inside the small one, where the large scale's samples start.
    let inner = small_longest / max(large_longest, 1.0);
    let frame = u.p[1].w;
    let noise_slice = gradient_noise(in.position.xy + vec2f(5.588238 * frame, 0.0));
    let noise_step = gradient_noise(in.position.xy + vec2f(17.0, 23.0 + 5.588238 * frame));
    let slices = u32(u.p[3].x);
    let steps = u32(u.p[3].y);
    var s: Search;
    s.h = h;
    s.p = p;
    s.v = v;
    s.n = n;
    s.texel_size = 2.0 * max(u.p[0].z, u.p[0].w);
    var visible_small = 0.0;
    var visible_large = 0.0;
    for (var slice = 0u; slice < slices; slice = slice + 1u) {
        let phi = (f32(slice) + noise_slice) * PI / f32(slices);
        let omega = vec2f(cos(phi), sin(phi));
        let direction = vec3f(omega.x, -omega.y, 0.0);
        let ortho = direction - dot(direction, v) * v;
        let axis = normalize(cross(direction, v));
        let projected = n - axis * dot(n, axis);
        let length_projected = max(length(projected), 1e-4);
        s.n_angle = sign(dot(ortho, projected)) * acos(clamp(dot(projected, v) / length_projected, -1.0, 1.0));
        var mask = 0u;
        var mask_large = 0u;
        for (var side = 0u; side < 2u; side = side + 1u) {
            s.sign_side = select(-1.0, 1.0, side == 0u);
            let jitter = fract(noise_step + f32(side) * 0.5);
            for (var t = 0u; t < steps; t = t + 1u) {
                var f = (f32(t) + jitter) / f32(steps);
                f = max(f * f, 1.0 / small_longest);
                // The fade toward the radius, spread by the noise across the frames.
                let reach = 0.6 + 0.4 * fract(noise_step * 7.0 + f);
                mask = mask | hidden(s, omega * small.xy * f * s.sign_side, small.z * reach, small_lit * reach,
                                     small.z * u.p[1].y);
            }
            for (var t = 0u; t < large_steps; t = t + 1u) {
                let f = mix(inner, 1.0, pow((f32(t) + jitter) / f32(large_steps), 1.5));
                // A longer fade, from a fifth of the radius, as the large scale's occluders weigh less
                // with their distance.
                let reach = 0.4 + 0.6 * fract(noise_step * 11.0 + f);
                mask_large = mask_large | hidden(s, omega * large.xy * f * s.sign_side, large.z * reach,
                                                 large_lit * reach, large.z * u.p[4].y);
            }
        }
        // The two sectors at each end, within about 11 degrees of the surface's plane, are left open:
        // a flat surface seen at a grazing angle, whose depth steps by whole pixels, would otherwise
        // hide them from itself.
        mask = mask & 0x3FFFFFFCu;
        mask_large = (mask_large | mask) & 0x3FFFFFFCu;
        visible_small = visible_small + (1.0 - f32(countOneBits(mask)) / 28.0);
        visible_large = visible_large + (1.0 - f32(countOneBits(mask_large)) / 28.0);
    }
    let visible = mix(visible_small, visible_large, select(0.0, u.p[3].w, large_steps > 0u)) / f32(slices);
    return vec4f(mix(1.0, visible, fade), z, 0.0, 0.0);
}

// ---- program occlusion_resolve
// The occlusion of this picture filtered across its neighbours of a similar depth, and added to the
// history of the pictures before it, found where the camera of the picture before saw the same
// point of the world; the history is kept where its distance and class agree with this picture's,
// and held to the range of the neighbours. A surface that moved on its own finds no such history and
// starts again.
// p[0]: the history's weight limit, 1 when the history is dropped (a cut), unused.
// p[1], p[2]: the centre and a pixel's size at distance 1 of the camera now and of the one before, in
//   pixels of the target.
// p[3] to p[5]: the rows of the matrix from the camera now to the world; p[6] to p[8]: the rows of the
//   matrix from the world to the camera before.
@group(0) @binding(2) var raw: texture_2d<f32>;
@group(0) @binding(3) var half_depth: texture_2d<f32>;
@group(0) @binding(4) var history: texture_2d<f32>;

@fragment
fn occlusion_resolve(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let level = textureLoad(half_depth, q, 0);
    let here = vec2f(level.x + level.z, level.y);
    if (here.x <= 0.0) {
        return vec4f(1.0, 0.0, 0.0, 0.0);
    }
    let z = here.x;
    let size = vec2i(textureDimensions(raw)) - vec2i(1);
    var sum = 0.0;
    var weights = 0.0;
    var low = 1.0;
    var high = 0.0;
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = -1; x <= 1; x = x + 1) {
            let s = textureLoad(raw, clamp(q + vec2i(x, y), vec2i(0), size), 0).rg;
            if (s.y <= 0.0) {
                continue;
            }
            let w = exp(-abs(s.y - z) / (0.03 * z)) * select(0.6, 1.0, x == 0 && y == 0);
            sum = sum + s.x * w;
            weights = weights + w;
            if (w > 0.3) {
                low = min(low, s.x);
                high = max(high, s.x);
            }
        }
    }
    let now = select(1.0, sum / weights, weights > 0.0);
    var count = 1.0;
    var result = now;
    if (u.p[0].y < 0.5) {
        // The point in the camera now, in the world, and in the camera before.
        let full = vec2f(q) * 2.0 + vec2f(1.0);
        let c = vec4f((full.x - u.p[1].x) * u.p[1].z * z, -(full.y - u.p[1].y) * u.p[1].w * z, -z, 1.0);
        let w = vec4f(dot(u.p[3], c), dot(u.p[4], c), dot(u.p[5], c), 1.0);
        let b = vec3f(dot(u.p[6], w), dot(u.p[7], w), dot(u.p[8], w));
        let z_before = -b.z;
        let before = vec2f(b.x / (u.p[2].z * z_before) + u.p[2].x, -b.y / (u.p[2].w * z_before) + u.p[2].y) * 0.5;
        let hsize = vec2f(textureDimensions(history));
        if (z_before > 0.0 && before.x >= 0.0 && before.y >= 0.0 && before.x < hsize.x && before.y < hsize.y) {
            let old = textureLoad(history, vec2i(before), 0);
            if (old.a > 0.0 && abs(old.g - z_before) < 0.04 * z_before && abs(old.b - here.y) < 0.25) {
                count = min(old.a + 1.0, u.p[0].x);
                let held = clamp(old.r, low - 0.05, high + 0.05);
                result = mix(held, now, 1.0 / count);
            }
        }
    }
    return vec4f(result, z, here.y, count);
}

// ---- program occlusion_factor
// The factor that the picture is multiplied by, at half size: the visibility A raised and weakened
// by the strength of the surface's class, through the bounce of light off the surface itself
// (Jimenez et al. 2016, per channel with the picture's color as its albedo), and on the places held
// back to half where the painted color is nearly black. Alpha: the brightness of the picture there, for the
// dither of the last step.
// p[0]: the strength on the places, on characters and objects, the power on the places, on
//   characters and objects.
@group(0) @binding(2) var resolved: texture_2d<f32>;
@group(0) @binding(3) var picture: texture_2d<f32>;

@fragment
fn occlusion_factor(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let s = textureLoad(resolved, q, 0);
    let uv = (vec2f(q) + 0.5) / vec2f(textureDimensions(resolved));
    let color = clamp(textureSampleLevel(picture, linear_clamp, uv, 0.0).rgb, vec3f(0.0), vec3f(1.0));
    let bright = luma(color);
    // The debug views of ZOHAR_PICTURE_VIEW: the visibility, the class, the distance.
    if (u.p[1].x > 0.5) {
        let shown = select(select(fract(s.g / 10.0), s.b, u.p[1].x < 2.5), s.r, u.p[1].x < 1.5);
        return vec4f(vec3f(shown), 1.0);
    }
    if (s.g <= 0.0) {
        return vec4f(1.0, 1.0, 1.0, bright);
    }
    let painted = s.b < 0.75;
    // The share of the surface's own color that the fog left (the class's range, base color output):
    // the occlusion fades out under thick fog, so that fogged scenery keeps its veil, and holds its
    // strength under the light haze many places have at every distance.
    let kept = clamp((s.b - select(0.8, 0.3, painted)) / (0.2 * 0.6), 0.0, 1.0);
    var strength = select(u.p[0].y, u.p[0].x, painted) * kept;
    if (painted) {
        strength = strength * mix(0.5, 1.0, smoothstep(0.02, 0.2, bright));
    }
    let a = pow(clamp(s.r, 0.0, 1.0), select(u.p[0].w, u.p[0].z, painted));
    let rho = color;
    let ca = 2.0404 * rho - 0.3324;
    let cb = -4.7951 * rho + 0.6417;
    let cc = 2.7552 * rho + 0.6903;
    let bounce = max(vec3f(a), ((ca * a + cb) * a + cc) * a);
    let factor = mix(vec3f(1.0), min(bounce, vec3f(1.0)), strength);
    return vec4f(factor, bright);
}

// ---- program occlusion_apply
// The factor brought to the target's size, each pixel taking the half-size texels around it that lie
// at its own depth, multiplied into the picture by the blend. p[0]: k, c of the view's depth, the
// dither (1 on), unused.
@group(0) @binding(2) var factor: texture_2d<f32>;
@group(0) @binding(3) var factor_depth: texture_2d<f32>;
@group(0) @binding(4) var target_depth: texture_2d<f32>;
@group(0) @binding(5) var target_base: texture_2d<f32>;

@fragment
fn occlusion_apply(in: ImageOut) -> @location(0) vec4f {
    let p = vec2i(in.position.xy);
    if (textureLoad(target_base, p, 0).a < 0.25) {
        return vec4f(1.0);
    }
    let z = view_distance(textureLoad(target_depth, p, 0).r, u.p[0].x, u.p[0].y);
    if (z <= 0.0) {
        return vec4f(1.0);
    }
    let size = vec2i(textureDimensions(factor)) - vec2i(1);
    let h = (in.position.xy - 1.0) * 0.5;
    let base = vec2i(floor(h));
    let t = h - floor(h);
    var sum = vec4f(0.0);
    var weights = 0.0;
    var nearest = vec4f(1.0);
    var nearest_gap = 1e30;
    for (var i = 0; i < 4; i = i + 1) {
        let o = vec2i(i & 1, i >> 1);
        let c = clamp(base + o, vec2i(0), size);
        let d = textureLoad(factor_depth, c, 0).g;
        let f = textureLoad(factor, c, 0);
        let bilinear = select(1.0 - t.x, t.x, o.x == 1) * select(1.0 - t.y, t.y, o.y == 1);
        let gap = abs(d - z);
        let w = (bilinear + 1e-3) * exp(-gap / (0.02 * z));
        sum = sum + f * w;
        weights = weights + w;
        if (gap < nearest_gap) {
            nearest_gap = gap;
            nearest = f;
        }
    }
    var f = select(nearest, sum / weights, weights > 1e-4);
    var rgb = f.rgb;
    if (u.p[0].z > 0.5) {
        // Noise of half a level of the result either way, as a share of the picture's brightness.
        let n = (gradient_noise(in.position.xy) - 0.5) / (255.0 * max(f.a, 0.02));
        rgb = clamp(rgb + vec3f(clamp(n, -0.05, 0.05)), vec3f(0.0), vec3f(1.0));
    }
    return vec4f(rgb, 1.0);
}

// ---- program glow_down
// A level of the glow: each texel the mean of the source over the texel's own area, from a grid of
// bilinear taps across it, times a factor. p[0]: the source's size, this level's size; p[1].x the
// factor.
@group(0) @binding(2) var glow_source: texture_2d<f32>;

@fragment
fn glow_down(in: ImageOut) -> @location(0) vec4f {
    let ratio = u.p[0].xy / u.p[0].zw;
    let taps = vec2i(max(ceil(ratio * 0.5), vec2f(1.0)));
    let corner = floor(in.position.xy) * ratio;
    let step = ratio / vec2f(taps);
    var sum = vec3f(0.0);
    for (var y = 0; y < taps.y; y = y + 1) {
        for (var x = 0; x < taps.x; x = x + 1) {
            let at = corner + (vec2f(f32(x), f32(y)) + 0.5) * step;
            sum = sum + textureSampleLevel(glow_source, linear_clamp, at / u.p[0].xy, 0.0).rgb;
        }
    }
    return vec4f(sum / f32(taps.x * taps.y) * u.p[1].x, 1.0);
}

// ---- program glow_spread
// A level of the original glow's pyramid of blurs, at its own size: the level before (p[0].x 1, or
// nothing at 0), and the copies of a smaller level brought up to this size by its bilinear filter
// and shifted around each texel by an offset of this level's texels, each times the copies'
// factor through the dead zone of the original's 8-bit steps, the sum held at 1 as its 8-bit pages
// held it. p[0]: the level before, the copies' factor, the offset, the copies (8 around, 4 on the
// diagonals); p[1]: the smaller level's texels per texel of this one.
@group(0) @binding(2) var spread_before: texture_2d<f32>;
@group(0) @binding(3) var spread_copies: texture_2d<f32>;

@fragment
fn glow_spread(in: ImageOut) -> @location(0) vec4f {
    let q = in.position.xy;
    var rgb = textureLoad(spread_before, vec2i(q), 0).rgb * u.p[0].x;
    let size = vec2f(textureDimensions(spread_copies));
    let o = u.p[0].z;
    let copies = i32(u.p[0].w);
    for (var i = 0; i < copies; i = i + 1) {
        // The four diagonals first, then the four sides.
        let a = select(-o, o, (i & 1) == 1);
        let b = select(-o, o, (i & 2) == 2);
        var shift = vec2f(a, b);
        if (i >= 4) {
            shift = select(vec2f(a, 0.0), vec2f(0.0, a), (i & 2) == 2);
        }
        let at = (q - shift) * u.p[1].xy;
        rgb = rgb + dead_zone(textureSampleLevel(spread_copies, linear_clamp, at / size, 0.0).rgb * u.p[0].y);
    }
    return vec4f(min(rgb, vec3f(1.0)), 1.0);
}

// ---- program glow_apply
// The original glow's last step, smoothed: its pyramid brought to the picture's size by a cubic
// B-spline and added at 127 of 128 twice through the dead zone, times the bloom's strength. The
// blend adds it to the picture, which holds at white as the original's page did. p[0]: the
// strength, the dither (1 on); p[1]: the picture's size.
@group(0) @binding(2) var glow_pyramid: texture_2d<f32>;

@fragment
fn glow_apply(in: ImageOut) -> @location(0) vec4f {
    let uv = in.position.xy / u.p[1].xy;
    let k = 127.0 / 128.0;
    var rgb = dead_zone(bspline(glow_pyramid, uv) * (k * k)) * u.p[0].x;
    if (u.p[0].y > 0.5) {
        rgb = rgb + vec3f((gradient_noise(in.position.xy) - 0.5) / 255.0);
    }
    return vec4f(max(rgb, vec3f(0.0)), 0.0);
}

// ---- program glow_copies
// Shifted copies of a picture added up in one pass (zr_fx_add_copies): what the copies drawn one
// after another as sprites give, each in whole levels as the draws compute them (draw.wgsl,
// integer_color): the texel modulated by the vertex color and taken by the fixed alpha, each
// product rounded down. The blend adds the sum to the target, which holds at white as after the
// last of the copies. p[0]: the texture coordinates at the rectangles' left, right, top and bottom
// edges; p[1]: the vertex color on the scale 0 to 255, and the fixed alpha / 128; p[2].x: the count
// of copies; p[3] on: each copy's left, right, top and bottom edges in pixels of the target. A
// pixel takes a copy whose rectangle holds its middle, the left and top edges included, at the
// coordinates interpolated along the rectangle.
@group(0) @binding(2) var copies_source: texture_2d<f32>;

@fragment
fn glow_copies(in: ImageOut) -> @location(0) vec4f {
    let at = in.position.xy;
    let count = u32(u.p[2].x);
    let cv = u.p[1].xyz;
    var sum = vec3f(0.0);
    for (var i = 0u; i < count; i++) {
        let r = u.p[3u + i];
        if (at.x < r.x || at.x >= r.y || at.y < r.z || at.y >= r.w) {
            continue;
        }
        let uv = vec2f(u.p[0].x + (at.x - r.x) / (r.y - r.x) * (u.p[0].y - u.p[0].x),
                       u.p[0].z + (at.y - r.z) / (r.w - r.z) * (u.p[0].w - u.p[0].z));
        let ct = floor(textureSampleLevel(copies_source, linear_clamp, uv, 0.0).rgb * 255.0 + 0.5);
        let rgb = floor(min(ct * cv / 128.0, vec3f(255.0)));
        sum = sum + floor(min(rgb * u.p[1].w, vec3f(255.0)));
    }
    return vec4f(min(sum, vec3f(255.0)) / 255.0, 0.0);
}

// ---- program glow_light
// The light of the glowing parts on the surfaces around them: the page's mean over two wide levels
// brought up by a cubic B-spline, times the surface's color before light (the base color output),
// where a surface wrote one. The blend screens it over the picture (the picture's own brightness
// held back from it), so that already bright places are hardly lifted. p[0]: the light's strength,
// the dither (1 on); p[1]: the picture's size.
@group(0) @binding(2) var light_near: texture_2d<f32>;
@group(0) @binding(3) var light_far: texture_2d<f32>;
@group(0) @binding(4) var light_base: texture_2d<f32>;

@fragment
fn glow_light(in: ImageOut) -> @location(0) vec4f {
    let base = textureLoad(light_base, vec2i(in.position.xy), 0);
    if (base.a < 0.25) {
        return vec4f(0.0);
    }
    let uv = in.position.xy / u.p[1].xy;
    let light = bspline(light_near, uv) * 0.5 + bspline(light_far, uv) * 0.5;
    var rgb = light * base.rgb * (1.5 * u.p[0].x);
    if (u.p[0].y > 0.5) {
        rgb = rgb + vec3f((gradient_noise(in.position.xy) - 0.5) / 255.0);
    }
    return vec4f(clamp(rgb, vec3f(0.0), vec3f(1.0)), 0.0);
}
