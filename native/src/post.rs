/// Post pass: vignette edge darken + cinematic grade + grain.
/// Mirrors applyVignette (edge spans + darken table) and
/// applyCinematicGrade (teal shadows / warm highlights + grain +
/// scanlines). Safety: valid pointers + element lengths.
use crate::{clamp_u8, material_noise};
#[no_mangle]
pub unsafe extern "C" fn fpsgame_post(
    px: *mut i32, width: i32, height: i32,
    vig_alpha: *const i32, vig_left: *const i32,
    vig_right: *const i32, frame_salt: i32,
) {
    if px.is_null() || vig_alpha.is_null() || vig_left.is_null()
        || vig_right.is_null() || width <= 0 || height <= 0 { return; }
    let w = width as usize; let h = height as usize;
    let px = core::slice::from_raw_parts_mut(px, w * h);
    let va = core::slice::from_raw_parts(vig_alpha, w * h);
    let vl = core::slice::from_raw_parts(vig_left, h);
    let vr = core::slice::from_raw_parts(vig_right, h);
    for y in 0..h {
        let row = y * w;
        let l = (vl[y] as usize).min(w);
        let r = (vr[y] as usize).min(w);
        for x in 0..l {
            let k = va[row + x] as u32; let c = px[row + x] as u32;
            px[row + x] = ((((c & 0xFF00FF) * k) >> 8) & 0xFF00FF
                | (((c & 0x00FF00) * k) >> 8) & 0x00FF00) as i32;
        }
        for x in r.max(l)..w {
            let k = va[row + x] as u32; let c = px[row + x] as u32;
            px[row + x] = ((((c & 0xFF00FF) * k) >> 8) & 0xFF00FF
                | (((c & 0x00FF00) * k) >> 8) & 0x00FF00) as i32;
        }
        let scan = (y & 3) == 0;
        for x in 0..w {
            let c = px[row + x];
            let mut r = ((c >> 16) & 255) as i32;
            let mut g = ((c >> 8) & 255) as i32;
            let mut b = (c & 255) as i32;
            let luma = (r * 54 + g * 183 + b * 19) >> 8;
            if luma < 92 {
                b = (b + (92 - luma) / 7 + 2).min(255);
                g = (g + (92 - luma) / 12).min(255);
                r = (r - (92 - luma) / 18).max(0);
            } else if luma > 160 {
                r = (r + (luma - 160) / 10 + 2).min(255);
                g = (g + (luma - 160) / 22).min(255);
            }
            let nz = super::material_noise(
                x as i32 + frame_salt * 17,
                y as i32 - frame_salt * 11);
            let mut grain = ((((nz as u32) >> 29) as i32) & 7) - 3;
            if scan { grain -= 1; }
            r = super::clamp_u8(r + grain);
            g = super::clamp_u8(g + grain);
            b = super::clamp_u8(b + grain);
            px[row + x] = (r << 16) | (g << 8) | b;
        }
    }
}
