// The vertex stage of the scene renderer on the graphics card: the triangle pass.
//
// One invocation per vertex that the vertex pass wrote. The vertex that ends a triangle of its
// strip writes the triangle's three indices, or three times its own index (a degenerate
// triangle, which draws nothing) when the triangle is dropped: one of its three vertices is
// outside the clip volume, or the face test marked it (stage_assemble of zr_scene.cpp). The
// runs lie one after another, so the triangles of run r start 2 (r + 1) places before the
// index of their last vertex. The kept triangles keep the order of the processor's list.

@group(0) @binding(0) var<storage, read> P: array<u32>;
@group(0) @binding(1) var<storage, read> F: array<u32>;
@group(0) @binding(2) var<storage, read_write> I: array<u32>;

const H_VERTICES: u32 = 5u;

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
    let t = v - 2u * ((f >> 3u) + 1u);
    let dropped = (((f | F[v - 1u] | F[v - 2u]) & 1u) | (f & 2u)) != 0u;
    I[t * 3u] = select(v - 2u, v, dropped);
    I[t * 3u + 1u] = select(v - 1u, v, dropped);
    I[t * 3u + 2u] = v;
}
