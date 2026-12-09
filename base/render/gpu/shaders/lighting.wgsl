// Per-pixel lighting (ZrGpuLighting of zr_gpu.h), placed after draw.wgsl. The color programs of the
// scene's vertex stage (vertex_program of zr_scene.cpp) for one pixel: the normal is the vertices'
// normals interpolated and brought to length 1, the position the world position interpolated, c
// the vertex colors interpolated in screen space as the lit colors are. Every term is computed in
// plain floats and in the order of the vertex program, and nothing is cut to a whole number: the
// lanes are clamped to 0 to 255 once, at the end, where the vertex stage clamps and cuts each
// vertex's color.

struct Lighting {
    direction: array<vec4f, 3>,
    color: array<vec4f, 3>,
    ambient: vec4f,
    point_position: array<vec4f, 3>,
    point_color: array<vec4f, 3>,
    material: vec4f,       // M, and in w the scale of the point lights' distances
    specular: vec4f,       // S
    specular_color: vec4f, // the specular color alone
    camera: vec4f,
    modes: vec4u,          // program, flags, point count, squarings
    shadow: vec4u,         // the receiver's owner (ZrGpuShadowItem.owner), the key light
    direction_more: array<vec4f, 3>, // LIGHT_SIX_SPLIT: the lights 3 to 5
    color_more: array<vec4f, 3>,
    ambient_lower: vec4f,
    split_axis: vec4f,
}

// The shadow map of the key light (ZrGpuShadowReceive of zr_gpu.h).
struct ShadowReceive {
    matrix: array<mat4x4f, 4>,
    texel: array<vec4f, 4>, // a texel's size in the world, the normal offset in texels, the depth bias, the filter's spacing in texels
    direction: vec4f,       // toward the light
    view: vec4f,            // a point's depth in the view is dot(view.xyz, p) + view.w
    fade: vec4f,            // the depths where the shadows start to fade out and where they end
    params: vec4f, // darkness, cascades, texels along a side, 1 when y grows upward and -1 when downward
    floors: array<vec4f, 64>, // the ground of each casting object (ZrGpuShadowReceive.floors)
}

@group(2) @binding(0) var<storage, read> lighting: array<Lighting>;
@group(2) @binding(1) var<uniform> shadow: ShadowReceive;
@group(2) @binding(2) var shadow_map: texture_depth_2d_array;
@group(2) @binding(3) var shadow_owner: texture_2d_array<u32>;
@group(2) @binding(4) var shadow_sampler: sampler;
// What lies around each tile of the map's layers (shadow_tiles.wgsl): the nearest depth, and the
// owner of the casters.
@group(2) @binding(5) var shadow_tiles: texture_2d_array<f32>;
@group(2) @binding(6) var shadow_tile_owners: texture_2d_array<u32>;
@group(2) @binding(7) var shadow_compare: sampler_comparison;

// The owner of casters of several objects, as shadow_tiles.wgsl makes it.
const SHADOW_MIXED: u32 = 0xFFFFFFFFu;
// The objects whose ground the parameters hold (ZR_GPU_SHADOW_FLOORS of zr_gpu.h).
const SHADOW_FLOORS: u32 = 256u;

const LIGHT_PROGRAM_LIGHT: u32 = 0u;
const LIGHT_PROGRAM_HIGHLIGHT: u32 = 1u;
const LIGHT_PROGRAM_TWO_STRIPS: u32 = 2u;
const LIGHT_PROGRAM_REFLECTION: u32 = 3u;
const LIGHT_PROGRAM_HIGHLIGHT_STRIP: u32 = 4u;
const LIGHT_PROGRAM_SHADE: u32 = 5u;
const LIGHT_POINTS: u32 = 1u;
const LIGHT_ADD_RIGID: u32 = 2u;
const LIGHT_ADD_SKINNED: u32 = 4u;
const LIGHT_FRONT: u32 = 8u;
const LIGHT_SHADOW: u32 = 16u;
const LIGHT_SHADOW_SHARE: u32 = 32u;
const LIGHT_SIX_SPLIT: u32 = 64u;
const LIGHT_FIELD: u32 = 128u;
// The weights of the filter's rows and columns of samples, at -1.5, -0.5, 0.5 and 1.5 spacings from
// the point: a Gaussian of a deviation of one spacing.
const SHADOW_WEIGHTS = array<f32, 4>(0.368, 1.0, 1.0, 0.368);
const SHADOW_WEIGHT_TOTAL: f32 = 7.485696; // (0.368 + 1.0 + 1.0 + 0.368)^2
// PCSS variable-penumbra constants: compact 8-tap Vogel disk (tap 0 at center so thin casters are
// never missed) clamped within the conservative shadow_tiles halo (1.5 * max_spacing + 2 <= tile).
const SHADOW_PCSS_MIN_PENUMBRA: f32 = 0.35;
const SHADOW_PCSS_MAX_PENUMBRA: f32 = 1.5;
const SHADOW_PCSS_LIGHT_SIZE: f32 = 0.05;
const SHADOW_VOGEL = array<vec2f, 8>(
    vec2f( 0.000000,  0.000000),
    vec2f(-0.319290,  0.292502),
    vec2f( 0.048870, -0.556878),
    vec2f( 0.402454,  0.524921),
    vec2f(-0.738534, -0.130650),
    vec2f( 0.699596, -0.445044),
    vec2f(-0.234538,  0.870343),
    vec2f(-0.446537, -0.859142),
);

// The pixel's normal: the interpolated normal of its vertices brought to length 1, or none.
fn lit_normal(in: VertexOutputs) -> vec3f {
    let square = dot(in.normal.xyz, in.normal.xyz);
    if (in.normal.w < 0.75 || !(square > 1e-12)) {
        return vec3f(0.0);
    }
    return in.normal.xyz * inverseSqrt(square);
}

// What the tiles say of the texels that the filter of shadow_cover reads around uv in a layer, for a
// point at depth of the object owner. x: none shadows the point, each holding no caster nearer to the
// light than depth, or one of that object. y: some may hold a caster of that object, so that the
// filter must read the texels' owners. z: every one shadows the point, each holding a caster nearer
// than depth of another object. Read from the tile of uv, which describes the texels of its tile and
// of the tiles around it, when those texels, with one more on each side, lie there. When they do
// not, x and z are false and y is true for an owner.
// Returns vec4<bool>(lit, read, whole, need_floor_keep).
fn shadow_tiles_read(uv: vec2f, size: f32, spacing: f32, layer: u32, depth: f32, owner: u32, height: f32) -> vec4<bool> {
    let tiles_w = max(textureDimensions(shadow_tiles).x, 1u);
    let shift = firstTrailingBit(u32(size)) - firstTrailingBit(tiles_w);
    let tile = 1u << shift;
    let centre = uv * size - vec2f(0.5);
    let last = vec2f(size - 1.0);
    let middle = vec2u(clamp(floor(centre), vec2f(0.0), last)) >> vec2u(shift);
    let reach_s = 1.5 * spacing;
    if (reach_s + 2.0 > f32(tile)) {
        let reach = vec2f(reach_s);
        let lo = vec2u(clamp(floor(centre - reach) - vec2f(1.0), vec2f(0.0), last)) >> vec2u(shift);
        let hi = vec2u(clamp(floor(centre + reach) + vec2f(2.0), vec2f(0.0), last)) >> vec2u(shift);
        if (any(lo + vec2u(1u) < middle) || any(hi > middle + vec2u(1u))) {
            return vec4<bool>(false, true, false, true);
        }
    }
    let depths = textureLoad(shadow_tiles, middle, layer, 0);
    if (depth <= depths.x) {
        return vec4<bool>(true, false, false, false);
    }
    let casters = textureLoad(shadow_tile_owners, middle, layer, 0).r;
    let own = owner != 0u && (casters == owner || casters == SHADOW_MIXED);
    var lit = owner != 0u && (casters == owner || casters == 0u);
    var whole = depth > depths.y && !own;
    var read = own;
    var need_floor = false;
    // Casters of several objects may stand on grounds the point lies below (shadow_floor_keep):
    // depths.zw hold the min and max caster ground heights in the 3x3 tile neighbourhood so
    // scenery pixels above every caster's floor fade still take the fast hardware-compare and
    // full-shadow early-out paths instead of reading shadow_owner per texel.
    if (casters == SHADOW_MIXED) {
        if (depths.w > -1e20) {
            let keep_worst = shadow_floor_keep_ground(depths.w, height);
            let keep_best = select(1.0, shadow_floor_keep_ground(depths.z, height),
                                   depths.z > -1e20 && depths.z < 1e20);
            if (keep_best <= 0.0) {
                lit = true;
            } else if (keep_worst < 1.0) {
                whole = false;
                read = true;
                need_floor = true;
            }
        }
    } else if (casters != 0u) {
        let keep = shadow_floor_keep(casters, height);
        if (keep <= 0.0) {
            lit = true;
        } else if (keep < 1.0) {
            whole = false;
            read = true;
            need_floor = true;
        }
    }
    return vec4<bool>(lit, read, whole, need_floor);
}

fn shadow_floor_keep_ground(ground: f32, height: f32) -> f32 {
    let below = (ground - height) * shadow.params.w;
    return 1.0 - smoothstep(shadow.fade.z, shadow.fade.z + shadow.fade.w, below);
}

// How much of the shadow of a caster of the object owner a receiver at height keeps: all of it down to
// fade.z below the object's ground (ZrGpuShadowReceive.floors of zr_gpu.h), none from fade.w lower
// still. The original's shadows lie on the ground their object stands on, never on a floor below it.
fn shadow_floor_keep(owner: u32, height: f32) -> f32 {
    if (owner == 0u || owner > SHADOW_FLOORS) {
        return 1.0;
    }
    let ground = shadow.floors[(owner - 1u) / 4u][(owner - 1u) % 4u];
    return shadow_floor_keep_ground(ground, height);
}

// The share of the shadow at the point p of a surface facing n, from 0 (lit) to 1: the
// first cascade that holds the point, read at 4 x 4 samples around it (texel.w texels apart, each a
// bilinear comparison of the 2 x 2 texels around it, weighted as a Gaussian), with the point moved
// along its normal by a part of a texel that grows as the surface turns away from the light and the
// depth moved toward the light by the cascade's bias. A texel whose caster is the receiver's own
// object (owner, 0 for none) counts as lit. The weighted share of the samples in a shadow, faded out
// toward the depth in the view where the shadows end. 0 outside every cascade.
fn shadow_cover(p: vec3f, n: vec3f, owner: u32) -> f32 {
    let depth_in_view = dot(shadow.view.xyz, p) + shadow.view.w;
    let away = clamp((shadow.fade.y - depth_in_view) / max(shadow.fade.y - shadow.fade.x, 1e-6), 0.0, 1.0);
    if (away <= 0.0) {
        return 0.0;
    }
    let ndotl = dot(n, shadow.direction.xyz);
    let lit_side = smoothstep(0.0, 0.15, ndotl);
    if (lit_side <= 0.0) {
        return 0.0;
    }
    let weight_scale = away * lit_side;
    let count = min(u32(shadow.params.y), 4u);
    let size = shadow.params.z;
    let facing = clamp(ndotl, 0.0, 1.0);
    let turned = sqrt(max(1.0 - facing * facing, 0.0));
    for (var k = 0u; k < count; k = k + 1u) {
        let texel = shadow.texel[k];
        let q = shadow.matrix[k] * vec4f(p + n * (texel.x * texel.y * (0.25 + turned)), 1.0);
        let uv = vec2f(q.x * 0.5 + 0.5, 0.5 - q.y * 0.5);
        let max_spacing = texel.w * SHADOW_PCSS_MAX_PENUMBRA;
        let margin = (1.5 * max_spacing + 2.0) / size;
        if (any(uv < vec2f(margin)) || any(uv > vec2f(1.0 - margin)) || q.z > 1.0) {
            continue;
        }
        let depth = q.z - texel.z;
        // No texel of the samples below shadows the point: it is lit. Where no texel can hold a caster
        // of the point's own object, the owners need not be read.
        let tiles = shadow_tiles_read(uv, size, max_spacing, k, depth, owner, p.y);
        if (tiles.x) {
            return 0.0;
        }
        // Every texel of the samples below shadows the point: it lies in the shadow.
        if (tiles.z) {
            return weight_scale;
        }
        let inv_size = 1.0 / size;
        // PCSS blocker search over a compact 8-tap Vogel disk (2x2 gather per tap = 32 texels)
        // within the conservative tile halo: sharp shadows right at contact, smoothly softer
        // penumbra further from the caster, and an early-out when no blocker lies in the disk.
        var eff_spacing = texel.w;
        if (texel.w > 1e-4) {
            let search_radius = 1.5 * max_spacing;
            let search_base = uv * size - vec2f(0.5);
            var blocker_sum = 0.0;
            var blocker_count = 0.0;
            for (var b = 0; b < 8; b = b + 1) {
                let at = search_base + SHADOW_VOGEL[b] * search_radius;
                let point = (floor(at) + vec2f(1.0)) * inv_size;
                let stored = textureGather(shadow_map, shadow_sampler, point, k);
                let cmp = vec4f(depth) > stored;
                if (!any(cmp)) {
                    continue;
                }
                if (!tiles.y) {
                    let mask = select(vec4f(0.0), vec4f(1.0), cmp);
                    blocker_sum = blocker_sum + dot(stored, mask);
                    blocker_count = blocker_count + dot(mask, vec4f(1.0));
                } else {
                    let words = textureGather(0, shadow_owner, shadow_sampler, point, k);
                    if (!tiles.w) {
                        let valid = cmp & (vec4<bool>(owner == 0u) | (words != vec4u(owner)));
                        let mask = select(vec4f(0.0), vec4f(1.0), valid);
                        blocker_sum = blocker_sum + dot(stored, mask);
                        blocker_count = blocker_count + dot(mask, vec4f(1.0));
                    } else {
                        for (var c = 0; c < 4; c = c + 1) {
                            if (cmp[c] && (owner == 0u || words[c] != owner) && shadow_floor_keep(words[c], p.y) > 0.0) {
                                blocker_sum = blocker_sum + stored[c];
                                blocker_count = blocker_count + 1.0;
                            }
                        }
                    }
                }
            }
            if (blocker_count <= 0.0) {
                return 0.0;
            }
            let avg_blocker = blocker_sum / blocker_count;
            // Physical blocker-to-receiver separation in resolution-normalized shadow texels:
            // texel.z = texel_world / cascade_depth, so (depth - avg_blocker) / texel.z cancels
            // cascade_depth and yields exact separation in shadow texels (invariant to near_side).
            let dz_texels = max(depth - avg_blocker, 0.0) / max(texel.z, 1e-6);
            let penumbra = clamp(dz_texels * (2048.0 / size) * SHADOW_PCSS_LIGHT_SIZE,
                                 SHADOW_PCSS_MIN_PENUMBRA, SHADOW_PCSS_MAX_PENUMBRA);
            eff_spacing = texel.w * penumbra;
        }
        var cover = 0.0;
        if (!tiles.y) {
            let step = eff_spacing * inv_size;
            for (var j = 0; j < 4; j = j + 1) {
                let wy = SHADOW_WEIGHTS[j];
                let oy = (f32(j) - 1.5) * step;
                for (var i = 0; i < 4; i = i + 1) {
                    let sample_uv = uv + vec2f((f32(i) - 1.5) * step, oy);
                    cover = cover + (SHADOW_WEIGHTS[i] * wy) *
                            textureSampleCompareLevel(shadow_map, shadow_compare, sample_uv, k, depth);
                }
            }
            return (cover / SHADOW_WEIGHT_TOTAL) * weight_scale;
        }
        let base_at = uv * size - vec2f(0.5);
        for (var j = 0; j < 4; j = j + 1) {
            let wy = SHADOW_WEIGHTS[j];
            let oy = (f32(j) - 1.5) * eff_spacing;
            for (var i = 0; i < 4; i = i + 1) {
                let at = base_at + vec2f((f32(i) - 1.5) * eff_spacing, oy);
                let corner = floor(at);
                // The 2 x 2 texels from corner on, gathered at the point they share: x (0, 1), y (1, 1),
                // z (1, 0) and w (0, 0).
                let point = (corner + vec2f(1.0)) * inv_size;
                let stored = textureGather(shadow_map, shadow_sampler, point, k);
                let cmp = vec4f(depth) > stored;
                if (!any(cmp)) {
                    continue;
                }
                let weight = SHADOW_WEIGHTS[i] * wy;
                let f = at - corner;
                let bilinear = vec4f((1.0 - f.x) * f.y, f.x * f.y, f.x * (1.0 - f.y), (1.0 - f.x) * (1.0 - f.y));
                let words = textureGather(0, shadow_owner, shadow_sampler, point, k);
                if (!tiles.w) {
                    let mask = select(vec4f(0.0), vec4f(1.0), cmp & (vec4<bool>(owner == 0u) | (words != vec4u(owner))));
                    cover = cover + weight * dot(bilinear, mask);
                } else {
                    for (var c = 0; c < 4; c = c + 1) {
                        if (cmp[c] && (owner == 0u || words[c] != owner)) {
                            cover = cover + weight * bilinear[c] * shadow_floor_keep(words[c], p.y);
                        }
                    }
                }
            }
        }
        return (cover / SHADOW_WEIGHT_TOTAL) * weight_scale;
    }
    return 0.0;
}

// The key light's share of the light of record i's surface facing n (ZR_GPU_LIGHT_SHADOW_SHARE of
// zr_gpu.h), per lane: its term times its color and M over the three lights' times M plus the ambient.
// In the six-light program (LIGHT_SIX_SPLIT) its term times its color over the six lights' and the
// split ambient, as lit_rgb sums them: the lights there are not multiplied by M.
fn key_share(i: u32, n: vec3f) -> vec3f {
    let w = vec3f(max(dot(n, lighting[i].direction[0].xyz), 0.0), max(dot(n, lighting[i].direction[1].xyz), 0.0),
                  max(dot(n, lighting[i].direction[2].xyz), 0.0));
    var m = lighting[i].material.rgb;
    let sum = (w.x * lighting[i].color[0].rgb + w.y * lighting[i].color[1].rgb) + w.z * lighting[i].color[2].rgb;
    var all = sum * m + lighting[i].ambient.rgb;
    if ((lighting[i].modes.y & LIGHT_SIX_SPLIT) != 0u) {
        let v = vec3f(max(dot(n, lighting[i].direction_more[0].xyz), 0.0),
                      max(dot(n, lighting[i].direction_more[1].xyz), 0.0),
                      max(dot(n, lighting[i].direction_more[2].xyz), 0.0));
        let h = (dot(n, lighting[i].split_axis.xyz) + 1.0) * 0.5;
        let upper = ((v.x * lighting[i].color_more[0].rgb + v.y * lighting[i].color_more[1].rgb) +
                     v.z * lighting[i].color_more[2].rgb) + h * lighting[i].ambient.rgb;
        m = vec3f(1.0);
        all = upper + sum + (1.0 - h) * lighting[i].ambient_lower.rgb;
    }
    // The field program (LIGHT_FIELD): the three lights and the ambient, without M.
    if ((lighting[i].modes.y & LIGHT_FIELD) != 0u) {
        m = vec3f(1.0);
        all = sum + lighting[i].ambient.rgb;
    }
    let key = w[min(lighting[i].shadow.y, 2u)] * lighting[i].color[min(lighting[i].shadow.y, 2u)].rgb * m;
    return select(vec3f(0.0), clamp(key / max(all, vec3f(1e-6)), vec3f(0.0), vec3f(1.0)), all > vec3f(0.0));
}

// The red, green and blue of the draw's program at one pixel, before the clamp, with optional
// specular occlusion multiplier (1.0 when unoccluded).
fn lit_rgb_occ(i: u32, n: vec3f, p: vec3f, c: vec3f, spec_occ: f32) -> vec3f {
    let program = lighting[i].modes.x;
    let flags = lighting[i].modes.y;
    // P.
    var points = vec3f(0.0);
    if ((flags & LIGHT_POINTS) != 0u) {
        var weight = vec3f(0.0);
        for (var k = 0u; k < min(lighting[i].modes.z, 3u); k = k + 1u) {
            let o = lighting[i].point_position[k].xyz - p;
            let square = dot(o, o);
            let d = max(dot(o, n), 0.0);
            if (square > 0.0) {
                weight[k] = d / square;
            }
        }
        points = ((weight.x * lighting[i].point_color[0].rgb + weight.y * lighting[i].point_color[1].rgb) +
                  weight.z * lighting[i].point_color[2].rgb) * lighting[i].material.w;
    }
    // D.
    let w = vec3f(max(dot(n, lighting[i].direction[0].xyz), 0.0), max(dot(n, lighting[i].direction[1].xyz), 0.0),
                  max(dot(n, lighting[i].direction[2].xyz), 0.0));
    let sum = (w.x * lighting[i].color[0].rgb + w.y * lighting[i].color[1].rgb) + w.z * lighting[i].color[2].rgb;
    var diffuse = sum * lighting[i].material.rgb + lighting[i].ambient.rgb;
    if ((flags & LIGHT_SIX_SPLIT) != 0u) {
        // The six lights and the split ambient: the lights 3 to 5 with the upper ambient times h, the
        // lights 0 to 2 with the lower ambient times 1 - h. A pixel without a normal has h = 1/2.
        let v = vec3f(max(dot(n, lighting[i].direction_more[0].xyz), 0.0),
                      max(dot(n, lighting[i].direction_more[1].xyz), 0.0),
                      max(dot(n, lighting[i].direction_more[2].xyz), 0.0));
        let h = (dot(n, lighting[i].split_axis.xyz) + 1.0) * 0.5;
        let upper = ((v.x * lighting[i].color_more[0].rgb + v.y * lighting[i].color_more[1].rgb) +
                     v.z * lighting[i].color_more[2].rgb) + h * lighting[i].ambient.rgb;
        let lower = sum + (1.0 - h) * lighting[i].ambient_lower.rgb;
        if (program == LIGHT_PROGRAM_LIGHT) {
            return (upper * c + points) + lower * c;
        }
        diffuse = upper + lower;
    }
    // The field program: D = W + A without M, no point lights (the record has none).
    if ((flags & LIGHT_FIELD) != 0u) {
        diffuse = sum + lighting[i].ambient.rgb;
    }
    if (program == LIGHT_PROGRAM_LIGHT) {
        return points + diffuse * c;
    }
    // m and H.
    let t = lighting[i].camera.xyz - p;
    let square = dot(t, t);
    var r = 0.0;
    if (square > 0.0) {
        r = inverseSqrt(square);
    }
    let along = dot(n, t);
    let a = n * along;
    let m = (a * r + a * r) - t * r;
    var power = vec3f(max(dot(m, lighting[i].direction[0].xyz), 0.0),
                      max(dot(m, lighting[i].direction[1].xyz), 0.0),
                      max(dot(m, lighting[i].direction[2].xyz), 0.0));
    let spec_steps = lighting[i].modes.w;
    for (var step = 0u; step < spec_steps; step = step + 1u) {
        power = power * power;
    }
    let shine = ((power.x * lighting[i].color[0].rgb + power.y * lighting[i].color[1].rgb) +
                 power.z * lighting[i].color[2].rgb) * spec_occ;
    let s = lighting[i].specular.rgb;
    let hdr = (draw.flags.w & 8u) != 0u;
    if ((flags & (LIGHT_SIX_SPLIT | LIGHT_FIELD)) != 0u && program == LIGHT_PROGRAM_HIGHLIGHT) {
        // The highlight routine of the six-light program: ((H (c S)) + P) + min(L c + U c, 255).
        let base_lit = select(min(diffuse * c, vec3f(255.0)), diffuse * c, hdr);
        return (shine * (c * s) + points) + base_lit;
    }
    let front = (flags & LIGHT_FRONT) != 0u;
    let add_rigid = (flags & LIGHT_ADD_RIGID) != 0u;
    if (program == LIGHT_PROGRAM_HIGHLIGHT_STRIP) {
        if (front) {
            return shine * lighting[i].specular_color.rgb * 128.0;
        }
        if (add_rigid) {
            return (shine * s) * c;
        }
        return shine * (c * s);
    }
    if (front) {
        if (program == LIGHT_PROGRAM_TWO_STRIPS) {
            return points + diffuse * c;
        }
        let spec_term = select(min(shine * s, vec3f(1.0)), shine * s, hdr);
        return (points + spec_term * 128.0) + diffuse * c;
    }
    if (add_rigid && program == LIGHT_PROGRAM_HIGHLIGHT) {
        let diff_term = select(min(diffuse, vec3f(1.0)), diffuse, hdr);
        return (points + shine * s * c) + diff_term * c;
    }
    if (add_rigid && program == LIGHT_PROGRAM_REFLECTION) {
        let lit = min(min(diffuse * c, vec3f(255.0)), vec3f(128.0));
        let spec_term = select(min(shine * s, vec3f(1.0)), shine * s, hdr);
        return (points + spec_term * 128.0) + lit;
    }
    if (program == LIGHT_PROGRAM_TWO_STRIPS) {
        return points + diffuse * c;
    }
    // The highlight and reflection programs of ENV, PLAIN and ADD_ENV.
    let lit = select(min(diffuse * c, vec3f(255.0)), diffuse * c, hdr);
    var shined = shine * s * c;
    if (program == LIGHT_PROGRAM_REFLECTION) {
        shined = shine * s * 128.0;
    }
    if ((flags & LIGHT_ADD_SKINNED) != 0u) {
        return (points + shined) + lit;
    }
    return lit + shined;
}

fn lit_rgb(i: u32, n: vec3f, p: vec3f, c: vec3f) -> vec3f {
    return lit_rgb_occ(i, n, p, c, 1.0);
}

// The vertex data of draw_color with the color of the pixel's light in place of the vertices', and
// that of the second layer's light where the second layer has a record of its own, attenuating
// specular terms by spec_occ when ambient occlusion is active.
fn lit_vertex_occ(in: VertexOutputs, n: vec3f, spec_occ: f32) -> VertexOut {
    var rgb = in.color.rgb * 255.0;
    let lit_first = lighting[draw.light.x].modes.x != LIGHT_PROGRAM_SHADE;
    let lit_second = SECOND_LAYER && draw.light.z != 0u;
    var color2 = in.color2;
    if (lit_first || lit_second) {
        let hdr = (draw.flags.w & 8u) != 0u;
        let c = in.base.rgb * 255.0;
        if (lit_first) {
            let v1 = lit_rgb_occ(draw.light.x, n, in.world, c, spec_occ);
            rgb = select(clamp(v1, vec3f(0.0), vec3f(255.0)), max(v1, vec3f(0.0)), hdr);
        }
        if (lit_second) {
            let v2 = lit_rgb_occ(draw.light.z - 1u, n, in.world, c, spec_occ);
            let rgb2 = select(clamp(v2, vec3f(0.0), vec3f(255.0)), max(v2, vec3f(0.0)), hdr);
            color2 = vec4f(rgb2 / 255.0, in.color2.a);
        }
    }
    let color = vec4f(rgb / 255.0, in.color.a);
    return VertexOut(in.position, in.uv, color, in.fog, in.uv2, color2, in.fog2, in.q);
}

fn lit_vertex_n(in: VertexOutputs, n: vec3f) -> VertexOut {
    return lit_vertex_occ(in, n, 1.0);
}

fn lit_vertex(in: VertexOutputs) -> VertexOut {
    return lit_vertex_n(in, lit_normal(in));
}

struct LitShades {
    shade: vec3f,
    shade2: vec3f,
}

// The shadow attenuation of a surviving lit pixel (LIGHT_SHADOW) looked up at the surface's own
// normal, or where the vertices have none at the plane of the triangle, which faces the camera:
// 1 - c d, with c the shadow's cover and d the darkness, or with the key light's share s at that
// normal 1 - c d s (LIGHT_SHADOW_SHARE).
fn lit_shades_n(in: VertexOutputs, plane: vec3f, lit_n: vec3f) -> LitShades {
    let idx = draw.light.x;
    let modes_y = lighting[idx].modes.y;
    // The second layer's record, when it has one: its light is shaded by the same shadow.
    var second_shadow = false;
    if (SECOND_LAYER && draw.light.z != 0u) {
        second_shadow = (lighting[draw.light.z - 1u].modes.y & LIGHT_SHADOW) != 0u;
    }
    if (((modes_y & LIGHT_SHADOW) == 0u && !second_shadow) || shadow.params.x <= 0.0 || shadow.params.y < 1.0) {
        return LitShades(vec3f(1.0), vec3f(1.0));
    }
    var n = lit_n;
    let square = dot(plane, plane);
    if (dot(n, n) == 0.0 && square > 0.0 && square < 3.0e38) {
        n = plane * inverseSqrt(square);
    }
    let owner = select(lighting[max(draw.light.z, 1u) - 1u].shadow.x, lighting[idx].shadow.x,
                       (modes_y & LIGHT_SHADOW) != 0u);
    let cover = shadow_cover(in.world, n, owner) * shadow.params.x;
    // Where no shadow covers the point, 1 - 0 s is 1 whatever the share (a number from 0 to 1): it is
    // not computed.
    var shade = vec3f(1.0);
    if ((modes_y & LIGHT_SHADOW) != 0u) {
        var share = vec3f(1.0);
        if ((modes_y & LIGHT_SHADOW_SHARE) != 0u && cover != 0.0) {
            share = key_share(idx, n);
        }
        shade = vec3f(1.0) - cover * share;
    }
    var shade2 = vec3f(1.0);
    if (second_shadow) {
        var share = vec3f(1.0);
        if ((lighting[draw.light.z - 1u].modes.y & LIGHT_SHADOW_SHARE) != 0u && cover != 0.0) {
            share = key_share(draw.light.z - 1u, n);
        }
        shade2 = vec3f(1.0) - cover * share;
    }
    return LitShades(shade, shade2);
}

fn lit_shades(in: VertexOutputs, plane: vec3f) -> LitShades {
    return lit_shades_n(in, plane, lit_normal(in));
}

// The finished color of a pixel with a lighting record, taking a pre-sampled first-layer texel and
// pre-computed triangle plane so fs_outputs never samples tex or differentiates world twice.
fn lit_color_pre(in: VertexOutputs, texel: vec4f, plane: vec3f) -> vec4f {
    if (DISCARDS && !SECOND_LAYER && ((draw.flags.w >> 4u) & 3u) == 0u) {
        discard_check_early(in.color.a, texel);
    }
    let n = lit_normal(in);
    let v = lit_vertex_n(in, n);
    let stage = prepare_layered_texel(v, texel);
    let shades = lit_shades_n(in, plane, n);
    return finish_shaded(v, stage, shades.shade, shades.shade2);
}

// The finished color of a pixel with a lighting record: derivatives and alpha-test discard run
// before shadow evaluation so discarded pixels skip shadow map sampling.
fn lit_color(in: VertexOutputs) -> vec4f {
    // The plane of the triangle, outside the branches and before discard, where derivatives are defined.
    let plane = cross(dpdy(in.world), dpdx(in.world));
    return lit_color_pre(in, texel_of(in.uv, in.position.w), plane);
}

// The color before light of a pixel lit here (the base color output): c times M. A record of the
// shade program colors nothing: its vertices' color before light is already c times M.
fn lit_base(in: VertexOutputs) -> vec3f {
    if (lighting[draw.light.x].modes.x == LIGHT_PROGRAM_SHADE) {
        return in.base.rgb * 255.0;
    }
    return in.base.rgb * 255.0 * lighting[draw.light.x].material.rgb;
}

@fragment
fn fs_lit(in: VertexOutputs) -> @location(0) vec4f {
    return lit_color(in);
}
