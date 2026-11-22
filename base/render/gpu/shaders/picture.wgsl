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

// ---- program occlusion_depth
// The half-size depth of the occlusion: of each 2 x 2 pixels of the target, the distance of the
// nearest surface and its class (the base color output's alpha: 1 lit, 0.5 painted, 0 none).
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
    return vec4f(best, 0.0, 0.0);
}

// ---- program occlusion_reduce
// A smaller level of the half-size depth: of each 2 x 2 texels the nearest surface.
@group(0) @binding(2) var depth_level: texture_2d<f32>;

@fragment
fn occlusion_reduce(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let size = vec2i(textureDimensions(depth_level));
    var best = vec2f(0.0, 0.0);
    for (var i = 0; i < 4; i = i + 1) {
        let s = textureLoad(depth_level, min(q * 2 + vec2i(i & 1, i >> 1), size - vec2i(1)), 0).rg;
        if (s.x > 0.0 && (best.x == 0.0 || s.x < best.x)) {
            best = s;
        }
    }
    return vec4f(best, 0.0, 0.0);
}

// ---- program occlusion_main
// The occlusion at half size by visibility bitmasks (Therrien, Levesque, Gilet 2023): along a few
// directions across the screen, the samples within the radius mark the sectors of the half circle
// above the surface that they hide, each sample from its front to its back, a constant thickness
// behind it, and the share of open sectors is the visibility.
// p[0]: x, y of the view's centre and the size of a pixel of the target at distance 1 along x and
//   y (the projection per axis, so that the footprint is round in the world at any shape).
// p[1]: the radius in the world, the thickness as a share of it, the largest radius in half-size
//   pixels, the frame's number for the noise.
// p[2]: the region of the view in half-size pixels (x0, y0, x1, y1).
// p[3]: slices, steps on each side, the share of the radius within which a character darkens the
//   place under it.
@group(0) @binding(2) var level0: texture_2d<f32>;
@group(0) @binding(3) var level1: texture_2d<f32>;
@group(0) @binding(4) var level2: texture_2d<f32>;

// The point of the view at a half-size position and distance: x right, y up, the camera looking
// along -z.
fn view_point(h: vec2f, z: f32) -> vec3f {
    let t = h * 2.0;
    return vec3f((t.x - u.p[0].x) * u.p[0].z * z, -(t.y - u.p[0].y) * u.p[0].w * z, -z);
}

fn level_sample(h: vec2f, distance: f32) -> vec2f {
    if (distance < 8.0) {
        return textureLoad(level0, vec2i(h), 0).rg;
    }
    if (distance < 20.0) {
        return textureLoad(level1, vec2i(h * 0.5), 0).rg;
    }
    return textureLoad(level2, vec2i(h * 0.25), 0).rg;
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

@fragment
fn occlusion_main(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let here = textureLoad(level0, q, 0).rg;
    let h = vec2f(q) + 0.5;
    if (here.x <= 0.0 || h.x < u.p[2].x || h.y < u.p[2].y || h.x > u.p[2].z || h.y > u.p[2].w) {
        return vec4f(1.0, here.x, 0.0, 0.0);
    }
    let z = here.x;
    let p = view_point(h, z);
    // The plane of the surface from the depth around it: on each axis the side nearer in depth.
    let size = vec2i(textureDimensions(level0)) - vec2i(1);
    let zl = textureLoad(level0, clamp(q - vec2i(1, 0), vec2i(0), size), 0).r;
    let zr = textureLoad(level0, clamp(q + vec2i(1, 0), vec2i(0), size), 0).r;
    let zu = textureLoad(level0, clamp(q - vec2i(0, 1), vec2i(0), size), 0).r;
    let zd = textureLoad(level0, clamp(q + vec2i(0, 1), vec2i(0), size), 0).r;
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
    // The radius on the screen along each axis, held to the largest radius.
    var radius = u.p[1].x;
    var r = vec2f(radius / (u.p[0].z * z), radius / (u.p[0].w * z)) * 0.5;
    let longest = max(r.x, r.y);
    if (longest > u.p[1].z) {
        r = r * (u.p[1].z / longest);
        radius = radius * (u.p[1].z / longest);
    }
    if (longest < 1.0) {
        return vec4f(1.0, z, 0.0, 0.0);
    }
    let thickness = radius * u.p[1].y;
    let receiver_painted = here.y < 0.75;
    let frame = u.p[1].w;
    let noise_slice = gradient_noise(in.position.xy + vec2f(5.588238 * frame, 0.0));
    let noise_step = gradient_noise(in.position.xy + vec2f(17.0, 23.0 + 5.588238 * frame));
    let slices = u32(u.p[3].x);
    let steps = u32(u.p[3].y);
    var visible = 0.0;
    for (var s = 0u; s < slices; s = s + 1u) {
        let phi = (f32(s) + noise_slice) * PI / f32(slices);
        let omega = vec2f(cos(phi), sin(phi));
        let direction = vec3f(omega.x, -omega.y, 0.0);
        let ortho = direction - dot(direction, v) * v;
        let axis = normalize(cross(direction, v));
        let projected = n - axis * dot(n, axis);
        let length_projected = max(length(projected), 1e-4);
        let n_angle = sign(dot(ortho, projected)) * acos(clamp(dot(projected, v) / length_projected, -1.0, 1.0));
        var mask = 0u;
        for (var side = 0u; side < 2u; side = side + 1u) {
            let sign_side = select(-1.0, 1.0, side == 0u);
            for (var t = 0u; t < steps; t = t + 1u) {
                var f = (f32(t) + fract(noise_step + f32(side) * 0.5)) / f32(steps);
                f = max(f * f, 1.0 / longest);
                let offset = omega * r * f * sign_side;
                let at = h + offset;
                if (at.x < 0.0 || at.y < 0.0 || at.x >= f32(size.x + 1) || at.y >= f32(size.y + 1)) {
                    continue;
                }
                let found = level_sample(at, length(offset));
                if (found.x <= 0.0) {
                    continue;
                }
                let delta = view_point(at, found.x) - p;
                let distance = length(delta);
                // The fade toward the radius, spread by the noise across the frames.
                if (distance < 1e-5 || distance > radius * (0.6 + 0.4 * fract(noise_step * 7.0 + f))) {
                    continue;
                }
                // A character darkens the place under it only close to it: its own shadow does the rest.
                if (receiver_painted && found.y > 0.75 && distance > radius * u.p[3].z) {
                    continue;
                }
                let front = acos(clamp(dot(delta / distance, v), -1.0, 1.0));
                let back = acos(clamp(dot(normalize(delta - v * thickness), v), -1.0, 1.0));
                let a = sign_side * front;
                let b = sign_side * back;
                let low = (min(a, b) - (n_angle - PI * 0.5)) / PI;
                let high = (max(a, b) - (n_angle - PI * 0.5)) / PI;
                mask = mask | sectors(clamp(low, 0.0, 1.0), clamp(high, 0.0, 1.0));
            }
        }
        // The two sectors at each end, within about 11 degrees of the surface's plane, are left open:
        // a flat surface seen at a grazing angle, whose depth steps by whole pixels, would otherwise
        // hide them from itself.
        mask = mask & 0x3FFFFFFCu;
        visible = visible + (1.0 - f32(countOneBits(mask)) / 28.0);
    }
    return vec4f(visible / f32(slices), z, 0.0, 0.0);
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
    let here = textureLoad(half_depth, q, 0).rg;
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
// back where the painted color is already dark. Alpha: the brightness of the picture there, for the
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
    var strength = select(u.p[0].y, u.p[0].x, painted);
    if (painted) {
        strength = strength * smoothstep(0.06, 0.4, bright);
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
// A level of the glow: each texel the mean of the F x F texels of the source under it (F = p[0].z),
// taken as bilinear taps at the corners of each 2 x 2 group.
@group(0) @binding(2) var glow_source: texture_2d<f32>;

@fragment
fn glow_down(in: ImageOut) -> @location(0) vec4f {
    let f = max(u.p[0].z, 2.0);
    let taps = i32(f * 0.5);
    let corner = floor(in.position.xy) * f;
    var sum = vec3f(0.0);
    for (var y = 0; y < taps; y = y + 1) {
        for (var x = 0; x < taps; x = x + 1) {
            let at = corner + vec2f(f32(x) * 2.0 + 1.0, f32(y) * 2.0 + 1.0);
            sum = sum + textureSampleLevel(glow_source, linear_clamp, at / u.p[0].xy, 0.0).rgb;
        }
    }
    return vec4f(sum / f32(taps * taps), 1.0);
}

// ---- program glow_up
// A level of the bloom on the way up: its own level times its weight (p[0].x), and the wider
// levels below it brought up with a 3 x 3 tent (p[0].y 1 when there are).
@group(0) @binding(2) var glow_level: texture_2d<f32>;
@group(0) @binding(3) var glow_wider: texture_2d<f32>;

@fragment
fn glow_up(in: ImageOut) -> @location(0) vec4f {
    let size = vec2f(textureDimensions(glow_level));
    let uv = in.position.xy / size;
    var rgb = textureLoad(glow_level, vec2i(in.position.xy), 0).rgb * u.p[0].x;
    if (u.p[0].y > 0.5) {
        let d = 1.0 / size;
        var wide = vec3f(0.0);
        for (var y = -1; y <= 1; y = y + 1) {
            for (var x = -1; x <= 1; x = x + 1) {
                let w = f32((2 - abs(x)) * (2 - abs(y)));
                wide = wide + w * textureSampleLevel(glow_wider, linear_clamp, uv + vec2f(f32(x), f32(y)) * d, 0.0).rgb;
            }
        }
        rgb = rgb + wide / 16.0;
    }
    return vec4f(rgb, 1.0);
}

// ---- program glow_apply
// The bloom and the light of the glowing parts on the surfaces around them, added to the picture:
// the light is the page's mean over a wide area times the surface's color before light (the base
// color output), where a surface wrote one. p[0]: the light's strength, the dither (1 on), the base
// color output (1 there).
@group(0) @binding(2) var bloom: texture_2d<f32>;
@group(0) @binding(3) var spread_near: texture_2d<f32>;
@group(0) @binding(4) var spread_far: texture_2d<f32>;
@group(0) @binding(5) var surface_base: texture_2d<f32>;

@fragment
fn glow_apply(in: ImageOut) -> @location(0) vec4f {
    let size = vec2f(textureDimensions(surface_base));
    let uv = in.position.xy / size;
    var rgb = textureSampleLevel(bloom, linear_clamp, uv, 0.0).rgb;
    if (u.p[0].z > 0.5 && u.p[0].x > 0.0) {
        let base = textureLoad(surface_base, vec2i(in.position.xy), 0);
        if (base.a > 0.25) {
            let light = textureSampleLevel(spread_near, linear_clamp, uv, 0.0).rgb * 0.5 +
                        textureSampleLevel(spread_far, linear_clamp, uv, 0.0).rgb * 0.5;
            rgb = rgb + light * base.rgb * (1.5 * u.p[0].x);
        }
    }
    // A soft limit of what is added, as the original's 8-bit pages saturated where the glow is
    // dense: equal for faint light, never more than a full level of white.
    rgb = vec3f(1.0) - exp(-max(rgb, vec3f(0.0)));
    if (u.p[0].y > 0.5) {
        rgb = rgb + vec3f((gradient_noise(in.position.xy) - 0.5) / 255.0);
    }
    return vec4f(max(rgb, vec3f(0.0)), 0.0);
}
