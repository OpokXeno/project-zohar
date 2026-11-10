// Presentation of the game target and the overlay.

@group(0) @binding(0) var tex: texture_2d<f32>;
@group(0) @binding(1) var samp: sampler;

struct BlitOut {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
}

@vertex
fn vs_blit(@builtin(vertex_index) index: u32) -> BlitOut {
    // One triangle that covers the viewport.
    var out: BlitOut;
    let x = f32((index << 1u) & 2u);
    let y = f32(index & 2u);
    out.position = vec4f(x * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0);
    out.uv = vec2f(x, y);
    return out;
}

@fragment
fn fs_blit(in: BlitOut) -> @location(0) vec4f {
    return vec4f(textureSample(tex, samp, in.uv).rgb, 1.0);
}

struct Ui {
    window_size: vec4f,
}
@group(1) @binding(0) var<uniform> ui: Ui;

struct UiIn {
    @location(0) position: vec2f,
    @location(1) uv: vec2f,
    @location(2) color: vec4f,
}
struct UiOut {
    @builtin(position) position: vec4f,
    @location(0) uv: vec2f,
    @location(1) color: vec4f,
}

@vertex
fn vs_ui(in: UiIn) -> UiOut {
    var out: UiOut;
    out.position = vec4f(in.position.x / ui.window_size.x * 2.0 - 1.0, 1.0 - in.position.y / ui.window_size.y * 2.0, 0.0, 1.0);
    out.uv = in.uv;
    out.color = in.color;
    return out;
}

@fragment
fn fs_ui(in: UiOut) -> @location(0) vec4f {
    return in.color * textureSample(tex, samp, in.uv);
}
