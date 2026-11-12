// The operations of the card's vertex stage in integer arithmetic: each one is the processor's
// own instruction in the stage's float mode, bit for bit (soft_float.wgsl, which is placed
// before this text). The stage of "fast".

fn x_add(a: u32, b: u32) -> u32 { return sf_add(a, b); }
fn x_sub(a: u32, b: u32) -> u32 { return sf_sub(a, b); }
fn x_mul(a: u32, b: u32) -> u32 { return sf_mul(a, b); }
fn x_div(a: u32, b: u32) -> u32 { return sf_div(a, b); }
fn x_sqrt(a: u32) -> u32 { return sf_sqrt(a); }
fn x_lane_min(value: u32, limit: u32) -> u32 { return sf_lane_min(value, limit); }
fn x_abs(a: u32) -> u32 { return sf_abs(a); }
fn x_lt(a: u32, b: u32) -> bool { return sf_lt(a, b); }
fn x_le(a: u32, b: u32) -> bool { return sf_le(a, b); }
fn x_gt(a: u32, b: u32) -> bool { return sf_gt(a, b); }
fn x_to_i32(a: u32) -> u32 { return sf_to_i32(a); }
fn x_from_i32(a: u32) -> u32 { return sf_from_i32(a); }
fn x_depth(a: u32) -> u32 { return sf_depth(a); }
fn x_color_byte(v: u32, limit: u32) -> u32 { return sf_color_byte(v, limit); }
fn x_clamp_byte(v: u32) -> u32 { return sf_clamp_byte(v); }
