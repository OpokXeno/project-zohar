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
    shadow: vec4u,         // the receiver's owner
}

// The shadow map of the key light (ZrGpuShadowReceive of zr_gpu.h).
struct ShadowReceive {
    matrix: array<mat4x4f, 4>,
    texel: array<vec4f, 4>, // a texel's size in the world, the normal offset in texels, the depth bias
    direction: vec4f,       // toward the light
    params: vec4f,          // strength, cascades, texels along a side, the share of a shadow of the own object
}

@group(2) @binding(0) var<storage, read> lighting: array<Lighting>;
@group(2) @binding(1) var<uniform> shadow: ShadowReceive;
@group(2) @binding(2) var shadow_map: texture_depth_2d_array;
@group(2) @binding(3) var shadow_owner: texture_2d_array<u32>;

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
const LIGHT_SHADOW_KEY: u32 = 16u;
const LIGHT_SHADOW_DARKEN: u32 = 32u;
const LIGHT_SHADOW_KEY_SHIFT: u32 = 8u;

// The pixel's normal: the interpolated normal of its vertices brought to length 1, or none.
fn lit_normal(in: VertexOutputs) -> vec3f {
    let square = dot(in.normal.xyz, in.normal.xyz);
    if (in.normal.w < 0.75 || !(square > 1e-12)) {
        return vec3f(0.0);
    }
    return in.normal.xyz * inverseSqrt(square);
}

// The share of the key light that reaches the point p of a surface facing n: the first cascade that
// holds the point, compared with the 4 x 4 texels around it and weighted as a 3 x 3 filter of
// bilinear comparisons, with the point moved along its normal by a part of a texel that grows as
// the surface turns away from the light and the depth moved toward the light by the cascade's bias.
// A texel whose caster is the receiver's own object (owner, 0 for none) keeps the share self of its
// shadow. 1 outside every cascade.
fn shadow_visibility(p: vec3f, n: vec3f, owner: u32) -> f32 {
    let count = u32(shadow.params.y);
    let size = shadow.params.z;
    let facing = clamp(dot(n, shadow.direction.xyz), 0.0, 1.0);
    let turned = sqrt(max(1.0 - facing * facing, 0.0));
    for (var k = 0u; k < min(count, 4u); k = k + 1u) {
        let texel = shadow.texel[k];
        let q = shadow.matrix[k] * vec4f(p + n * (texel.x * texel.y * (0.25 + turned)), 1.0);
        let uv = vec2f(q.x * 0.5 + 0.5, 0.5 - q.y * 0.5);
        let margin = 3.0 / size;
        if (any(uv < vec2f(margin)) || any(uv > vec2f(1.0 - margin)) || q.z > 1.0) {
            continue;
        }
        let depth = q.z - texel.z;
        let at = uv * size - vec2f(0.5);
        let base = vec2i(floor(at));
        let f = at - floor(at);
        let wx = array<f32, 4>(1.0 - f.x, 1.0, 1.0, f.x);
        let wy = array<f32, 4>(1.0 - f.y, 1.0, 1.0, f.y);
        var sum = 0.0;
        for (var y = 0; y < 4; y = y + 1) {
            for (var x = 0; x < 4; x = x + 1) {
                let at = base + vec2i(x - 1, y - 1);
                let stored = textureLoad(shadow_map, at, i32(k), 0);
                let own = owner != 0u && textureLoad(shadow_owner, at, i32(k), 0).x == owner;
                let dark = select(1.0, shadow.params.w, own);
                sum = sum + select(wx[x] * wy[y] * (1.0 - dark), wx[x] * wy[y], depth <= stored);
            }
        }
        return sum / 9.0;
    }
    return 1.0;
}

// The red, green and blue of the draw's program at one pixel, before the clamp. vis: the share of
// the key light the shadow map lets through (ZR_GPU_LIGHT_SHADOW_KEY).
fn lit_rgb(i: u32, n: vec3f, p: vec3f, c: vec3f, vis: f32) -> vec3f {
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
    var w = vec3f(max(dot(n, lighting[i].direction[0].xyz), 0.0), max(dot(n, lighting[i].direction[1].xyz), 0.0),
                  max(dot(n, lighting[i].direction[2].xyz), 0.0));
    var key = vec3f(1.0);
    if ((flags & LIGHT_SHADOW_KEY) != 0u) {
        key[min((flags >> LIGHT_SHADOW_KEY_SHIFT) & 3u, 2u)] = vis;
        w = w * key;
    }
    let sum = (w.x * lighting[i].color[0].rgb + w.y * lighting[i].color[1].rgb) + w.z * lighting[i].color[2].rgb;
    let diffuse = sum * lighting[i].material.rgb + lighting[i].ambient.rgb;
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
    var power = vec3f(0.0);
    for (var k = 0u; k < 3u; k = k + 1u) {
        var q = max(dot(m, lighting[i].direction[k].xyz), 0.0);
        for (var step = 0u; step < lighting[i].modes.w; step = step + 1u) {
            q = q * q;
        }
        power[k] = q;
    }
    if ((flags & LIGHT_SHADOW_KEY) != 0u) {
        power = power * key;
    }
    let shine = (power.x * lighting[i].color[0].rgb + power.y * lighting[i].color[1].rgb) +
                power.z * lighting[i].color[2].rgb;
    let s = lighting[i].specular.rgb;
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
        return (points + min(shine * s, vec3f(1.0)) * 128.0) + diffuse * c;
    }
    if (add_rigid && program == LIGHT_PROGRAM_HIGHLIGHT) {
        return (points + shine * s * c) + min(diffuse, vec3f(1.0)) * c;
    }
    if (add_rigid && program == LIGHT_PROGRAM_REFLECTION) {
        let lit = min(min(diffuse * c, vec3f(255.0)), vec3f(128.0));
        return (points + min(shine * s, vec3f(1.0)) * 128.0) + lit;
    }
    if (program == LIGHT_PROGRAM_TWO_STRIPS) {
        return points + diffuse * c;
    }
    // The highlight and reflection programs of ENV, PLAIN and ADD_ENV.
    let lit = min(diffuse * c, vec3f(255.0));
    var shined = shine * s * c;
    if (program == LIGHT_PROGRAM_REFLECTION) {
        shined = shine * s * 128.0;
    }
    if ((flags & LIGHT_ADD_SKINNED) != 0u) {
        return (points + shined) + lit;
    }
    return lit + shined;
}

// The vertex data of draw_color with the color of the pixel's light in place of the vertices'.
fn lit_vertex(in: VertexOutputs) -> VertexOut {
    let c = in.base.rgb * 255.0;
    // The plane of the triangle, outside the branches, where the derivatives are defined.
    let plane = cross(dpdy(in.world), dpdx(in.world));
    let record = lighting[draw.light.x];
    let n = lit_normal(in);
    // The shadow: at the surface's own normal, or where the vertices have none at the plane of the
    // triangle, which faces the camera.
    var vis = 1.0;
    var facing_n = n;
    if ((record.modes.y & (LIGHT_SHADOW_KEY | LIGHT_SHADOW_DARKEN)) != 0u) {
        let square = dot(plane, plane);
        if (dot(n, n) == 0.0 && square > 0.0 && square < 3.0e38) {
            facing_n = plane * inverseSqrt(square);
        }
        vis = shadow_visibility(in.world, facing_n, record.shadow.x);
    }
    var rgb = in.color.rgb * 255.0;
    if (record.modes.x != LIGHT_PROGRAM_SHADE) {
        rgb = clamp(lit_rgb(draw.light.x, n, in.world, c, vis), vec3f(0.0), vec3f(255.0));
    }
    if ((record.modes.y & LIGHT_SHADOW_DARKEN) != 0u) {
        // Only where the surface faces the light: a surface turned away has none of it to lose.
        let toward = smoothstep(0.0, 0.2, dot(facing_n, shadow.direction.xyz));
        rgb = rgb * (1.0 - shadow.params.x * (1.0 - vis) * toward);
    }
    let color = vec4f(clamp(rgb, vec3f(0.0), vec3f(255.0)) / 255.0, in.color.a);
    return VertexOut(in.position, in.uv, color, in.fog);
}

// The color before light of a pixel lit here (the base color output): c times M.
fn lit_base(in: VertexOutputs) -> vec3f {
    return in.base.rgb * 255.0 * lighting[draw.light.x].material.rgb;
}

@fragment
fn fs_lit(in: VertexOutputs) -> @location(0) vec4f {
    return draw_color(lit_vertex(in));
}
