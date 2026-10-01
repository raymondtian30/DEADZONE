/// Wall + door strip fills. Java casts rays (DDA) and pre-shades each
/// strip; native code does the vertical pixel fills.
/// kind: 0 skip, 1 wall, 2 door. Door uses flat c0/c1 bands.
/// Textured walls sample wall_tex with lit/fog + hi/shadow + seam.
/// zbuffer[i] = corrected[i]. Safety: valid pointers + element lengths.
use crate::{clamp_u8, floor_mod};
#[no_mangle]
pub unsafe extern "C" fn fpsgame_wall_strips(
    px: *mut i32, width: i32, height: i32, n: i32,
    sx: *const i32, xb: *const i32, kind: *const i32,
    y0: *const i32, y1: *const i32,
    c0: *const i32, c1: *const i32, c2: *const i32,
    m1: *const i32, m2: *const i32,
    tex_u: *const i32, syv: *const i32, whv: *const i32,
    flags: *const i32, lit_q16: *const i32, fog_q8: *const i32,
    wall_tex: *const i32, wall_tw: i32, wall_th: i32,
    corrected: *const f64, zbuffer: *mut f64,
) {
    if px.is_null() || n <= 0 || width <= 0 || height <= 0 { return; }
    let w = width as usize; let h = height as usize; let n = n as usize;
    let px = core::slice::from_raw_parts_mut(px, w * h);
    macro_rules! sl { ($p:expr) => { core::slice::from_raw_parts($p, n) }; }
    let (sx, xb, kind, y0, y1) = (sl!(sx), sl!(xb), sl!(kind), sl!(y0), sl!(y1));
    let (c0, c1, c2, m1, m2) = (sl!(c0), sl!(c1), sl!(c2), sl!(m1), sl!(m2));
    let (tu, sy, wh, fl) = (sl!(tex_u), sl!(syv), sl!(whv), sl!(flags));
    let (lit, fog, corr) = (sl!(lit_q16), sl!(fog_q8), sl!(corrected));
    let wtex = if wall_tex.is_null() || wall_tw <= 0 || wall_th <= 0 {
        None
    } else {
        Some(core::slice::from_raw_parts(
            wall_tex, (wall_tw as usize) * (wall_th as usize)))
    };
    if !zbuffer.is_null() {
        let zb = core::slice::from_raw_parts_mut(zbuffer, n);
        for i in 0..n { zb[i] = corr[i]; }
    }
    for i in 0..n {
        let k = kind[i];
        if k == 0 { continue; }
        let xa = sx[i].clamp(0, width) as usize;
        let xe = xb[i].clamp(0, width) as usize;
        if xa >= xe { continue; }
        let top = y0[i].clamp(0, height);
        let bot = y1[i].clamp(0, height);
        if top >= bot { continue; }
        let mm1 = m1[i].clamp(top, bot);
        let mm2 = m2[i].clamp(mm1, bot);
        if k == 2 {
            for y in top..bot {
                let c = if y < mm1 { c0[i] } else { c1[i] };
                let row = (y as usize) * w;
                for x in xa..xe { px[row + x] = c; }
            }
            continue;
        }
        let litf = (lit[i] as f64) / 65536.0;
        let fogf = (fog[i] as f64) / 256.0;
        let keep = 1.0 - fogf * 0.58;
        let hi = (fl[i] & 1) != 0; let sh = (fl[i] & 2) != 0;
        let seam = (fl[i] & 4) != 0;
        for x in xa..xe {
            let scol = seam && (x as i32) == sx[i];
            let mut idx = (top as usize) * w + x;
            for y in top..bot {
                let mut c: i32;
                if let Some(t) = wtex {
                    let tv = super::floor_mod(
                        (y - sy[i]) * wall_th / wh[i].max(1), wall_th) as usize;
                    let tuc = (tu[i] as usize).min((wall_tw as usize) - 1);
                    let s = t[tv * (wall_tw as usize) + tuc];
                    let mut r = ((((s >> 16) & 255) as f64) * litf * keep
                        + 12.0 * (1.0 - keep)) as i32;
                    let mut g = ((((s >> 8) & 255) as f64) * litf * keep
                        + 17.0 * (1.0 - keep)) as i32;
                    let mut b = ((((s & 255) as f64)) * litf * keep
                        + 22.0 * (1.0 - keep)) as i32;
                    if hi { r += 18; g += 17; b += 12; }
                    if sh { r = r * 62 / 100; g = g * 62 / 100; b = b * 62 / 100; }
                    c = (super::clamp_u8(r) << 16)
                        | (super::clamp_u8(g) << 8) | super::clamp_u8(b);
                } else if y < mm1 { c = c0[i]; }
                else if y < mm2 { c = c1[i]; }
                else { c = c2[i]; }
                if scol {
                    let r = ((c >> 16) & 255) * 220 / 255;
                    let g = ((c >> 8) & 255) * 220 / 255;
                    let b = (c & 255) * 220 / 255;
                    c = (r << 16) | (g << 8) | b;
                }
                px[idx] = c; idx += w;
            }
        }
    }
}
