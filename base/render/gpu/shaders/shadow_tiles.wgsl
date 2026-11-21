// What lies around each tile of a shadow map's layer (zr_gpu_shadow_tiles), in two passes. fs_tiles
// keeps, for each tile of TILE x TILE texels with TILE = ceil(side / SHADOW_TILES), the nearest depth
// of its texels and the owner of its casters: the one object that every texel with a caster
// belongs to, 0 when no texel has one, and SHADOW_MIXED when they belong to several objects or to
// none. fs_spread keeps the same of each tile and its eight neighbours. The lit draws
// (lighting.wgsl) read the second to skip the filter of a pixel that no caster around it can shadow.
// SHADOW_TILES and SHADOW_MIXED are the same numbers there.

const SHADOW_TILES: u32 = 256u;
const SHADOW_MIXED: u32 = 0xFFFFFFFFu;

@group(0) @binding(0) var depth_layer: texture_depth_2d;
@group(0) @binding(1) var owner_layer: texture_2d<u32>;
@group(0) @binding(2) var nearest_layer: texture_2d<f32>;
@group(0) @binding(3) var owners_layer: texture_2d<u32>;
@group(0) @binding(4) var nearest_sampler: sampler;

struct Tile {
    @location(0) nearest: f32,
    @location(1) owner: u32,
}

// The owner of two sets of casters.
fn owner_join(a: u32, b: u32) -> u32 {
    if (a == 0u || a == b) {
        return b;
    }
    if (b == 0u) {
        return a;
    }
    return SHADOW_MIXED;
}

// A triangle that covers the whole target.
@vertex
fn vs_tiles(@builtin(vertex_index) index: u32) -> @builtin(position) vec4f {
    let x = f32((index << 1u) & 2u);
    let y = f32(index & 2u);
    return vec4f(x * 2.0 - 1.0, 1.0 - y * 2.0, 0.0, 1.0);
}

// The texels of the tile 2 x 2 at a time (with a row and a column of the next tile when TILE is
// odd, which only makes the tile's description hold more texels).
@fragment
fn fs_tiles(@builtin(position) at: vec4f) -> Tile {
    let side = textureDimensions(depth_layer).x;
    let tile = (side + SHADOW_TILES - 1u) / SHADOW_TILES;
    let origin = vec2f(vec2u(at.xy) * tile);
    var nearest = 1.0;
    var owner = 0u;
    for (var y = 0u; y < tile; y = y + 2u) {
        for (var x = 0u; x < tile; x = x + 2u) {
            let point = (origin + vec2f(f32(x) + 1.0, f32(y) + 1.0)) / f32(side);
            let depths = textureGather(depth_layer, nearest_sampler, point);
            nearest = min(nearest, min(min(depths.x, depths.y), min(depths.z, depths.w)));
            // A texel the depth pass did not write keeps the far side and no owner. A caster
            // without an owner is no object's.
            if (any(depths < vec4f(1.0))) {
                let words = textureGather(0, owner_layer, nearest_sampler, point);
                for (var c = 0; c < 4; c = c + 1) {
                    if (depths[c] < 1.0) {
                        owner = owner_join(owner, select(SHADOW_MIXED, words[c], words[c] != 0u));
                    }
                }
            }
        }
    }
    return Tile(nearest, owner);
}

@fragment
fn fs_spread(@builtin(position) at: vec4f) -> Tile {
    let last = vec2i(textureDimensions(nearest_layer)) - vec2i(1);
    let centre = vec2i(at.xy);
    var nearest = textureLoad(nearest_layer, centre, 0).r;
    var owner = 0u;
    for (var y = -1; y <= 1; y = y + 1) {
        for (var x = -1; x <= 1; x = x + 1) {
            let tile = clamp(centre + vec2i(x, y), vec2i(0), last);
            nearest = min(nearest, textureLoad(nearest_layer, tile, 0).r);
            owner = owner_join(owner, textureLoad(owners_layer, tile, 0).r);
        }
    }
    return Tile(nearest, owner);
}
