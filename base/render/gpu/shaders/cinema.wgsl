// Optional cinematic HDR post-processing passes (zr_cinema.cpp): volumetric light shafts, physical
// HDR depth-of-field bokeh, and compact anamorphic lens flare. Each program is a section of this
// file, from the line that names it (four dashes, the word program and its name) to the next such
// line, placed after the shared header before the first section. All programs share uniform block 0
// (ZR_GPU_IMAGE_UNIFORM_BYTES = 16 vec4f) and linear clamp sampler at 1.

struct Params {
    p: array<vec4f, 16>,
}
@group(0) @binding(0) var<uniform> u: Params;
@group(0) @binding(1) var linear_clamp: sampler;

struct ImageOut {
    @builtin(position) position: vec4f,
}

@vertex
fn vs_image(@builtin(vertex_index) index: u32) -> ImageOut {
    var out: ImageOut;
    let x = f32((index << 1u) & 2u);
    let y = f32(index & 2u);
    out.position = vec4f(x * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0);
    return out;
}

const PI: f32 = 3.14159265;
const TAU: f32 = 6.28318530;

// Interleaved gradient noise (Jimenez 2014): 0 to 1.
fn gradient_noise(p: vec2f) -> f32 {
    return fract(52.9829189 * fract(dot(floor(p), vec2f(0.06711056, 0.00583715))));
}

fn luma_rec709(c: vec3f) -> f32 {
    return dot(c, vec3f(0.2126, 0.7152, 0.0722));
}

fn finite_clamp(v: f32, hi: f32) -> f32 {
    if (!(v >= 0.0) || !(v < hi)) {
        return select(0.0, hi, v >= hi);
    }
    return v;
}

fn sanitize_rgb(c: vec3f) -> vec3f {
    return vec3f(finite_clamp(c.r, 64.0), finite_clamp(c.g, 64.0), finite_clamp(c.b, 64.0));
}

fn sanitize_alpha(a: f32) -> f32 {
    return finite_clamp(a, 1.0);
}

// Extended sRGB <-> linear light conversions (handles HDR values > 1.0 smoothly) so additive
// volumetric scattering and lens flare operate physically without lifting dark shadows.
fn srgb_to_linear_c(c: f32) -> f32 {
    let x = max(c, 0.0);
    return select(pow((x + 0.055) / 1.055, 2.4), x / 12.92, x <= 0.04045);
}

fn linear_to_srgb_c(c: f32) -> f32 {
    let x = max(c, 0.0);
    return select(1.055 * pow(x, 1.0 / 2.4) - 0.055, x * 12.92, x <= 0.0031308);
}

fn srgb_to_linear_ext(c: vec3f) -> vec3f {
    return vec3f(srgb_to_linear_c(c.r), srgb_to_linear_c(c.g), srgb_to_linear_c(c.b));
}

fn linear_to_srgb_ext(c: vec3f) -> vec3f {
    return vec3f(linear_to_srgb_c(c.r), linear_to_srgb_c(c.g), linear_to_srgb_c(c.b));
}

// Linear view distance from stored reversed-Z depth (D / 2^24): k / (D - c), 0 for sky/far.
fn view_distance(stored: f32, k: f32, c: f32) -> f32 {
    let d = stored * 16777216.0 - c;
    if (abs(d) < 1e-3) {
        return 0.0;
    }
    let z = k / d;
    return select(0.0, z, z > 0.0);
}

// View-space position at target pixel t and linear distance z: x right, y up, camera looks along -z.
fn view_point(t: vec2f, z: f32, centre: vec2f, pixel: vec2f) -> vec3f {
    return vec3f((t.x - centre.x) * pixel.x * z, -(t.y - centre.y) * pixel.y * z, -z);
}

// Target pixel coordinates of a view-space point in front of the camera.
fn view_pixel(v: vec3f, centre: vec2f, pixel: vec2f) -> vec2f {
    let z = max(-v.z, 1e-6);
    return vec2f(v.x / (pixel.x * z) + centre.x, -v.y / (pixel.y * z) + centre.y);
}

// Henyey-Greenstein phase function for forward atmospheric scattering.
fn hg_phase(cos_theta: f32, g: f32) -> f32 {
    let g2 = g * g;
    let denom = max(1.0 + g2 - 2.0 * g * cos_theta, 1e-4);
    return (1.0 - g2) / (4.0 * PI * denom * sqrt(denom));
}

// Physical thin-lens Circle of Confusion in half-res pixels (far background only, >= 0).
// Controlled characters, mechas, near-camera geometry, nearby speakers, and everything within
// max(f_dist * 2.2, f_dist + 3.0, 4.5) stay 100% razor sharp; blur ramps gently only in the
// distant background so close-up cutscenes never blur nearby subjects or walls right behind them.
fn signed_coc(z: f32, focus_dist: f32, max_coc: f32, aperture_scale: f32, strength: f32) -> f32 {
    if (strength <= 1e-4 || focus_dist <= 1e-3) {
        return 0.0;
    }
    if (z <= 0.0) {
        // Sky / far background: softly blurred when focusing on near or mid-range subjects.
        let sky_fade = 1.0 - smoothstep(14.0, 38.0, focus_dist);
        return max_coc * 0.55 * sky_fade * strength;
    }
    let f_dist = max(focus_dist, 0.20);
    let sharp_end = max(max(f_dist * 2.2, f_dist + 3.0), 4.5);
    if (z <= sharp_end) {
        return 0.0;
    }
    let excess = (z - sharp_end) / max(z, 1.0);
    return clamp(excess * aperture_scale * strength, 0.0, max_coc);
}

// ---- shared cinema_shadow
// The cascaded shadow map of the key light, bound at group 1 by zr_gpu_image_program_create_shadowed.
struct ShadowReceive {
    matrix: array<mat4x4f, 4>,
    texel: array<vec4f, 4>,
    direction: vec4f,
    view: vec4f,
    fade: vec4f,
    params: vec4f,
    floors: array<vec4f, 64>,
}
@group(1) @binding(1) var<uniform> shadow: ShadowReceive;
@group(1) @binding(2) var shadow_map: texture_depth_2d_array;
@group(1) @binding(3) var shadow_owner: texture_2d_array<u32>;
@group(1) @binding(4) var shadow_sampler: sampler;
@group(1) @binding(5) var shadow_tiles: texture_2d_array<f32>;
@group(1) @binding(6) var shadow_tile_owners: texture_2d_array<u32>;
@group(1) @binding(7) var shadow_compare: sampler_comparison;

fn vol_shadow_lit(p_world: vec3f) -> f32 {
    let count = min(u32(shadow.params.y), 4u);
    let size = max(shadow.params.z, 1.0);
    let margin = 2.0 / size;
    for (var k = 0u; k < count; k = k + 1u) {
        let q = shadow.matrix[k] * vec4f(p_world, 1.0);
        let uv = vec2f(q.x * 0.5 + 0.5, 0.5 - q.y * 0.5);
        if (all(uv >= vec2f(margin)) && all(uv <= vec2f(1.0 - margin)) && q.z > 0.0 && q.z < 1.0) {
            let depth = q.z - shadow.texel[k].z * 2.0;
            // shadow_compare uses Greater: returns 1 when in shadow, 0 when lit.
            return 1.0 - textureSampleCompareLevel(shadow_map, shadow_compare, uv, k, depth);
        }
    }
    return 0.0;
}

// ---- program volumetric_shadowed
// Quarter-res volumetric raymarch against the active cascaded shadow map with Henyey-Greenstein
// phase scattering. Out: (scatter.rgb, linear_depth).
// p[0]: (k, c, full_w, full_h)
// p[1]: (centre.x, centre.y, pixel.x, pixel.y)
// p[2]: (region.x0, region.y0, region.x1, region.y1)
// p[3]: (light_dir_view.xyz, steps)
// p[4]: (light_color.rgb, frame_phase)
// p[5..7]: camera-to-world 3x4 rows
// p[8]: (max_dist, intensity, anisotropy_g, 0)
@group(0) @binding(2) var src_color: texture_2d<f32>;
@group(0) @binding(3) var depth_full: texture_2d<f32>;

@fragment
fn volumetric_shadowed(in: ImageOut) -> @location(0) vec4f {
    let q = vec2i(floor(in.position.xy));
    let full_size = vec2i(u.p[0].zw);
    let at = clamp(q * 4 + vec2i(2), vec2i(0), full_size - vec2i(1));
    let t = vec2f(at) + 0.5;
    let stored = textureLoad(depth_full, at, 0).r;
    let z = view_distance(stored, u.p[0].x, u.p[0].y);
    let z_store = finite_clamp(z, 65000.0);
    if (t.x < u.p[2].x || t.y < u.p[2].y || t.x > u.p[2].z || t.y > u.p[2].w) {
        return vec4f(0.0, 0.0, 0.0, z_store);
    }

    let uv = t / u.p[0].zw;
    let bg_luma = luma_rec709(sanitize_rgb(textureSampleLevel(src_color, linear_clamp, uv, 0.0).rgb));
    // Gate pure black unrendered sky/letterbox voids so dark cutscenes stay pitch black.
    if (z <= 0.0 && bg_luma < 0.015) {
        return vec4f(0.0, 0.0, 0.0, 0.0);
    }

    let rd_view = normalize(view_point(t, 1.0, u.p[1].xy, u.p[1].zw));
    let max_dist = u.p[8].x;
    let ray_dist = z / max(-rd_view.z, 1e-4);
    let t_max = select(min(ray_dist, max_dist), max_dist, z <= 0.0);
    let cam_world = vec3f(u.p[5].w, u.p[6].w, u.p[7].w);
    let rd_world = vec3f(dot(u.p[5].xyz, rd_view), dot(u.p[6].xyz, rd_view), dot(u.p[7].xyz, rd_view));

    let cos_theta = dot(rd_view, u.p[3].xyz);
    let phase = hg_phase(cos_theta, u.p[8].z);
    // Strictly directional forward scattering so volumetric shafts only glow along light-facing
    // paths carved by real shadows, with zero uniform screen-wide brightening.
    let forward = smoothstep(-0.15, 0.85, cos_theta);
    let phase_weight = forward * clamp(phase * 1.6, 0.0, 2.8);

    let steps = clamp(i32(u.p[3].w), 4, 32);
    let dt = t_max / f32(steps);
    let jitter = fract(gradient_noise(vec2f(q)) + u.p[4].w);
    let sigma_t = 0.032;

    var scatter_acc = 0.0;
    for (var s = 0; s < steps; s = s + 1) {
        let dist = (f32(s) + jitter) * dt;
        let p_world = cam_world + rd_world * dist;
        let lit = vol_shadow_lit(p_world);
        let transmittance = exp(-dist * sigma_t);
        scatter_acc = scatter_acc + lit * transmittance * dt;
    }

    let norm_scatter = (1.0 - exp(-scatter_acc * 0.055)) * phase_weight * u.p[8].y;
    let sky_gate = select(1.0, smoothstep(0.015, 0.12, bg_luma), z <= 0.0);
    let rgb = sanitize_rgb(u.p[4].rgb * (norm_scatter * sky_gate));
    return vec4f(rgb, z_store);
}

// ---- program cs_volumetric
// Quarter-res compute volumetric shafts for scenes without a directional shadow map (indoor,
// space, or original shadows): localized screen-space occlusion raymarch toward the projected
// light/sky source modulated by strictly forward Henyey-Greenstein scattering.
// p[0]: (k, c, full_w, full_h)
// p[1]: (centre.x, centre.y, pixel.x, pixel.y)
// p[2]: (region.x0, region.y0, region.x1, region.y1)
// p[3]: (light_dir_view.xyz, steps)
// p[4]: (light_color.rgb, frame_phase)
// p[5]: (light_uv.x, light_uv.y, light_front_fade, 0)
// p[8]: (max_dist, intensity, anisotropy_g, 0)
@group(0) @binding(2) var src_color: texture_2d<f32>;
@group(0) @binding(3) var depth_full: texture_2d<f32>;
@group(0) @binding(4) var vol_out: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_volumetric(@builtin(global_invocation_id) gid: vec3u) {
    let q_dims = vec2i(textureDimensions(vol_out));
    let q = vec2i(gid.xy);
    if (q.x >= q_dims.x || q.y >= q_dims.y) {
        return;
    }
    let full_size = vec2i(u.p[0].zw);
    let at = clamp(q * 4 + vec2i(2), vec2i(0), full_size - vec2i(1));
    let t = vec2f(at) + 0.5;
    let stored = textureLoad(depth_full, at, 0).r;
    let z = view_distance(stored, u.p[0].x, u.p[0].y);
    let z_store = finite_clamp(z, 65000.0);
    if (t.x < u.p[2].x || t.y < u.p[2].y || t.x > u.p[2].z || t.y > u.p[2].w) {
        textureStore(vol_out, q, vec4f(0.0, 0.0, 0.0, z_store));
        return;
    }

    let uv = t / u.p[0].zw;

    let rd_view = normalize(view_point(t, 1.0, u.p[1].xy, u.p[1].zw));
    let cos_theta = dot(rd_view, u.p[3].xyz);
    let phase = hg_phase(cos_theta, u.p[8].z);
    let forward = smoothstep(0.0, 0.85, cos_theta);
    let phase_weight = forward * clamp(phase * 1.5, 0.0, 2.4);

    let reg_uv_min = u.p[2].xy / u.p[0].zw;
    let reg_uv_max = u.p[2].zw / u.p[0].zw;
    // Smoothly attenuate screen-space shafts as the directional light moves behind the camera;
    // clamp any fallback anchor strictly inside the active viewport region.
    let light_front_fade = clamp(u.p[5].z, 0.0, 1.0);
    let fallback_anchor = clamp(vec2f((reg_uv_min.x + reg_uv_max.x) * 0.5,
                                      mix(reg_uv_min.y, reg_uv_max.y, 0.08)),
                                reg_uv_min, reg_uv_max);
    let anchor = select(fallback_anchor, u.p[5].xy, light_front_fade > 0.0);

    var shaft_rgb = vec3f(0.0);
    if (light_front_fade > 1e-4) {
        var ray = anchor - uv;
        let ray_len = length(ray);
        let max_ray = 0.36;
        if (ray_len > max_ray) {
            ray = ray * (max_ray / ray_len);
        }

        let steps = clamp(i32(u.p[3].w), 4, 32);
        let jitter = fract(gradient_noise(vec2f(q)) + u.p[4].w);
        let inv_steps = 1.0 / f32(steps);

        var decay = 1.0;
        let decay_step = pow(0.32, inv_steps);
        for (var s = 0; s < steps; s = s + 1) {
            let frac = (f32(s) + jitter) * inv_steps;
            let suv = uv + ray * frac;
            if (any(suv < reg_uv_min) || any(suv > reg_uv_max)) {
                break;
            }
            let sat = clamp(vec2i(suv * u.p[0].zw), vec2i(0), full_size - vec2i(1));
            let sz = view_distance(textureLoad(depth_full, sat, 0).r, u.p[0].x, u.p[0].y);
            // Unoccluded sky or bright light source behind current pixel.
            let open_sky = select(0.0, 1.0, sz <= 0.0 || (z > 0.0 && sz > z * 1.15));
            let sc = srgb_to_linear_ext(sanitize_rgb(textureSampleLevel(src_color, linear_clamp, suv, 0.0).rgb));
            let sl = luma_rec709(sc);
            // Extract only genuine bright sky / windows / emissive openings in linear light so
            // interiors never wash out.
            let bright = max(sl - 0.55, 0.0) / max(sl, 1e-4);
            let sky_boost = select(0.45, 1.0, sz <= 0.0);
            shaft_rgb = shaft_rgb + sc * (bright * open_sky * sky_boost * decay * inv_steps);
            decay = decay * decay_step;
        }
        shaft_rgb = shaft_rgb * light_front_fade;
    }

    let out_rgb = sanitize_rgb(shaft_rgb * (phase_weight * 0.55 * u.p[8].y));
    textureStore(vol_out, q, vec4f(out_rgb, z_store));
}

// ---- program cs_volumetric_temporal
// Quarter-res temporal reprojection and variance-clamped accumulation for volumetric shafts.
// p[0]: (qw, qh, full_w, full_h)
// p[1]: (centre.x, centre.y, pixel.x, pixel.y)
// p[2]: (prev_centre.x, prev_centre.y, prev_pixel.x, prev_pixel.y)
// p[3..5]: to_world 3x4 rows
// p[6..8]: to_before 3x4 rows
// p[9]: (cut, blend_alpha, 0, 0)
@group(0) @binding(2) var vol_raw: texture_2d<f32>;
@group(0) @binding(3) var vol_prev: texture_2d<f32>;
@group(0) @binding(4) var vol_out: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_volumetric_temporal(@builtin(global_invocation_id) gid: vec3u) {
    let q_dims = vec2i(textureDimensions(vol_out));
    let q = vec2i(gid.xy);
    if (q.x >= q_dims.x || q.y >= q_dims.y) {
        return;
    }
    let cur = textureLoad(vol_raw, q, 0);
    let cur_rgb = sanitize_rgb(cur.rgb);
    let z = finite_clamp(cur.a, 65000.0);

    if (u.p[9].x > 0.5) {
        textureStore(vol_out, q, vec4f(cur_rgb, z));
        return;
    }

    // 3x3 neighborhood clamp box to prevent ghosting when light shafts move.
    var lo = cur_rgb;
    var hi = cur_rgb;
    let last = q_dims - vec2i(1);
    for (var dy = -1; dy <= 1; dy = dy + 1) {
        for (var dx = -1; dx <= 1; dx = dx + 1) {
            let n = sanitize_rgb(textureLoad(vol_raw, clamp(q + vec2i(dx, dy), vec2i(0), last), 0).rgb);
            lo = min(lo, n);
            hi = max(hi, n);
        }
    }

    // Reproject quarter-res sample into previous frame.
    let t_now = vec2f(q) * 4.0 + vec2f(2.5);
    let z_reproj = select(48.0, z, z > 0.0);
    let v_now = view_point(t_now, z_reproj, u.p[1].xy, u.p[1].zw);
    let w_now = vec3f(dot(u.p[3].xyz, v_now) + u.p[3].w,
                      dot(u.p[4].xyz, v_now) + u.p[4].w,
                      dot(u.p[5].xyz, v_now) + u.p[5].w);
    let v_prev = vec3f(dot(u.p[6].xyz, w_now) + u.p[6].w,
                       dot(u.p[7].xyz, w_now) + u.p[7].w,
                       dot(u.p[8].xyz, w_now) + u.p[8].w);

    var alpha = 1.0;
    var hist_rgb = cur_rgb;
    if (v_prev.z < -0.05) {
        let p_prev = view_pixel(v_prev, u.p[2].xy, u.p[2].zw);
        let prev_uv = ((p_prev - vec2f(2.5)) * 0.25 + vec2f(0.5)) / vec2f(q_dims);
        if (all(prev_uv >= vec2f(0.0)) && all(prev_uv <= vec2f(1.0))) {
            let h = textureSampleLevel(vol_prev, linear_clamp, prev_uv, 0.0);
            let hz = h.a;
            let depth_ok = (z <= 0.0 && hz <= 0.0) ||
                           (z > 0.0 && hz > 0.0 && abs(hz - z) <= max(z, 1.0) * 0.22);
            if (depth_ok) {
                hist_rgb = clamp(sanitize_rgb(h.rgb), lo, hi);
                alpha = u.p[9].y;
            }
        }
    }
    let out_rgb = sanitize_rgb(mix(hist_rgb, cur_rgb, alpha));
    textureStore(vol_out, q, vec4f(out_rgb, z));
}

// ---- program cs_volumetric_apply
// Full-res bilateral depth-aware upsample and additive HDR blend of volumetric light shafts.
// p[0]: (k, c, full_w, full_h)
// p[1]: (region.x0, region.y0, region.x1, region.y1)
// p[2]: (dither, 0, 0, 0)
@group(0) @binding(2) var src_color: texture_2d<f32>;
@group(0) @binding(3) var depth_full: texture_2d<f32>;
@group(0) @binding(4) var vol_tex: texture_2d<f32>;
@group(0) @binding(5) var dst_color: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_volumetric_apply(@builtin(global_invocation_id) gid: vec3u) {
    let dims = vec2i(textureDimensions(dst_color));
    let p = vec2i(gid.xy);
    if (p.x >= dims.x || p.y >= dims.y) {
        return;
    }
    let own = textureLoad(src_color, p, 0);
    let own_rgb = sanitize_rgb(own.rgb);
    let own_a = sanitize_alpha(own.a);
    let t = vec2f(p) + 0.5;
    if (t.x < u.p[1].x || t.y < u.p[1].y || t.x > u.p[1].z || t.y > u.p[1].w) {
        textureStore(dst_color, p, vec4f(own_rgb, own_a));
        return;
    }

    let z = finite_clamp(view_distance(textureLoad(depth_full, p, 0).r, u.p[0].x, u.p[0].y), 65000.0);
    let q_dims = vec2i(textureDimensions(vol_tex));
    let q_last = q_dims - vec2i(1);
    let qf = (vec2f(p) - vec2f(2.0)) * 0.25;
    let q0 = vec2i(floor(qf));
    let frac = clamp(qf - vec2f(q0), vec2f(0.0), vec2f(1.0));

    var acc = vec3f(0.0);
    var w_sum = 0.0;
    for (var j = 0; j < 2; j = j + 1) {
        let wy = select(1.0 - frac.y, frac.y, j == 1);
        for (var i = 0; i < 2; i = i + 1) {
            let wx = select(1.0 - frac.x, frac.x, i == 1);
            let coord = clamp(q0 + vec2i(i, j), vec2i(0), q_last);
            let s = textureLoad(vol_tex, coord, 0);
            let sz = finite_clamp(s.a, 65000.0);
            var wz = 1.0;
            if ((z <= 0.0) != (sz <= 0.0)) {
                wz = 0.08;
            } else if (z > 0.0 && sz > 0.0) {
                wz = 1.0 / (1.0 + abs(sz - z) * 2.5 / max(z, 0.5));
            }
            let w = wx * wy * wz;
            acc = acc + sanitize_rgb(s.rgb) * w;
            w_sum = w_sum + w;
        }
    }
    var scatter = select(vec3f(0.0), acc / max(w_sum, 1e-5), w_sum > 1e-5);
    // Add volumetric light scattering in linear light so dark shadows retain full contrast.
    let own_lin = srgb_to_linear_ext(own_rgb);
    var out_rgb = linear_to_srgb_ext(own_lin + scatter);
    if (u.p[2].x > 0.5) {
        let n = (gradient_noise(vec2f(p)) - 0.5) / 512.0;
        out_rgb = max(out_rgb + vec3f(n), vec3f(0.0));
    }
    textureStore(dst_color, p, vec4f(sanitize_rgb(out_rgb), own_a));
}

// ---- program cs_dof_autofocus
// Single-workgroup (8x8) center-weighted smart auto-focus prioritizing character/object pixels
// (base.a > 0.75) with temporal smoothing across frames in a 1x1 RGBA16F state texture.
// p[0]: (k, c, full_w, full_h)
// p[1]: (region.x0, region.y0, region.x1, region.y1)
// p[2]: (cut, dt, dof_mode, cutscene_hint)
@group(0) @binding(2) var depth_full: texture_2d<f32>;
@group(0) @binding(3) var base_full: texture_2d<f32>;
@group(0) @binding(4) var focus_prev: texture_2d<f32>;
@group(0) @binding(5) var focus_out: texture_storage_2d<rgba16float, write>;

var<workgroup> sh_in_z: array<f32, 64>;
var<workgroup> sh_in_char: array<f32, 64>;
var<workgroup> sh_out_z: array<f32, 64>;
var<workgroup> sh_out_char: array<f32, 64>;

@compute @workgroup_size(8, 8, 1)
fn cs_dof_autofocus(@builtin(local_invocation_id) lid: vec3u) {
    let idx = lid.y * 8u + lid.x;
    let full_size = vec2i(u.p[0].zw);
    let reg_min = u.p[1].xy;
    let reg_max = u.p[1].zw;
    let reg_mid = (reg_min + reg_max) * 0.5;
    let reg_span = max(reg_max - reg_min, vec2f(1.0));
    let base_dims = vec2i(textureDimensions(base_full));
    let base_scale = vec2f(base_dims) / max(u.p[0].zw, vec2f(1.0));

    // 8x8 coordinates sampled on TWO grids:
    // 1. Center/lower-center AF grid (u in [0.36, 0.64], v in [0.32, 0.80]) covering where the
    //    controlled character / mecha sits in 3rd-person fields, battles, and cutscenes.
    // 2. Wide rule-of-thirds frame (94% W x 72% H) to catch off-center close-up speakers.
    let g_unit = (vec2f(f32(lid.x), f32(lid.y)) + 0.5) / 8.0;
    let g = g_unit * 2.0 - 1.0;

    let inner_uv = vec2f(mix(0.36, 0.64, g_unit.x), mix(0.32, 0.80, g_unit.y));
    let pos_in = reg_min + inner_uv * reg_span;
    let at_in = clamp(vec2i(pos_in), vec2i(0), full_size - vec2i(1));
    let z_in = view_distance(textureLoad(depth_full, at_in, 0).r, u.p[0].x, u.p[0].y);
    let bat_in = clamp(vec2i(vec2f(at_in) * base_scale), vec2i(0), base_dims - vec2i(1));
    let ba_in = textureLoad(base_full, bat_in, 0).a;
    let ok_in = z_in > 0.75 && z_in < 500.0;
    sh_in_z[idx] = select(0.0, z_in, ok_in);
    sh_in_char[idx] = select(0.0, 1.0, ok_in && ba_in > 0.75);

    let pos_out = reg_mid + g * (reg_span * vec2f(0.47, 0.36));
    let at_out = clamp(vec2i(pos_out), vec2i(0), full_size - vec2i(1));
    let z_out = view_distance(textureLoad(depth_full, at_out, 0).r, u.p[0].x, u.p[0].y);
    let bat_out = clamp(vec2i(vec2f(at_out) * base_scale), vec2i(0), base_dims - vec2i(1));
    let ba_out = textureLoad(base_full, bat_out, 0).a;
    let ok_out = z_out > 0.75 && z_out < 500.0;
    sh_out_z[idx] = select(0.0, z_out, ok_out);
    sh_out_char[idx] = select(0.0, 1.0, ok_out && ba_out > 0.75);
    workgroupBarrier();

    if (idx == 0u) {
        let prev = textureLoad(focus_prev, vec2i(0, 0), 0);
        let prev_valid = prev.w > 0.5 && u.p[2].x < 0.5;

        // Zone 1: Nearest valid character/mecha cluster inside center/lower-center AF grid,
        // strongly preferred over peripheral actors so focus always locks onto the player.
        var in_cluster_z = 1e6;
        var in_cluster_cnt = 0.0;
        var in_cluster_found = false;
        var in_single_z = 1e6;
        for (var i = 0u; i < 64u; i = i + 1u) {
            if (sh_in_char[i] < 0.5) {
                continue;
            }
            let zi = sh_in_z[i];
            in_single_z = min(in_single_z, zi);
            let tol = zi * 0.20 + 0.20;
            var cnt = 0.0;
            var zsum = 0.0;
            for (var j = 0u; j < 64u; j = j + 1u) {
                if (sh_in_char[j] < 0.5) {
                    continue;
                }
                let zj = sh_in_z[j];
                if (abs(zj - zi) <= tol) {
                    cnt = cnt + 1.0;
                    zsum = zsum + zj;
                }
            }
            let mean_z = zsum / max(cnt, 1.0);
            if (cnt >= 2.0 && mean_z < in_cluster_z) {
                in_cluster_z = mean_z;
                in_cluster_cnt = cnt;
                in_cluster_found = true;
            }
        }

        // Zone 2: Nearest valid character cluster in the wide rule-of-thirds frame for off-center
        // close-up speakers (only overrides Zone 1 if substantially closer and dominant).
        var out_cluster_z = 1e6;
        var out_cluster_cnt = 0.0;
        var out_cluster_found = false;
        var out_single_z = 1e6;
        for (var i = 0u; i < 64u; i = i + 1u) {
            if (sh_out_char[i] < 0.5) {
                continue;
            }
            let zi = sh_out_z[i];
            out_single_z = min(out_single_z, zi);
            let tol = zi * 0.22 + 0.20;
            var cnt = 0.0;
            var zsum = 0.0;
            for (var j = 0u; j < 64u; j = j + 1u) {
                if (sh_out_char[j] < 0.5) {
                    continue;
                }
                let zj = sh_out_z[j];
                if (abs(zj - zi) <= tol) {
                    cnt = cnt + 1.0;
                    zsum = zsum + zj;
                }
            }
            let mean_z = zsum / max(cnt, 1.0);
            if (cnt >= 2.0 && mean_z < out_cluster_z) {
                out_cluster_z = mean_z;
                out_cluster_cnt = cnt;
                out_cluster_found = true;
            }
        }

        var best_z = 0.0;
        var has_focus = false;
        if (in_cluster_found) {
            best_z = in_cluster_z;
            has_focus = true;
            if (in_cluster_cnt < 3.0 && out_cluster_found && out_cluster_cnt >= 4.0 &&
                out_cluster_z < in_cluster_z * 0.70) {
                best_z = out_cluster_z;
            }
        } else if (out_cluster_found) {
            best_z = out_cluster_z;
            has_focus = true;
        } else if (in_single_z < 500.0) {
            best_z = in_single_z;
            has_focus = true;
        } else if (out_single_z < 500.0) {
            best_z = out_single_z;
            has_focus = true;
        } else {
            // Zone 3: Center/lower-center scenery fallback when no character is present.
            var cnt = 0.0;
            var zsum = 0.0;
            for (var i = 0u; i < 64u; i = i + 1u) {
                let zi = sh_in_z[i];
                if (zi > 0.0) {
                    cnt = cnt + 1.0;
                    zsum = zsum + zi;
                }
            }
            if (cnt > 0.0) {
                best_z = zsum / cnt;
                has_focus = true;
            }
        }

        has_focus = has_focus && best_z > 0.35;
        let raw_focus = select(0.0, best_z, has_focus);

        let dt = clamp(u.p[2].y, 0.001, 0.25);
        let smooth_k = 1.0 - exp(-dt * 6.0);
        var focus_dist = raw_focus;
        if (has_focus && prev_valid && prev.x > 0.05) {
            focus_dist = mix(prev.x, raw_focus, smooth_k);
        } else if (!has_focus && prev_valid) {
            focus_dist = prev.x;
        }

        var target_active = 0.0;
        if (has_focus) {
            if (u.p[2].z >= 1.5) {
                // ZR_DOF_ON: always active.
                target_active = 1.0;
            } else {
                // ZR_DOF_CUTSCENES: letterbox/narrow cutscene FOV hint OR true close-up (< 2.2 units);
                // never activates on standard field (3.5..10m) or battle cameras.
                let close_up = 1.0 - smoothstep(1.6, 2.3, focus_dist);
                target_active = max(u.p[2].w, close_up);
            }
        }

        var active_strength = target_active;
        if (!has_focus && prev_valid) {
            active_strength = prev.y * 0.85;
            if (active_strength < 0.005) {
                active_strength = 0.0;
            }
        } else if (prev_valid) {
            active_strength = mix(prev.y, target_active, 1.0 - exp(-dt * 5.0));
        }

        let out_valid = has_focus || (prev_valid && active_strength > 0.0);
        textureStore(focus_out, vec2i(0, 0),
                     vec4f(finite_clamp(focus_dist, 500.0),
                           finite_clamp(active_strength, 1.0),
                           finite_clamp(raw_focus, 500.0),
                           select(0.0, 1.0, out_valid)));
    }
}

// ---- program cs_dof_coc
// Half-res HDR color + signed Circle-of-Confusion preparation with foreground-safe downsampling.
// p[0]: (k, c, full_w, full_h)
// p[1]: (region.x0, region.y0, region.x1, region.y1)
// p[2]: (max_coc, aperture_scale, 0, 0)
@group(0) @binding(2) var src_color: texture_2d<f32>;
@group(0) @binding(3) var depth_full: texture_2d<f32>;
@group(0) @binding(4) var focus_tex: texture_2d<f32>;
@group(0) @binding(5) var coc_out: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_dof_coc(@builtin(global_invocation_id) gid: vec3u) {
    let h_dims = vec2i(textureDimensions(coc_out));
    let q = vec2i(gid.xy);
    if (q.x >= h_dims.x || q.y >= h_dims.y) {
        return;
    }
    let center = vec2f(q * 2) + vec2f(1.0);
    if (u.p[1].z <= u.p[1].x || u.p[1].w <= u.p[1].y ||
        center.x < u.p[1].x || center.y < u.p[1].y ||
        center.x > u.p[1].z || center.y > u.p[1].w) {
        textureStore(coc_out, q, vec4f(0.0, 0.0, 0.0, 0.0));
        return;
    }

    let full_last = vec2i(u.p[0].zw) - vec2i(1);
    let reg_min = clamp(vec2i(floor(u.p[1].xy)), vec2i(0), full_last);
    let reg_max = clamp(vec2i(ceil(u.p[1].zw)) - vec2i(1), reg_min, full_last);
    let focus = textureLoad(focus_tex, vec2i(0, 0), 0);
    let focus_dist = focus.x;
    let strength = focus.y;
    let max_coc = u.p[2].x;
    let aperture = u.p[2].y;

    var cols: array<vec3f, 4>;
    var cocs: array<f32, 4>;
    var avg_coc = 0.0;
    let base = q * 2;

    for (var j = 0; j < 2; j = j + 1) {
        for (var i = 0; i < 2; i = i + 1) {
            let idx = j * 2 + i;
            let p = clamp(base + vec2i(i, j), reg_min, reg_max);
            let col = sanitize_rgb(textureLoad(src_color, p, 0).rgb);
            let z = view_distance(textureLoad(depth_full, p, 0).r, u.p[0].x, u.p[0].y);
            let coc = signed_coc(z, focus_dist, max_coc, aperture, strength);
            cols[idx] = col;
            cocs[idx] = coc;
            avg_coc = avg_coc + coc * 0.25;
        }
    }

    var c_sum = vec3f(0.0);
    var w_sum = 0.0;
    for (var k = 0; k < 4; k = k + 1) {
        let col = cols[k];
        let coc = cocs[k];
        // Inverse-luma Karis-like weight prevents extreme single-pixel HDR fireflies while
        // preserving genuine HDR bokeh highlights; CoC affinity stops sharp/blurred cross-bleed.
        let karis = 1.0 / (1.0 + luma_rec709(col) * 0.12);
        let aff = smoothstep(0.0, 1.0, coc) + 0.05;
        let w = karis * aff;
        c_sum = c_sum + col * w;
        w_sum = w_sum + w;
    }
    let rgb = sanitize_rgb(c_sum / max(w_sum, 1e-5));
    textureStore(coc_out, q, vec4f(rgb, clamp(avg_coc, 0.0, max_coc)));
}

// ---- program cs_dof_bokeh
// Half-res physical circular Vogel-disk bokeh gather (24 taps) with foreground silhouette protection.
// p[0]: (hw, hh, max_coc, 0)
// p[1]: (reg_u0, reg_v0, reg_u1, reg_v1) inset half-res UV bounds inside the active viewport
@group(0) @binding(2) var coc_tex: texture_2d<f32>;
@group(0) @binding(3) var focus_tex: texture_2d<f32>;
@group(0) @binding(4) var bokeh_out: texture_storage_2d<rgba16float, write>;

const GOLDEN_ANGLE: f32 = 2.39996323;
const BOKEH_TAPS: i32 = 24;

@compute @workgroup_size(8, 8, 1)
fn cs_dof_bokeh(@builtin(global_invocation_id) gid: vec3u) {
    let h_dims = vec2i(textureDimensions(bokeh_out));
    let q = vec2i(gid.xy);
    if (q.x >= h_dims.x || q.y >= h_dims.y) {
        return;
    }
    let inv_size = 1.0 / max(u.p[0].xy, vec2f(1.0));
    let uv = (vec2f(q) + 0.5) * inv_size;
    let reg_uv_min = u.p[1].xy;
    let reg_uv_max = max(reg_uv_min, u.p[1].zw);
    if (uv.x < reg_uv_min.x - 0.25 * inv_size.x || uv.y < reg_uv_min.y - 0.25 * inv_size.y ||
        uv.x > reg_uv_max.x + 0.25 * inv_size.x || uv.y > reg_uv_max.y + 0.25 * inv_size.y) {
        textureStore(bokeh_out, q, vec4f(0.0, 0.0, 0.0, 0.0));
        return;
    }

    let center = textureLoad(coc_tex, q, 0);
    let center_rgb = sanitize_rgb(center.rgb);
    let center_coc = center.a;
    let strength = textureLoad(focus_tex, vec2i(0, 0), 0).y;
    if (strength < 0.005) {
        textureStore(bokeh_out, q, vec4f(center_rgb, 0.0));
        return;
    }

    let max_coc = u.p[0].z;
    let gather_r = min(center_coc * 1.15, max_coc + 0.5);
    if (center_coc < 0.25 || gather_r < 0.5) {
        textureStore(bokeh_out, q, vec4f(center_rgb, 0.0));
        return;
    }

    let angle_off = gradient_noise(vec2f(q)) * TAU;
    var bg_acc = center_rgb * 0.5;
    var bg_w = 0.5;

    for (var i = 0; i < BOKEH_TAPS; i = i + 1) {
        let fi = f32(i) + 0.5;
        let r_norm = sqrt(fi / f32(BOKEH_TAPS));
        let theta = fi * GOLDEN_ANGLE + angle_off;
        let tap_r = r_norm * gather_r;
        let offset_uv = vec2f(cos(theta), sin(theta)) * tap_r * inv_size;
        let tap_uv = clamp(uv + offset_uv, reg_uv_min, reg_uv_max);
        let s = textureSampleLevel(coc_tex, linear_clamp, tap_uv, 0.0);
        let s_rgb = sanitize_rgb(s.rgb);
        let s_coc = s.a;

        // Background tap: only gathers into background pixels at same/farther depth,
        // strictly blocking bleed from sharp foreground characters/mechas.
        if (s_coc >= center_coc - 0.6) {
            let cover = smoothstep(tap_r - 0.85, tap_r + 0.85, s_coc);
            let w = cover * smoothstep(0.0, 1.0, s_coc);
            bg_acc = bg_acc + s_rgb * w;
            bg_w = bg_w + w;
        }
    }

    let bg_rgb = bg_acc / max(bg_w, 1e-5);
    textureStore(bokeh_out, q, vec4f(sanitize_rgb(bg_rgb), 0.0));
}

// ---- program cs_dof_composite
// Full-res DoF composite preserving sharp foreground silhouettes and exact alpha.
// p[0]: (k, c, full_w, full_h)
// p[1]: (region.x0, region.y0, region.x1, region.y1)
// p[2]: (max_coc, aperture_scale, 0, 0)
@group(0) @binding(2) var src_color: texture_2d<f32>;
@group(0) @binding(3) var depth_full: texture_2d<f32>;
@group(0) @binding(4) var bokeh_tex: texture_2d<f32>;
@group(0) @binding(5) var focus_tex: texture_2d<f32>;
@group(0) @binding(6) var dst_color: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_dof_composite(@builtin(global_invocation_id) gid: vec3u) {
    let dims = vec2i(textureDimensions(dst_color));
    let p = vec2i(gid.xy);
    if (p.x >= dims.x || p.y >= dims.y) {
        return;
    }
    let own = textureLoad(src_color, p, 0);
    let own_rgb = sanitize_rgb(own.rgb);
    let own_a = sanitize_alpha(own.a);

    let focus = textureLoad(focus_tex, vec2i(0, 0), 0);
    let strength = focus.y;
    let t = vec2f(p) + 0.5;
    if (strength < 0.005 || t.x < u.p[1].x || t.y < u.p[1].y || t.x > u.p[1].z || t.y > u.p[1].w) {
        textureStore(dst_color, p, vec4f(own_rgb, own_a));
        return;
    }

    let z = view_distance(textureLoad(depth_full, p, 0).r, u.p[0].x, u.p[0].y);
    let full_coc = signed_coc(z, focus.x, u.p[2].x, u.p[2].y, strength);
    // Far-background-only blur strictly gated by full-res pixel CoC (full_coc >= 0) so controlled
    // characters, mechas, and near-camera geometry stay 100% razor sharp with zero halos.
    let bg_blend = smoothstep(0.65, 2.8, full_coc);
    if (bg_blend <= 1e-4) {
        textureStore(dst_color, p, vec4f(own_rgb, own_a));
        return;
    }
    let h_dims_i = vec2i(textureDimensions(bokeh_tex));
    let h_last = max(h_dims_i - vec2i(1), vec2i(0));
    let q_min = clamp(vec2i(ceil((u.p[1].xy - vec2f(1.0)) * 0.5)), vec2i(0), h_last);
    let q_max = clamp(vec2i(floor((u.p[1].zw - vec2f(1.0)) * 0.5)), q_min, h_last);
    let inv_h = 1.0 / max(vec2f(h_dims_i), vec2f(1.0));
    let uv_lo = (vec2f(q_min) + 0.5) * inv_h;
    let uv_hi = (vec2f(q_max) + 0.5) * inv_h;
    let uv = clamp((t * 0.5) * inv_h, uv_lo, uv_hi);
    let bokeh_rgb = sanitize_rgb(textureSampleLevel(bokeh_tex, linear_clamp, uv, 0.0).rgb);

    let out_rgb = sanitize_rgb(mix(own_rgb, bokeh_rgb, bg_blend));
    textureStore(dst_color, p, vec4f(out_rgb, own_a));
}

// ---- program cs_flare_extract
// Quarter-res HDR highlight extraction for compact anamorphic lens flare (luma_lin > threshold).
// p[0]: (qw, qh, threshold, max_clamp)
// p[1]: (reg_u0, reg_v0, reg_u1, reg_v1)
@group(0) @binding(2) var src_color: texture_2d<f32>;
@group(0) @binding(3) var flare_out: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_flare_extract(@builtin(global_invocation_id) gid: vec3u) {
    let q_dims = vec2i(textureDimensions(flare_out));
    let q = vec2i(gid.xy);
    if (q.x >= q_dims.x || q.y >= q_dims.y) {
        return;
    }
    let inv_q = 1.0 / max(u.p[0].xy, vec2f(1.0));
    let base_uv = (vec2f(q) + 0.5) * inv_q;
    let reg_min = u.p[1].xy;
    let reg_max = u.p[1].zw;
    if (reg_max.x <= reg_min.x || reg_max.y <= reg_min.y ||
        any(base_uv < reg_min) || any(base_uv > reg_max)) {
        textureStore(flare_out, q, vec4f(0.0));
        return;
    }
    let duv = inv_q * 0.25;
    let thresh = u.p[0].z;
    let hi_cap = u.p[0].w;

    var acc = vec3f(0.0);
    for (var j = -1; j <= 1; j = j + 2) {
        for (var i = -1; i <= 1; i = i + 2) {
            let uv = clamp(base_uv + vec2f(f32(i) * duv.x, f32(j) * duv.y), reg_min, reg_max);
            let c_srgb = sanitize_rgb(textureSampleLevel(src_color, linear_clamp, uv, 0.0).rgb);
            let c_lin = srgb_to_linear_ext(c_srgb);
            let y = luma_rec709(c_lin);
            if (y > thresh) {
                let excess = pow(y - thresh, 1.15);
                acc = acc + min(c_lin * (excess / max(y, 1e-4)), vec3f(hi_cap));
            }
        }
    }
    textureStore(flare_out, q, vec4f(sanitize_rgb(acc * 0.25), 0.0));
}

// ---- program cs_flare_streak
// Quarter-res compact localized horizontal sci-fi anamorphic glint blur (no wide ghosts).
// p[0]: (qw, qh, stride, pass_idx)
// p[1]: (reg_u0, reg_v0, reg_u1, reg_v1)
@group(0) @binding(2) var flare_in: texture_2d<f32>;
@group(0) @binding(3) var flare_out: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_flare_streak(@builtin(global_invocation_id) gid: vec3u) {
    let q_dims = vec2i(textureDimensions(flare_out));
    let q = vec2i(gid.xy);
    if (q.x >= q_dims.x || q.y >= q_dims.y) {
        return;
    }
    let inv_q = 1.0 / max(u.p[0].xy, vec2f(1.0));
    let uv = (vec2f(q) + 0.5) * inv_q;
    let reg_min = u.p[1].xy;
    let reg_max = u.p[1].zw;
    if (reg_max.x <= reg_min.x || reg_max.y <= reg_min.y ||
        any(uv < reg_min) || any(uv > reg_max)) {
        textureStore(flare_out, q, vec4f(0.0));
        return;
    }
    let dx = inv_q.x * u.p[0].z;

    // Compact exponential horizontal glint kernel localized around bright HDR light sources.
    var acc = vec3f(0.0);
    var w_sum = 0.0;
    let is_pass2 = u.p[0].w >= 0.5;
    let radius = select(6, 8, is_pass2);
    let decay = select(0.44, 0.36, is_pass2);
    for (var i = -8; i <= 8; i = i + 1) {
        if (abs(i) > radius) {
            continue;
        }
        let fi = f32(i);
        let w = exp(-abs(fi) * decay);
        let suv = vec2f(clamp(uv.x + fi * dx, reg_min.x, reg_max.x), uv.y);
        let s = sanitize_rgb(textureSampleLevel(flare_in, linear_clamp, suv, 0.0).rgb);
        acc = acc + s * w;
        w_sum = w_sum + w;
    }
    var streak = acc / max(w_sum, 1e-5);

    if (!is_pass2) {
        // First pass: apply tasteful sci-fi anamorphic blue-cyan tint.
        let tint = vec3f(0.55, 0.85, 1.32);
        streak = mix(streak, streak * tint, 0.50);
    }
    textureStore(flare_out, q, vec4f(sanitize_rgb(streak), 0.0));
}

// ---- program cs_flare_apply
// Full-res additive HDR lens flare composite with smooth vertical softening.
// p[0]: (full_w, full_h, intensity, 0)
// p[1]: (region.x0, region.y0, region.x1, region.y1)
@group(0) @binding(2) var src_color: texture_2d<f32>;
@group(0) @binding(3) var flare_tex: texture_2d<f32>;
@group(0) @binding(4) var dst_color: texture_storage_2d<rgba16float, write>;

@compute @workgroup_size(8, 8, 1)
fn cs_flare_apply(@builtin(global_invocation_id) gid: vec3u) {
    let dims = vec2i(textureDimensions(dst_color));
    let p = vec2i(gid.xy);
    if (p.x >= dims.x || p.y >= dims.y) {
        return;
    }
    let own = textureLoad(src_color, p, 0);
    let own_rgb = sanitize_rgb(own.rgb);
    let own_a = sanitize_alpha(own.a);

    let t = vec2f(p) + 0.5;
    if (u.p[1].z <= u.p[1].x || u.p[1].w <= u.p[1].y ||
        t.x < u.p[1].x || t.y < u.p[1].y ||
        t.x > u.p[1].z || t.y > u.p[1].w) {
        textureStore(dst_color, p, vec4f(own_rgb, own_a));
        return;
    }

    let inv_full = 1.0 / max(u.p[0].xy, vec2f(1.0));
    let uv = t * inv_full;
    let dy = 1.0 / max(f32(textureDimensions(flare_tex).y), 1.0);
    let reg_v0 = u.p[1].y * inv_full.y;
    let reg_v1 = max(reg_v0, u.p[1].w * inv_full.y);

    let f0 = sanitize_rgb(textureSampleLevel(flare_tex, linear_clamp, uv, 0.0).rgb);
    let fu = sanitize_rgb(textureSampleLevel(flare_tex, linear_clamp, vec2f(uv.x, clamp(uv.y - dy, reg_v0, reg_v1)), 0.0).rgb);
    let fd = sanitize_rgb(textureSampleLevel(flare_tex, linear_clamp, vec2f(uv.x, clamp(uv.y + dy, reg_v0, reg_v1)), 0.0).rgb);
    let flare = (f0 * 0.5 + (fu + fd) * 0.25) * u.p[0].z;
    // Composite linear HDR flare into extended sRGB target so streaks glow without lifting blacks.
    let out_rgb = linear_to_srgb_ext(srgb_to_linear_ext(own_rgb) + flare);
    textureStore(dst_color, p, vec4f(sanitize_rgb(out_rgb), own_a));
}
