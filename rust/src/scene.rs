//! What the shell's other widgets hand over to be drawn: boxes, arcs and
//! pictures (of text, made once by the shell), in the widget's flat units.
//!
//!   b X Y W H RADIUS COLOUR               a rounded box
//!   a CX CY RADIUS THICK FROM SWEEP COLOUR   an arc with round ends, degrees
//!                                            clockwise from three o'clock
//!   i ID X Y W H COLOUR [X0 X1 ALPHA]...  a picture stretched to a box, in a
//!                                         colour; fainter between X0 and X1
//!                                         (from its left) where those are given
//!   c [X Y W H]                           nothing after it outside this box

use std::collections::HashMap;

use crate::draw::{Plane, Round};

#[derive(Clone, Debug, PartialEq)]
pub enum Shape {
    Clip(Option<[f32; 4]>),
    Box {
        x: f32,
        y: f32,
        w: f32,
        h: f32,
        radius: f32,
        colour: [u8; 4],
    },
    Arc {
        cx: f32,
        cy: f32,
        radius: f32,
        thick: f32,
        from: f32,
        sweep: f32,
        colour: [u8; 4],
    },
    Picture {
        id: String,
        x: f32,
        y: f32,
        w: f32,
        h: f32,
        colour: [u8; 4],
        /// Left, right and opacity.
        spans: Vec<[f32; 3]>,
    },
}

/// How much of each pixel a picture covers.
pub struct Picture {
    pub width: usize,
    pub height: usize,
    pub alpha: Vec<u8>,
    /// Not 0 where there is any ink within `REACH_INK` of the pixel. Most of a
    /// picture of words has none near, and is passed over at a glance.
    near: Vec<u8>,
}

const REACH_INK: usize = 3;

impl Picture {
    pub fn new(width: usize, height: usize, alpha: Vec<u8>) -> Self {
        let mut across = vec![0; alpha.len()];
        for (row, out) in alpha.chunks(width.max(1)).zip(across.chunks_mut(width.max(1))) {
            for (x, out) in out.iter_mut().enumerate() {
                *out = row[x.saturating_sub(REACH_INK)..(x + REACH_INK + 1).min(width)].iter().fold(0, |all, a| all | a);
            }
        }
        let mut near = vec![0; alpha.len()];
        for y in 0..height {
            for from in y.saturating_sub(REACH_INK)..(y + REACH_INK + 1).min(height) {
                for x in 0..width {
                    near[y * width + x] |= across[from * width + x];
                }
            }
        }
        Self { width, height, alpha, near }
    }

    /// Whether anything can be seen within `REACH_INK` of a point of the picture.
    #[inline]
    fn inked(&self, x: f32, y: f32) -> bool {
        let reach = REACH_INK as f32;
        if !(x > -reach && y > -reach && x < self.width as f32 + reach && y < self.height as f32 + reach) {
            return false;
        }
        let x = (x as usize).min(self.width.saturating_sub(1));
        let y = (y as usize).min(self.height.saturating_sub(1));
        self.near.get(y * self.width + x).is_some_and(|&ink| ink != 0)
    }

    /// The coverage at a point in pixels of the picture, between its pixels.
    #[inline]
    fn at(&self, x: f32, y: f32) -> f32 {
        let (x, y) = (x - 0.5, y - 0.5);
        if !(x > -1.0 && y > -1.0 && x < self.width as f32 && y < self.height as f32) {
            return 0.0;
        }
        // Rounded down by cutting off, a whole one up so that nothing is below 0.
        let (left, top) = ((x + 1.0) as usize, (y + 1.0) as usize);
        let (fx, fy) = (x + 1.0 - left as f32, y + 1.0 - top as f32);
        let pixel = |x: usize, y: usize| {
            if x == 0 || y == 0 || x > self.width || y > self.height {
                0.0
            } else {
                f32::from(self.alpha[(y - 1) * self.width + x - 1])
            }
        };
        let upper = pixel(left, top) + (pixel(left + 1, top) - pixel(left, top)) * fx;
        let lower = pixel(left, top + 1) + (pixel(left + 1, top + 1) - pixel(left, top + 1)) * fx;
        (upper + (lower - upper) * fy) / 255.0
    }
}

pub fn colour(text: &str) -> Option<[u8; 4]> {
    let hex = text.strip_prefix('#')?;
    let value = u32::from_str_radix(hex, 16).ok()?;
    let [a, r, g, b] = value.to_be_bytes();
    match hex.len() {
        6 => Some([r, g, b, 255]),
        8 => Some([r, g, b, a]),
        _ => None,
    }
}

/// None for a command that is not one of these, or does not add up.
pub fn parse(command: &str) -> Option<Shape> {
    let words: Vec<&str> = command.split_ascii_whitespace().collect();
    let number = |at: usize| words.get(at)?.parse::<f32>().ok().filter(|v| v.is_finite() && v.abs() < 100_000.0);
    match *words.first()? {
        "c" if words.len() == 1 => Some(Shape::Clip(None)),
        "c" if words.len() == 5 => Some(Shape::Clip(Some([number(1)?, number(2)?, number(3)?, number(4)?]))),
        "b" if words.len() == 7 => Some(Shape::Box {
            x: number(1)?,
            y: number(2)?,
            w: number(3)?,
            h: number(4)?,
            radius: number(5)?,
            colour: colour(words[6])?,
        }),
        "a" if words.len() == 8 => Some(Shape::Arc {
            cx: number(1)?,
            cy: number(2)?,
            radius: number(3)?,
            thick: number(4)?,
            from: number(5)?,
            sweep: number(6)?.clamp(0.0, 360.0),
            colour: colour(words[7])?,
        }),
        "i" if words.len() >= 7 && (words.len() - 7) % 3 == 0 => {
            let mut spans = Vec::new();
            for at in (7..words.len()).step_by(3) {
                spans.push([number(at)?, number(at + 1)?, number(at + 2)?.clamp(0.0, 1.0)]);
            }
            Some(Shape::Picture {
                id: words[1].to_owned(),
                x: number(2)?,
                y: number(3)?,
                w: number(4)?,
                h: number(5)?,
                colour: colour(words[6])?,
                spans,
            })
        }
        _ => None,
    }
}

/// Lays `colour` over a pixel (blue, green, red, opacity, multiplied by it),
/// covering this much of it.
#[inline]
fn over(pixel: &mut u32, colour: [u8; 4], cover: f32) {
    let a = cover * f32::from(colour[3]) / 255.0;
    if a <= 0.002 {
        return;
    }
    let keep = 1.0 - a;
    let [b, g, r, alpha] = pixel.to_le_bytes();
    let mix = |new: u8, old: u8| (f32::from(new) * a + f32::from(old) * keep + 0.5) as u8;
    *pixel = u32::from_le_bytes([
        mix(colour[2], b),
        mix(colour[1], g),
        mix(colour[0], r),
        mix(255, alpha),
    ]);
}

/// Draws the shapes into `out`, which is cleared first.
pub fn paint(shapes: &[Shape], plane: &Plane, pictures: &HashMap<String, Picture>, out: &mut [u32], width: usize, height: usize) {
    out.fill(0);
    let mut clip: Option<[f32; 4]> = None;
    for shape in shapes {
        // The flat rectangle the shape lies in.
        let (mut x0, mut y0, mut x1, mut y1) = match shape {
            Shape::Clip(to) => {
                clip = *to;
                continue;
            }
            Shape::Box { x, y, w, h, .. } | Shape::Picture { x, y, w, h, .. } => (*x, *y, x + w, y + h),
            Shape::Arc { cx, cy, radius, thick, .. } => {
                let reach = radius + thick / 2.0;
                (cx - reach, cy - reach, cx + reach, cy + reach)
            }
        };
        // A pixel over, for the soft edge; then only what the clip lets through.
        x0 -= 1.0;
        y0 -= 1.0;
        x1 += 1.0;
        y1 += 1.0;
        if let Some([cx, cy, cw, ch]) = clip {
            x0 = x0.max(cx);
            y0 = y0.max(cy);
            x1 = x1.min(cx + cw);
            y1 = y1.min(cy + ch);
        }
        if x1 <= x0 || y1 <= y0 {
            continue;
        }
        let (left, top, right, bottom) = plane.touched(x0, y0, x1, y1, width, height);
        let inside = |u: f32, v: f32| clip.is_none_or(|[x, y, w, h]| u >= x && v >= y && u < x + w && v < y + h);
        let mut each = |draw: &mut dyn FnMut(&mut u32, crate::draw::Flat)| {
            for y in top..bottom {
                let py = y as f32 + 0.5;
                for x in left..right {
                    let at = plane.flat(x as f32 + 0.5, py);
                    if inside(at.u, at.v) {
                        draw(&mut out[y * width + x], at);
                    }
                }
            }
        };
        match shape {
            Shape::Clip(_) => {}
            Shape::Box { x, y, w, h, radius, colour } => {
                if *w <= 0.0 || *h <= 0.0 {
                    continue;
                }
                let round = Round::new(*x, *y, *w, *h, *radius);
                each(&mut |pixel, at| {
                    let (distance, nx, ny) = round.distance(at.u, at.v);
                    if distance < 8.0 {
                        let cover = (0.5 - distance / plane.pixel(at, nx, ny)).clamp(0.0, 1.0);
                        over(pixel, *colour, cover);
                    }
                });
            }
            Shape::Arc { cx, cy, radius, thick, from, sweep, colour } => {
                if *thick <= 0.0 || *sweep <= 0.0 {
                    continue;
                }
                let end = |degrees: f32| {
                    let angle = degrees.to_radians();
                    (cx + radius * angle.cos(), cy + radius * angle.sin())
                };
                let (first, last) = (end(*from), end(from + sweep));
                let half = thick / 2.0;
                each(&mut |pixel, at| {
                    let (dx, dy) = (at.u - cx, at.v - cy);
                    let far = (dx * dx + dy * dy).sqrt();
                    let round = (dy.atan2(dx).to_degrees() - from).rem_euclid(360.0);
                    // How far from the arc's middle line, and which way.
                    let (distance, nx, ny) = if round <= *sweep {
                        let side = if far >= *radius { 1.0 } else { -1.0 };
                        let unit = far.max(1e-6);
                        ((far - radius).abs(), side * dx / unit, side * dy / unit)
                    } else {
                        let to = |p: (f32, f32)| (at.u - p.0, at.v - p.1);
                        let (a, b) = (to(first), to(last));
                        let near = if a.0 * a.0 + a.1 * a.1 < b.0 * b.0 + b.1 * b.1 { a } else { b };
                        let length = (near.0 * near.0 + near.1 * near.1).sqrt();
                        let unit = length.max(1e-6);
                        (length, near.0 / unit, near.1 / unit)
                    };
                    if distance - half < 8.0 {
                        let cover = (0.5 - (distance - half) / plane.pixel(at, nx, ny)).clamp(0.0, 1.0);
                        over(pixel, *colour, cover);
                    }
                });
            }
            Shape::Picture { id, x, y, w, h, colour, spans } => {
                let Some(picture) = pictures.get(id) else { continue };
                if *w <= 0.0 || *h <= 0.0 {
                    continue;
                }
                let (sx, sy) = (picture.width as f32 / w, picture.height as f32 / h);
                // Read at four places in each pixel and averaged: the pictures
                // are twice as fine as the screen, and stay sharp that way. How
                // far apart the places lie in the picture is as good as the same
                // all over it, so that is worked out once.
                let (mx, my) = plane.picture(x + w / 2.0, y + h / 2.0);
                let (here, right, below) = (plane.flat(mx, my), plane.flat(mx + 0.25, my), plane.flat(mx, my + 0.25));
                let (ax, ay) = ((right.u - here.u) * sx, (right.v - here.v) * sy);
                let (bx, by) = ((below.u - here.u) * sx, (below.v - here.v) * sy);
                // As long as the four places stay within what `inked` looks at.
                let glance = ax.abs() + bx.abs() < 1.5 && ay.abs() + by.abs() < 1.5;
                each(&mut |pixel, at| {
                    let u = at.u - x;
                    let (cu, cv) = (u * sx, (at.v - y) * sy);
                    if glance && !picture.inked(cu, cv) {
                        return;
                    }
                    let mut cover = (picture.at(cu - ax - bx, cv - ay - by)
                        + picture.at(cu + ax - bx, cv + ay - by)
                        + picture.at(cu - ax + bx, cv - ay + by)
                        + picture.at(cu + ax + bx, cv + ay + by))
                        / 4.0;
                    if cover > 0.0 {
                        if let Some(span) = spans.iter().find(|s| u >= s[0] && u < s[1]) {
                            cover *= span[2];
                        }
                        over(pixel, *colour, cover);
                    }
                });
            }        }
    }
}

/// How far past the widget's edges its shadow goes, in flat units.
pub const REACH: f32 = 16.0;

/// Working room for a shadow, kept from one frame to the next.
#[derive(Default)]
pub struct Shade {
    soft: Vec<u8>,
    turn: Vec<u8>,
}

impl Shade {
    /// Puts a soft shadow under what is drawn, `scale` pixels to a flat unit:
    /// for what is not on a card, to be read over any wallpaper.
    pub fn under(&mut self, out: &mut [u32], width: usize, height: usize, scale: f32) {
        let radius = (3.0 * scale).round().clamp(1.0, 12.0) as usize;
        let drop = (2.0 * scale).round() as usize;
        self.soft.clear();
        self.soft.resize(width * height, 0);
        self.turn.clear();
        self.turn.resize(width * height, 0);
        for y in drop..height {
            for x in 0..width {
                self.soft[y * width + x] = (out[(y - drop) * width + x] >> 24) as u8;
            }
        }
        // Box blurs, three times over, come close to a smooth one.
        for _ in 0..3 {
            blur(&self.soft, &mut self.turn, width, height, 1, width, radius);
            blur(&self.turn, &mut self.soft, height, width, width, 1, radius);
        }
        for (pixel, &shade) in out.iter_mut().zip(&self.soft) {
            if shade == 0 {
                continue;
            }
            let a = *pixel >> 24;
            // The shadow is black: it only adds to the opacity.
            let under = u32::from(shade) * 115 / 255 * (255 - a) / 255;
            *pixel = (*pixel & 0x00ff_ffff) | (a + under) << 24;
        }
    }
}

/// Averages each run of pixels of one line or column with `radius` either side.
fn blur(from: &[u8], to: &mut [u8], along: usize, lines: usize, step: usize, stride: usize, radius: usize) {
    let span = (2 * radius + 1) as u32;
    for line in 0..lines {
        let start = line * stride;
        let pixel = |i: usize| u32::from(from[start + i * step]);
        let mut sum: u32 = (0..radius.min(along)).map(pixel).sum();
        for i in 0..along {
            if i + radius < along {
                sum += pixel(i + radius);
            }
            if i > radius {
                sum -= pixel(i - radius - 1);
            }
            to[start + i * step] = (sum / span) as u8;
        }
    }
}

/// Standard base 64, as the shell sends a picture's pixels.
pub fn unpack(text: &str) -> Option<Vec<u8>> {
    let mut out = Vec::with_capacity(text.len() / 4 * 3);
    let mut held = 0u32;
    let mut bits = 0;
    for byte in text.bytes() {
        let value = match byte {
            b'A'..=b'Z' => byte - b'A',
            b'a'..=b'z' => byte - b'a' + 26,
            b'0'..=b'9' => byte - b'0' + 52,
            b'+' => 62,
            b'/' => 63,
            b'=' => break,
            _ => return None,
        };
        held = held << 6 | u32::from(value);
        bits += 6;
        if bits >= 8 {
            bits -= 8;
            out.push((held >> bits) as u8);
        }
    }
    Some(out)
}

#[cfg(test)]
mod tests {
    use super::*;

    const SIZE: usize = 100;

    fn flat() -> Plane {
        Plane::new(100.0, 100.0, [(0.0, 0.0), (100.0, 0.0), (100.0, 100.0), (0.0, 100.0)]).unwrap()
    }

    fn drawn(commands: &[&str], pictures: &HashMap<String, Picture>) -> Vec<u32> {
        let shapes: Vec<Shape> = commands.iter().map(|c| parse(c).unwrap_or_else(|| panic!("{c}"))).collect();
        let mut out = vec![0; SIZE * SIZE];
        paint(&shapes, &flat(), pictures, &mut out, SIZE, SIZE);
        out
    }

    #[test]
    fn a_box_fills_and_a_clip_cuts_it() {
        let out = drawn(&["b 10 10 50 20 5 #ff0000"], &HashMap::new());
        assert_eq!(out[20 * SIZE + 30], 0xffff_0000);
        assert_eq!(out[40 * SIZE + 30], 0);
        let out = drawn(&["c 0 0 20 100", "b 10 10 50 20 0 #80ffffff"], &HashMap::new());
        assert_eq!(out[20 * SIZE + 30], 0);
        assert_eq!(out[20 * SIZE + 15] >> 24, 128);
    }

    #[test]
    fn an_arc_runs_clockwise_from_where_it_starts() {
        // A quarter from the top to three o'clock.
        let out = drawn(&["a 50 50 30 6 -90 90 #00ff00"], &HashMap::new());
        let at = |x: usize, y: usize| out[y * SIZE + x] >> 24;
        assert_eq!(at(71, 29), 255, "on the way round");
        assert_eq!(at(50, 20), 255, "at the top");
        assert_eq!(at(29, 29), 0, "not anticlockwise");
        assert_eq!(at(50, 50), 0, "not in the middle");
    }

    #[test]
    fn a_picture_is_tinted_and_dimmed_where_asked() {
        let mut pictures = HashMap::new();
        pictures.insert("p1".to_owned(), Picture::new(4, 2, vec![255; 8]));
        let out = drawn(&["i p1 10 10 40 20 #0000ff 20 40 0.5"], &pictures);
        assert_eq!(out[20 * SIZE + 20], 0xff00_00ff);
        assert_eq!(out[20 * SIZE + 40] >> 24, 128);
    }

    #[test]
    fn a_shadow_goes_under_without_colouring() {
        let mut out = drawn(&["b 30 30 40 20 0 #ffffff"], &HashMap::new());
        Shade::default().under(&mut out, SIZE, SIZE, 1.0);
        let below = out[53 * SIZE + 50];
        assert!(below >> 24 > 0 && below & 0x00ff_ffff == 0, "{below:08x}");
        assert_eq!(out[40 * SIZE + 50], 0xffff_ffff);
    }

    #[test]
    fn base_64_and_bad_commands() {
        assert_eq!(unpack("aGVsbG8=").unwrap(), b"hello");
        assert!(unpack("a b").is_none());
        for bad in ["", "z 1", "b 1 2 3", "a 1 2 3 4 5 6 red", "i p 1 2 3 4 #fff 1"] {
            assert!(parse(bad).is_none(), "{bad}");
        }
    }
}
