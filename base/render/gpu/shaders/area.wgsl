// The area filter: a picture brought down to a smaller size, each pixel of the smaller picture the
// mean of the source pixels under it, each weighted by the share of it that the pixel covers. The
// colours are averaged in linear light (the sRGB curve, which the picture's 8-bit levels follow as a
// display shows them), so that a thin bright line on a dark ground or dark text on a light one keeps
// its weight; the alpha is averaged as it is stored. Shared by the presentation (present.wgsl) and
// the passes of the picture (picture.wgsl), placed before each.

fn srgb_to_linear(c: vec3f) -> vec3f {
    return select(pow((c + vec3f(0.055)) / 1.055, vec3f(2.4)), c / 12.92, c <= vec3f(0.04045));
}

fn linear_to_srgb(c: vec3f) -> vec3f {
    let x = clamp(c, vec3f(0.0), vec3f(1.0));
    return select(1.055 * pow(x, vec3f(1.0 / 2.4)) - vec3f(0.055), x * 12.92, x <= vec3f(0.0031308));
}

// The most source pixels taken along a side: a factor of 48 at most, past which the edges of the
// rectangle are left out.
const AREA_MAX_SPAN: i32 = 48;

// The mean of the pixels of t that the rectangle from lo to hi covers (in source pixels, which
// span i to i + 1), each weighted by the area of it inside the rectangle. Pixels past the picture's
// edges take the nearest edge's. Rows from first_black on count as black of alpha 0 (the copy of
// the line blend moved past the picture's last row).
fn area_mean(t: texture_2d<f32>, lo: vec2f, hi: vec2f, first_black: f32) -> vec4f {
    let last = vec2i(textureDimensions(t)) - vec2i(1);
    let i0 = vec2i(floor(lo));
    let n = min(vec2i(ceil(hi)) - i0, vec2i(AREA_MAX_SPAN));
    var sum = vec4f(0.0);
    var total = 0.0;
    for (var y = 0; y < n.y; y++) {
        let py = i0.y + y;
        let wy = min(hi.y, f32(py + 1)) - max(lo.y, f32(py));
        if (wy <= 0.0) {
            continue;
        }
        var row = vec4f(0.0);
        var row_weight = 0.0;
        for (var x = 0; x < n.x; x++) {
            let px = i0.x + x;
            let wx = min(hi.x, f32(px + 1)) - max(lo.x, f32(px));
            if (wx <= 0.0) {
                continue;
            }
            let c = clamp(textureLoad(t, clamp(vec2i(px, py), vec2i(0), last), 0), vec4f(0.0), vec4f(1.0));
            row += vec4f(srgb_to_linear(c.rgb), c.a) * wx;
            row_weight += wx;
        }
        if (f32(py) < first_black) {
            sum += row * wy;
        }
        total += row_weight * wy;
    }
    let mean = sum / max(total, 1e-9);
    return vec4f(linear_to_srgb(mean.rgb), mean.a);
}

// Fast hardware-sRGB area mean: t is bound through an RGBA8UnormSrgb view (free hardware sRGB-to-
// linear decode on rgb, alpha kept linear) and s is a linear-clamp sampler. Pairs each 2 x 2 block
// of source pixels with arbitrary separable area weights into one hardware bilinear sample, giving
// the exact linear-light area mean with up to 4x fewer fetches and zero per-texel pow() calls.
fn area_mean_linear(t: texture_2d<f32>, s: sampler, lo: vec2f, hi: vec2f, first_black: f32) -> vec4f {
    let dim = vec2f(textureDimensions(t));
    let inv = 1.0 / dim;
    let i0 = vec2i(floor(lo));
    let n = min(vec2i(ceil(hi)) - i0, vec2i(AREA_MAX_SPAN));
    let span_x = max(min(hi.x, f32(i0.x + n.x)) - max(lo.x, f32(i0.x)), 0.0);
    var sum = vec4f(0.0);
    var total = 0.0;
    var y = 0;
    while (y < n.y) {
        let py0 = i0.y + y;
        let wy0 = max(min(hi.y, f32(py0 + 1)) - max(lo.y, f32(py0)), 0.0);
        let has_y1 = y + 1 < n.y;
        let py1 = py0 + 1;
        let wy1 = select(0.0, max(min(hi.y, f32(py1 + 1)) - max(lo.y, f32(py1)), 0.0), has_y1);
        let wy_all = wy0 + wy1;
        if (wy_all > 0.0) {
            let y0_ok = f32(py0) < first_black;
            let y1_ok = has_y1 && f32(py1) < first_black;
            if (!y0_ok) {
                total += span_x * wy_all;
            } else {
                let wy_eff = select(wy0, wy_all, y1_ok);
                if (wy_eff > 0.0) {
                    let ty = select(0.0, wy1 / wy_all, y1_ok);
                    let cy = (f32(py0) + 0.5 + ty) * inv.y;
                    var row = vec4f(0.0);
                    var row_weight = 0.0;
                    var x = 0;
                    while (x < n.x) {
                        let px0 = i0.x + x;
                        let wx0 = max(min(hi.x, f32(px0 + 1)) - max(lo.x, f32(px0)), 0.0);
                        let wx1 = select(0.0, max(min(hi.x, f32(px0 + 2)) - max(lo.x, f32(px0 + 1)), 0.0),
                                         x + 1 < n.x);
                        let wx = wx0 + wx1;
                        if (wx > 0.0) {
                            let cx = (f32(px0) + 0.5 + wx1 / wx) * inv.x;
                            row += textureSampleLevel(t, s, vec2f(cx, cy), 0.0) * wx;
                            row_weight += wx;
                        }
                        x += 2;
                    }
                    sum += row * wy_eff;
                    total += row_weight * wy_all;
                } else {
                    total += span_x * wy_all;
                }
            }
        }
        y += 2;
    }
    let mean = sum / max(total, 1e-9);
    return vec4f(linear_to_srgb(mean.rgb), mean.a);
}
