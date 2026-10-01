/// Full-frame floor + ceiling pass. Mirrors
/// GameFx.renderGroundAndCeiling (same projection, fog, grain, seams,
/// light panels, texture mapping). Null floor_tex (or w/h<=0) selects
/// the procedural fallback.
/// Safety: valid pointers + element lengths.
use crate::{clamp_u8, floor_mod, material_noise};
#[no_mangle]
pub unsafe extern "C" fn fpsgame_floor_ceiling(
    px: *mut i32, width: i32, height: i32, horizon: i32,
    ex: f64, ey: f64, ang0: f64, step: f64, projection: f64,
    floor_tex: *const i32, floor_tw: i32, floor_th: i32,
) {
    if px.is_null() || width <= 0 || height <= 0 { return; }
    let w = width as usize; let h = height as usize;
    let px = core::slice::from_raw_parts_mut(px, w * h);
    let ftex = if floor_tex.is_null() || floor_tw <= 0 || floor_th <= 0 {
        None
    } else {
        Some(core::slice::from_raw_parts(
            floor_tex, (floor_tw as usize) * (floor_th as usize)))
    };
    let wc = w.min(4096);
    let mut dx = [0.0f64; 4096]; let mut dy = [0.0f64; 4096];
    let mut a = ang0 + 0.5 * step;
    for x in 0..wc { dx[x] = a.cos(); dy[x] = a.sin(); a += step; }
    for y in 0..h {
        let dyy = y as i32 - horizon;
        let floor = dyy >= 0;
        let mut dist = projection / (if dyy < 0 { -dyy } else { dyy } as f64).max(1.0);
        if dist > 9000.0 { dist = 9000.0; }
        let fog = ((dist * 0.038) as i32).min(170);
        let row = y * w;
        for x in 0..w {
            let xi = if x < wc { x } else { wc - 1 };
            let wx = (ex + dx[xi] * dist) as i32;
            let wy = (ey + dy[xi] * dist) as i32;
            let grain = ((((material_noise(wx >> 4, wy >> 4) as u32) >> 27) as i32) & 15) - 7;
            let tx = wx >> 8; let ty = wy >> 8;
            let lx = wx & 255; let ly = wy & 255;
            let seam = lx < 3 || ly < 3;
            let (mut r, mut g, mut b): (i32, i32, i32);
            if floor {
                if let Some(t) = ftex {
                    let tu = floor_mod(wx.wrapping_mul(2), floor_tw) as usize;
                    let tv = floor_mod(wy.wrapping_mul(2), floor_th) as usize;
                    let s = t[tv * (floor_tw as usize) + tu];
                    r = ((s >> 16) & 255) + grain / 3;
                    g = ((s >> 8) & 255) + grain / 3;
                    b = (s & 255) + grain / 3;
                } else {
                    let st = ((((material_noise(tx, ty) as u32) >> 24) as i32) & 15) - 7;
                    r = 48 + grain + st; g = 52 + grain + st; b = 50 + grain;
                }
                if seam { r -= 12; g -= 12; b -= 11; }
            } else {
                let p = if ((tx + ty) & 1) == 0 { 2 } else { -2 };
                r = 30 + grain / 2 + p; g = 35 + grain / 2 + p; b = 42 + grain / 2 + p;
                if seam { r -= 9; g -= 9; b -= 7; }
                if lx > 88 && lx < 152 && ly > 100 && ly < 122 {
                    r += 30; g += 38; b += 42;
                }
            }
            r = (r * (255 - fog) + 13 * fog) >> 8;
            g = (g * (255 - fog) + 17 * fog) >> 8;
            b = (b * (255 - fog) + 22 * fog) >> 8;
            px[row + x] = (clamp_u8(r) << 16) | (clamp_u8(g) << 8) | clamp_u8(b);
        }
    }
}
