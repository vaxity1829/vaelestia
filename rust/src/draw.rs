//! The bars, drawn on the processor: rounded ends, a soft shadow, and the
//! widget's perspective, straight into the picture the window shows.
//!
//! A visualiser is a few thousand pixels. Drawing them here costs less than
//! waking the graphics chip to draw them.

/// How the widget looks, in its own flat units.
#[derive(Clone, Debug, PartialEq)]
pub struct Look {
    pub width: f32,
    pub height: f32,
    pub bars: usize,
    pub gap: f32,
    pub bar_width: f32,
    /// What a silent bar still shows.
    pub least: f32,
    pub mirror: bool,
    /// Red, green, blue, opacity.
    pub colour: [u8; 4],
    pub shadow: bool,
}

/// The shadow of what is not on a card: how far down, how soft, how dark.
const DROP: f32 = 2.0;
const SOFT: f32 = 7.0;
const DARK: f32 = 0.45;

/// How far outside the widget's own corners anything is drawn, in flat units.
pub fn reach(look: &Look) -> f32 {
    if look.shadow {
        SOFT + DROP + 1.0
    } else {
        1.0
    }
}

/// Each bar's height: the loudness of the band it stands for.
pub fn heights(look: &Look, levels: &[f32], out: &mut Vec<f32>) {
    out.clear();
    for index in 0..look.bars {
        let level = if levels.is_empty() {
            0.0
        } else {
            levels[index * levels.len() / look.bars].clamp(0.0, 1.0)
        };
        out.push((look.height * level).max(look.bar_width.min(look.least)));
    }
}

/// The flat widget laid onto its four corners on the screen, and back.
#[derive(Clone, Copy)]
pub struct Plane {
    /// Flat to picture.
    to: [f32; 9],
    /// Picture to flat.
    back: [f32; 9],
}

impl Plane {
    /// Corners in the picture's pixels: top left, top right, bottom right,
    /// bottom left. None if they make no shape.
    pub fn new(width: f32, height: f32, corners: [(f32, f32); 4]) -> Option<Self> {
        if !(width > 0.0 && height > 0.0) {
            return None;
        }
        let [p0, p1, p2, p3] = corners.map(|(x, y)| (f64::from(x), f64::from(y)));
        let (dx1, dx2, dx3) = (p1.0 - p2.0, p3.0 - p2.0, p0.0 - p1.0 + p2.0 - p3.0);
        let (dy1, dy2, dy3) = (p1.1 - p2.1, p3.1 - p2.1, p0.1 - p1.1 + p2.1 - p3.1);
        let (g, h) = if dx3.abs() < 1e-6 && dy3.abs() < 1e-6 {
            (0.0, 0.0)
        } else {
            let det = dx1 * dy2 - dx2 * dy1;
            if det.abs() < 1e-9 {
                return None;
            }
            ((dx3 * dy2 - dx2 * dy3) / det, (dx1 * dy3 - dx3 * dy1) / det)
        };
        let (w, t) = (f64::from(width), f64::from(height));
        // The unit square onto the corners, then the widget onto the square.
        let m = [
            (p1.0 - p0.0 + g * p1.0) / w,
            (p3.0 - p0.0 + h * p3.0) / t,
            p0.0,
            (p1.1 - p0.1 + g * p1.1) / w,
            (p3.1 - p0.1 + h * p3.1) / t,
            p0.1,
            g / w,
            h / t,
            1.0,
        ];
        let adjugate = [
            m[4] * m[8] - m[5] * m[7],
            m[2] * m[7] - m[1] * m[8],
            m[1] * m[5] - m[2] * m[4],
            m[5] * m[6] - m[3] * m[8],
            m[0] * m[8] - m[2] * m[6],
            m[2] * m[3] - m[0] * m[5],
            m[3] * m[7] - m[4] * m[6],
            m[1] * m[6] - m[0] * m[7],
            m[0] * m[4] - m[1] * m[3],
        ];
        let det = m[0] * adjugate[0] + m[1] * adjugate[3] + m[2] * adjugate[6];
        if det.abs() < 1e-12 {
            return None;
        }
        Some(Self {
            to: m.map(|v| v as f32),
            back: adjugate.map(|v| (v / det) as f32),
        })
    }

    /// Where a flat point lands in the picture.
    pub fn picture(&self, u: f32, v: f32) -> (f32, f32) {
        let m = &self.to;
        let q = m[6] * u + m[7] * v + m[8];
        (
            (m[0] * u + m[1] * v + m[2]) / q,
            (m[3] * u + m[4] * v + m[5]) / q,
        )
    }

    /// The flat point a picture's point shows.
    #[inline]
    pub fn flat(&self, x: f32, y: f32) -> Flat {
        let m = &self.back;
        let q = m[6] * x + m[7] * y + m[8];
        Flat {
            u: (m[0] * x + m[1] * y + m[2]) / q,
            v: (m[3] * x + m[4] * y + m[5]) / q,
            q,
        }
    }

    /// How many flat units one pixel crosses at `at`, going the way (nx, ny).
    #[inline]
    pub fn pixel(&self, at: Flat, nx: f32, ny: f32) -> f32 {
        let m = &self.back;
        let across = ((m[0] - at.u * m[6]) * nx + (m[3] - at.v * m[6]) * ny) / at.q;
        let down = ((m[1] - at.u * m[7]) * nx + (m[4] - at.v * m[7]) * ny) / at.q;
        (across * across + down * down).sqrt().max(1e-6)
    }

    /// The pixels a flat rectangle can touch, within a picture of this size:
    /// left, top, right, bottom.
    pub fn touched(&self, x0: f32, y0: f32, x1: f32, y1: f32, width: usize, height: usize) -> (usize, usize, usize, usize) {
        let corners = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)].map(|(u, v)| self.picture(u, v));
        let least = |f: fn(&(f32, f32)) -> f32| corners.iter().map(f).fold(f32::MAX, f32::min);
        let most = |f: fn(&(f32, f32)) -> f32| corners.iter().map(f).fold(f32::MIN, f32::max);
        let clip = |v: f32, limit: usize| v.clamp(0.0, limit as f32) as usize;
        (
            clip(least(|p| p.0).floor(), width),
            clip(least(|p| p.1).floor(), height),
            clip(most(|p| p.0).ceil(), width),
            clip(most(|p| p.1).ceil(), height),
        )
    }
}

/// A point of the flat widget, seen through one pixel.
#[derive(Clone, Copy)]
pub struct Flat {
    pub u: f32,
    pub v: f32,
    q: f32,
}

/// A rounded box: its middle, half its size and the rounding of its corners.
#[derive(Clone, Copy)]
pub struct Round {
    pub cx: f32,
    pub cy: f32,
    pub hw: f32,
    pub hh: f32,
    pub radius: f32,
}

impl Round {
    /// The box at (x, y), its corners no rounder than it has room for.
    pub fn new(x: f32, y: f32, width: f32, height: f32, radius: f32) -> Self {
        Self {
            cx: x + width / 2.0,
            cy: y + height / 2.0,
            hw: width / 2.0,
            hh: height / 2.0,
            radius: radius.min(width / 2.0).min(height / 2.0).max(0.0),
        }
    }

    fn bar(look: &Look, index: usize, height: f32) -> Self {
        let x = index as f32 * (look.bar_width + look.gap);
        let y = if look.mirror {
            (look.height - height) / 2.0
        } else {
            look.height - height
        };
        Self::new(x, y, look.bar_width, height, look.bar_width)
    }

    /// How far a point is outside (negative: inside), and which way is out.
    #[inline]
    pub fn distance(&self, u: f32, v: f32) -> (f32, f32, f32) {
        let (px, py) = (u - self.cx, v - self.cy);
        let qx = px.abs() - (self.hw - self.radius);
        let qy = py.abs() - (self.hh - self.radius);
        if qx > 0.0 && qy > 0.0 {
            let length = (qx * qx + qy * qy).sqrt();
            (
                length - self.radius,
                qx / length * px.signum(),
                qy / length * py.signum(),
            )
        } else if qx > qy {
            (qx - self.radius, px.signum(), 0.0)
        } else {
            (qy - self.radius, 0.0, py.signum())
        }
    }
}

/// A picture, and the working room for drawing one.
#[derive(Default)]
pub struct Canvas {
    pub width: usize,
    pub height: usize,
    cover: Vec<u8>,
    shade: Vec<u8>,
}

impl Canvas {
    pub fn resize(&mut self, width: usize, height: usize) {
        self.width = width;
        self.height = height;
        self.cover = vec![0; width * height];
        self.shade = vec![0; width * height];
    }

    /// Draws the bars into `out`: rows from the top, blue green red opacity,
    /// colours already multiplied by the opacity.
    pub fn draw(&mut self, look: &Look, plane: &Plane, heights: &[f32], out: &mut [u32]) {
        debug_assert_eq!(out.len(), self.width * self.height);
        self.cover.fill(0);
        self.shade.fill(0);
        for (index, &height) in heights.iter().enumerate() {
            let bar = Round::bar(look, index, height);
            if look.shadow {
                let mut below = bar;
                below.cy += DROP;
                self.fill(plane, below, SOFT, true);
            }
            self.fill(plane, bar, 0.0, false);
        }
        let [red, green, blue, alpha] = look.colour.map(u32::from);
        for ((pixel, &cover), &shade) in out.iter_mut().zip(&self.cover).zip(&self.shade) {
            if cover == 0 && shade == 0 {
                *pixel = 0;
                continue;
            }
            let a = u32::from(cover) * alpha / 255;
            // The shadow is black: it only adds to the opacity.
            let under = (f32::from(shade) * DARK) as u32 * (255 - a) / 255;
            *pixel = (a + under) << 24
                | (red * a / 255) << 16
                | (green * a / 255) << 8
                | (blue * a / 255);
        }
    }

    /// Lays one bar into the coverage, or `soft` units wide into the shadow.
    fn fill(&mut self, plane: &Plane, bar: Round, soft: f32, shadow: bool) {
        let grow = soft + 1.0;
        let (left, top, right, bottom) = plane.touched(
            bar.cx - bar.hw - grow,
            bar.cy - bar.hh - grow,
            bar.cx + bar.hw + grow,
            bar.cy + bar.hh + grow,
            self.width,
            self.height,
        );
        for y in top..bottom {
            let py = y as f32 + 0.5;
            let row = y * self.width;
            for x in left..right {
                let at = plane.flat(x as f32 + 0.5, py);
                let (distance, nx, ny) = bar.distance(at.u, at.v);
                // Far outside needs no sum for the edge.
                if distance > soft + 8.0 {
                    continue;
                }
                if shadow {
                    // A blurred edge: half dark on the bar's own edge.
                    let t = (0.5 - distance / (2.0 * soft)).clamp(0.0, 1.0);
                    let part = (t * t * (3.0 - 2.0 * t) * 255.0) as u32;
                    if part > 0 {
                        // Neighbours' shadows run together.
                        let old = u32::from(self.shade[row + x]);
                        self.shade[row + x] = (old + part * (255 - old) / 255) as u8;
                    }
                } else {
                    let pixel = plane.pixel(at, nx, ny);
                    let part = ((0.5 - distance / pixel).clamp(0.0, 1.0) * 255.0) as u8;
                    self.cover[row + x] = self.cover[row + x].max(part);
                }
            }
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn look() -> Look {
        Look {
            width: 100.0,
            height: 50.0,
            bars: 4,
            gap: 4.0,
            bar_width: 22.0,
            least: 4.0,
            mirror: false,
            colour: [10, 200, 30, 255],
            shadow: false,
        }
    }

    fn picture(look: &Look, corners: [(f32, f32); 4], levels: &[f32]) -> Vec<u32> {
        let mut canvas = Canvas::default();
        canvas.resize(120, 70);
        let mut out = vec![0; 120 * 70];
        let mut tall = Vec::new();
        heights(look, levels, &mut tall);
        let plane = Plane::new(look.width, look.height, corners).unwrap();
        canvas.draw(look, &plane, &tall, &mut out);
        out
    }

    const FLAT: [(f32, f32); 4] = [(10.0, 10.0), (110.0, 10.0), (110.0, 60.0), (10.0, 60.0)];

    #[test]
    fn a_full_bar_fills_its_place_and_the_gap_stays_empty() {
        let out = picture(&look(), FLAT, &[1.0, 0.0, 1.0, 0.0]);
        let at = |x: usize, y: usize| out[y * 120 + x];
        assert_eq!(at(21, 35), 0xff0a_c81e, "inside the first bar");
        assert_eq!(at(10 + 24, 35), 0, "in the gap");
        assert_eq!(at(10 + 37, 20), 0, "above the silent second bar");
        assert_eq!(at(10 + 37, 58), 0xff0a_c81e, "the silent bar's stub");
        assert_eq!(at(5, 5), 0);
    }

    #[test]
    fn heights_follow_the_bands() {
        let mut tall = Vec::new();
        heights(&look(), &[0.0, 0.0, 0.5, 0.0, 1.0, 0.0, 2.0, 0.0], &mut tall);
        assert_eq!(tall, vec![4.0, 25.0, 50.0, 50.0]);
    }

    #[test]
    fn corners_land_where_they_were_asked() {
        let corners = [(20.0, 5.0), (100.0, 15.0), (110.0, 65.0), (5.0, 55.0)];
        let plane = Plane::new(100.0, 50.0, corners).unwrap();
        for (flat, want) in [(0.0, 0.0), (100.0, 0.0), (100.0, 50.0), (0.0, 50.0)]
            .into_iter()
            .zip(corners)
        {
            let got = plane.picture(flat.0, flat.1);
            assert!((got.0 - want.0).abs() < 0.01 && (got.1 - want.1).abs() < 0.01, "{got:?} {want:?}");
        }
    }

    #[test]
    fn a_shadow_falls_below_and_no_shape_is_refused() {
        let mut shaded = look();
        shaded.shadow = true;
        let out = picture(&shaded, FLAT, &[0.5; 4]);
        let below = out[63 * 120 + 21];
        assert!(below >> 24 > 0 && below & 0x00ff_ffff == 0, "{below:08x}");
        assert!(Plane::new(10.0, 10.0, [(0.0, 0.0); 4]).is_none());
    }
}
