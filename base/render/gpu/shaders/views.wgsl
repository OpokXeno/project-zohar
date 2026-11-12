// The debug views of the picture: passes over a whole target that turn the depth buffer or the
// counts of the overdraw view into a picture for a person. The source is read texel by texel,
// one texel per pixel of a target of the same size.

struct Resolve {
    a: vec4f, // depth: mode (0 raw, 1 linear, 2 the depth packed in red, green, blue), k, c. heat: the count shown white
    b: vec4f, // depth: the value shown white, the value shown black
}

@group(0) @binding(0) var<uniform> resolve: Resolve;
@group(0) @binding(1) var depth_source: texture_2d<f32>; // the depth aspect, read as a float

@vertex
fn vs_full(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
    // One triangle that covers the target.
    let x = f32((index << 1u) & 2u) * 2.0 - 1.0;
    let y = f32(index & 2u) * 2.0 - 1.0;
    return vec4f(x, y, 0.0, 1.0);
}

@fragment
fn fs_depth(@builtin(position) position: vec4f) -> @location(0) vec4f {
    // The device stores the depth as D / 2^24, D on the original's 24-bit scale, larger nearer.
    let depth = floor(textureLoad(depth_source, vec2i(position.xy), 0).r * 16777216.0 + 0.5);
    if (resolve.a.x > 1.5) {
        // The depth itself in red, green and blue, for a read back.
        let high = floor(depth / 65536.0);
        let middle = floor((depth - high * 65536.0) / 256.0);
        let low = depth - high * 65536.0 - middle * 256.0;
        return vec4f(high / 255.0, middle / 255.0, low / 255.0, 1.0);
    }
    if (depth < 0.5) {
        return vec4f(0.0, 0.0, 0.18, 1.0); // nothing drawn here: the cleared depth
    }
    var value = depth;
    if (resolve.a.x > 0.5) {
        // The distance along the view, from the projection: w = k / (D - c).
        let below = depth - resolve.a.z;
        value = select(1.0e30, resolve.a.y / below, abs(below) > 1.0e-6);
    }
    let span = resolve.b.y - resolve.b.x;
    let t = clamp(select(0.0, (value - resolve.b.x) / span, abs(span) > 1.0e-30), 0.0, 1.0);
    let grey = 1.0 - t;
    return vec4f(grey, grey, grey, 1.0);
}

@group(0) @binding(2) var count_source: texture_2d<f32>;

@fragment
fn fs_heat(@builtin(position) position: vec4f) -> @location(0) vec4f {
    // The overdraw view adds 1/255 to red for every pixel a draw writes.
    let count = floor(textureLoad(count_source, vec2i(position.xy), 0).r * 255.0 + 0.5);
    if (count < 0.5) {
        return vec4f(0.0, 0.0, 0.0, 1.0);
    }
    // Blue for one draw, then cyan, green, yellow and red, white at the given count and above.
    let t = clamp((count - 1.0) / max(resolve.a.x - 1.0, 1.0), 0.0, 1.0);
    var stops = array<vec3f, 6>(vec3f(0.1, 0.15, 0.7), vec3f(0.0, 0.7, 0.9), vec3f(0.1, 0.8, 0.2),
                                vec3f(0.95, 0.9, 0.1), vec3f(0.95, 0.15, 0.1), vec3f(1.0, 1.0, 1.0));
    let at = t * 5.0;
    let i = min(u32(at), 4u);
    return vec4f(mix(stops[i], stops[i + 1u], at - f32(i)), 1.0);
}
