// The vertex stage of the scene renderer on the graphics card: the vertex pass.
//
// One invocation per vertex of every run that the frame gives to the card, the runs one after
// another. The strips of map blocks are short (a few vertices), so a workgroup spans several
// runs: the group table names the run that holds the group's first vertex, and each invocation
// walks from there to its own run. The runs of one item share their program, so the branches
// on it are mostly the same within a group.
//
// The pass follows base/render/services/zr_scene.cpp step by step: stage_shape_blend (colors,
// or positions with s and normals with t), stage_skin with the mirror, the copy of the normals
// that the point lights of the rigid ADD highlight programs see, stage_normalize,
// stage_positions (the clip product and test, the divide, the screen position in sixteenths,
// the depth, s and t from the UV scroll and the window or from the projector, q, the fog byte),
// and stage_colors with vertex_program for every family: vertex color, light, highlight, two
// strips and reflection, the point lights with their normal from the vertex or from the normal
// table, the front face programs and the other programs of the rigid ADD family, the program of
// six lights and the split ambient with the light record of each run's material, the hard step
// of the projected texture, the flat colors of the drop shadow and of the silhouette, and the
// silhouette's alpha limit. Each x_ call is one operation of the C++ code, in its order. The x_
// functions come from one of two sets placed before this text: vstage_integer.wgsl (the
// processor's operations in integer arithmetic, bit for bit) or vstage_native.wgsl (the card's
// own floats). Every value is held as its 32-bit pattern, three of them in a vec3<u32>.
//
// A vertex outside the clip volume gets an output of zeros, as the processor's stage leaves it,
// so of such a vertex only the position after the shape blend and the joints is computed (the
// face test needs it): its normal, color, texture coordinates and light terms are not. The
// processor computes them and does not use them, so the outputs are the same.
//
// Output per vertex: the device vertex of zr_frame.cpp's convert (x / 16, y / 16, z, q, u, v,
// the color bytes, fog / 255), the vertex of its second strip where the run has one, the
// position after the shape blend and the joints for the face test of the triangle pass, a flag
// word for the triangle pass: bit 0 outside the clip volume, bit 2 the vertex ends a triangle, the
// run's index from bit 3 on, and what the extra outputs know of the vertex (ZrGpuSurface, with the
// second strip's vertex too): its position in the frame before (x, y and q, q 0 for none) for the
// motion output, its position in the world and its normal there.
//
// The position in the frame before follows stage_previous of zr_scene.cpp: the item's record of
// the frame before gives the clip product and the screen of that frame, and unless the positions
// before the clip product are this frame's, its joint matrices, its shape weight and its mirror.
// It is computed in the card's own floats in both variants: it never reaches the picture. An
// item without a record has no motion.
//
// The position in the world and the normal there follow stage_surface of zr_scene.cpp, in the
// card's own floats too: the position after the shape blend, the joints and the mirror through
// the item's world matrix, the normal after the same (its y turned over with the mirror) through
// the item's matrix of normals and brought to length 1, or the direction of the normal table
// for a block with normal indices and no normals.

@group(0) @binding(0) var<storage, read> P: array<u32>;
@group(0) @binding(1) var<storage, read> A: array<u32>;
@group(0) @binding(2) var<storage, read_write> V: array<u32>;
@group(0) @binding(3) var<storage, read_write> F: array<u32>;
@group(0) @binding(4) var<storage, read_write> W: array<u32>;
@group(0) @binding(5) var<storage, read_write> M: array<u32>;

// The header of P: where each table starts, in words, and the counts (zr_vstage.h).
const H_ITEMS: u32 = 1u;
const H_RUNS: u32 = 2u;
const H_GROUPS: u32 = 3u;
const H_VERTICES: u32 = 5u;
const H_FOG: u32 = 6u;
const H_RUN_COUNT: u32 = 7u;
const H_ITEM_EXTRAS: u32 = 8u;
const H_LIGHTS: u32 = 9u;
const H_BONES: u32 = 10u;
const H_MATERIALS: u32 = 12u;
const H_BONE_LISTS: u32 = 13u;
const H_NORMAL_TABLE: u32 = 14u;
const H_VIEWS: u32 = 0u;
const H_FLAGS: u32 = 15u; // bit 0: the positions keep their fraction (a raised internal resolution)
const H_PREVIOUS: u32 = 16u;
const H_PREVIOUS_RECORDS: u32 = 17u;
const H_JITTER: u32 = 18u; // x and y: the offset of the vertices in units of the drawing space

// A view: screen scale x, y, z, screen offset x, y, z, the draw origin in sixteenths.
const VIEW_WORDS: u32 = 8u;
// An item.
const ITEM_WORDS: u32 = 56u;
const I_CLIP: u32 = 0u;
const I_VIEW: u32 = 16u;
const I_FLAGS: u32 = 17u;
const I_FOG: u32 = 20u;
const I_MULTIPLY: u32 = 24u;
const I_LIGHT: u32 = 28u;
const I_EXTRA: u32 = 29u;
const I_FOG_BYTE: u32 = 30u;
const I_FLAT_COLOR: u32 = 31u;
const I_WORLD: u32 = 32u;         // rows 0 to 3 of the world matrix, 3 words each
const I_NORMAL_MATRIX: u32 = 44u; // 3 rows of 3
const I_KEY: u32 = 53u;           // the item's key, low word first
// The bits of an item's flags.
const FLAG_LIT: u32 = 1u;
const FLAG_NO_FOG: u32 = 2u;
const FLAG_FOG_CONSTANT: u32 = 16u;
const FLAG_POINT_LIGHTS: u32 = 32u;
const FLAG_ADD_SKINNED: u32 = 64u;
const FLAG_NORMALIZE: u32 = 128u;
const FLAG_SKINNED: u32 = 1024u;
const FLAG_MIRROR: u32 = 2048u;
const FLAG_LANES3: u32 = 16384u;
const FLAG_ADD_RIGID: u32 = 32768u;
const FLAG_FRONT_PROGRAMS: u32 = 0x80000u;
const FLAG_RAW_POINT_NORMALS: u32 = 0x100000u;
const FLAG_FLAT: u32 = 0x200000u;
const FLAG_NO_CLIP_TEST: u32 = 0x400000u;
const FLAG_ALPHA110: u32 = 0x800000u;
const FLAG_HARD_STEP: u32 = 0x1000000u;
const FLAG_PROJECTOR: u32 = 0x2000000u;
const FLAG_PIXEL_LIGHT: u32 = 0x4000000u;
const FLAG_ALPHA_FADE: u32 = 0x8000000u;
const FLAG_PLANE_DROP: u32 = 0x10000000u;
const FLAG_FACING_DROP: u32 = 0x20000000u;
// The color programs.
const PROGRAM_LIGHT: u32 = 0u;
const PROGRAM_HIGHLIGHT: u32 = 1u;
const PROGRAM_TWO_STRIPS: u32 = 2u;
const PROGRAM_REFLECTION: u32 = 3u;
// The routines of the six-light program by material (kMatSixProgram 1 to 3).
const PROGRAM_SIX_HIGHLIGHT: u32 = 4u;
const PROGRAM_SIX_STRIP: u32 = 5u;
const PROGRAM_SIX_ENVIRONMENT: u32 = 6u;
// An item's extension.
const IX_WORDS: u32 = 72u;
const X_BONES: u32 = 0u;
const X_BONE_COUNT: u32 = 1u;
const X_SHAPE_SHIFT: u32 = 3u;
const X_SHAPE_FRACTION: u32 = 4u;
const X_SHAPE_REST: u32 = 5u;
const X_ROTATION: u32 = 6u;
const X_REFLECTION_WINDOW: u32 = 8u;
const X_REFLECTION_ROTATION: u32 = 12u;
const X_PROJECTOR: u32 = 24u;
const X_PROJECTION_WINDOW: u32 = 40u;
const X_FADE: u32 = 48u; // the plane, the start, the length and 1 / length (ZrDrawItem.alpha_fade)
const X_PLANES: u32 = 56u; // the two planes of ZrDrawItem.plane_drop
const X_FACING: u32 = 64u; // the direction and the centre of ZrDrawItem.facing_drop
// A light record.
const LIGHT_WORDS: u32 = 92u;
const L_DIRECTION: u32 = 0u;
const L_COLOR: u32 = 12u;
const L_AMBIENT: u32 = 24u;
const L_CAMERA: u32 = 28u;
const L_POINT_POSITION: u32 = 32u;
const L_POINT_COLOR: u32 = 44u;
const L_POINT_COUNT: u32 = 56u;
const L_PROGRAM: u32 = 57u; // 1: six lights and the split ambient
const L_DIRECTION_MORE: u32 = 60u;
const L_COLOR_MORE: u32 = 72u;
const L_AMBIENT_LOWER: u32 = 84u;
const L_SPLIT_AXIS: u32 = 88u;
const LIGHT_PROGRAM_SIX_SPLIT: u32 = 1u;
// A material record.
const MAT_WORDS: u32 = 38u;
const M_COLOR: u32 = 0u;
const M_MAP: u32 = 4u; // u scale, u offset, v scale, v offset
const M_SPECULAR: u32 = 8u;
const M_SQUARINGS: u32 = 11u;
const M_SPECULAR_COLOR: u32 = 12u;
const M_REFLECTION_MAP: u32 = 15u;
const M_REFLECTION_COLOR: u32 = 19u;
const M_LIGHT: u32 = 20u; // the run's own light record, or NONE for the item's
const M_MULTIPLY: u32 = 24u; // the run's multiply color
const M_SIX_PROGRAM: u32 = 28u; // the routine of the six-light program, 0 for the item's program
const M_FADE_SPECULAR: u32 = 29u; // 1: the strip highlight takes the vertex's fade factor
const M_SECOND_SCROLL: u32 = 30u;
const M_SECOND_SCALE: u32 = 32u;
const M_SCROLL: u32 = 34u; // the scroll of the run's first layer
const M_DISTANCE_FADE: u32 = 36u; // start and range of the fade by the distance from the camera, range 0 for none
// A block record, in the arena.
const B_POSITIONS: u32 = 0u;
const B_TEX_T: u32 = 1u;
const B_NORMALS: u32 = 2u;
const B_COLORS: u32 = 3u;
const B_COLOR_KIND: u32 = 4u; // 0 none, 1 floats, 2 bytes, 3 signed bytes
const B_JOINT_INDICES: u32 = 6u;
const B_JOINT_WEIGHTS: u32 = 7u;
const B_MORPH: u32 = 8u;
const B_MORPH_QUADWORDS: u32 = 9u;
const B_NORMAL_INDICES: u32 = 10u; // a byte address
// A run.
const RUN_WORDS: u32 = 8u;
const R_ITEM: u32 = 0u;
const R_COUNT: u32 = 1u;
const R_FIRST: u32 = 2u;
const R_BLOCK: u32 = 3u;
const R_LOCAL: u32 = 4u;
const R_MATERIAL: u32 = 5u;
const R_MODES: u32 = 6u; // bits 2 and 3: 1 the highlight strip, 2 the reflection strip, 3 a six-light routine's
const R_SECOND: u32 = 7u;

// An item's record of the frame before.
const PREVIOUS_WORDS: u32 = 28u;
const PV_CLIP: u32 = 0u;
const PV_SCALE: u32 = 16u;
const PV_OFFSET: u32 = 18u;
const PV_ORIGIN: u32 = 20u;
const PV_BONES: u32 = 22u;
const PV_BONE_COUNT: u32 = 23u;
const PV_SHAPE_SHIFT: u32 = 24u;
const PV_SHAPE_FRACTION: u32 = 25u;
const PV_SHAPE_REST: u32 = 26u;
const PV_FLAGS: u32 = 27u;
const PV_FLAG_POSE: u32 = 1u;
const PV_FLAG_MIRROR: u32 = 2u;
const PV_FLAG_BLEND: u32 = 4u;

const NONE: u32 = 0xffffffffu;
const ZERO: u32 = 0u;
const ONE: u32 = 0x3f800000u;
const HALF: u32 = 0x3f000000u;
const F110: u32 = 0x42dc0000u;
const F128: u32 = 0x43000000u;
const F255: u32 = 0x437f0000u;
const NORMAL_TABLE_SIZE: u32 = 114u;
// A ZrGpuSurface: the motion, the position in the world, the normal as four 16-bit fractions, the
// color before light as four bytes, the identity.
const SURFACE_WORDS: u32 = 11u;
const NORMAL_NONE: i32 = 0;
const NORMAL_TABLE: i32 = 16384;
const NORMAL_VERTEX: i32 = 32767;

fn load3(at: u32) -> vec3<u32> {
    return vec3<u32>(P[at], P[at + 1u], P[at + 2u]);
}

fn arena3(at: u32) -> vec3<u32> {
    return vec3<u32>(A[at], A[at + 1u], A[at + 2u]);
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

// ((m0 p0 + m4 p1) + m8 p2) + m12 of a matrix of P at m, for lane j.
fn row(m: u32, j: u32, x: u32, y: u32, z: u32) -> u32 {
    return x_add(x_add(x_add(x_mul(P[m + j], x), x_mul(P[m + 4u + j], y)), x_mul(P[m + 8u + j], z)), P[m + 12u + j]);
}

// What the shape blend of a run reads: its targets in the arena, how many quadwords they are,
// the whole part of the weight as a shift, the fraction and 1 - fraction.
struct Shape {
    base: u32,
    quadwords: i32,
    shift: i32,
    f: u32,
    rest: u32,
}

// stage_shape_blend for value j of a run: a (1 - f) + b f in the first lanes, where a and b are
// the quadwords 2 j + shift and the next one of the run's targets, 0 outside them. The other
// lanes keep what the value had.
fn shape_blend(v: vec4<u32>, j: u32, lanes: u32, s: Shape) -> vec4<u32> {
    let first = i32(2u * j) + s.shift;
    var out = v;
    for (var k = 0u; k < lanes; k = k + 1u) {
        var a = ZERO;
        var b = ZERO;
        if (first >= 0 && first < s.quadwords) {
            a = A[s.base + u32(first) * 4u + k];
        }
        if (first + 1 >= 0 && first + 1 < s.quadwords) {
            b = A[s.base + u32(first + 1) * 4u + k];
        }
        out[k] = x_add(x_mul(a, s.rest), x_mul(b, s.f));
    }
    return out;
}

// What stage_skin reads for one vertex: the four joint indices, where its weights are, the
// item's joint list and its length, the joint mode.
struct Skin {
    indices: u32,
    weights: u32,
    list: u32,
    count: u32,
    mode: u32,
}

// The weighted sum of stage_skin over the vertex's joints for one value: the position (with
// the translation) or the normal (without).
fn skin(s: Skin, value: vec3<u32>, translate: bool) -> vec3<u32> {
    let limit = select(select(4u, 2u, s.mode == 2u), 1u, s.mode == 1u);
    var sum = vec3<u32>(ZERO, ZERO, ZERO);
    for (var k = 0u; k < limit; k = k + 1u) {
        let index = (s.indices >> (k * 8u)) & 0xffu;
        if (index == 0xffu) {
            if (s.mode == 4u) {
                break;
            }
            continue;
        }
        if (index >= s.count) {
            continue;
        }
        let m = P[H_BONES] + P[s.list + index] * 16u;
        let w = select(A[s.weights + k], ONE, s.mode == 1u);
        for (var j = 0u; j < 3u; j = j + 1u) {
            var product = x_add(x_add(x_mul(P[m + j], value.x), x_mul(P[m + 4u + j], value.y)), x_mul(P[m + 8u + j], value.z));
            if (translate) {
                product = x_add(product, P[m + 12u + j]);
            }
            sum[j] = x_add(sum[j], x_mul(w, product));
        }
    }
    return sum;
}

// P of vertex_program: the point lights of the light record L for the normal n at the position p.
fn point_sum(L: u32, n: vec3<u32>, p: vec3<u32>) -> vec3<u32> {
    var weight = vec3<u32>(ZERO, ZERO, ZERO);
    let count = bitcast<i32>(P[L + L_POINT_COUNT]);
    for (var k = 0u; k < 3u; k = k + 1u) {
        if (i32(k) >= count) {
            break;
        }
        let o = sub3(load3(L + L_POINT_POSITION + k * 4u), p);
        let square = x_add(x_add(x_mul(o.x, o.x), x_mul(o.y, o.y)), x_mul(o.z, o.z));
        let d = positive(x_add(x_add(x_mul(o.x, n.x), x_mul(o.y, n.y)), x_mul(o.z, n.z)));
        weight[k] = select(ZERO, x_mul(d, x_div(ONE, square)), x_gt(square, ZERO));
    }
    var out: vec3<u32>;
    let E = L + L_POINT_COLOR;
    for (var k = 0u; k < 3u; k = k + 1u) {
        out[k] = weighted(weight, E, k);
    }
    return out;
}

fn as_f32(bits: u32) -> f32 {
    return bitcast<f32>(bits);
}

// shape_blend of a position in the card's own floats.
fn shape_blend_real(v: vec4<f32>, j: u32, lanes: u32, s: Shape) -> vec4<f32> {
    let first = i32(2u * j) + s.shift;
    var out = v;
    for (var k = 0u; k < lanes; k = k + 1u) {
        var a = 0.0;
        var b = 0.0;
        if (first >= 0 && first < s.quadwords) {
            a = as_f32(A[s.base + u32(first) * 4u + k]);
        }
        if (first + 1 >= 0 && first + 1 < s.quadwords) {
            b = as_f32(A[s.base + u32(first + 1) * 4u + k]);
        }
        out[k] = a * as_f32(s.rest) + b * as_f32(s.f);
    }
    return out;
}

// skin of a position in the card's own floats.
fn skin_real(s: Skin, value: vec3<f32>) -> vec3<f32> {
    let limit = select(select(4u, 2u, s.mode == 2u), 1u, s.mode == 1u);
    var sum = vec3<f32>(0.0, 0.0, 0.0);
    for (var k = 0u; k < limit; k = k + 1u) {
        let index = (s.indices >> (k * 8u)) & 0xffu;
        if (index == 0xffu) {
            if (s.mode == 4u) {
                break;
            }
            continue;
        }
        if (index >= s.count) {
            continue;
        }
        let m = P[H_BONES] + P[s.list + index] * 16u;
        let w = select(as_f32(A[s.weights + k]), 1.0, s.mode == 1u);
        for (var j = 0u; j < 3u; j = j + 1u) {
            let product = ((as_f32(P[m + j]) * value.x + as_f32(P[m + 4u + j]) * value.y) + as_f32(P[m + 8u + j]) * value.z) +
                          as_f32(P[m + 12u + j]);
            sum[j] = sum[j] + w * product;
        }
    }
    return sum;
}

// row of a matrix of P in the card's own floats.
fn row_real(m: u32, j: u32, p: vec3<f32>) -> f32 {
    return ((as_f32(P[m + j]) * p.x + as_f32(P[m + 4u + j]) * p.y) + as_f32(P[m + 8u + j]) * p.z) + as_f32(P[m + 12u + j]);
}

// Writes the 8 words of a device vertex at vertex index at.
fn put_vertex(at: u32, words: array<u32, 8>) {
    var w = words;
    for (var k = 0u; k < 8u; k = k + 1u) {
        V[at * 8u + k] = w[k];
    }
}

// The ZrGpuSurface of an output vertex: the position of the frame before (x, y and q as their bit
// patterns), the position in the world, the normal's two words, the color before light and the
// identity (the item's key, or 0 for a vertex outside the clip volume).
fn put_surface(at: u32, motion: vec3<u32>, world: vec3<f32>, normal: vec2<u32>, base: u32, id: vec2<u32>) {
    let o = at * SURFACE_WORDS;
    M[o + 8u] = base;
    M[o + 9u] = id.x;
    M[o + 10u] = id.y;
    M[o] = motion.x;
    M[o + 1u] = motion.y;
    M[o + 2u] = motion.z;
    M[o + 3u] = bitcast<u32>(world.x);
    M[o + 4u] = bitcast<u32>(world.y);
    M[o + 5u] = bitcast<u32>(world.z);
    M[o + 6u] = normal.x;
    M[o + 7u] = normal.y;
}

// A lane of a unit vector as a signed 16-bit fraction, in the low 16 bits.
fn snorm16(v: f32) -> u32 {
    return u32(i32(round(clamp(v, -1.0, 1.0) * 32767.0))) & 0xffffu;
}

// The normal of stage_surface: n through the item's matrix of normals, brought to length 1, as
// the two words of four 16-bit fractions with where it came from in lane w. No normal when its
// length is 0 or not a number.
fn surface_normal(item: u32, n: vec3<f32>, kind: i32) -> vec2<u32> {
    let N = item + I_NORMAL_MATRIX;
    var t: vec3<f32>;
    for (var c = 0u; c < 3u; c = c + 1u) {
        t[c] = (n.x * as_f32(P[N + c]) + n.y * as_f32(P[N + 3u + c])) + n.z * as_f32(P[N + 6u + c]);
    }
    let square = (t.x * t.x + t.y * t.y) + t.z * t.z;
    if (!(square > 0.0) || !(square < 3.0e38)) {
        return vec2<u32>(0u, 0u);
    }
    let u = t * (1.0 / sqrt(square));
    return vec2<u32>(snorm16(u.x) | (snorm16(u.y) << 16u), snorm16(u.z) | (u32(kind) << 16u));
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
    let M = P[H_MATERIALS] + P[R + R_MATERIAL] * MAT_WORDS;
    let L = P[H_LIGHTS] + select(P[item + I_LIGHT], P[M + M_LIGHT], P[M + M_LIGHT] != NONE) * LIGHT_WORDS;
    var X = NONE;
    if (P[item + I_EXTRA] != NONE) {
        X = P[H_ITEM_EXTRAS] + P[item + I_EXTRA] * IX_WORDS;
    }
    // The block record and the vertex's place in the block's arrays.
    let B = P[R + R_BLOCK];
    let j = P[R + R_LOCAL] + i;
    let second = P[R + R_SECOND];
    let second_kind = (P[R + R_MODES] >> 2u) & 3u;
    let ends_triangle = select(0u, 4u, i >= 2u);
    let flag_word = ends_triangle | (run_index << 3u);

    // The position, through the shape blend and the joints.
    let pa = A[B + B_POSITIONS] + j * 4u;
    var p = vec4<u32>(A[pa], A[pa + 1u], A[pa + 2u], A[pa + 3u]);
    let blend = (flags >> 12u) & 3u;
    let lanes = select(4u, 3u, (flags & FLAG_LANES3) != 0u);
    var shape: Shape;
    if (blend != 0u) {
        let quadwords = A[B + B_MORPH_QUADWORDS];
        shape.base = A[B + B_MORPH] + P[R + R_LOCAL] * quadwords * 4u;
        shape.quadwords = i32(n_run * quadwords);
        shape.shift = bitcast<i32>(P[X + X_SHAPE_SHIFT]);
        shape.f = P[X + X_SHAPE_FRACTION];
        shape.rest = P[X + X_SHAPE_REST];
    }
    if (blend == 2u) {
        p = shape_blend(p, i, lanes, shape);
    }
    let shaped = p;
    let skinned = (flags & FLAG_SKINNED) != 0u;
    var sk: Skin;
    if (skinned) {
        sk.indices = A[A[B + B_JOINT_INDICES] + j];
        sk.weights = A[B + B_JOINT_WEIGHTS] + j * 4u;
        sk.list = P[H_BONE_LISTS] + P[X + X_BONES];
        sk.count = P[X + X_BONE_COUNT];
        sk.mode = (flags >> 16u) & 7u;
        p = vec4<u32>(skin(sk, p.xyz, true), p.w);
        if ((flags & FLAG_MIRROR) != 0u) {
            p.y = x_sub(ZERO, p.y);
        }
    }

    // The position for the face test.
    W[v * 3u] = p.x;
    W[v * 3u + 1u] = p.y;
    W[v * 3u + 2u] = p.z;

    // stage_positions: the clip product and the clip test.
    let x = row(item + I_CLIP, 0u, p.x, p.y, p.z);
    let y = row(item + I_CLIP, 1u, p.x, p.y, p.z);
    let z = row(item + I_CLIP, 2u, p.x, p.y, p.z);
    let w = row(item + I_CLIP, 3u, p.x, p.y, p.z);
    let limit = x_abs(w);
    var inside = x_gt(limit, ZERO);
    if ((flags & FLAG_NO_CLIP_TEST) == 0u) {
        inside = x_le(x_abs(x), limit) && x_le(x_abs(y), limit) && x_le(x_abs(z), limit) && inside;
    }
    if (!inside) {
        var nothing: array<u32, 8>;
        put_vertex(v, nothing);
        put_surface(v, vec3<u32>(0u, 0u, 0u), vec3<f32>(0.0, 0.0, 0.0), vec2<u32>(0u, 0u), 0u, vec2<u32>(0u, 0u));
        if (second != NONE) {
            put_vertex(P[H_VERTICES] + second + i, nothing);
            put_surface(P[H_VERTICES] + second + i, vec3<u32>(0u, 0u, 0u), vec3<f32>(0.0, 0.0, 0.0), vec2<u32>(0u, 0u),
                        0u, vec2<u32>(0u, 0u));
        }
        F[v] = flag_word | 1u;
        return;
    }

    // The other values of the vertex: t, the normal and the color, through the shape blend and
    // the joints.
    var t = A[A[B + B_TEX_T] + j];
    let no = A[B + B_NORMALS];
    let has_normals = no != NONE;
    var n = vec3<u32>(ZERO, ZERO, ZERO);
    if (has_normals) {
        n = arena3(no + j * 3u);
    }
    if (blend == 2u) {
        let nt = shape_blend(vec4<u32>(n, t), n_run + i, lanes, shape);
        if (has_normals) {
            n = nt.xyz;
        }
        t = nt.w;
    }
    if (skinned && has_normals) {
        n = skin(sk, n, false);
    }
    // The normal of the point lights of the rigid ADD highlight programs, before the
    // normalisation.
    let raw_normal = n;
    if ((flags & FLAG_NORMALIZE) != 0u && has_normals) {
        let square = dot3(n, n);
        if (x_gt(square, ZERO)) {
            let scale = x_div(ONE, x_sqrt(square));
            n = vec3<u32>(x_mul(n.x, scale), x_mul(n.y, scale), x_mul(n.z, scale));
        }
    }

    // stage_positions: the divide, the screen position, the depth, s, t and the fog.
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
    var vs: u32;
    var vt: u32;
    if ((flags & FLAG_PROJECTOR) != 0u) {
        // The projected texture: x and y in the projector's space fitted into the window.
        let pm = X + X_PROJECTOR;
        let window = X + X_PROJECTION_WINDOW;
        let px = row(pm, 0u, p.x, p.y, p.z);
        let py = row(pm, 1u, p.x, p.y, p.z);
        vs = x_add(x_mul(px, P[window + 1u]), P[window]);
        vt = x_add(x_mul(py, P[window + 3u]), P[window + 2u]);
    } else {
        let s = x_add(p.w, P[M + M_SCROLL]);
        let tt = x_add(t, P[M + M_SCROLL + 1u]);
        vs = x_add(x_mul(s, P[M + M_MAP]), P[M + M_MAP + 1u]);
        vt = x_add(x_mul(tt, P[M + M_MAP + 2u]), P[M + M_MAP + 3u]);
    }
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

    // stage_colors and vertex_program.
    var program = (flags >> 8u) & 3u;
    var fade = ONE;
    // The color of the second strip of a routine of the six-light program.
    var six_second = 0u;
    let front = (flags & FLAG_FRONT_PROGRAMS) != 0u;
    let add_rigid = (flags & FLAG_ADD_RIGID) != 0u;
    let alpha_limit = select(F128, F110, (flags & FLAG_ALPHA110) != 0u);
    var rgba = 0u;
    var highlight = 0u;
    // The color before light of stage_surface's base_color, in the card's own floats.
    var base = 0x808080u;
    var in_lights = vec3<u32>(ZERO, ZERO, ZERO);
    var mirrored = vec3<u32>(ZERO, ZERO, ZERO);
    if ((flags & FLAG_FLAT) != 0u) {
        rgba = P[item + I_FLAT_COLOR];
    } else {
        // vertex_color.
        var c: vec4<u32>;
        let kind = A[B + B_COLOR_KIND];
        if (kind == 1u) {
            let co = A[B + B_COLORS] + j * 4u;
            c = vec4<u32>(A[co], A[co + 1u], A[co + 2u], A[co + 3u]);
        } else if (kind >= 2u) {
            let packed = A[A[B + B_COLORS] + j];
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
        if (blend == 1u) {
            c = shape_blend(c, i, lanes, shape);
        }
        // alpha_fade: the alpha by the distance from the plane past the start, held to 0 to the length,
        // and the fade factor beside it.
        if ((flags & FLAG_ALPHA_FADE) != 0u) {
            let FX = X + X_FADE;
            var d = x_sub(x_add(x_add(x_add(x_mul(P[FX], p.x), x_mul(P[FX + 1u], p.y)), x_mul(P[FX + 2u], p.z)), P[FX + 3u]),
                          P[FX + 4u]);
            c.w = x_mul(c.w, P[FX + 6u]);
            d = positive(d);
            d = select(P[FX + 5u], d, x_lt(d, P[FX + 5u]));
            c.w = x_mul(c.w, d);
            fade = x_mul(P[FX + 6u], d);
        }
        // distance_fade: past the start (the whole part of the distance from the camera less the
        // start above 0), the alpha times 1 - |distance - start| / range, held at 0.
        if (P[M + M_DISTANCE_FADE + 1u] != ZERO) {
            let to_camera = sub3(load3(L + L_CAMERA), p.xyz);
            let past = x_sub(x_sqrt(dot3(to_camera, to_camera)), P[M + M_DISTANCE_FADE]);
            if (i32(x_to_i32(past)) > 0) {
                let keep = x_sub(ONE, x_div(x_abs(past), P[M + M_DISTANCE_FADE + 1u]));
                c.w = x_mul(c.w, positive(keep));
            }
        }
        base = 0u;
        for (var k = 0u; k < 3u; k = k + 1u) {
            var factor = 128.0 * as_f32(P[M + M_MULTIPLY + k]);
            if ((flags & FLAG_LIT) != 0u) {
                factor = as_f32(c[k]) * as_f32(P[M + M_COLOR + k]);
            }
            var lane = 0u;
            if ((flags & FLAG_PIXEL_LIGHT) != 0u) {
                // pixel_light_color: the vertex color itself, rounded.
                let v = as_f32(c[k]);
                if (v >= 254.5) {
                    lane = 255u;
                } else if (v > 0.0) {
                    lane = u32(v + 0.5);
                }
            } else if (factor >= 255.0) {
                lane = 255u;
            } else if (factor > 0.0) {
                lane = u32(factor);
            }
            base = base | (lane << (k * 8u));
        }
        // Lane w: 255 for the lit programs, the class of the surface (stage_surface).
        if ((flags & FLAG_LIT) != 0u) {
            base = base | 0xFF000000u;
        }
        // The normal from the table by the vertex's index, for the point lights and the hard step
        // of a block without normals.
        var has_table = false;
        var table_normal = vec3<u32>(ZERO, ZERO, ZERO);
        let ni = A[B + B_NORMAL_INDICES];
        if (!has_normals && ni != NONE && (flags & (FLAG_POINT_LIGHTS | FLAG_HARD_STEP)) != 0u) {
            let address = ni + j;
            let index = (A[address >> 2u] >> ((address & 3u) * 8u)) & 0xffu;
            if (index < NORMAL_TABLE_SIZE) {
                has_table = true;
                table_normal = load3(P[H_NORMAL_TABLE] + index * 3u);
            }
        }
        var points = vec3<u32>(ZERO, ZERO, ZERO);
        if ((flags & FLAG_POINT_LIGHTS) != 0u) {
            if (has_normals) {
                points = point_sum(L, select(n, raw_normal, (flags & FLAG_RAW_POINT_NORMALS) != 0u), p.xyz);
            } else if (has_table) {
                points = point_sum(L, table_normal, p.xyz);
            }
        }
        if ((flags & FLAG_HARD_STEP) != 0u && (has_normals || has_table)) {
            // No color where the normal turns away from the first light direction.
            if (!x_gt(dot3(select(table_normal, n, has_normals), load3(L + L_DIRECTION)), ZERO)) {
                c = vec4<u32>(ZERO, ZERO, ZERO, c.w);
            }
        }
        if ((flags & FLAG_LIT) == 0u && has_normals && P[M + M_SIX_PROGRAM] == 3u) {
            // The environment routine of the vertex colour program: the first strip c g without the
            // point lights, the second the same color (held to 255) plus them, and m for its
            // coordinates.
            program = PROGRAM_SIX_ENVIRONMENT;
            for (var k = 0u; k < 3u; k = k + 1u) {
                let lane = x_lane_min(x_mul(c[k], P[M + M_MULTIPLY + k]), F255);
                rgba = rgba | (x_color_byte(lane, F255) << (k * 8u));
                six_second = six_second | (x_color_byte(x_add(points[k], lane), F255) << (k * 8u));
            }
            let alpha_byte = x_color_byte(x_mul(c[3], P[M + M_MULTIPLY + 3u]), F255);
            rgba = rgba | (alpha_byte << 24u);
            six_second = six_second | (alpha_byte << 24u);
            let to_camera = sub3(load3(L + L_CAMERA), p.xyz);
            let square = dot3(to_camera, to_camera);
            let r = select(ZERO, x_div(ONE, x_sqrt(square)), x_gt(square, ZERO));
            let along = dot3(n, to_camera);
            for (var k = 0u; k < 3u; k = k + 1u) {
                let a = x_mul(n[k], along);
                mirrored[k] = x_sub(x_add(x_mul(a, r), x_mul(a, r)), x_mul(to_camera[k], r));
            }
        } else if ((flags & FLAG_LIT) == 0u) {
            for (var k = 0u; k < 3u; k = k + 1u) {
                rgba = rgba | (x_color_byte(x_add(x_mul(c[k], P[M + M_MULTIPLY + k]), points[k]), F255) << (k * 8u));
            }
            rgba = rgba | (x_color_byte(x_mul(c[3], P[M + M_MULTIPLY + 3u]), F255) << 24u);
        } else {
            // D.
            var weight = vec3<u32>(ZERO, ZERO, ZERO);
            if (has_normals) {
                for (var k = 0u; k < 3u; k = k + 1u) {
                    weight[k] = positive(dot3(n, load3(L + L_DIRECTION + k * 4u)));
                }
            }
            var diffuse: vec3<u32>;
            let C = L + L_COLOR;
            let six_split = P[L + L_PROGRAM] == LIGHT_PROGRAM_SIX_SPLIT;
            let six_program = P[M + M_SIX_PROGRAM];
            if (six_split && has_normals && six_program >= 1u && six_program <= 3u) {
                program = PROGRAM_SIX_HIGHLIGHT + six_program - 1u;
            }
            var split_upper: vec3<u32>;
            var split_lower: vec3<u32>;
            if (six_split) {
                // The program of six lights and the split ambient, in its order of sums: the lights
                // 3 to 5 with the upper ambient times h, and the lights 0 to 2 with the lower
                // ambient times 1 - h.
                var more = vec3<u32>(ZERO, ZERO, ZERO);
                var h = HALF;
                if (has_normals) {
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        more[k] = positive(dot3(n, load3(L + L_DIRECTION_MORE + k * 4u)));
                    }
                    h = x_mul(x_add(dot3(n, load3(L + L_SPLIT_AXIS)), ONE), HALF);
                }
                let low = x_add(x_mul(h, 0xbf800000u), ONE);
                for (var k = 0u; k < 3u; k = k + 1u) {
                    split_upper[k] = x_add(weighted(more, L + L_COLOR_MORE, k), x_mul(h, P[L + L_AMBIENT + k]));
                    split_lower[k] = x_add(weighted(weight, C, k), x_mul(low, P[L + L_AMBIENT_LOWER + k]));
                    diffuse[k] = x_add(split_upper[k], split_lower[k]);
                }
            } else {
                for (var k = 0u; k < 3u; k = k + 1u) {
                    let sum = weighted(weight, C, k);
                    diffuse[k] = x_add(x_mul(sum, P[M + M_COLOR + k]), P[L + L_AMBIENT + k]);
                }
            }
            let diffuse_alpha = P[M + M_COLOR + 3u];
            var alpha = x_mul(diffuse_alpha, c[3]);
            if (program == PROGRAM_LIGHT && six_split) {
                // That program sums the upper half times c, the point lights and the lower half times c.
                for (var k = 0u; k < 3u; k = k + 1u) {
                    let value = x_add(x_add(x_mul(split_upper[k], c[k]), points[k]), x_mul(split_lower[k], c[k]));
                    rgba = rgba | (x_color_byte(value, F255) << (k * 8u));
                }
            } else if (program == PROGRAM_LIGHT) {
                for (var k = 0u; k < 3u; k = k + 1u) {
                    rgba = rgba | (x_color_byte(x_add(points[k], x_mul(diffuse[k], c[k])), F255) << (k * 8u));
                }
            } else {
                // m, d and H.
                let to_camera = sub3(load3(L + L_CAMERA), p.xyz);
                let square = dot3(to_camera, to_camera);
                let r = select(ZERO, x_div(ONE, x_sqrt(square)), x_gt(square, ZERO));
                let along = dot3(n, to_camera);
                for (var k = 0u; k < 3u; k = k + 1u) {
                    let a = x_mul(n[k], along);
                    mirrored[k] = x_sub(x_add(x_mul(a, r), x_mul(a, r)), x_mul(to_camera[k], r));
                }
                var power: vec3<u32>;
                let squarings = P[M + M_SQUARINGS];
                for (var k = 0u; k < 3u; k = k + 1u) {
                    in_lights[k] = dot3(mirrored, load3(L + L_DIRECTION + k * 4u));
                    var q2 = positive(in_lights[k]);
                    // A zero stays zero when it is squared: the loop stops there.
                    for (var step = 0u; step < squarings && q2 != ZERO; step = step + 1u) {
                        q2 = x_mul(q2, q2);
                    }
                    power[k] = q2;
                }
                var shine: vec3<u32>;
                for (var k = 0u; k < 3u; k = k + 1u) {
                    shine[k] = weighted(power, C, k);
                }
                let spec = M + M_SPECULAR;
                if (program >= PROGRAM_SIX_HIGHLIGHT) {
                    // The routines of the six-light program by material.
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        var value: u32;
                        if (program == PROGRAM_SIX_STRIP) {
                            value = x_add(x_add(x_mul(split_lower[k], c[k]), points[k]), x_mul(split_upper[k], c[k]));
                            var specular = P[spec + k];
                            if (P[M + M_FADE_SPECULAR] != 0u) {
                                specular = x_mul(specular, fade);
                            }
                            six_second = six_second | (x_color_byte(x_mul(shine[k], x_mul(c[k], specular)), F255) << (k * 8u));
                        } else {
                            let lit = x_lane_min(x_add(x_mul(split_lower[k], c[k]), x_mul(split_upper[k], c[k])), F255);
                            value = x_add(x_add(x_mul(shine[k], x_mul(c[k], P[spec + k])), points[k]), lit);
                            six_second = six_second | (x_color_byte(c[k], F255) << (k * 8u));
                        }
                        rgba = rgba | (x_color_byte(value, F255) << (k * 8u));
                    }
                } else if (front) {
                    // The rigid ADD front face programs.
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        let lit_color = x_mul(diffuse[k], c[k]);
                        var value: u32;
                        if (program == PROGRAM_TWO_STRIPS) {
                            value = x_add(points[k], lit_color);
                        } else {
                            value = x_add(x_add(points[k], x_mul(x_lane_min(x_mul(shine[k], P[spec + k]), ONE), F128)),
                                          lit_color);
                        }
                        rgba = rgba | (x_color_byte(value, F255) << (k * 8u));
                    }
                    if (program == PROGRAM_TWO_STRIPS) {
                        highlight = 128u << 24u;
                        for (var k = 0u; k < 3u; k = k + 1u) {
                            let value = x_mul(x_mul(shine[k], P[M + M_SPECULAR_COLOR + k]), F128);
                            highlight = highlight | (x_color_byte(value, F255) << (k * 8u));
                        }
                    }
                } else if (add_rigid && program == PROGRAM_HIGHLIGHT) {
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        let value = x_add(x_add(points[k], x_mul(x_mul(shine[k], P[spec + k]), c[k])),
                                          x_mul(x_lane_min(diffuse[k], ONE), c[k]));
                        rgba = rgba | (x_color_byte(value, F255) << (k * 8u));
                    }
                    alpha = x_mul(x_lane_min(diffuse_alpha, ONE), c[3]);
                } else if (add_rigid && program == PROGRAM_REFLECTION) {
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        let lit_color = x_lane_min(x_lane_min(x_mul(diffuse[k], c[k]), F255), F128);
                        let value = x_add(x_add(points[k], x_mul(x_lane_min(x_mul(shine[k], P[spec + k]), ONE), F128)),
                                          lit_color);
                        rgba = rgba | (x_color_byte(value, F255) << (k * 8u));
                    }
                } else if (program == PROGRAM_TWO_STRIPS) {
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        rgba = rgba | (x_color_byte(x_add(points[k], x_mul(diffuse[k], c[k])), F255) << (k * 8u));
                    }
                    // ADD multiplies the highlight by S and then by c, the others multiply c by S first.
                    highlight = x_color_byte(c[3], F128) << 24u;
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        var value: u32;
                        if (add_rigid) {
                            value = x_mul(x_mul(shine[k], P[spec + k]), c[k]);
                        } else {
                            value = x_mul(shine[k], x_mul(c[k], P[spec + k]));
                        }
                        highlight = highlight | (x_color_byte(value, F255) << (k * 8u));
                    }
                } else {
                    // The highlight and reflection programs of ENV, PLAIN and ADD_ENV.
                    let reflection = program == PROGRAM_REFLECTION;
                    for (var k = 0u; k < 3u; k = k + 1u) {
                        let lit_color = x_lane_min(x_mul(diffuse[k], c[k]), F255);
                        let shined = x_mul(x_mul(shine[k], P[spec + k]), select(c[k], F128, reflection));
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
            let alpha_byte = x_color_byte(alpha, alpha_limit);
            rgba = rgba | (alpha_byte << 24u);
            six_second = six_second | (alpha_byte << 24u);
        }
    }

    // The device vertex of convert: x / 16 and y / 16 are exact, as is the depth's float.
    var out: array<u32, 8>;
    out[0] = x_mul(x_from_i32(vx), 0x3d800000u);
    out[1] = x_mul(x_from_i32(vy), 0x3d800000u);
    if ((P[H_FLAGS] & 1u) != 0u) {
        // A raised internal resolution: the drawing offset is taken off the unrounded position,
        // as stage_positions does it then.
        out[0] = x_sub(sx, x_mul(x_from_i32(P[view + 6u]), 0x3d800000u));
        out[1] = x_sub(sy, x_mul(x_from_i32(P[view + 7u]), 0x3d800000u));
    }
    // The frame's offset, after the cut to sixteenths, only when it is not 0 (adding 0 would turn
    // -0 into 0). The silhouette draws into an auxiliary target and keeps its place.
    let jitter = vec2<f32>(as_f32(P[H_JITTER]), as_f32(P[H_JITTER + 1u]));
    let jittered = (jitter.x != 0.0 || jitter.y != 0.0) && (flags & FLAG_NO_CLIP_TEST) == 0u;
    if (jittered) {
        out[0] = x_add(out[0], P[H_JITTER]);
        out[1] = x_add(out[1], P[H_JITTER + 1u]);
    }
    out[2] = x_from_i32(vz);
    out[3] = q;
    out[4] = vs;
    out[5] = vt;
    out[6] = rgba;
    out[7] = P[P[H_FOG] + fog_byte];
    put_vertex(v, out);

    // The position in the frame before: where the vertex is drawn now plus the difference between
    // the positions with their fraction of the frame before and of now.
    var motion = vec3<u32>(0u, 0u, 0u);
    let previous = P[P[H_PREVIOUS] + P[R + R_ITEM]];
    if (previous != NONE) {
        let PR = P[H_PREVIOUS_RECORDS] + previous * PREVIOUS_WORDS;
        let pflags = P[PR + PV_FLAGS];
        var pp = vec3<f32>(as_f32(p.x), as_f32(p.y), as_f32(p.z));
        if ((pflags & PV_FLAG_POSE) == 0u) {
            pp = vec3<f32>(as_f32(shaped.x), as_f32(shaped.y), as_f32(shaped.z));
            if ((pflags & PV_FLAG_BLEND) != 0u) {
                var before = shape;
                before.shift = bitcast<i32>(P[PR + PV_SHAPE_SHIFT]);
                before.f = P[PR + PV_SHAPE_FRACTION];
                before.rest = P[PR + PV_SHAPE_REST];
                let raw = vec4<f32>(as_f32(A[pa]), as_f32(A[pa + 1u]), as_f32(A[pa + 2u]), as_f32(A[pa + 3u]));
                pp = shape_blend_real(raw, i, lanes, before).xyz;
            }
            if (skinned) {
                var before = sk;
                before.list = P[H_BONE_LISTS] + P[PR + PV_BONES];
                before.count = P[PR + PV_BONE_COUNT];
                pp = skin_real(before, pp);
                if ((pflags & PV_FLAG_MIRROR) != 0u) {
                    pp.y = -pp.y;
                }
            }
        }
        let bx = row_real(PR + PV_CLIP, 0u, pp);
        let by = row_real(PR + PV_CLIP, 1u, pp);
        let bw = row_real(PR + PV_CLIP, 3u, pp);
        if (bw > 0.0) {
            let bq = 1.0 / bw;
            let bsx = clamp(bx * bq * as_f32(P[PR + PV_SCALE]) + as_f32(P[PR + PV_OFFSET]), -1.0e6, 1.0e6);
            let bsy = clamp(by * bq * as_f32(P[PR + PV_SCALE + 1u]) + as_f32(P[PR + PV_OFFSET + 1u]), -1.0e6, 1.0e6);
            let before_x = bsx - f32(bitcast<i32>(P[PR + PV_ORIGIN])) * 0.0625;
            let before_y = bsy - f32(bitcast<i32>(P[PR + PV_ORIGIN + 1u])) * 0.0625;
            let now_x = as_f32(sx) - f32(bitcast<i32>(P[view + 6u])) * 0.0625;
            let now_y = as_f32(sy) - f32(bitcast<i32>(P[view + 7u])) * 0.0625;
            // out[0] and out[1] carry the frame's offset, so the motion leaves it out.
            let mx = as_f32(out[0]) + (before_x - now_x);
            let my = as_f32(out[1]) + (before_y - now_y);
            if (mx == mx && my == my) {
                motion = vec3<u32>(bitcast<u32>(mx), bitcast<u32>(my), bitcast<u32>(bq));
            }
        }
    }
    // stage_surface: where the vertex lies in the world and which way its surface faces there.
    let wp = vec3<f32>(as_f32(p.x), as_f32(p.y), as_f32(p.z));
    let WM = item + I_WORLD;
    var world: vec3<f32>;
    for (var c = 0u; c < 3u; c = c + 1u) {
        world[c] = ((wp.x * as_f32(P[WM + c]) + wp.y * as_f32(P[WM + 3u + c])) + wp.z * as_f32(P[WM + 6u + c])) +
                   as_f32(P[WM + 9u + c]);
    }
    var normal = vec2<u32>(0u, 0u);
    let mirror_sign = select(1.0, -1.0, (flags & FLAG_MIRROR) != 0u);
    if (has_normals) {
        let rn = vec3<f32>(as_f32(raw_normal.x), as_f32(raw_normal.y), as_f32(raw_normal.z));
        normal = surface_normal(item, vec3<f32>(rn.x, rn.y * mirror_sign, rn.z), NORMAL_VERTEX);
    } else if (A[B + B_NORMAL_INDICES] != NONE) {
        let address = A[B + B_NORMAL_INDICES] + j;
        let index = (A[address >> 2u] >> ((address & 3u) * 8u)) & 0xffu;
        if (index < NORMAL_TABLE_SIZE) {
            let tn = load3(P[H_NORMAL_TABLE] + index * 3u);
            let table_n = vec3<f32>(as_f32(tn.x), as_f32(tn.y), as_f32(tn.z));
            normal = surface_normal(item, vec3<f32>(table_n.x, table_n.y * mirror_sign, table_n.z), NORMAL_TABLE);
        }
    }
    let id = vec2<u32>(P[item + I_KEY], P[item + I_KEY + 1u]);
    put_surface(v, motion, world, normal, base, id);
    // stage_plane_drop: bit 1 of the flag word drops the triangle that ends at a vertex beyond the
    // planes.
    var dropped = 0u;
    if ((flags & FLAG_PLANE_DROP) != 0u) {
        var at: vec3<u32>;
        for (var c = 0u; c < 3u; c = c + 1u) {
            at[c] = x_add(x_add(x_add(x_mul(p.x, P[WM + c]), x_mul(p.y, P[WM + 3u + c])), x_mul(p.z, P[WM + 6u + c])),
                          P[WM + 9u + c]);
        }
        let PL = X + X_PLANES;
        let first = x_add(x_add(x_add(x_add(x_mul(P[PL], at.x), x_mul(P[PL + 1u], at.y)), x_mul(P[PL + 2u], at.z)),
                                0xbc23d70au),
                          P[PL + 3u]);
        let second_plane = x_add(x_add(x_add(x_mul(P[PL + 4u], at.x), x_mul(P[PL + 5u], at.y)), x_mul(P[PL + 6u], at.z)),
                                 P[PL + 7u]);
        if (!(x_lt(first, ZERO) && x_lt(second_plane, ZERO))) {
            dropped = 2u;
        }
    }
    // stage_facing_drop: the same bit for a vertex whose normal turns away from the direction or from
    // the centre.
    if ((flags & FLAG_FACING_DROP) != 0u) {
        var facing = raw_normal;
        var has_facing = has_normals;
        if (!has_normals && A[B + B_NORMAL_INDICES] != NONE) {
            let address = A[B + B_NORMAL_INDICES] + j;
            let index = (A[address >> 2u] >> ((address & 3u) * 8u)) & 0xffu;
            if (index < NORMAL_TABLE_SIZE) {
                facing = load3(P[H_NORMAL_TABLE] + index * 3u);
                has_facing = true;
            }
        }
        if (has_facing) {
            let FD = X + X_FACING;
            let toward = x_add(x_add(x_mul(facing.x, P[FD]), x_mul(facing.y, P[FD + 1u])), x_mul(facing.z, P[FD + 2u]));
            let centre = x_add(x_add(x_mul(x_sub(P[FD + 4u], p.x), facing.x), x_mul(x_sub(P[FD + 5u], p.y), facing.y)),
                               x_mul(x_sub(P[FD + 6u], p.z), facing.z));
            if (x_lt(toward, ZERO) || x_lt(centre, ZERO)) {
                dropped = 2u;
            }
        }
    }
    F[v] = flag_word | dropped;

    // The second strip: the same vertex with the highlight's color, or with the reflection's
    // coordinates and its constant color. The front face programs of the rigid ADD family turn
    // the mirrored direction itself and write the coordinates with a q of 1.
    if (second != NONE) {
        if (second_kind == 1u) {
            out[6] = highlight;
        } else if (second_kind == 3u) {
            // The second strip of a routine of the six-light program: the coordinates of the second
            // layer, or those of the mirrored direction through the world matrix.
            var u: u32;
            var vv: u32;
            if (program == PROGRAM_SIX_STRIP) {
                u = x_mul(x_add(p.w, P[M + M_SECOND_SCROLL]), P[M + M_SECOND_SCALE]);
                vv = x_mul(x_add(t, P[M + M_SECOND_SCROLL + 1u]), P[M + M_SECOND_SCALE + 1u]);
            } else {
                var e: vec2<u32>;
                for (var k = 0u; k < 2u; k = k + 1u) {
                    e[k] = x_add(x_add(x_mul(mirrored.x, P[WM + k]), x_mul(mirrored.y, P[WM + 3u + k])),
                                 x_mul(mirrored.z, P[WM + 6u + k]));
                }
                u = x_mul(x_mul(x_add(e.x, ONE), HALF), P[M + M_SECOND_SCALE]);
                vv = x_mul(x_mul(x_add(e.y, ONE), HALF), P[M + M_SECOND_SCALE + 1u]);
            }
            let map = M + M_REFLECTION_MAP;
            out[4] = x_add(x_mul(u, P[map]), P[map + 1u]);
            out[5] = x_add(x_mul(vv, P[map + 2u]), P[map + 3u]);
            out[6] = six_second;
        } else {
            let d = select(in_lights, mirrored, front);
            var e = vec2<u32>(d.x, d.y);
            if (P[X + X_ROTATION] != 0u) {
                let Q = X + X_REFLECTION_ROTATION;
                e.x = x_add(x_add(x_mul(P[Q], d.x), x_mul(P[Q + 4u], d.y)), x_mul(P[Q + 8u], d.z));
                e.y = x_add(x_add(x_mul(P[Q + 1u], d.x), x_mul(P[Q + 5u], d.y)), x_mul(P[Q + 9u], d.z));
            }
            let window = X + X_REFLECTION_WINDOW;
            let u = x_add(x_mul(x_mul(x_add(e.x, ONE), HALF), P[window + 1u]), P[window]);
            let vv = x_add(x_mul(x_mul(x_add(e.y, ONE), HALF), P[window + 3u]), P[window + 2u]);
            let map = M + M_REFLECTION_MAP;
            out[4] = x_add(x_mul(u, P[map]), P[map + 1u]);
            out[5] = x_add(x_mul(vv, P[map + 2u]), P[map + 3u]);
            if (front) {
                out[3] = ONE;
            }
            out[6] = P[M + M_REFLECTION_COLOR];
        }
        put_vertex(P[H_VERTICES] + second + i, out);
        put_surface(P[H_VERTICES] + second + i, motion, world, normal, base, id);
    }
}
