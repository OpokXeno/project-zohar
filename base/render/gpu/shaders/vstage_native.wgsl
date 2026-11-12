// The operations of the card's vertex stage on the card's own floats. The bit casts between
// the calls cost nothing, so the shader compiler sees one float expression that it may fuse,
// regroup and round as its rules allow: the results are close to the processor's, not equal.
// The stage of "very fast".

fn x_f(b: u32) -> f32 { return bitcast<f32>(b); }
fn x_u(a: f32) -> u32 { return bitcast<u32>(a); }
fn x_add(a: u32, b: u32) -> u32 { return x_u(x_f(a) + x_f(b)); }
fn x_sub(a: u32, b: u32) -> u32 { return x_u(x_f(a) - x_f(b)); }
fn x_mul(a: u32, b: u32) -> u32 { return x_u(x_f(a) * x_f(b)); }
fn x_div(a: u32, b: u32) -> u32 { return x_u(x_f(a) / x_f(b)); }
fn x_sqrt(a: u32) -> u32 { return x_u(sqrt(x_f(a))); }
fn x_lane_min(value: u32, limit: u32) -> u32 { return select(limit, value, x_f(value) < x_f(limit)); }
fn x_abs(a: u32) -> u32 { return x_u(abs(x_f(a))); }
fn x_lt(a: u32, b: u32) -> bool { return x_f(a) < x_f(b); }
fn x_le(a: u32, b: u32) -> bool { return x_f(a) <= x_f(b); }
fn x_gt(a: u32, b: u32) -> bool { return x_f(a) > x_f(b); }
fn x_to_i32(a: u32) -> u32 { return u32(i32(x_f(a))); }
fn x_from_i32(a: u32) -> u32 { return x_u(f32(i32(a))); }
fn x_depth(a: u32) -> u32 {
    if (!(x_f(a) > 0.0)) { return 0u; }
    if (x_f(a) >= 16777215.0) { return 0xffffffu; }
    return u32(x_f(a));
}
fn x_color_byte(value: u32, limit: u32) -> u32 {
    var v = x_f(value);
    if (!(v < x_f(limit))) { v = x_f(limit); }
    if (v < -2147483520.0) { v = -2147483520.0; }
    return u32(i32(v)) & 0xffu;
}
fn x_clamp_byte(value: u32) -> u32 {
    let v = x_f(value);
    if (!(v > 0.0)) { return 0u; }
    if (v >= 255.0) { return 255u; }
    return u32(i32(v)) & 0xffu;
}
