// The vertex stage of the scene renderer on the graphics card: the vertex pass.
//
// One invocation per vertex of every run that the frame gives to the card, the runs one after
// another. The strips of map blocks are short (a few vertices), so a workgroup spans several
// runs: the group table names the run that holds the group's first vertex, and each invocation
// walks from there to its own run. The runs of one item share their program, so the branches
// on it are mostly the same within a group.
//
// The pass follows base/render/services/zr_scene.cpp step by step: stage_shape_blend (colors,
// or positions with s and normals with t), stage_skin with the mirror, stage_normalize,
// stage_positions (the clip product and test, the divide, the screen position in sixteenths,
// the depth, s, t, q, the fog byte), and vertex_program for the programs of the families PLAIN,
// ENV and ADD_ENV: vertex color, light, highlight, two strips and reflection, with the point
// lights of ADD_ENV. Each x_ call is one operation of the C++ code, in its order. The x_
// functions come from one of two sets placed before this text: vstage_integer.wgsl (the
// processor's operations in integer arithmetic, bit for bit) or vstage_native.wgsl (the card's
// own floats). Every value is held as its 32-bit pattern, three of them in a vec3<u32>.
//
// Output per vertex: the device vertex of zr_frame.cpp's convert (x / 16, y / 16, z, q, u, v,
// the color bytes, fog / 255), all zero for a vertex outside the clip volume as the processor's
// stage leaves it, the vertex of its second strip where the run has one, the position after the
// shape blend and the joints for the face test of the triangle pass, and a flag word for the
// triangle pass: bit 0 outside the clip volume, bit 2 the vertex ends a triangle, the run's
// index from bit 3 on.

@group(0) @binding(0) var<storage, read> P: array<u32>;
@group(0) @binding(1) var<storage, read> A: array<u32>;
@group(0) @binding(2) var<storage, read_write> V: array<u32>;
@group(0) @binding(3) var<storage, read_write> F: array<u32>;
@group(0) @binding(4) var<storage, read_write> W: array<u32>;

// The header of P: where each table starts, in words, and the counts.
const H_VIEWS: u32 = 0u;
const H_ITEMS: u32 = 1u;
const H_RUNS: u32 = 2u;
const H_GROUPS: u32 = 3u;
const H_VERTICES: u32 = 5u;
const H_FOG: u32 = 6u;
const H_RUN_COUNT: u32 = 7u;
const H_ITEM_EXTRAS: u32 = 8u;
const H_RUN_EXTRAS: u32 = 9u;
const H_BONES: u32 = 10u;

// A view: screen scale x, y, z, screen offset x, y, z, the draw origin in sixteenths.
const VIEW_WORDS: u32 = 8u;
// An item.
const ITEM_WORDS: u32 = 64u;
const I_CLIP: u32 = 0u;
const I_VIEW: u32 = 16u;
const I_FLAGS: u32 = 17u;
const I_SCROLL: u32 = 18u;
const I_FOG: u32 = 20u;
const I_MULTIPLY: u32 = 24u;
const I_DIRECTION: u32 = 28u;
const I_COLOR: u32 = 40u;
const I_AMBIENT: u32 = 52u;
const I_CAMERA: u32 = 56u;
const I_EXTRA: u32 = 60u;
const I_FOG_BYTE: u32 = 61u;
// The bits of an item's flags (zr_vstage.h).
const FLAG_LIT: u32 = 1u;
const FLAG_NO_FOG: u32 = 2u;
const FLAG_FOG_CONSTANT: u32 = 16u;
const FLAG_POINT_LIGHTS: u32 = 32u;
const FLAG_ADD_SKINNED: u32 = 64u;
const FLAG_NORMALIZE: u32 = 128u;
const FLAG_SKINNED: u32 = 1024u;
const FLAG_MIRROR: u32 = 2048u;
const FLAG_LANES3: u32 = 16384u;
// The color programs.
const PROGRAM_LIGHT: u32 = 0u;
const PROGRAM_TWO_STRIPS: u32 = 2u;
const PROGRAM_REFLECTION: u32 = 3u;
// An item's extension.
const IX_WORDS: u32 = 48u;
const X_BONES: u32 = 0u;
const X_BONE_COUNT: u32 = 1u;
const X_POINT_COUNT: u32 = 2u;
const X_SHAPE_SHIFT: u32 = 3u;
const X_SHAPE_FRACTION: u32 = 4u;
const X_SHAPE_REST: u32 = 5u;
const X_ROTATION: u32 = 6u;
const X_POINT_POSITION: u32 = 8u;
const X_POINT_COLOR: u32 = 20u;
const X_REFLECTION_WINDOW: u32 = 32u;
const X_REFLECTION_ROTATION: u32 = 36u;
// A run.
const RUN_WORDS: u32 = 20u;
const R_ITEM: u32 = 0u;
const R_COUNT: u32 = 1u;
const R_FIRST: u32 = 2u;
const R_POSITIONS: u32 = 3u;
const R_TEX_T: u32 = 4u;
const R_NORMALS: u32 = 5u;
const R_COLORS: u32 = 6u;
const R_COLOR_KIND: u32 = 7u; // 0 none, 1 floats, 2 bytes, 3 signed bytes
const R_MATERIAL: u32 = 9u;
const R_MAP: u32 = 13u; // u scale, u offset, v scale, v offset
const R_EXTRA: u32 = 18u;
const R_SECOND: u32 = 19u;
// A run's extension.
const RX_WORDS: u32 = 16u;
const RX_JOINT_INDICES: u32 = 0u;
const RX_JOINT_WEIGHTS: u32 = 1u;
const RX_MORPH: u32 = 2u;
const RX_MORPH_QUADWORDS: u32 = 3u;
const RX_SPECULAR: u32 = 4u;
const RX_SQUARINGS: u32 = 7u;
const RX_REFLECTION_MAP: u32 = 8u;
const RX_REFLECTION_COLOR: u32 = 12u;
const RX_SECOND_KIND: u32 = 13u; // 1 the highlight strip, 2 the reflection strip

const NONE: u32 = 0xffffffffu;
const ZERO: u32 = 0u;
const ONE: u32 = 0x3f800000u;
const HALF: u32 = 0x3f000000u;
const F128: u32 = 0x43000000u;
const F255: u32 = 0x437f0000u;

fn pos(at: u32, i: u32, k: u32) -> u32 {
    return A[at + i * 4u + k];
}

fn load3(at: u32) -> vec3<u32> {
    return vec3<u32>(P[at], P[at + 1u], P[at + 2u]);
}

// dot3 of zr_scene.cpp: (a0 b0 + a1 b1) + a2 b2.
fn dot3(a: vec3<u32>, b: vec3<u32>) -> u32 {
    return x_add(x_add(x_mul(a.x, b.x), x_mul(a.y, b.y)), x_mul(a.z, b.z));
}

fn sub3(a: vec3<u32>, b: vec3<u32>) -> vec3<u32> {
    return vec3<u32>(x_sub(a.x, b.x), x_sub(a.y, b.y), x_sub(a.z, b.z));
}

// (w0 E0 + w1 E1) + w2 E2 for lane k of three colors of four words from at on.
fn weighted(w: vec3<u32>, at: u32, k: u32) -> u32 {
    return x_add(x_add(x_mul(w.x, P[at + k]), x_mul(w.y, P[at + 4u + k])), x_mul(w.z, P[at + 8u + k]));
}

// value > 0 ? value : 0.
fn positive(value: u32) -> u32 {
    return select(ZERO, value, x_gt(value, ZERO));
}

// ((m0 p0 + m4 p1) + m8 p2) + m12 of stage_positions, for lane j of the item's clip matrix.
fn clip_row(item: u32, j: u32, x: u32, y: u32, z: u32) -> u32 {
    let m = item + I_CLIP;
    return x_add(x_add(x_add(x_mul(P[m + j], x), x_mul(P[m + 4u + j], y)), x_mul(P[m + 8u + j], z)), P[m + 12u + j]);
}

// stage_shape_blend for value j of a run: a (1 - f) + b f in the first lanes, where a and b are
// the quadwords 2 j + shift and the next one of the run's targets, 0 outside them. The other
// lanes keep what the value had.
fn shape_blend(v: vec4<u32>, j: u32, lanes: u32, X: u32, RX: u32) -> vec4<u32> {
    let first = i32(2u * j) + bitcast<i32>(P[X + X_SHAPE_SHIFT]);
    let quadwords = i32(P[RX + RX_MORPH_QUADWORDS]);
    let rest = P[X + X_SHAPE_REST];
    let f = P[X + X_SHAPE_FRACTION];
    let base = P[RX + RX_MORPH];
    var out = v;
    for (var k = 0u; k < lanes; k = k + 1u) {
        var a = ZERO;
        var b = ZERO;
        if (first >= 0 && first < quadwords) {
            a = A[base + u32(first) * 4u + k];
        }
        if (first + 1 >= 0 && first + 1 < quadwords) {
            b = A[base + u32(first + 1) * 4u + k];
        }
        out[k] = x_add(x_mul(a, rest), x_mul(b, f));
    }
    return out;
}

// P of vertex_program: the point lights for the normal n at the position p.
fn point_sum(X: u32, n: vec3<u32>, p: vec3<u32>) -> vec3<u32> {
    var weight = vec3<u32>(ZERO, ZERO, ZERO);
    let count = bitcast<i32>(P[X + X_POINT_COUNT]);
    for (var k = 0u; k < 3u; k = k + 1u) {
        if (i32(k) >= count) {
            break;
        }
        let o = sub3(load3(X + X_POINT_POSITION + k * 4u), p);
        let square = x_add(x_add(x_mul(o.x, o.x), x_mul(o.y, o.y)), x_mul(o.z, o.z));
        let d = positive(x_add(x_add(x_mul(o.x, n.x), x_mul(o.y, n.y)), x_mul(o.z, n.z)));
        weight[k] = select(ZERO, x_mul(d, x_div(ONE, square)), x_gt(square, ZERO));
    }
    var out: vec3<u32>;
    let E = X + X_POINT_COLOR;
    for (var k = 0u; k < 3u; k = k + 1u) {
        out[k] = weighted(weight, E, k);
    }
    return out;
}

// Writes the 8 words of a device vertex at vertex index at.
fn put_vertex(at: u32, words: array<u32, 8>) {
    var w = words;
    for (var k = 0u; k < 8u; k = k + 1u) {
        V[at * 8u + k] = w[k];
    }
}

@compute @workgroup_size(64)
fn vertex_pass(@builtin(workgroup_id) wid: vec3<u32>, @builtin(local_invocation_id) lid: vec3<u32>,
               @builtin(num_workgroups) groups: vec3<u32>) {
    let g = wid.x + wid.y * groups.x;
    let v = g * 64u + lid.x;
    if (v >= P[H_VERTICES]) {
        return;
    }
    var run_index = P[P[H_GROUPS] + g];
    let run_count = P[H_RUN_COUNT];
    loop {
        if (run_index + 1u >= run_count || P[P[H_RUNS] + (run_index + 1u) * RUN_WORDS + R_FIRST] > v) {
            break;
        }
        run_index = run_index + 1u;
    }
    let R = P[H_RUNS] + run_index * RUN_WORDS;
    let i = v - P[R + R_FIRST];
    let n_run = P[R + R_COUNT];
    let item = P[H_ITEMS] + P[R + R_ITEM] * ITEM_WORDS;
    let view = P[H_VIEWS] + P[item + I_VIEW] * VIEW_WORDS;
    let flags = P[item + I_FLAGS];
    var X = NONE;
    if (P[item + I_EXTRA] != NONE) {
        X = P[H_ITEM_EXTRAS] + P[item + I_EXTRA] * IX_WORDS;
    }
    var RX = NONE;
    if (P[R + R_EXTRA] != NONE) {
        RX = P[H_RUN_EXTRAS] + P[R + R_EXTRA] * RX_WORDS;
    }
    let second = P[R + R_SECOND];
    let ends_triangle = select(0u, 4u, i >= 2u);
    let flag_word = ends_triangle | (run_index << 3u);

    // The arrays of the vertex.
    let at = P[R + R_POSITIONS];
    var p = vec4<u32>(pos(at, i, 0u), pos(at, i, 1u), pos(at, i, 2u), pos(at, i, 3u));
    var t = A[P[R + R_TEX_T] + i];
    let no = P[R + R_NORMALS];
    let has_normals = no != NONE;
    var n = vec3<u32>(ZERO, ZERO, ZERO);
    if (has_normals) {
        n = vec3<u32>(A[no + i * 3u], A[no + i * 3u + 1u], A[no + i * 3u + 2u]);
    }
    // vertex_color.
    var c: vec4<u32>;
    let kind = P[R + R_COLOR_KIND];
    if (kind == 1u) {
        let co = P[R + R_COLORS] + i * 4u;
        c = vec4<u32>(A[co], A[co + 1u], A[co + 2u], A[co + 3u]);
    } else if (kind >= 2u) {
        let packed = A[P[R + R_COLORS] + i];
        for (var k = 0u; k < 4u; k = k + 1u) {
            var b = (packed >> (k * 8u)) & 0xffu;
            if (kind == 3u) {
                b = u32(i32(b << 24u) >> 24u);
            }
            c[k] = x_from_i32(b);
        }
    } else {
        c = vec4<u32>(F128, F128, F128, F128);
    }

    // stage_shape_blend: the colors, or the positions with s and then the normals with t (the
    // normal of vertex i is value n + i of the run).
    let blend = (flags >> 12u) & 3u;
    if (blend != 0u) {
        let lanes = select(4u, 3u, (flags & FLAG_LANES3) != 0u);
        if (blend == 1u) {
            c = shape_blend(c, i, lanes, X, RX);
        } else {
            p = shape_blend(p, i, lanes, X, RX);
            let nt = shape_blend(vec4<u32>(n, t), n_run + i, lanes, X, RX);
            if (has_normals) {
                n = nt.xyz;
            }
            t = nt.w;
        }
    }

    // stage_skin and the mirror.
    if ((flags & FLAG_SKINNED) != 0u) {
        let mode = (flags >> 16u) & 7u;
        let limit = select(select(4u, 2u, mode == 2u), 1u, mode == 1u);
        let indices = A[P[RX + RX_JOINT_INDICES] + i];
        let weights = P[RX + RX_JOINT_WEIGHTS] + i * 4u;
        let bones = P[H_BONES] + P[X + X_BONES];
        let bone_count = P[X + X_BONE_COUNT];
        var sum = vec3<u32>(ZERO, ZERO, ZERO);
        var normal = vec3<u32>(ZERO, ZERO, ZERO);
        for (var k = 0u; k < limit; k = k + 1u) {
            let index = (indices >> (k * 8u)) & 0xffu;
            if (index == 0xffu) {
                if (mode == 4u) {
                    break;
                }
                continue;
            }
            if (index >= bone_count) {
                continue;
            }
            let m = bones + index * 16u;
            let w = select(A[weights + k], ONE, mode == 1u);
            for (var j = 0u; j < 3u; j = j + 1u) {
                sum[j] = x_add(sum[j], x_mul(w, x_add(x_add(x_add(x_mul(P[m + j], p.x), x_mul(P[m + 4u + j], p.y)),
                                                           x_mul(P[m + 8u + j], p.z)), P[m + 12u + j])));
                if (has_normals) {
                    normal[j] = x_add(normal[j], x_mul(w, x_add(x_add(x_mul(P[m + j], n.x), x_mul(P[m + 4u + j], n.y)),
                                                                 x_mul(P[m + 8u + j], n.z))));
                }
            }
        }
        p = vec4<u32>(sum, p.w);
        if (has_normals) {
            n = normal;
        }
        if ((flags & FLAG_MIRROR) != 0u) {
            p.y = x_sub(ZERO, p.y);
        }
    }

    // stage_normalize.
    if ((flags & FLAG_NORMALIZE) != 0u && has_normals) {
        let square = dot3(n, n);
        if (x_gt(square, ZERO)) {
            let scale = x_div(ONE, x_sqrt(square));
            n = vec3<u32>(x_mul(n.x, scale), x_mul(n.y, scale), x_mul(n.z, scale));
        }
    }

    // The position for the face test.
    W[v * 3u] = p.x;
    W[v * 3u + 1u] = p.y;
    W[v * 3u + 2u] = p.z;

    // stage_positions.
    let x = clip_row(item, 0u, p.x, p.y, p.z);
    let y = clip_row(item, 1u, p.x, p.y, p.z);
    let z = clip_row(item, 2u, p.x, p.y, p.z);
    let w = clip_row(item, 3u, p.x, p.y, p.z);
    let limit = x_abs(w);
    let inside = x_le(x_abs(x), limit) && x_le(x_abs(y), limit) && x_le(x_abs(z), limit) && x_gt(limit, ZERO);
    if (!inside) {
        var nothing: array<u32, 8>;
        put_vertex(v, nothing);
        if (second != NONE) {
            put_vertex(P[H_VERTICES] + second + i, nothing);
        }
        F[v] = flag_word | 1u;
        return;
    }
    let q = x_div(ONE, w);
    var sx = x_add(x_mul(x_mul(x, q), P[view]), P[view + 3u]);
    var sy = x_add(x_mul(x_mul(y, q), P[view + 1u]), P[view + 4u]);
    let sz = x_add(x_mul(x_mul(z, q), P[view + 2u]), P[view + 5u]);
    let lo = 0xc9742400u; // -1.0e6
    let hi = 0x49742400u; // 1.0e6
    if (!x_gt(sx, lo)) {
        sx = lo;
    }
    if (x_gt(sx, hi)) {
        sx = hi;
    }
    if (!x_gt(sy, lo)) {
        sy = lo;
    }
    if (x_gt(sy, hi)) {
        sy = hi;
    }
    let sixteen = 0x41800000u;
    let vx = x_to_i32(x_mul(sx, sixteen)) - P[view + 6u];
    let vy = x_to_i32(x_mul(sy, sixteen)) - P[view + 7u];
    let vz = x_depth(sz);
    let s = x_add(p.w, P[item + I_SCROLL]);
    let tt = x_add(t, P[item + I_SCROLL + 1u]);
    let vs = x_add(x_mul(s, P[R + R_MAP]), P[R + R_MAP + 1u]);
    let vt = x_add(x_mul(tt, P[R + R_MAP + 2u]), P[R + R_MAP + 3u]);
    var fog_byte = 255u;
    if ((flags & FLAG_NO_FOG) == 0u) {
        if ((flags & FLAG_FOG_CONSTANT) != 0u) {
            fog_byte = P[item + I_FOG_BYTE];
        } else {
            var fog = x_add(P[item + I_FOG + 2u], x_mul(P[item + I_FOG + 3u], q));
            if (x_lt(fog, P[item + I_FOG])) {
                fog = P[item + I_FOG];
            }
            if (x_gt(fog, P[item + I_FOG + 1u])) {
                fog = P[item + I_FOG + 1u];
            }
            fog_byte = x_clamp_byte(fog);
        }
    }

    // vertex_program.
    let program = (flags >> 8u) & 3u;
    var points = vec3<u32>(ZERO, ZERO, ZERO);
    if ((flags & FLAG_POINT_LIGHTS) != 0u && has_normals) {
        points = point_sum(X, n, p.xyz);
    }
    var rgba = 0u;
    var highlight = 0u;
    var in_lights = vec3<u32>(ZERO, ZERO, ZERO);
    if ((flags & FLAG_LIT) == 0u) {
        for (var k = 0u; k < 3u; k = k + 1u) {
            rgba = rgba | (x_color_byte(x_add(x_mul(c[k], P[item + I_MULTIPLY + k]), points[k]), F255) << (k * 8u));
        }
        rgba = rgba | (x_color_byte(x_mul(c[3], P[item + I_MULTIPLY + 3u]), F255) << 24u);
    } else {
        // D.
        var weight = vec3<u32>(ZERO, ZERO, ZERO);
        if (has_normals) {
            for (var k = 0u; k < 3u; k = k + 1u) {
                weight[k] = positive(dot3(n, load3(item + I_DIRECTION + k * 4u)));
            }
        }
        var diffuse: vec3<u32>;
        let C = item + I_COLOR;
        for (var k = 0u; k < 3u; k = k + 1u) {
            let sum = weighted(weight, C, k);
            diffuse[k] = x_add(x_mul(sum, P[R + R_MATERIAL + k]), P[item + I_AMBIENT + k]);
        }
        let diffuse_alpha = P[R + R_MATERIAL + 3u];
        if (program == PROGRAM_LIGHT) {
            for (var k = 0u; k < 3u; k = k + 1u) {
                rgba = rgba | (x_color_byte(x_add(points[k], x_mul(diffuse[k], c[k])), F255) << (k * 8u));
            }
        } else {
            // m, d and H.
            let to_camera = sub3(load3(item + I_CAMERA), p.xyz);
            let square = dot3(to_camera, to_camera);
            let r = select(ZERO, x_div(ONE, x_sqrt(square)), x_gt(square, ZERO));
            let along = dot3(n, to_camera);
            var m: vec3<u32>;
            for (var k = 0u; k < 3u; k = k + 1u) {
                let a = x_mul(n[k], along);
                m[k] = x_sub(x_add(x_mul(a, r), x_mul(a, r)), x_mul(to_camera[k], r));
            }
            var power: vec3<u32>;
            let squarings = P[RX + RX_SQUARINGS];
            for (var k = 0u; k < 3u; k = k + 1u) {
                in_lights[k] = dot3(m, load3(item + I_DIRECTION + k * 4u));
                var q2 = positive(in_lights[k]);
                for (var step = 0u; step < squarings; step = step + 1u) {
                    q2 = x_mul(q2, q2);
                }
                power[k] = q2;
            }
            var shine: vec3<u32>;
            for (var k = 0u; k < 3u; k = k + 1u) {
                shine[k] = weighted(power, C, k);
            }
            if (program == PROGRAM_TWO_STRIPS) {
                for (var k = 0u; k < 3u; k = k + 1u) {
                    rgba = rgba | (x_color_byte(x_add(points[k], x_mul(diffuse[k], c[k])), F255) << (k * 8u));
                }
                highlight = x_color_byte(c[3], F128) << 24u;
                for (var k = 0u; k < 3u; k = k + 1u) {
                    highlight = highlight |
                        (x_color_byte(x_mul(shine[k], x_mul(c[k], P[RX + RX_SPECULAR + k])), F255) << (k * 8u));
                }
            } else {
                // The highlight and reflection programs of ENV, PLAIN and ADD_ENV.
                let reflection = program == PROGRAM_REFLECTION;
                for (var k = 0u; k < 3u; k = k + 1u) {
                    let lit_color = x_lane_min(x_mul(diffuse[k], c[k]), F255);
                    let shined = x_mul(x_mul(shine[k], P[RX + RX_SPECULAR + k]), select(c[k], F128, reflection));
                    var value: u32;
                    if ((flags & FLAG_ADD_SKINNED) != 0u) {
                        value = x_add(x_add(points[k], shined), lit_color);
                    } else {
                        value = x_add(lit_color, shined);
                    }
                    rgba = rgba | (x_color_byte(value, F255) << (k * 8u));
                }
            }
        }
        rgba = rgba | (x_color_byte(x_mul(diffuse_alpha, c[3]), F128) << 24u);
    }

    // The device vertex of convert: x / 16 and y / 16 are exact, as is the depth's float.
    var out: array<u32, 8>;
    out[0] = x_mul(x_from_i32(vx), 0x3d800000u);
    out[1] = x_mul(x_from_i32(vy), 0x3d800000u);
    out[2] = x_from_i32(vz);
    out[3] = q;
    out[4] = vs;
    out[5] = vt;
    out[6] = rgba;
    out[7] = P[P[H_FOG] + fog_byte];
    put_vertex(v, out);
    F[v] = flag_word;

    // The second strip: the same vertex with the highlight's color, or with the reflection's
    // coordinates and its constant color.
    if (second != NONE) {
        if (P[RX + RX_SECOND_KIND] == 1u) {
            out[6] = highlight;
        } else {
            var e = vec2<u32>(in_lights.x, in_lights.y);
            if (P[X + X_ROTATION] != 0u) {
                let Q = X + X_REFLECTION_ROTATION;
                let d = in_lights;
                e.x = x_add(x_add(x_mul(P[Q], d.x), x_mul(P[Q + 4u], d.y)), x_mul(P[Q + 8u], d.z));
                e.y = x_add(x_add(x_mul(P[Q + 1u], d.x), x_mul(P[Q + 5u], d.y)), x_mul(P[Q + 9u], d.z));
            }
            let window = X + X_REFLECTION_WINDOW;
            let u = x_add(x_mul(x_mul(x_add(e.x, ONE), HALF), P[window + 1u]), P[window]);
            let vv = x_add(x_mul(x_mul(x_add(e.y, ONE), HALF), P[window + 3u]), P[window + 2u]);
            let map = RX + RX_REFLECTION_MAP;
            out[4] = x_add(x_mul(u, P[map]), P[map + 1u]);
            out[5] = x_add(x_mul(vv, P[map + 2u]), P[map + 3u]);
            out[6] = P[RX + RX_REFLECTION_COLOR];
        }
        put_vertex(P[H_VERTICES] + second + i, out);
    }
}
