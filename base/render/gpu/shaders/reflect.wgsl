// The screen-space reflections (zr_reflect.cpp): the scene as the picture shows it, mirrored on the
// surfaces that the game draws with a reflection strip. Each program is a section of this file, from
// the line that names it (four dashes, the word program and its name, in a comment) to the next such
// line, placed after the part before the first of them, which every program shares. The device draws
// each as an image pass (zr_gpu_image_pass): a full-screen triangle, the parameters at binding 0, a
// linear sampler at 1 and the inputs from binding 2 on.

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

// Interleaved gradient noise (Jimenez 2014): 0 to 1, different from the neighbours' in every
// direction.
fn gradient_noise(p: vec2f) -> f32 {
    return fract(52.9829189 * fract(dot(floor(p), vec2f(0.06711056, 0.00583715))));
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

// The point of the camera's space (x right, y up, looking along -z) that a pixel of the target at
// distance z along the view shows: the projection's centre in centre.xy and the size of a pixel at
// distance 1 along x and y in centre.zw.
fn camera_point(pixel: vec2f, z: f32, centre: vec4f) -> vec3f {
    return vec3f((pixel.x - centre.x) * centre.z * z, -(pixel.y - centre.y) * centre.w * z, -z);
}

// The pixel of the target where a point of the camera's space is drawn (z below 0).
fn screen_point(c: vec3f, centre: vec4f) -> vec2f {
    let z = -c.z;
    return vec2f(c.x / (centre.z * z) + centre.x, -c.y / (centre.w * z) + centre.y);
}

// ---- program reflect_trace
// The reflection of each half-size pixel of a mirroring surface: of each 2 x 2 pixels of the target,
// the one whose surface mirrors most (the reflect output) sends a ray from its point, the direction to
// it mirrored about the surface's plane (depth_normal), and the ray is followed across the screen in even steps of the
// picture, perspective kept, until it passes behind a surface of the depth by less than the thickness
// of a surface; the crossing is then found by halving. A ray that reaches a surface's back, that
// leaves the view or that finds nothing is a miss. The colour of the picture where the ray ends,
// spread a little by the length of the ray (a polished surface is not a perfect mirror), and the
// confidence: 1 for a clean hit, fading toward the edges of the view, toward the end of the ray's
// reach and for rays that turn back toward the camera. Alpha is -1 where no surface mirrors.
// p[0]: k, c of the view's depth, the target's size.
// p[1]: the view's centre and the size of a pixel at distance 1 along x and y.
// p[2]: the view's region in pixels of the target (x0, y0, x1, y1).
// p[6]: the ray's reach in the world, the thickness of a surface at distance 0 and its growth with
//   the distance, the steps.
// p[7]: the spread of the colour per unit of the ray's length, the share of the view's size over
//   which the edges fade, unused.
@group(0) @binding(2) var depth_full: texture_2d<f32>;
@group(0) @binding(3) var reflect_full: texture_2d<f32>;
@group(0) @binding(4) var picture: texture_2d<f32>;

// The distance along the view of the surface at a pixel, 0 where none.
fn depth_at(pixel: vec2f) -> f32 {
    let size = vec2i(u.p[0].zw) - vec2i(1);
    let p = clamp(vec2i(floor(pixel)), vec2i(0), size);
    return view_distance(textureLoad(depth_full, p, 0).r, u.p[0].x, u.p[0].y);
}

// The normal of the surface at a pixel in the camera's space, from the depth around it: the plane
// through the point and its neighbours across and down, each taken on the side whose depth lies
// nearer the point's, so that a neighbour beyond the surface's edge is not taken. Facing the camera.
// The places' normals are those of their faces, and the reflections of characters and objects are
// spread wide, so the plane of the pixels is all they need: the normal output is not drawn for them.
fn depth_normal(pixel: vec2i, z: f32) -> vec3f {
    let centre = u.p[1];
    let at = vec2f(pixel) + 0.5;
    let c = camera_point(at, z, centre);
    let zl = depth_at(at - vec2f(1.0, 0.0));
    let zr = depth_at(at + vec2f(1.0, 0.0));
    let zu = depth_at(at - vec2f(0.0, 1.0));
    let zd = depth_at(at + vec2f(0.0, 1.0));
    var dx = camera_point(at + vec2f(1.0, 0.0), zr, centre) - c;
    if (zr <= 0.0 || (zl > 0.0 && abs(zl - z) < abs(zr - z))) {
        dx = c - camera_point(at - vec2f(1.0, 0.0), zl, centre);
    }
    var dy = camera_point(at + vec2f(0.0, 1.0), zd, centre) - c;
    if (zd <= 0.0 || (zu > 0.0 && abs(zu - z) < abs(zd - z))) {
        dy = c - camera_point(at - vec2f(0.0, 1.0), zu, centre);
    }
    var n = cross(dy, dx);
    let square = dot(n, n);
    if (!(square > 1e-20)) {
        return vec3f(0.0);
    }
    n = n * inverseSqrt(square);
    return select(n, -n, dot(n, c) > 0.0);
}

@fragment
fn reflect_trace(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let size = vec2i(u.p[0].zw) - vec2i(1);
    // The pixel of the 2 x 2 that mirrors most, and its class.
    var best = vec2i(-1);
    var share = 0.0;
    var lit = false;
    for (var i = 0; i < 4; i = i + 1) {
        let p = min(q * 2 + vec2i(i & 1, i >> 1), size);
        let s = textureLoad(reflect_full, p, 0);
        if (s.r > share) {
            share = s.r;
            best = p;
            lit = s.g > 0.75;
        }
    }
    if (share <= 0.0) {
        return vec4f(0.0, 0.0, 0.0, -1.0);
    }
    let z = view_distance(textureLoad(depth_full, best, 0).r, u.p[0].x, u.p[0].y);
    if (z <= 0.0) {
        return vec4f(0.0, 0.0, 0.0, -1.0);
    }
    let n = depth_normal(best, z);
    if (dot(n, n) == 0.0) {
        return vec4f(0.0, 0.0, 0.0, -1.0);
    }
    let centre = u.p[1];
    let start_pixel = vec2f(best) + 0.5;
    let c0 = camera_point(start_pixel, z, centre);
    let v = normalize(c0);
    let r = reflect(v, n);
    // The end of the ray's reach, held in front of the camera.
    var reach = u.p[6].x;
    let near = 0.05 * z + 0.05;
    if (c0.z + r.z * reach > -near) {
        reach = (-near - c0.z) / r.z;
    }
    if (reach <= 0.0) {
        return vec4f(0.0, 0.0, 0.0, 0.0);
    }
    let c1 = c0 + r * reach;
    let s0 = start_pixel;
    var s1 = screen_point(c1, centre);
    let w0 = 1.0 / z;
    var w1 = 1.0 / (-c1.z);
    // The part of the ray within the view's region.
    let region = u.p[2];
    let d = s1 - s0;
    var t_end = 1.0;
    if (d.x > 0.0) { t_end = min(t_end, (region.z - 0.5 - s0.x) / d.x); }
    if (d.x < 0.0) { t_end = min(t_end, (region.x + 0.5 - s0.x) / d.x); }
    if (d.y > 0.0) { t_end = min(t_end, (region.w - 0.5 - s0.y) / d.y); }
    if (d.y < 0.0) { t_end = min(t_end, (region.y + 0.5 - s0.y) / d.y); }
    t_end = max(t_end, 0.0);
    let length_pixels = length(d) * t_end;
    if (length_pixels < 2.0) {
        return vec4f(0.0, 0.0, 0.0, 0.0);
    }
    let steps = u.p[6].w;
    // The first step leaves the surface's own pixel and its neighbour.
    let t_first = min(2.5 / length(d), t_end);
    var t_before = t_first;
    var t_hit = -1.0;
    // The steps start at a different fraction of a step at each pixel (a noise that stays the same
    // from picture to picture), so that the stairs of the steps become a fine grain the filter
    // takes out.
    let jitter = gradient_noise(vec2f(q));
    for (var k = 0.0; k < steps; k = k + 1.0) {
        let t = mix(t_first, t_end, (k + jitter) / steps);
        let s = mix(s0, s1, t);
        let zr = 1.0 / mix(w0, w1, t);
        let zs = depth_at(s);
        if (zs > 0.0 && zr > zs) {
            // Behind a surface: a hit when within its thickness and the ray's own step, else the ray
            // passes behind it and goes on.
            if (zr - zs < u.p[6].y + u.p[6].z * zs + (zr - 1.0 / mix(w0, w1, t_before))) {
                t_hit = t;
                break;
            }
        } else {
            t_before = t;
        }
    }
    if (t_hit < 0.0) {
        return vec4f(0.0, 0.0, 0.0, 0.0);
    }
    // The crossing between the last step in front and the first behind, by halving.
    var lo = t_before;
    var hi = t_hit;
    for (var k = 0; k < 5; k = k + 1) {
        let t = 0.5 * (lo + hi);
        let zr = 1.0 / mix(w0, w1, t);
        let zs = depth_at(mix(s0, s1, t));
        if (zs > 0.0 && zr > zs) {
            hi = t;
        } else {
            lo = t;
        }
    }
    let hit = mix(s0, s1, hi);
    let zr = 1.0 / mix(w0, w1, hi);
    let zs = depth_at(hit);
    if (zs <= 0.0 || zr - zs > u.p[6].y + u.p[6].z * zs) {
        return vec4f(0.0, 0.0, 0.0, 0.0);
    }
    // A surface seen from behind is not what a mirror shows. A character or an object mirrors the
    // places alone: its own parts and its neighbours' would only break its shine into patches.
    let hit_pixel = clamp(vec2i(floor(hit)), vec2i(0), size);
    if (lit && textureLoad(reflect_full, hit_pixel, 0).g > 0.75) {
        return vec4f(0.0, 0.0, 0.0, 0.0);
    }
    if (dot(depth_normal(hit_pixel, zs), r) > 0.05) {
        return vec4f(0.0, 0.0, 0.0, 0.0);
    }
    // The confidence: the edges of the view, the end of the reach, a ray that turns to the camera.
    let margin = u.p[7].y * min(region.z - region.x, region.w - region.y);
    let edge = min(min(hit.x - region.x, region.z - hit.x), min(hit.y - region.y, region.w - hit.y));
    let edge_fade = clamp(edge / max(margin, 1.0), 0.0, 1.0);
    // How far the ray went in the world: the screen's steps are not even along the ray.
    let travelled = length(camera_point(hit, zr, centre) - c0);
    let reach_fade = 1.0 - smoothstep(0.6 * u.p[6].x, u.p[6].x, travelled);
    let facing_fade = 1.0 - smoothstep(0.2, 0.6, r.z);
    let confidence = edge_fade * edge_fade * (3.0 - 2.0 * edge_fade) * reach_fade * facing_fade;
    // The colour, spread over a disc that grows with the ray's length. A character's or an object's
    // facets each mirror another part of the place, so their shine is spread wider, into the soft
    // colour of the place around them rather than its patches.
    var radius = clamp(u.p[7].x * travelled / (zs * centre.w), 0.0, 6.0);
    if (lit) {
        radius = max(radius, 10.0);
    }
    let tex = vec2f(textureDimensions(picture));
    var color = textureSampleLevel(picture, linear_clamp, hit / tex, 0.0).rgb;
    if (radius > 0.5) {
        let a = radius * 0.7071;
        color = color * 0.2;
        color = color + 0.2 * textureSampleLevel(picture, linear_clamp, (hit + vec2f(a, a * 0.5)) / tex, 0.0).rgb;
        color = color + 0.2 * textureSampleLevel(picture, linear_clamp, (hit + vec2f(-a * 0.5, a)) / tex, 0.0).rgb;
        color = color + 0.2 * textureSampleLevel(picture, linear_clamp, (hit + vec2f(-a, -a * 0.5)) / tex, 0.0).rgb;
        color = color + 0.2 * textureSampleLevel(picture, linear_clamp, (hit + vec2f(a * 0.5, -a)) / tex, 0.0).rgb;
    }
    // A surface mirrors more at a grazing angle (the term of Schlick's form of Fresnel's law, up to
    // twice the reflection): a floor seen far off shines more than the same floor seen from above.
    let grazing = pow(1.0 - clamp(-dot(n, v), 0.0, 1.0), 5.0);
    return vec4f(color * (1.0 + grazing), confidence);
}

// ---- program reflect_filter
// The half-size reflections filtered across their neighbours of a similar depth: a weighted mean of
// the 5 x 5 texels around each, weighted by their confidence, by their distance on the screen and by
// how near their surface lies to this one's, which takes out the grain of the steps and the stairs of
// the half size without spreading a reflection across the edge of its surface. On a character or an
// object the texels are two apart, which blends the reflections of its facets.
// p[0]: k, c of the view's depth, unused.
@group(0) @binding(2) var raw: texture_2d<f32>;
@group(0) @binding(3) var filter_depth: texture_2d<f32>;
@group(0) @binding(4) var filter_reflect: texture_2d<f32>;

@fragment
fn reflect_filter(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let here = textureLoad(raw, q, 0);
    if (here.a < 0.0) {
        return here;
    }
    let size = vec2i(textureDimensions(raw)) - vec2i(1);
    let full = vec2i(textureDimensions(filter_depth)) - vec2i(1);
    let z = view_distance(textureLoad(filter_depth, min(q * 2, full), 0).r, u.p[0].x, u.p[0].y);
    let spacing = select(1, 2, textureLoad(filter_reflect, min(q * 2, full), 0).g > 0.75);
    var sum = vec4f(0.0);
    var weights = 0.0;
    for (var y = -2; y <= 2; y = y + 1) {
        for (var x = -2; x <= 2; x = x + 1) {
            let c = clamp(q + vec2i(x, y) * spacing, vec2i(0), size);
            let s = textureLoad(raw, c, 0);
            if (s.a < 0.0) {
                continue;
            }
            let d = view_distance(textureLoad(filter_depth, min(c * 2, full), 0).r, u.p[0].x, u.p[0].y);
            let w = exp(-abs(d - z) / (0.02 * z + 1e-4)) * exp(-f32(x * x + y * y) / 4.0);
            sum = sum + vec4f(s.rgb * s.a, s.a) * w;
            weights = weights + w;
        }
    }
    if (weights <= 1e-5) {
        return here;
    }
    let confidence = sum.a / weights;
    let color = select(here.rgb, sum.rgb / sum.a, sum.a > 1e-4);
    return vec4f(color, confidence);
}

// ---- program reflect_apply
// The reflections brought to the target's size and laid over the picture: each pixel of a mirroring
// surface takes the half-size reflections around it of the surfaces at its own depth, and screens
// them over the picture times its share, the strength and the confidence. Every other pixel keeps
// the picture's bytes.
// p[0]: k, c of the view's depth, the strength, unused.
// p[1]: the debug view (ZOHAR_REFLECT_VIEW: 1 the share, 2 the confidence, 3 the reflection alone,
//   4 the reflection before the confidence weighs it),
//   the dither (1 on), unused.
@group(0) @binding(2) var traced: texture_2d<f32>;
@group(0) @binding(3) var target_depth: texture_2d<f32>;
@group(0) @binding(4) var target_reflect: texture_2d<f32>;
@group(0) @binding(5) var before: texture_2d<f32>;

@fragment
fn reflect_apply(in: ImageOut) -> @location(0) vec4f {
    let p = vec2i(in.position.xy);
    let color = textureLoad(before, p, 0);
    let share = textureLoad(target_reflect, p, 0).r;
    let view = u.p[1].x;
    if (share <= 0.0) {
        if (view > 0.5) {
            return vec4f(color.rgb * 0.35, color.a);
        }
        return color;
    }
    let z = view_distance(textureLoad(target_depth, p, 0).r, u.p[0].x, u.p[0].y);
    if (z <= 0.0) {
        return color;
    }
    let size = vec2i(textureDimensions(traced)) - vec2i(1);
    let full = vec2i(textureDimensions(target_depth)) - vec2i(1);
    let h = (in.position.xy - 1.0) * 0.5;
    let base = vec2i(floor(h));
    let t = h - floor(h);
    var sum = vec4f(0.0);
    var weights = 0.0;
    for (var i = 0; i < 4; i = i + 1) {
        let o = vec2i(i & 1, i >> 1);
        let c = clamp(base + o, vec2i(0), size);
        let r = textureLoad(traced, c, 0);
        if (r.a < 0.0) {
            continue;
        }
        let d = view_distance(textureLoad(target_depth, min(c * 2, full), 0).r, u.p[0].x, u.p[0].y);
        let bilinear = select(1.0 - t.x, t.x, o.x == 1) * select(1.0 - t.y, t.y, o.y == 1);
        let w = (bilinear + 1e-3) * exp(-abs(d - z) / (0.02 * z));
        sum = sum + vec4f(r.rgb * r.a, r.a) * w;
        weights = weights + w;
    }
    var reflection = vec3f(0.0);
    var confidence = 0.0;
    if (weights > 1e-4) {
        confidence = sum.a / weights;
        reflection = select(vec3f(0.0), sum.rgb / sum.a, sum.a > 1e-4);
    }
    if (view > 0.5) {
        if (view < 1.5) {
            return vec4f(mix(color.rgb * 0.35, vec3f(1.0, 0.1, 0.1), clamp(share * 2.0, 0.25, 1.0)), color.a);
        }
        if (view < 2.5) {
            return vec4f(vec3f(confidence), color.a);
        }
        if (view > 3.5) {
            return vec4f(min(reflection, vec3f(1.0)), color.a);
        }
        return vec4f(reflection * confidence, color.a);
    }
    let amount = clamp(share * u.p[0].z * confidence, 0.0, 1.0);
    // Screened over the picture: the reflection lightens the surface by its share, never darkens it,
    // and a bright surface is lifted less, so that the painted light and the original's strip stay.
    var rgb = 1.0 - (1.0 - color.rgb) * (1.0 - clamp(reflection * amount, vec3f(0.0), vec3f(1.0)));
    if (u.p[1].y > 0.5) {
        rgb = rgb + vec3f((gradient_noise(in.position.xy) - 0.5) / 255.0);
    }
    return vec4f(clamp(rgb, vec3f(0.0), vec3f(1.0)), color.a);
}
