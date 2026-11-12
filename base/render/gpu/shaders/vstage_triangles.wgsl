// The vertex stage of the scene renderer on the graphics card: the triangle pass.
//
// One invocation per vertex that the vertex pass wrote. The vertex that ends a triangle of its
// strip writes the triangle's three indices, or three times its own index (a degenerate
// triangle, which draws nothing) when the triangle is dropped: one of its three vertices is
// outside the clip volume, or the face test of a pass that draws one side rejects it
// (stage_face_test and stage_assemble of zr_scene.cpp). The face test takes the stored face
// normal of the vertex, or the cross product of the last three positions after the shape blend
// and the joints (written by the vertex pass), with the sign alternating along the strip, and
// dots it with the direction to the camera as (x + z) + y. The runs lie one after another, so
// the triangles of run r start 2 (r + 1) places before the index of their last vertex. The kept
// triangles keep the order of the processor's list.
//
// The x_ operations come from the same set as the vertex pass's, placed before this text.

@group(0) @binding(0) var<storage, read> P: array<u32>;
@group(0) @binding(1) var<storage, read> A: array<u32>;
@group(0) @binding(2) var<storage, read> F: array<u32>;
@group(0) @binding(3) var<storage, read> W: array<u32>;
@group(0) @binding(4) var<storage, read_write> I: array<u32>;

const H_ITEMS: u32 = 1u;
const H_RUNS: u32 = 2u;
const H_VERTICES: u32 = 5u;
const ITEM_WORDS: u32 = 64u;
const I_FLAGS: u32 = 17u;
const I_CAMERA: u32 = 56u;
const RUN_WORDS: u32 = 20u;
const R_ITEM: u32 = 0u;
const R_FIRST: u32 = 2u;
const R_FACE_NORMALS: u32 = 8u;
const R_FACE_MODE: u32 = 17u; // 0 none, 1 the stored face normals, 2 from the positions
const ZERO: u32 = 0u;
const ONE: u32 = 0x3f800000u;

fn position(v: u32) -> vec3<u32> {
    return vec3<u32>(W[v * 3u], W[v * 3u + 1u], W[v * 3u + 2u]);
}

// stage_face_test for the triangle that ends at vertex v, the i-th of its run: true when the
// pass does not draw it.
fn face_skip(R: u32, v: u32, i: u32) -> bool {
    let item = P[H_ITEMS] + P[R + R_ITEM] * ITEM_WORDS;
    var normal: vec3<u32>;
    let p2 = position(v);
    if (P[R + R_FACE_MODE] == 2u) {
        let p0 = position(v - 2u);
        let p1 = position(v - 1u);
        let a = vec3<u32>(x_sub(p1.x, p0.x), x_sub(p1.y, p0.y), x_sub(p1.z, p0.z));
        let b = vec3<u32>(x_sub(p2.x, p0.x), x_sub(p2.y, p0.y), x_sub(p2.z, p0.z));
        let sign = select(0xbf800000u, ONE, (i & 1u) != 0u);
        normal.x = x_mul(sign, x_sub(x_mul(a.y, b.z), x_mul(a.z, b.y)));
        normal.y = x_mul(sign, x_sub(x_mul(a.z, b.x), x_mul(a.x, b.z)));
        normal.z = x_mul(sign, x_sub(x_mul(a.x, b.y), x_mul(a.y, b.x)));
    } else {
        let fo = P[R + R_FACE_NORMALS] + i * 3u;
        normal = vec3<u32>(A[fo], A[fo + 1u], A[fo + 2u]);
    }
    let c = item + I_CAMERA;
    let t = vec3<u32>(x_sub(P[c], p2.x), x_sub(P[c + 1u], p2.y), x_sub(P[c + 2u], p2.z));
    let product = x_add(x_add(x_mul(normal.x, t.x), x_mul(normal.z, t.z)), x_mul(normal.y, t.y));
    let front = x_lt(product, ZERO);
    let front_pass = ((P[item + I_FLAGS] >> 2u) & 3u) == 1u;
    return select(front, !front, front_pass);
}

@compute @workgroup_size(64)
fn triangle_pass(@builtin(global_invocation_id) gid: vec3<u32>, @builtin(num_workgroups) groups: vec3<u32>) {
    let v = gid.x + gid.y * groups.x * 64u;
    if (v >= P[H_VERTICES]) {
        return;
    }
    let f = F[v];
    if ((f & 4u) == 0u) {
        return;
    }
    let run = f >> 3u;
    let t = v - 2u * (run + 1u);
    var dropped = ((f | F[v - 1u] | F[v - 2u]) & 1u) != 0u;
    if (!dropped) {
        let R = P[H_RUNS] + run * RUN_WORDS;
        if (P[R + R_FACE_MODE] != 0u) {
            dropped = face_skip(R, v, v - P[R + R_FIRST]);
        }
    }
    I[t * 3u] = select(v - 2u, v, dropped);
    I[t * 3u + 1u] = select(v - 1u, v, dropped);
    I[t * 3u + 2u] = v;
}
