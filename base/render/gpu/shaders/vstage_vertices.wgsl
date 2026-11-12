// The vertex stage of the scene renderer on the graphics card: the vertex pass.
//
// One invocation per vertex of every run that the frame gives to the card, the runs one after
// another. The strips of map blocks are short (a few vertices), so a workgroup spans several
// runs: the group table names the run that holds the group's first vertex, and each invocation
// walks from there to its own run. The runs of one item share their program, so the branches
// on it are mostly the same within a group.
//
// The pass follows base/render/services/zr_scene.cpp step by step: stage_positions (the clip
// product and test, the divide, the screen position in sixteenths, the depth, s, t, q, the fog
// byte), vertex_program for the PLAIN family's vertex color and light programs, and
// stage_face_test. Each x_ call is one operation of the C++ code, in its order. The x_
// functions come from one of two sets placed before this text: vstage_integer.wgsl (the
// processor's operations in integer arithmetic, bit for bit) or vstage_native.wgsl (the card's
// own floats). Every value is held as its 32-bit pattern.
//
// Output per vertex: the device vertex of zr_frame.cpp's convert (x / 16, y / 16, z, q, u, v,
// the color bytes, fog / 255), all zero for a vertex outside the clip volume as the processor's
// stage leaves it, and a flag word for the triangle pass: bit 0 outside the clip volume, bit 1
// dropped by the face test, bit 2 the vertex ends a triangle, the run's index from bit 3 on.

@group(0) @binding(0) var<storage, read> P: array<u32>;
@group(0) @binding(1) var<storage, read> A: array<u32>;
@group(0) @binding(2) var<storage, read_write> V: array<u32>;
@group(0) @binding(3) var<storage, read_write> F: array<u32>;

// The header of P: where each table starts, in words.
const H_VIEWS: u32 = 0u;
const H_ITEMS: u32 = 1u;
const H_RUNS: u32 = 2u;
const H_GROUPS: u32 = 3u;
const H_VERTICES: u32 = 5u;
const H_FOG: u32 = 6u;
const H_RUN_COUNT: u32 = 7u;

// A view: screen scale x, y, z, screen offset x, y, z, the draw origin in sixteenths.
const VIEW_WORDS: u32 = 8u;
// An item.
const ITEM_WORDS: u32 = 64u;
const I_CLIP: u32 = 0u;
const I_VIEW: u32 = 16u;
const I_FLAGS: u32 = 17u; // bit 0 lit, bit 1 no fog, bits 2 and 3 the sides
const I_SCROLL: u32 = 18u;
const I_FOG: u32 = 20u;
const I_MULTIPLY: u32 = 24u;
const I_DIRECTION: u32 = 28u;
const I_COLOR: u32 = 40u;
const I_AMBIENT: u32 = 52u;
const I_CAMERA: u32 = 56u;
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
const R_FACE_NORMALS: u32 = 8u;
const R_MATERIAL: u32 = 9u;
const R_MAP: u32 = 13u; // u scale, u offset, v scale, v offset
const R_FACE_MODE: u32 = 17u; // 0 none, 1 the stored face normals, 2 from the positions

const NONE: u32 = 0xffffffffu;
const ZERO: u32 = 0u;
const ONE: u32 = 0x3f800000u;

fn pos(at: u32, i: u32, k: u32) -> u32 {
    return A[at + i * 4u + k];
}

// ((m0 p0 + m4 p1) + m8 p2) + m12 of stage_positions, for lane j of the item's clip matrix.
fn clip_row(item: u32, j: u32, x: u32, y: u32, z: u32) -> u32 {
    let m = item + I_CLIP;
    return x_add(x_add(x_add(x_mul(P[m + j], x), x_mul(P[m + 4u + j], y)), x_mul(P[m + 8u + j], z)), P[m + 12u + j]);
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
    let item = P[H_ITEMS] + P[R + R_ITEM] * ITEM_WORDS;
    let view = P[H_VIEWS] + P[item + I_VIEW] * VIEW_WORDS;
    let flags = P[item + I_FLAGS];
    let out = (P[R + R_FIRST] + i) * 8u;
    let at = P[R + R_POSITIONS];
    let px = pos(at, i, 0u);
    let py = pos(at, i, 1u);
    let pz = pos(at, i, 2u);
    let ps = pos(at, i, 3u);

    // stage_face_test: the triangle that ends at this vertex.
    var skip = 0u;
    let face_mode = P[R + R_FACE_MODE];
    if (face_mode != 0u && i >= 2u) {
        var n0 = ZERO;
        var n1 = ZERO;
        var n2 = ZERO;
        if (face_mode == 2u) {
            let a0 = x_sub(pos(at, i - 1u, 0u), pos(at, i - 2u, 0u));
            let a1 = x_sub(pos(at, i - 1u, 1u), pos(at, i - 2u, 1u));
            let a2 = x_sub(pos(at, i - 1u, 2u), pos(at, i - 2u, 2u));
            let b0 = x_sub(px, pos(at, i - 2u, 0u));
            let b1 = x_sub(py, pos(at, i - 2u, 1u));
            let b2 = x_sub(pz, pos(at, i - 2u, 2u));
            let sign = select(0xbf800000u, ONE, (i & 1u) != 0u);
            n0 = x_mul(sign, x_sub(x_mul(a1, b2), x_mul(a2, b1)));
            n1 = x_mul(sign, x_sub(x_mul(a2, b0), x_mul(a0, b2)));
            n2 = x_mul(sign, x_sub(x_mul(a0, b1), x_mul(a1, b0)));
        } else {
            let fo = P[R + R_FACE_NORMALS] + i * 3u;
            n0 = A[fo];
            n1 = A[fo + 1u];
            n2 = A[fo + 2u];
        }
        let t0 = x_sub(P[item + I_CAMERA], px);
        let t1 = x_sub(P[item + I_CAMERA + 1u], py);
        let t2 = x_sub(P[item + I_CAMERA + 2u], pz);
        let product = x_add(x_add(x_mul(n0, t0), x_mul(n2, t2)), x_mul(n1, t1));
        let front = x_lt(product, ZERO);
        let front_pass = ((flags >> 2u) & 3u) == 1u;
        skip = select(select(0u, 1u, front), select(1u, 0u, front), front_pass);
    }
    let ends_triangle = select(0u, 4u, i >= 2u);
    let flag_word = (skip << 1u) | ends_triangle | (run_index << 3u);

    // stage_positions.
    let x = clip_row(item, 0u, px, py, pz);
    let y = clip_row(item, 1u, px, py, pz);
    let z = clip_row(item, 2u, px, py, pz);
    let w = clip_row(item, 3u, px, py, pz);
    let limit = x_abs(w);
    let inside = x_le(x_abs(x), limit) && x_le(x_abs(y), limit) && x_le(x_abs(z), limit) && x_gt(limit, ZERO);
    if (!inside) {
        for (var k = 0u; k < 8u; k = k + 1u) {
            V[out + k] = 0u;
        }
        F[P[R + R_FIRST] + i] = flag_word | 1u;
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
    let s = x_add(ps, P[item + I_SCROLL]);
    let t = x_add(A[P[R + R_TEX_T] + i], P[item + I_SCROLL + 1u]);
    let vs = x_add(x_mul(s, P[R + R_MAP]), P[R + R_MAP + 1u]);
    let vt = x_add(x_mul(t, P[R + R_MAP + 2u]), P[R + R_MAP + 3u]);
    var fog_byte = 255u;
    if (((flags >> 1u) & 1u) == 0u) {
        var fog = x_add(P[item + I_FOG + 2u], x_mul(P[item + I_FOG + 3u], q));
        if (x_lt(fog, P[item + I_FOG])) {
            fog = P[item + I_FOG];
        }
        if (x_gt(fog, P[item + I_FOG + 1u])) {
            fog = P[item + I_FOG + 1u];
        }
        fog_byte = x_clamp_byte(fog);
    }

    // vertex_color.
    var c: array<u32, 4>;
    let kind = P[R + R_COLOR_KIND];
    if (kind == 1u) {
        let co = P[R + R_COLORS] + i * 4u;
        for (var k = 0u; k < 4u; k = k + 1u) {
            c[k] = A[co + k];
        }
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
        for (var k = 0u; k < 4u; k = k + 1u) {
            c[k] = 0x43000000u; // 128
        }
    }

    // vertex_program: the vertex color program, or the light program without point lights.
    let byte_limit = 0x437f0000u; // 255
    var rgba = 0u;
    if ((flags & 1u) == 0u) {
        for (var k = 0u; k < 3u; k = k + 1u) {
            rgba = rgba | (x_color_byte(x_add(x_mul(c[k], P[item + I_MULTIPLY + k]), ZERO), byte_limit) << (k * 8u));
        }
        rgba = rgba | (x_color_byte(x_mul(c[3], P[item + I_MULTIPLY + 3u]), byte_limit) << 24u);
    } else {
        var weight: array<u32, 3>;
        weight[0] = ZERO;
        weight[1] = ZERO;
        weight[2] = ZERO;
        let no = P[R + R_NORMALS];
        if (no != NONE) {
            let nb = no + i * 3u;
            for (var k = 0u; k < 3u; k = k + 1u) {
                let L = item + I_DIRECTION + k * 4u;
                let d = x_add(x_add(x_mul(A[nb], P[L]), x_mul(A[nb + 1u], P[L + 1u])), x_mul(A[nb + 2u], P[L + 2u]));
                weight[k] = select(ZERO, d, x_gt(d, ZERO));
            }
        }
        for (var k = 0u; k < 3u; k = k + 1u) {
            let C = item + I_COLOR;
            let sum = x_add(x_add(x_mul(weight[0], P[C + k]), x_mul(weight[1], P[C + 4u + k])),
                            x_mul(weight[2], P[C + 8u + k]));
            let diffuse = x_add(x_mul(sum, P[R + R_MATERIAL + k]), P[item + I_AMBIENT + k]);
            rgba = rgba | (x_color_byte(x_add(ZERO, x_mul(diffuse, c[k])), byte_limit) << (k * 8u));
        }
        rgba = rgba | (x_color_byte(x_mul(P[R + R_MATERIAL + 3u], c[3]), 0x43000000u) << 24u);
    }

    // The device vertex of convert: x / 16 and y / 16 are exact, as is the depth's float.
    V[out] = x_mul(x_from_i32(vx), 0x3d800000u);
    V[out + 1u] = x_mul(x_from_i32(vy), 0x3d800000u);
    V[out + 2u] = x_from_i32(vz);
    V[out + 3u] = q;
    V[out + 4u] = vs;
    V[out + 5u] = vt;
    V[out + 6u] = rgba;
    V[out + 7u] = P[P[H_FOG] + fog_byte];
    F[P[R + R_FIRST] + i] = flag_word;
}
