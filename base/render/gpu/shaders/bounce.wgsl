// The light that the scenery around them throws on the surfaces lit by the scene's lights (zr_bounce.cpp):
// the colour of the places near a character or an object, gathered in screen space, added to it as
// indirect light. Each program is a section of this file, from the line that names it (four dashes, the
// word program and its name, in a comment) to the next such line; the part of picture.wgsl before its
// first program (the image pass's vertices, its parameters and sampler, the distance of a stored depth)
// comes before it, then the part of this file before its first program. The places themselves are never changed: their light is painted.
//
// The levels of the light are textures of two halves side by side, the same layout in each: the left half
// holds the picture's colour of the painted pixels under a texel times their weight and their distance
// along the view times their weight; the right half the weight itself, the surface's direction across
// the view (x and y of its normal in the camera's space) times the weight, and the precomputed scenery
// tint gain in lane w. A texel of the first level is
// 4 x 4 pixels of the target, of the next 16 x 16 and of the last 64 x 64. Every value is a mean of
// weighted values, so the card's bilinear filter of a level is a mean too.

// The weight of a pixel as a source, from its class in the base color output's alpha: the share of its
// colour the fog left where its light is painted (0.3 to 0.5), else 0.
fn source_weight(kind: f32) -> f32 {
    if (kind < 0.25 || kind >= 0.75) {
        return 0.0;
    }
    return clamp((kind - 0.3) / 0.2, 0.0, 1.0);
}

// The weight of a pixel as a source for the light on the scenery: the places as source_weight, and with
// them the surfaces lit by the scene's lights (0.8 to 1), each by the share of fog it left. With all
// false, source_weight alone.
fn source_weight_of(kind: f32, all: bool) -> f32 {
    if (all && kind >= 0.75) {
        return clamp((kind - 0.8) / 0.2, 0.0, 1.0);
    }
    return source_weight(kind);
}

// Safe screen composite for RGBA16F targets (both Classic and HDR): matches hardware SCREEN
// (dst + src * (1 - dst)) identically on [0, 1] and clamps the attenuation factor to >= 0 so
// HDR highlights (dst > 1) never subtract or turn negative.
fn safe_screen(dst: vec3f, src: vec3f) -> vec3f {
    return dst + src * max(vec3f(1.0) - max(dst, vec3f(0.0)), vec3f(0.0));
}

// The light of a texture whose texels stand for b x b pixels, brought to a pixel at distance z: the
// texels around it at its own distance, bilinear. Lane w: the weights' sum (0: none).
fn quarter_light(t: texture_2d<f32>, position: vec2f, z: f32, b: f32) -> vec4f {
    let size = vec2i(textureDimensions(t)) - vec2i(1);
    let h = (position - 0.5 * b) / b;
    let corner = vec2i(floor(h));
    let f = h - floor(h);
    let inv_sigma = 1.44269504 / (0.03 * z);
    var sum = vec3f(0.0);
    var weights = 0.0;
    for (var i = 0; i < 4; i = i + 1) {
        let o = vec2i(i & 1, i >> 1);
        let s = textureLoad(t, clamp(corner + o, vec2i(0), size), 0);
        if (s.w <= 0.0) {
            continue;
        }
        let bilinear = select(1.0 - f.x, f.x, o.x == 1) * select(1.0 - f.y, f.y, o.y == 1);
        let w = (bilinear + 1e-3) * exp2(-abs(s.w - z) * inv_sigma);
        sum = sum + s.rgb * w;
        weights = weights + w;
    }
    return vec4f(sum / max(weights, 1e-6), weights);
}

// ---- program bounce_level
// The first level, both halves in one pass. The left half: of each 4 x 4 pixels, the mean of the picture's colour and of the
// distance of those whose light is painted (the base color output's class 0.3 to 0.5), each weighed by
// the share of its colour the fog left, so that a fogged place throws the fog's colour less.
// The right half: of the same 4 x 4 pixels the mean weight, and the direction of the surface across the
// view from the depth of the block's corners (none, 0, where a corner is not painted or lies at another
// depth), times the weight.
// p[0]: k, c of the view's depth, the target's size; p[1]: the view's centre and the size of a pixel at
//   distance 1 along x and y; p[2].x: the width of a half of the level; p[2].y: 1 when the surfaces lit
//   by the scene's lights are sources too (source_weight_of); p[2].z: the pixels between two pixels read
//   (0: 1), for a level whose texels stand for more than 4 x 4 pixels, read from one of each few.
@group(0) @binding(2) var light_picture: texture_2d<f32>;
@group(0) @binding(3) var light_base: texture_2d<f32>;
@group(0) @binding(4) var light_depth: texture_2d<f32>;

fn light_half(q: vec2i) -> vec4f {
    let size = vec2i(u.p[0].zw);
    let stride = select(1, i32(u.p[2].z), u.p[2].z > 0.5);
    var sum = vec4f(0.0);
    for (var i = 0; i < 16; i = i + 1) {
        let p = min(q * 4 * stride + vec2i(i & 3, i >> 2) * stride + vec2i(stride / 2), size - vec2i(1));
        let w = source_weight_of(textureLoad(light_base, p, 0).a, u.p[2].y > 0.5);
        if (w <= 0.0) {
            continue;
        }
        let z = view_distance(textureLoad(light_depth, p, 0).r, u.p[0].x, u.p[0].y);
        if (z <= 0.0) {
            continue;
        }
        sum = sum + vec4f(clamp(textureLoad(light_picture, p, 0).rgb, vec3f(0.0), vec3f(1.0)), z) * w;
    }
    return sum / 16.0;
}


// The point of the camera's space at a pixel of the target and a distance: x right, y up, the camera
// looking along -z.
fn shape_point(t: vec2f, z: f32) -> vec3f {
    return vec3f((t.x - u.p[1].x) * u.p[1].z * z, -(t.y - u.p[1].y) * u.p[1].w * z, -z);
}

fn shape_half(q: vec2i) -> vec4f {
    let size = vec2i(u.p[0].zw);
    let stride = select(1, i32(u.p[2].z), u.p[2].z > 0.5);
    let all = u.p[2].y > 0.5;
    var w = 0.0;
    var sum_rgb = vec3f(0.0);
    var known = true;
    for (var i = 0; i < 16; i = i + 1) {
        let p = min(q * 4 * stride + vec2i(i & 3, i >> 2) * stride + vec2i(stride / 2), size - vec2i(1));
        let sw = source_weight_of(textureLoad(light_base, p, 0).a, all);
        w = w + sw;
        if (sw > 0.0) {
            let z = view_distance(textureLoad(light_depth, p, 0).r, u.p[0].x, u.p[0].y);
            if (z > 0.0) {
                sum_rgb = sum_rgb + clamp(textureLoad(light_picture, p, 0).rgb, vec3f(0.0), vec3f(1.0)) * sw;
            }
        }
        if (stride == 1 && (i == 0 || i == 3 || i == 12 || i == 15) && sw <= 0.0) {
            known = false;
        }
    }
    w = w / 16.0;
    if (w <= 0.0) {
        return vec4f(0.0);
    }
    var corner: array<vec3f, 4>;
    if (known) {
        for (var i = 0; i < 4; i = i + 1) {
            let p = min(q * 4 * stride + vec2i(i & 1, i >> 1) * (4 * stride - 1), size - vec2i(1));
            if (stride != 1 && source_weight_of(textureLoad(light_base, p, 0).a, all) <= 0.0) {
                known = false;
                break;
            }
            let z = view_distance(textureLoad(light_depth, p, 0).r, u.p[0].x, u.p[0].y);
            if (z <= 0.0) {
                known = false;
                break;
            }
            corner[i] = shape_point(vec2f(p) + 0.5, z);
        }
    }
    var n = vec2f(0.0);
    if (known) {
        let near = min(min(corner[0].z, corner[1].z), min(corner[2].z, corner[3].z));
        let far = max(max(corner[0].z, corner[1].z), max(corner[2].z, corner[3].z));
        // A block across an edge of depth has no plane.
        if (far - near < 0.2 * abs(far)) {
            var m = cross(corner[3] - corner[0], corner[1] - corner[2]);
            let l = length(m);
            if (l > 1e-12) {
                m = m / l;
                if (dot(m, -corner[0]) < 0.0) {
                    m = -m;
                }
                n = m.xy;
            }
        }
    }
    let own = (sum_rgb / 16.0) / max(w, 1e-4);
    let bright = dot(own, vec3f(0.299, 0.587, 0.114));
    let top = max(max(own.r, own.g), own.b);
    let saturation = select(0.0, (top - min(min(own.r, own.g), own.b)) / top, top > 1e-4);
    let scenery_gain = 1.8 * bright * (1.0 - saturation);
    return vec4f(w, n * w, scenery_gain);
}

@fragment
fn bounce_level(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let half = i32(u.p[2].x);
    if (q.x < half) {
        return light_half(q);
    }
    return shape_half(q - vec2i(half, 0));
}

// ---- program bounce_reduce
// A smaller level: each texel the mean of 4 x 4 texels of the level before in the same half.
// p[0].x: the width of a half of this level, of a half of the level before, the height of the level
//   before.
@group(0) @binding(2) var reduce_level: texture_2d<f32>;

@fragment
fn bounce_reduce(in: ImageOut) -> @location(0) vec4f {
    let half_now = i32(u.p[0].x);
    let right = i32(in.position.x) >= half_now;
    let half_before = i32(u.p[0].y);
    let height_before = i32(u.p[0].z);
    let q = vec2i(in.position.xy) - vec2i(select(0, half_now, right), 0);
    let offset = select(0, half_before, right);
    let base = q * 4;
    // Four hardware bilinear taps at the centres of the four 2 x 2 sub-blocks average all 16 texels
    // identically when the 4 x 4 block lies inside its half; the border row/column falls back to the
    // exact clamped loop so clamping never bleeds across the left/right half seam.
    if (base.x + 3 < half_before && base.y + 3 < height_before) {
        let inv = 1.0 / vec2f(textureDimensions(reduce_level));
        let p0 = vec2f(f32(offset + base.x), f32(base.y));
        let a = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(1.0, 1.0)) * inv, 0.0);
        let b = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(3.0, 1.0)) * inv, 0.0);
        let c = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(1.0, 3.0)) * inv, 0.0);
        let d = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(3.0, 3.0)) * inv, 0.0);
        return (a + b + c + d) * 0.25;
    }
    var sum = vec4f(0.0);
    for (var i = 0; i < 16; i = i + 1) {
        let p = min(base + vec2i(i & 3, i >> 2), vec2i(half_before - 1, height_before - 1));
        sum = sum + textureLoad(reduce_level, p + vec2i(offset, 0), 0);
    }
    return sum / 16.0;
}

// ---- program bounce_gather
// The light that reaches the surfaces lit by the scene's lights, at a quarter of the target's size: for
// a pixel of such a surface near the middle of each 4 x 4, the painted places within a radius in the
// world around it, taken from the levels at 16 points of a disc on the screen (the radius at the
// surface's distance, held to the picture's height), each from the levels whose texels are as large as
// the gaps between the points. Each point stands for a patch of the place; its light counts by the solid
// angle the patch fills seen from the surface and by how squarely the surface faces it (the irradiance
// of a Lambert surface over pi), and fades out over the far half of the radius, so that a wall far
// behind the character, although near on the screen, throws nothing. The points off the screen give no
// light, and near its edges the points fade out, so that a place leaving the screen does not pop. Lane w:
// the distance of the surface (0: none).
// p[0]: the view's centre and the size of a pixel at distance 1 along x and y, in pixels of the target.
// p[1]: k, c of the view's depth, the target's size.
// p[2]: the region of the view in pixels of the target (x0, y0, x1, y1).
// p[3]: the radius in the world, the largest radius on the screen in pixels, the distance at which a
//   source has half its weight as a share of the radius, the width of the fade at the screen's edges.
// p[4] to p[6]: the rows of the matrix from the world to the camera.
// p[7].x: 1 for the light on the scenery: painted receivers, levels that hold every surface, and no
//   source in the receiver's own plane; p[7].y: the pixels of the target on each side of a pixel of the
//   passes' grid (1; more for a large picture): the sizes in pixels above and below are of that grid.
@group(0) @binding(2) var level1: texture_2d<f32>;
@group(0) @binding(3) var level2: texture_2d<f32>;
@group(0) @binding(4) var level3: texture_2d<f32>;
@group(0) @binding(5) var gather_depth: texture_2d<f32>;
@group(0) @binding(6) var gather_normal: texture_2d<f32>;
@group(0) @binding(7) var gather_base: texture_2d<f32>;

// The 16 points of a unit disc in a golden-angle spiral: vec2f(cos(k * 2.39996323), sin(k * 2.39996323)) * sqrt((k + 0.5) / 16.0).
const GATHER_SPIRAL = array<vec2f, 16>(
    vec2f(0.17677670, 0.00000000),
    vec2f(-0.22577219, 0.20682582),
    vec2f(0.03455805, -0.39377118),
    vec2f(0.28457122, 0.37117276),
    vec2f(-0.52222319, -0.09237393),
    vec2f(0.49469539, -0.31468471),
    vec2f(-0.16546593, 0.61552500),
    vec2f(-0.31556147, -0.60759440),
    vec2f(0.68464216, 0.25003022),
    vec2f(-0.71225609, 0.29400896),
    vec2f(0.34335450, -0.73372862),
    vec2f(0.25373024, 0.80893199),
    vec2f(-0.76474589, -0.44318588),
    vec2f(0.89713398, -0.19723239),
    vec2f(-0.54750691, 0.77877223),
    vec2f(-0.12648677, -0.97608970)
);

fn gather_point(t: vec2f, z: f32) -> vec3f {
    return vec3f((t.x - u.p[0].x) * u.p[0].z * z, -(t.y - u.p[0].y) * u.p[0].w * z, -z);
}

// The two halves of a level at a point of the target in pixels: the texel's size there is size pixels.
struct Source {
    light: vec4f,
    shape: vec4f,
}

fn level_at(t: texture_2d<f32>, at: vec2f, size: f32) -> Source {
    let dims = vec2f(textureDimensions(t));
    let half = floor(dims.x * 0.5);
    let c = clamp(at / size, vec2f(0.5), vec2f(half - 0.5, dims.y - 0.5));
    var s: Source;
    s.light = textureSampleLevel(t, linear_clamp, c / dims, 0.0);
    s.shape = textureSampleLevel(t, linear_clamp, (c + vec2f(half, 0.0)) / dims, 0.0);
    return s;
}

fn level_mix(at: vec2f, level: f32) -> Source {
    var a: Source;
    var b: Source;
    var f = 0.0;
    if (level < 1.0) {
        a = level_at(level1, at, 16.0 * u.p[7].y);
        b = level_at(level2, at, 64.0 * u.p[7].y);
        f = level;
    } else {
        a = level_at(level2, at, 64.0 * u.p[7].y);
        b = level_at(level3, at, 256.0 * u.p[7].y);
        f = level - 1.0;
    }
    var s: Source;
    s.light = mix(a.light, b.light, f);
    s.shape = mix(a.shape, b.shape, f);
    return s;
}

@fragment
fn bounce_gather(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let size = vec2i(u.p[1].zw);
    // The receiver: the first pixel lit by the scene's lights of the four in the middle of the 4 x 4, or
    // for the light on the scenery (u.p[7].x 1) the first painted one.
    let scenery = u.p[7].x > 0.5;
    var px = vec2i(-1);
    for (var i = 0; i < 4; i = i + 1) {
        let p = min((q * 4 + vec2i(1 + (i & 1), 1 + (i >> 1))) * i32(u.p[7].y), size - vec2i(1));
        let kind = textureLoad(gather_base, p, 0).a;
        if ((!scenery && kind >= 0.75) || (scenery && source_weight(kind) > 0.0)) {
            px = p;
            break;
        }
    }
    if (px.x < 0) {
        return vec4f(0.0);
    }
    let t = vec2f(px) + 0.5;
    if (t.x < u.p[2].x || t.y < u.p[2].y || t.x > u.p[2].z || t.y > u.p[2].w) {
        return vec4f(0.0);
    }
    let z = view_distance(textureLoad(gather_depth, px, 0).r, u.p[1].x, u.p[1].y);
    let world_normal = textureLoad(gather_normal, px, 0);
    if (z <= 0.0 || world_normal.w <= 0.0) {
        return vec4f(0.0);
    }
    let wn = world_normal.xyz * 2.0 - 1.0;
    let n = normalize(vec3f(dot(u.p[4].xyz, wn), dot(u.p[5].xyz, wn),
                            dot(u.p[6].xyz, wn)));
    let p = gather_point(t, z);
    // The radius in the world, at least half the surface's distance: what the camera sees from far is
    // large (a mech above a street), and its surroundings are as far. On the screen it is round in the
    // world and held to the largest.
    let reach = max(u.p[3].x, 0.5 * z);
    var r = vec2f(reach / (u.p[0].z * z), reach / (u.p[0].w * z));
    let longest = max(r.x, r.y);
    if (longest > u.p[3].y) {
        r = r * (u.p[3].y / longest);
    }
    let count = 16.0;
    // The level whose texels are as wide as the gaps between the points: 16, 64 or 256 pixels.
    let gap = max(r.x, r.y) * sqrt(PI / count) / u.p[7].y;
    let level = clamp(log2(max(gap, 16.0) / 16.0) * 0.5, 0.0, 2.0);
    let margin = u.p[3].w;
    let region = u.p[2];
    // The area in the world, square to the view, of the part of the disc each point stands for at
    // distance 1: the disc's area on the screen over the points, in pixels at distance 1.
    let share = PI * r.x * r.y / count * u.p[0].z * u.p[0].w;
    var light = vec3f(0.0);
    var total = 0.0;
    var plain = 0.0;
    for (var k = 0; k < 16; k = k + 1) {
        // The points of a disc in a golden-angle spiral, the same at every picture.
        let at = t + GATHER_SPIRAL[k] * r;
        let inside = min(min(at.x - region.x, region.z - at.x), min(at.y - region.y, region.w - at.y));
        if (inside <= 0.0) {
            continue;
        }
        let edge = smoothstep(0.0, margin, inside);
        let s = level_mix(at, level);
        let w = s.shape.x;
        if (w <= 1e-4) {
            continue;
        }
        let zs = s.light.w / w;
        let source = gather_point(at, zs);
        let delta = source - p;
        let distance = max(length(delta), 0.05 * reach);
        if (distance >= reach) {
            continue;
        }
        // The scenery takes nothing from its own plane: a floor gathers from the wall that rises from it
        // and from what stands on it, not from the floor around.
        if (scenery && dot(n, delta) < 0.25 * distance) {
            continue;
        }
        let d = delta / distance;
        // Wrapped: a surface square to the source takes half, one turned away a little.
        let facing = 0.15 + 0.85 * clamp(dot(n, d) * 0.5 + 0.5, 0.0, 1.0);
        // The source's own direction: x and y across the view, z toward the camera. Its patch's area
        // in the world is the area square to the view over the cosine toward the camera, and the solid
        // angle it fills seen from the surface that area times the cosine toward the surface over the
        // distance squared. A mean of directions that disagree is shorter: such a patch counts as
        // facing the surface as squarely as the camera.
        let sn = s.shape.yz / w;
        let known = min(length(sn), 1.0);
        let n_source = vec3f(sn, sqrt(max(1.0 - dot(sn, sn), 0.0)));
        let to_camera = normalize(-source);
        let slant = max(dot(n_source, -d), 0.0) / max(dot(n_source, to_camera), 0.15);
        let ratio = mix(1.0, slant, known);
        let solid = min(share * zs * zs * ratio / (distance * distance), 0.5 * PI);
        let fade = 1.0 - smoothstep(0.5 * reach, reach, distance);
        let weight = w * edge * facing * solid * fade;
        light = light + s.light.rgb / w * weight;
        total = total + weight;
        plain = plain + weight / facing;
    }
    // The mean colour of the places around the surface, weighed as above, times how much of its
    // surroundings they fill: a quarter of the half of the world it faces is enough for their whole
    // colour, so that a floor beside the feet or a wall beside the arm tints it fully.
    if (total <= 0.0) {
        return vec4f(0.0, 0.0, 0.0, z);
    }
    // Times how squarely the surface faces them on the whole, so that its side turned toward a red
    // floor is redder than its side turned away.
    let fill = 1.0 - exp(-plain / (0.25 * PI));
    return vec4f(light / total * fill * (total / plain), z);
}

// ---- program bounce_resolve
// The light gathered for this picture, filtered across its neighbours at a similar distance, and mixed
// into the history of the pictures before it, found where the camera of the picture before saw the same
// point of the world; where the history's distance does not agree (a cut, a surface that moved on its
// own, a point that was hidden) this picture's light is taken alone.
// p[0]: the share of this picture, 1 when the history is dropped; z: the pixels of the target a texel
//   stands for along each side (0: 4).
// p[1], p[2]: the centre and a pixel's size at distance 1 of the camera now and of the one before, in
//   pixels of the target.
// p[3] to p[5]: the rows of the matrix from the camera now to the world; p[6] to p[8]: the rows of the
//   matrix from the world to the camera before.
@group(0) @binding(2) var gathered: texture_2d<f32>;
@group(0) @binding(3) var bounce_history: texture_2d<f32>;

@fragment
fn bounce_resolve(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(in.position.xy);
    let here = textureLoad(gathered, q, 0);
    let z = here.w;
    if (z <= 0.0) {
        return vec4f(0.0);
    }
    let size = vec2i(textureDimensions(gathered)) - vec2i(1);
    var sum = vec3f(0.0);
    var weights = 0.0;
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = -1; x <= 1; x = x + 1) {
            let s = textureLoad(gathered, clamp(q + vec2i(x, y), vec2i(0), size), 0);
            if (s.w <= 0.0) {
                continue;
            }
            let w = exp(-abs(s.w - z) / (0.03 * z)) * select(0.5, 1.0, x == 0 && y == 0);
            sum = sum + s.rgb * w;
            weights = weights + w;
        }
    }
    let now = sum / max(weights, 1e-6);
    var result = now;
    if (u.p[0].x < 0.999) {
        let b = select(4.0, u.p[0].z, u.p[0].z > 0.5);
        let full = vec2f(q) * b + vec2f(0.5 * b);
        let c = vec4f((full.x - u.p[1].x) * u.p[1].z * z, -(full.y - u.p[1].y) * u.p[1].w * z, -z, 1.0);
        let w = vec4f(dot(u.p[3], c), dot(u.p[4], c), dot(u.p[5], c), 1.0);
        let c_b = vec3f(dot(u.p[6], w), dot(u.p[7], w), dot(u.p[8], w));
        let z_before = -c_b.z;
        let before = vec2f(c_b.x / (u.p[2].z * z_before) + u.p[2].x, -c_b.y / (u.p[2].w * z_before) + u.p[2].y) * (1.0 / b);
        let hsize = vec2f(textureDimensions(bounce_history));
        if (z_before > 0.0 && before.x >= 0.0 && before.y >= 0.0 && before.x < hsize.x && before.y < hsize.y) {
            let old = textureLoad(bounce_history, vec2i(before), 0);
            if (old.w > 0.0 && abs(old.w - z_before) < 0.05 * z_before) {
                result = mix(old.rgb, now, u.p[0].x);
            }
        }
    }
    return vec4f(result, z);
}

// ---- program bounce_apply
// The light brought to the target's size on the pixels lit by the scene's lights, each taking the
// quarter-size texels around it that lie at its own distance, times the surface's colour before light
// (the base color output) and the strength, as a tint (see below), and screened over the picture (the picture's own brightness held back from it), so that it lifts the
// shaded side more than the lit side and never goes past white. The places are left as they are.
// p[0]: k, c of the view's depth, the strength, the share of the light added as it is (the rest is
//   its colour beyond its grey).
// p[1].x: the dither (1 on); p[1].z: the strength on the scenery (0: none, see scenery_light);
// p[1].y: a debug view (ZOHAR_BOUNCE_VIEW): 1 the light alone on the lit
//   surfaces, 2 the places' colour of the first level and 3 its weight, over the whole picture, 4 the
//   surfaces it acts on in white.
@group(0) @binding(2) var resolved_light: texture_2d<f32>;
@group(0) @binding(3) var apply_depth: texture_2d<f32>;
@group(0) @binding(4) var apply_base: texture_2d<f32>;
@group(0) @binding(5) var apply_level: texture_2d<f32>;
@group(0) @binding(6) var resolved_scenery: texture_2d<f32>;

// The light on a painted pixel (video.bounce_light_scenery): a tint that moves its colour toward the
// colour its neighbours have beyond their grey, in proportion to its precomputed gain (brightness
// held back where its own colour is already saturated, stored in lane w of apply_level's right
// half), never darker. p[1].z: the strength on the scenery, p[1].w: the pixels a texel of its light
// stands for.
fn scenery_light(base: vec4f, z: f32, position: vec2f, gain: f32) -> vec4f {
    let kept = clamp((base.a - 0.3) / 0.2, 0.0, 1.0);
    if (kept <= 0.0) {
        discard;
    }
    let gathered = quarter_light(resolved_scenery, position, z, u.p[1].w);
    if (gathered.w <= 1e-5) {
        discard;
    }
    let light = min(gathered.rgb, vec3f(1.0));
    let grey = dot(light, vec3f(0.299, 0.587, 0.114));
    let chroma = max(light - vec3f(grey), vec3f(0.0));
    if (all(chroma <= vec3f(0.0))) {
        discard;
    }
    let rgb = chroma * (gain * u.p[1].z * kept);
    if (all(rgb <= vec3f(0.0))) {
        discard;
    }
    return vec4f(clamp(rgb, vec3f(0.0), vec3f(1.0)), 0.0);
}

@fragment
fn bounce_apply(in: ImageOut) -> @location(0) vec4f {
    let p = vec2i(in.position.xy);
    if (u.p[1].y > 1.5 && u.p[1].y < 3.5) {
        let q = vec2i(floor((vec2f(p) + 0.25) / u.p[1].w));
        let half = i32(textureDimensions(apply_level).x) / 2;
        let light = textureLoad(apply_level, q, 0);
        let shape = textureLoad(apply_level, q + vec2i(half, 0), 0);
        if (u.p[1].y > 2.5) {
            return vec4f(vec3f(shape.x), 0.0);
        }
        return vec4f(light.rgb / max(shape.x, 1e-4), 0.0);
    }
    let base = textureLoad(apply_base, p, 0);
    if (base.a < 0.75) {
        if (u.p[1].z > 0.0 && base.a > 0.3) {
            let q = vec2i(floor((vec2f(p) + 0.25) / u.p[1].w));
            let half = i32(textureDimensions(apply_level).x) / 2;
            let gain = textureLoad(apply_level, q + vec2i(half, 0), 0).w;
            if (gain > 0.0) {
                let zs = view_distance(textureLoad(apply_depth, p, 0).r, u.p[0].x, u.p[0].y);
                if (zs > 0.0) {
                    return scenery_light(base, zs, in.position.xy, gain);
                }
            }
        }
        discard;
    }
    if (u.p[1].y > 3.5) {
        return vec4f(1.0, 1.0, 1.0, 0.0);
    }
    let z = view_distance(textureLoad(apply_depth, p, 0).r, u.p[0].x, u.p[0].y);
    if (z <= 0.0) {
        discard;
    }
    let gathered = quarter_light(resolved_light, in.position.xy, z, u.p[1].w);
    if (gathered.w <= 1e-5) {
        discard;
    }
    let light = min(gathered.rgb, vec3f(1.0));
    if (u.p[1].y > 0.5) {
        return vec4f(light, 0.0);
    }
    // Light tinted by the surroundings rather than more light: a little of their colour as it is, and
    // more of what it has beyond its own grey, so that grey places lift the surface only a little and
    // a red floor or a green meadow shifts it toward red or green. Times the surface's colour before
    // light, so that its own texture shows through.
    let grey = dot(light, vec3f(0.299, 0.587, 0.114));
    let tint = u.p[0].w * light + 4.0 * max(light - vec3f(grey), vec3f(0.0));
    // The share of the surface's own colour the fog left (the class's range, 0.8 to 1).
    let kept = clamp((base.a - 0.8) / 0.2, 0.0, 1.0);
    var rgb = tint * base.rgb * (u.p[0].z * kept);
    if (u.p[1].x > 0.5) {
        rgb = rgb + vec3f((gradient_noise(in.position.xy) - 0.5) / 255.0);
    }
    return vec4f(clamp(rgb, vec3f(0.0), vec3f(1.0)), 0.0);
}

// ---- program bounce_apply_safe
// Read-modify-write version of bounce_apply for RGBA16F targets (both Classic and HDR): reads the
// current picture from apply_picture and composites bounce light with safe_screen so [0, 1] matches
// Classic SCREEN identically (no HDR ADD over-brightening) while dst > 1.0 never subtracts.
@group(0) @binding(2) var resolved_light: texture_2d<f32>;
@group(0) @binding(3) var apply_depth: texture_2d<f32>;
@group(0) @binding(4) var apply_base: texture_2d<f32>;
@group(0) @binding(5) var apply_level: texture_2d<f32>;
@group(0) @binding(6) var resolved_scenery: texture_2d<f32>;
@group(0) @binding(7) var apply_picture: texture_2d<f32>;

@fragment
fn bounce_apply_safe(in: ImageOut) -> @location(0) vec4f {
    let p = vec2i(in.position.xy);
    let own = textureLoad(apply_picture, p, 0);
    let lvl_dim = vec2i(textureDimensions(apply_level));
    let half = lvl_dim.x / 2;
    let max_q = vec2i(max(half - 1, 0), max(lvl_dim.y - 1, 0));
    if (u.p[1].y > 1.5 && u.p[1].y < 3.5) {
        let q = clamp(vec2i(floor((vec2f(p) + 0.25) / u.p[1].w)), vec2i(0), max_q);
        let light = textureLoad(apply_level, q, 0);
        let shape = textureLoad(apply_level, q + vec2i(half, 0), 0);
        let dbg = select(light.rgb / max(shape.x, 1e-4), vec3f(shape.x), u.p[1].y > 2.5);
        return vec4f(safe_screen(own.rgb, clamp(dbg, vec3f(0.0), vec3f(1.0))), own.a);
    }
    let base = textureLoad(apply_base, p, 0);
    if (base.a < 0.75) {
        if (u.p[1].z > 0.0 && base.a > 0.3) {
            let q = clamp(vec2i(floor((vec2f(p) + 0.25) / u.p[1].w)), vec2i(0), max_q);
            let gain = textureLoad(apply_level, q + vec2i(half, 0), 0).w;
            if (gain > 0.0) {
                let zs = view_distance(textureLoad(apply_depth, p, 0).r, u.p[0].x, u.p[0].y);
                let kept = clamp((base.a - 0.3) / 0.2, 0.0, 1.0);
                if (zs > 0.0 && kept > 0.0) {
                    let gathered = quarter_light(resolved_scenery, in.position.xy, zs, u.p[1].w);
                    if (gathered.w > 1e-5) {
                        let light = min(gathered.rgb, vec3f(1.0));
                        let grey = dot(light, vec3f(0.299, 0.587, 0.114));
                        let chroma = max(light - vec3f(grey), vec3f(0.0));
                        let rgb = clamp(chroma * (gain * u.p[1].z * kept), vec3f(0.0), vec3f(1.0));
                        if (any(rgb > vec3f(0.0))) {
                            return vec4f(safe_screen(own.rgb, rgb), own.a);
                        }
                    }
                }
            }
        }
        return own;
    }
    if (u.p[1].y > 3.5) {
        return vec4f(safe_screen(own.rgb, vec3f(1.0)), own.a);
    }
    let z = view_distance(textureLoad(apply_depth, p, 0).r, u.p[0].x, u.p[0].y);
    if (z <= 0.0) {
        return own;
    }
    let gathered = quarter_light(resolved_light, in.position.xy, z, u.p[1].w);
    if (gathered.w <= 1e-5) {
        return own;
    }
    let light = min(gathered.rgb, vec3f(1.0));
    if (u.p[1].y > 0.5) {
        return vec4f(safe_screen(own.rgb, light), own.a);
    }
    let grey = dot(light, vec3f(0.299, 0.587, 0.114));
    let tint = u.p[0].w * light + 4.0 * max(light - vec3f(grey), vec3f(0.0));
    let kept = clamp((base.a - 0.8) / 0.2, 0.0, 1.0);
    var rgb = tint * base.rgb * (u.p[0].z * kept);
    if (u.p[1].x > 0.5) {
        rgb = rgb + vec3f((gradient_noise(in.position.xy) - 0.5) / 255.0);
    }
    let contrib = clamp(rgb, vec3f(0.0), vec3f(1.0));
    return vec4f(safe_screen(own.rgb, contrib), own.a);
}

// ---- program cs_bounce_level
// Compute version of bounce_level: each 16 x 16 workgroup loads a 16 x 16 tile of target pixels
// once (coalesced across warps) into workgroup memory and reduces its 4 x 4 output cells into both
// halves of out_level.
@group(0) @binding(2) var light_picture: texture_2d<f32>;
@group(0) @binding(3) var light_base: texture_2d<f32>;
@group(0) @binding(4) var light_depth: texture_2d<f32>;
@group(0) @binding(5) var out_level: texture_storage_2d<rgba16float, write>;

// Stride 17 eliminates bank conflicts during the 16-lane leader reduction over sub-entries 0..15.
var<workgroup> sh_light: array<vec4f, 272>;
var<workgroup> sh_weight: array<f32, 272>;
var<workgroup> sh_depth: array<f32, 272>;

fn cs_shape_point(t: vec2f, z: f32) -> vec3f {
    return vec3f((t.x - u.p[1].x) * u.p[1].z * z, -(t.y - u.p[1].y) * u.p[1].w * z, -z);
}

@compute @workgroup_size(16, 16, 1)
fn cs_bounce_level(
    @builtin(workgroup_id) wg_id: vec3u,
    @builtin(local_invocation_id) lid: vec3u,
    @builtin(local_invocation_index) lidx: u32,
) {
    let size = vec2i(u.p[0].zw);
    let stride = select(1, i32(u.p[2].z), u.p[2].z > 0.5);
    let all = u.p[2].y > 0.5;
    let half = i32(u.p[2].x);
    let height = i32(textureDimensions(out_level).y);

    let cell_x = lid.x >> 2u;
    let cell_y = lid.y >> 2u;
    let cell_id = cell_y * 4u + cell_x;
    let sub_id = (lid.y & 3u) * 4u + (lid.x & 3u);
    let slot = sub_id * 17u + cell_id;

    let q_own = vec2i(wg_id.xy) * 4 + vec2i(i32(cell_x), i32(cell_y));
    var contrib = vec4f(0.0);
    var sw = 0.0;
    var z = 0.0;
    if (q_own.x < half && q_own.y < height) {
        let p = min((vec2i(wg_id.xy) * 16 + vec2i(lid.xy)) * stride + vec2i(stride / 2), size - vec2i(1));
        sw = source_weight_of(textureLoad(light_base, p, 0).a, all);
        if (sw > 0.0) {
            z = view_distance(textureLoad(light_depth, p, 0).r, u.p[0].x, u.p[0].y);
            if (z > 0.0) {
                let pic = clamp(textureLoad(light_picture, p, 0).rgb, vec3f(0.0), vec3f(1.0));
                contrib = vec4f(pic, z) * sw;
            }
        }
    }
    sh_light[slot] = contrib;
    sh_weight[slot] = sw;
    sh_depth[slot] = z;
    workgroupBarrier();

    if (lidx >= 16u) {
        return;
    }
    let lx = lidx & 3u;
    let ly = lidx >> 2u;
    let q = vec2i(wg_id.xy) * 4 + vec2i(i32(lx), i32(ly));
    if (q.x >= half || q.y >= height) {
        return;
    }
    var sum_light = vec4f(0.0);
    var w = 0.0;
    for (var i = 0u; i < 16u; i = i + 1u) {
        let idx = i * 17u + lidx;
        sum_light = sum_light + sh_light[idx];
        w = w + sh_weight[idx];
    }
    textureStore(out_level, q, sum_light / 16.0);

    w = w / 16.0;
    var shape_out = vec4f(0.0);
    if (w > 0.0) {
        var known = true;
        var corner: array<vec3f, 4>;
        for (var i = 0; i < 4; i = i + 1) {
            let cx_bit = i & 1;
            let cy_bit = i >> 1;
            let c_sub = u32(cy_bit * 12 + cx_bit * 3);
            let c_idx = c_sub * 17u + lidx;
            let cz = sh_depth[c_idx];
            if (sh_weight[c_idx] <= 0.0 || cz <= 0.0) {
                known = false;
                break;
            }
            let p = min((q * 4 + vec2i(cx_bit * 3, cy_bit * 3)) * stride + vec2i(stride / 2), size - vec2i(1));
            corner[i] = cs_shape_point(vec2f(p) + 0.5, cz);
        }
        var n = vec2f(0.0);
        if (known) {
            let near = min(min(corner[0].z, corner[1].z), min(corner[2].z, corner[3].z));
            let far = max(max(corner[0].z, corner[1].z), max(corner[2].z, corner[3].z));
            // A block across an edge of depth has no plane.
            if (far - near < 0.2 * abs(far)) {
                var m = cross(corner[3] - corner[0], corner[1] - corner[2]);
                let l = length(m);
                if (l > 1e-12) {
                    m = m / l;
                    if (dot(m, -corner[0]) < 0.0) {
                        m = -m;
                    }
                    n = m.xy;
                }
            }
        }
        let own = (sum_light.rgb / 16.0) / max(w, 1e-4);
        let bright = dot(own, vec3f(0.299, 0.587, 0.114));
        let top = max(max(own.r, own.g), own.b);
        let saturation = select(0.0, (top - min(min(own.r, own.g), own.b)) / top, top > 1e-4);
        let scenery_gain = 1.8 * bright * (1.0 - saturation);
        shape_out = vec4f(w, n * w, scenery_gain);
    }
    textureStore(out_level, q + vec2i(half, 0), shape_out);
}

// ---- program cs_bounce_reduce
// Compute version of bounce_reduce: each texel is the mean of 4 x 4 texels of the level before in
// the same half.
// p[0].x: the width of a half of this level, of a half of the level before, the height of the level
//   before.
@group(0) @binding(2) var reduce_level: texture_2d<f32>;
@group(0) @binding(3) var out_reduce: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_bounce_reduce(@builtin(global_invocation_id) gid: vec3u) {
    let out_dims = vec2i(textureDimensions(out_reduce));
    let pos = vec2i(gid.xy);
    if (pos.x >= out_dims.x || pos.y >= out_dims.y) {
        return;
    }
    let half_now = i32(u.p[0].x);
    let right = pos.x >= half_now;
    let half_before = i32(u.p[0].y);
    let height_before = i32(u.p[0].z);
    let q = pos - vec2i(select(0, half_now, right), 0);
    let offset = select(0, half_before, right);
    let base = q * 4;
    if (base.x + 3 < half_before && base.y + 3 < height_before) {
        let inv = 1.0 / vec2f(textureDimensions(reduce_level));
        let p0 = vec2f(f32(offset + base.x), f32(base.y));
        let a = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(1.0, 1.0)) * inv, 0.0);
        let b = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(3.0, 1.0)) * inv, 0.0);
        let c = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(1.0, 3.0)) * inv, 0.0);
        let d = textureSampleLevel(reduce_level, linear_clamp, (p0 + vec2f(3.0, 3.0)) * inv, 0.0);
        textureStore(out_reduce, pos, (a + b + c + d) * 0.25);
        return;
    }
    var sum = vec4f(0.0);
    for (var i = 0; i < 16; i = i + 1) {
        let p = min(base + vec2i(i & 3, i >> 2), vec2i(half_before - 1, height_before - 1));
        sum = sum + textureLoad(reduce_level, p + vec2i(offset, 0), 0);
    }
    textureStore(out_reduce, pos, sum / 16.0);
}

// ---- program cs_bounce_gather
// Compute version of bounce_gather: hoists level dimensions, skips zero-weight pyramid levels,
// cancels redundant w / facing / total divisions, and batches into the same compute pass as the
// pyramid build and resolve.
@group(0) @binding(2) var level1: texture_2d<f32>;
@group(0) @binding(3) var level2: texture_2d<f32>;
@group(0) @binding(4) var level3: texture_2d<f32>;
@group(0) @binding(5) var gather_depth: texture_2d<f32>;
@group(0) @binding(6) var gather_normal: texture_2d<f32>;
@group(0) @binding(7) var gather_base: texture_2d<f32>;
@group(0) @binding(8) var out_gathered: texture_storage_2d<rgba16float, write>;

const CS_GATHER_SPIRAL = array<vec2f, 16>(
    vec2f(0.17677670, 0.00000000),
    vec2f(-0.22577219, 0.20682582),
    vec2f(0.03455805, -0.39377118),
    vec2f(0.28457122, 0.37117276),
    vec2f(-0.52222319, -0.09237393),
    vec2f(0.49469539, -0.31468471),
    vec2f(-0.16546593, 0.61552500),
    vec2f(-0.31556147, -0.60759440),
    vec2f(0.68464216, 0.25003022),
    vec2f(-0.71225609, 0.29400896),
    vec2f(0.34335450, -0.73372862),
    vec2f(0.25373024, 0.80893199),
    vec2f(-0.76474589, -0.44318588),
    vec2f(0.89713398, -0.19723239),
    vec2f(-0.54750691, 0.77877223),
    vec2f(-0.12648677, -0.97608970)
);

struct CsSource {
    light: vec4f,
    shape: vec4f,
}

struct CsLevelInfo {
    inv_dims: vec2f,
    half: f32,
    inv_size: f32,
    hi: vec2f,
}

fn cs_level_info(t: texture_2d<f32>, size: f32) -> CsLevelInfo {
    let dims = vec2f(textureDimensions(t));
    let half = floor(dims.x * 0.5);
    return CsLevelInfo(1.0 / dims, half, 1.0 / size, vec2f(half - 0.5, dims.y - 0.5));
}

fn cs_level_at(t: texture_2d<f32>, info: CsLevelInfo, at: vec2f) -> CsSource {
    let c = clamp(at * info.inv_size, vec2f(0.5), info.hi);
    var s: CsSource;
    s.light = textureSampleLevel(t, linear_clamp, c * info.inv_dims, 0.0);
    s.shape = textureSampleLevel(t, linear_clamp, (c + vec2f(info.half, 0.0)) * info.inv_dims, 0.0);
    return s;
}

fn cs_gather_point(t: vec2f, z: f32) -> vec3f {
    return vec3f((t.x - u.p[0].x) * u.p[0].z * z, -(t.y - u.p[0].y) * u.p[0].w * z, -z);
}

@compute @workgroup_size(8, 8, 1)
fn cs_bounce_gather(@builtin(global_invocation_id) gid: vec3u) {
    let out_dims = vec2i(textureDimensions(out_gathered));
    let q = vec2i(gid.xy);
    if (q.x >= out_dims.x || q.y >= out_dims.y) {
        return;
    }
    let size = vec2i(u.p[1].zw);
    let scenery = u.p[7].x > 0.5;
    let cell_i = i32(u.p[7].y);
    var px = vec2i(-1);
    for (var i = 0; i < 4; i = i + 1) {
        let p = min((q * 4 + vec2i(1 + (i & 1), 1 + (i >> 1))) * cell_i, size - vec2i(1));
        let kind = textureLoad(gather_base, p, 0).a;
        if ((!scenery && kind >= 0.75) || (scenery && source_weight(kind) > 0.0)) {
            px = p;
            break;
        }
    }
    if (px.x < 0) {
        textureStore(out_gathered, q, vec4f(0.0));
        return;
    }
    let t = vec2f(px) + 0.5;
    let region = u.p[2];
    if (t.x < region.x || t.y < region.y || t.x > region.z || t.y > region.w) {
        textureStore(out_gathered, q, vec4f(0.0));
        return;
    }
    let z = view_distance(textureLoad(gather_depth, px, 0).r, u.p[1].x, u.p[1].y);
    let world_normal = textureLoad(gather_normal, px, 0);
    if (z <= 0.0 || world_normal.w <= 0.0) {
        textureStore(out_gathered, q, vec4f(0.0));
        return;
    }
    let wn = world_normal.xyz * 2.0 - 1.0;
    let n = normalize(vec3f(dot(u.p[4].xyz, wn), dot(u.p[5].xyz, wn), dot(u.p[6].xyz, wn)));
    let p = cs_gather_point(t, z);
    let reach = max(u.p[3].x, 0.5 * z);
    var r = vec2f(reach / (u.p[0].z * z), reach / (u.p[0].w * z));
    let longest = max(r.x, r.y);
    if (longest > u.p[3].y) {
        r = r * (u.p[3].y / longest);
    }
    let gap = max(r.x, r.y) * (sqrt(PI / 16.0) / u.p[7].y);
    let level = clamp(log2(max(gap, 16.0) * (1.0 / 16.0)) * 0.5, 0.0, 2.0);
    let info1 = cs_level_info(level1, 16.0 * u.p[7].y);
    let info2 = cs_level_info(level2, 64.0 * u.p[7].y);
    let info3 = cs_level_info(level3, 256.0 * u.p[7].y);
    let margin = u.p[3].w;
    let share = (PI / 16.0) * r.x * r.y * u.p[0].z * u.p[0].w;
    let min_dist = 0.05 * reach;
    let half_reach = 0.5 * reach;
    var light = vec3f(0.0);
    var plain = 0.0;
    for (var k = 0; k < 16; k = k + 1) {
        let at = t + CS_GATHER_SPIRAL[k] * r;
        let inside = min(min(at.x - region.x, region.z - at.x), min(at.y - region.y, region.w - at.y));
        if (inside <= 0.0) {
            continue;
        }
        let edge = smoothstep(0.0, margin, inside);
        var s: CsSource;
        if (level <= 0.0) {
            s = cs_level_at(level1, info1, at);
        } else if (level >= 2.0) {
            s = cs_level_at(level3, info3, at);
        } else if (level < 1.0) {
            let a = cs_level_at(level1, info1, at);
            let b = cs_level_at(level2, info2, at);
            s.light = mix(a.light, b.light, level);
            s.shape = mix(a.shape, b.shape, level);
        } else {
            let a = cs_level_at(level2, info2, at);
            let b = cs_level_at(level3, info3, at);
            let f = level - 1.0;
            s.light = mix(a.light, b.light, f);
            s.shape = mix(a.shape, b.shape, f);
        }
        let w = s.shape.x;
        if (w <= 1e-4) {
            continue;
        }
        let inv_w = 1.0 / w;
        let zs = s.light.w * inv_w;
        let source = cs_gather_point(at, zs);
        let delta = source - p;
        let distance = max(length(delta), min_dist);
        if (distance >= reach) {
            continue;
        }
        let n_dot_delta = dot(n, delta);
        if (scenery && n_dot_delta < 0.25 * distance) {
            continue;
        }
        let inv_dist = 1.0 / distance;
        let d = delta * inv_dist;
        let facing = 0.15 + 0.85 * clamp(n_dot_delta * inv_dist * 0.5 + 0.5, 0.0, 1.0);
        let sn = s.shape.yz * inv_w;
        let sn2 = dot(sn, sn);
        let known = min(sqrt(sn2), 1.0);
        let n_source = vec3f(sn, sqrt(max(1.0 - sn2, 0.0)));
        let to_camera = normalize(-source);
        let slant = max(dot(n_source, -d), 0.0) / max(dot(n_source, to_camera), 0.15);
        let ratio = mix(1.0, slant, known);
        let solid = min(share * (zs * zs) * ratio * (inv_dist * inv_dist), 0.5 * PI);
        let fade = 1.0 - smoothstep(half_reach, reach, distance);
        let base_w = edge * solid * fade;
        light = light + s.light.rgb * (base_w * facing);
        plain = plain + w * base_w;
    }
    if (plain <= 0.0) {
        textureStore(out_gathered, q, vec4f(0.0, 0.0, 0.0, z));
        return;
    }
    let fill = 1.0 - exp2(-plain * (1.44269504 / (0.25 * PI)));
    textureStore(out_gathered, q, vec4f(light * (fill / plain), z));
}

// ---- program cs_bounce_resolve
// Compute version of bounce_resolve with an 18 x 18 workgroup tile preload of gathered so the
// 3 x 3 depth-aware filter hits shared memory instead of 9 global textureLoads per texel.
@group(0) @binding(2) var gathered: texture_2d<f32>;
@group(0) @binding(3) var bounce_history: texture_2d<f32>;
@group(0) @binding(4) var out_resolved: texture_storage_2d<rgba16float, write>;

var<workgroup> sh_gath: array<vec4f, 324>;

@compute @workgroup_size(16, 16, 1)
fn cs_bounce_resolve(
    @builtin(workgroup_id) wid: vec3u,
    @builtin(local_invocation_id) lid: vec3u,
    @builtin(local_invocation_index) lidx: u32,
) {
    let dims = vec2i(textureDimensions(gathered));
    let last = dims - vec2i(1);
    let tile_origin = vec2i(wid.xy * 16u) - vec2i(1);
    for (var i = lidx; i < 324u; i = i + 256u) {
        let sx = i32(i % 18u);
        let sy = i32(i / 18u);
        sh_gath[i] = textureLoad(gathered, clamp(tile_origin + vec2i(sx, sy), vec2i(0), last), 0);
    }
    workgroupBarrier();
    let q = vec2i(wid.xy * 16u + lid.xy);
    if (q.x >= dims.x || q.y >= dims.y) {
        return;
    }
    let here = sh_gath[(lid.y + 1u) * 18u + (lid.x + 1u)];
    let z = here.w;
    if (z <= 0.0) {
        textureStore(out_resolved, q, vec4f(0.0));
        return;
    }
    let inv_sigma = 1.44269504 / (0.03 * z);
    var sum = here.rgb;
    var weights = 1.0;
    for (var dy = 0u; dy < 3u; dy = dy + 1u) {
        let row = (lid.y + dy) * 18u + lid.x;
        for (var dx = 0u; dx < 3u; dx = dx + 1u) {
            if (dx == 1u && dy == 1u) {
                continue;
            }
            let s = sh_gath[row + dx];
            if (s.w <= 0.0) {
                continue;
            }
            let w = exp2(-abs(s.w - z) * inv_sigma) * 0.5;
            sum = sum + s.rgb * w;
            weights = weights + w;
        }
    }
    let now = sum / max(weights, 1e-6);
    var result = now;
    if (u.p[0].x < 0.999) {
        let b = select(4.0, u.p[0].z, u.p[0].z > 0.5);
        let full = vec2f(q) * b + vec2f(0.5 * b);
        let c = vec4f((full.x - u.p[1].x) * u.p[1].z * z, -(full.y - u.p[1].y) * u.p[1].w * z, -z, 1.0);
        let w = vec4f(dot(u.p[3], c), dot(u.p[4], c), dot(u.p[5], c), 1.0);
        let c_b = vec3f(dot(u.p[6], w), dot(u.p[7], w), dot(u.p[8], w));
        let z_before = -c_b.z;
        let before = vec2f(c_b.x / (u.p[2].z * z_before) + u.p[2].x, -c_b.y / (u.p[2].w * z_before) + u.p[2].y) * (1.0 / b);
        let hsize = vec2f(textureDimensions(bounce_history));
        if (z_before > 0.0 && before.x >= 0.0 && before.y >= 0.0 && before.x < hsize.x && before.y < hsize.y) {
            let old = textureLoad(bounce_history, vec2i(before), 0);
            if (old.w > 0.0 && abs(old.w - z_before) < 0.05 * z_before) {
                result = mix(old.rgb, now, u.p[0].x);
            }
        }
    }
    textureStore(out_resolved, q, vec4f(result, z));
}