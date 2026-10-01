/// Shared integer helpers (mirror GameBase Java math exactly).
#[inline(always)]
pub(crate) fn clamp_u8(v: i32) -> i32 {
    if v < 0 { 0 } else if v > 255 { 255 } else { v }
}
/// Java Math.floorMod semantics for possibly-negative dividends.
#[inline(always)]
pub(crate) fn floor_mod(a: i32, m: i32) -> i32 {
    let r = a % m;
    if (r == 0) || ((r > 0) == (m > 0)) { r } else { r + m }
}
/// Integer hash matching GameBase.materialNoise (Java int wrap).
#[inline(always)]
pub(crate) fn material_noise(x: i32, y: i32) -> i32 {
    let mut n = x.wrapping_mul(0x1f1f_1f1f_u32 as i32)
        .wrapping_add(y.wrapping_mul(0x5f35_6495_u32 as i32));
    n ^= ((n as u32) >> 16) as i32;
    n = n.wrapping_mul(0x045d_9f3b);
    n ^= ((n as u32) >> 16) as i32;
    n
}
#[path = "floor.rs"]
mod floor;
#[path = "walls.rs"]
mod walls;
#[path = "post.rs"]
mod post;
