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
            let c = textureLoad(t, clamp(vec2i(px, py), vec2i(0), last), 0);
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
