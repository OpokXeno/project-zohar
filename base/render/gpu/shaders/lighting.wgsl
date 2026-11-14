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
}

@group(2) @binding(0) var<storage, read> lighting: array<Lighting>;

const LIGHT_PROGRAM_LIGHT: u32 = 0u;
const LIGHT_PROGRAM_HIGHLIGHT: u32 = 1u;
const LIGHT_PROGRAM_TWO_STRIPS: u32 = 2u;
const LIGHT_PROGRAM_REFLECTION: u32 = 3u;
const LIGHT_PROGRAM_HIGHLIGHT_STRIP: u32 = 4u;
const LIGHT_POINTS: u32 = 1u;
const LIGHT_ADD_RIGID: u32 = 2u;
const LIGHT_ADD_SKINNED: u32 = 4u;
const LIGHT_FRONT: u32 = 8u;

// The pixel's normal: the interpolated normal of its vertices brought to length 1, or none.
fn lit_normal(in: VertexOutputs) -> vec3f {
    let square = dot(in.normal.xyz, in.normal.xyz);
    if (in.normal.w < 0.75 || !(square > 1e-12)) {
        return vec3f(0.0);
    }
    return in.normal.xyz * inverseSqrt(square);
}

// The red, green and blue of the draw's program at one pixel, before the clamp.
fn lit_rgb(i: u32, n: vec3f, p: vec3f, c: vec3f) -> vec3f {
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
    let rgb = lit_rgb(draw.light.x, lit_normal(in), in.world, in.base.rgb * 255.0);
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
