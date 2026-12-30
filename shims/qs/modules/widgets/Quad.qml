pragma Singleton

// The geometry of Free Transform: a widget's rectangle drawn onto any four
// corners. Points are [x, y], clockwise from the top left.
import QtQuick
import Quickshell

Singleton {
    id: root

    // The map from the unit square onto the four points (Heckbert's), as the
    // nine terms of a 3x3 matrix.
    function unitToQuad(p: var): var {
        const [p0, p1, p2, p3] = p;
        const dx3 = p0[0] - p1[0] + p2[0] - p3[0];
        const dy3 = p0[1] - p1[1] + p2[1] - p3[1];
        let g = 0;
        let h = 0;
        if (Math.abs(dx3) > 1e-9 || Math.abs(dy3) > 1e-9) {
            const dx1 = p1[0] - p2[0];
            const dx2 = p3[0] - p2[0];
            const dy1 = p1[1] - p2[1];
            const dy2 = p3[1] - p2[1];
            const den = dx1 * dy2 - dx2 * dy1;
            if (Math.abs(den) < 1e-9)
                return [1, 0, 0, 0, 1, 0, 0, 0, 1];
            g = (dx3 * dy2 - dx2 * dy3) / den;
            h = (dx1 * dy3 - dx3 * dy1) / den;
        }
        return [p1[0] - p0[0] + g * p1[0], p3[0] - p0[0] + h * p3[0], p0[0], p1[1] - p0[1] + g * p1[1], p3[1] - p0[1] + h * p3[1], p0[1], g, h, 1];
    }

    // The transform that carries the rectangle (sx, sy, sw, sh) of an item onto
    // the four points.
    function matrix(sx: real, sy: real, sw: real, sh: real, p: var): matrix4x4 {
        if (sw <= 0 || sh <= 0)
            return Qt.matrix4x4();
        const [a, b, c, d, e, f, g, h, i] = unitToQuad(p);
        // After moving that rectangle onto the unit square.
        const ox = sx / sw;
        const oy = sy / sh;
        const k = i - g * ox - h * oy;
        if (Math.abs(k) < 1e-9)
            return Qt.matrix4x4();
        const m = [a / sw, b / sh, c - a * ox - b * oy, d / sw, e / sh, f - d * ox - e * oy, g / sw, h / sh, k].map(v => v / k);
        return Qt.matrix4x4(m[0], m[1], 0, m[2], m[3], m[4], 0, m[5], 0, 0, 1, 0, m[6], m[7], 0, 1);
    }

    // Convex and the right way round: anything else folds the widget over.
    function convex(p: var, least: real): bool {
        for (let i = 0; i < 4; ++i) {
            const a = p[i];
            const b = p[(i + 1) % 4];
            const c = p[(i + 2) % 4];
            if ((b[0] - a[0]) * (c[1] - b[1]) - (b[1] - a[1]) * (c[0] - b[0]) <= least)
                return false;
        }
        return true;
    }

    function contains(p: var, x: real, y: real): bool {
        for (let i = 0; i < 4; ++i) {
            const a = p[i];
            const b = p[(i + 1) % 4];
            if ((b[0] - a[0]) * (y - a[1]) - (b[1] - a[1]) * (x - a[0]) < 0)
                return false;
        }
        return true;
    }

    function bounds(p: var): rect {
        const xs = p.map(q => q[0]);
        const ys = p.map(q => q[1]);
        const left = Math.min(...xs);
        const top = Math.min(...ys);
        return Qt.rect(left, top, Math.max(...xs) - left, Math.max(...ys) - top);
    }

    // Corners as a widget stores them: how far each is from where it would be,
    // in fractions of the widget's size.
    function points(corners: var, w: real, h: real): var {
        const at = [[0, 0], [w, 0], [w, h], [0, h]];
        if (!corners || corners.length !== 4)
            return at;
        return at.map((p, i) => [p[0] + corners[i][0] * w, p[1] + corners[i][1] * h]);
    }

    function offsets(p: var, w: real, h: real): var {
        const at = [[0, 0], [w, 0], [w, h], [0, h]];
        return p.map((q, i) => [(q[0] - at[i][0]) / w, (q[1] - at[i][1]) / h]);
    }

    // ── Planes ───────────────────────────────────────────────────────────────
    // A perspective grid is the unit square drawn onto four points: u runs
    // along its top side, v down its left one.

    function invert(m: var): var {
        const [a, b, c, d, e, f, g, h, i] = m;
        const A = e * i - f * h;
        const B = f * g - d * i;
        const C = d * h - e * g;
        const det = a * A + b * B + c * C;
        if (Math.abs(det) < 1e-12)
            return null;
        return [A, c * h - b * i, b * f - c * e, B, a * i - c * g, c * d - a * f, C, b * g - a * h, a * e - b * d].map(v => v / det);
    }

    // [x, y, w]: w near or below nought is past the plane's horizon.
    function apply(m: var, x: real, y: real): var {
        const w = m[6] * x + m[7] * y + m[8];
        return [(m[0] * x + m[1] * y + m[2]) / w, (m[3] * x + m[4] * y + m[5]) / w, w];
    }

    // Where a point of the screen is on the plane of the four points, or null.
    function onPlane(p: var, x: real, y: real): var {
        const back = invert(unitToQuad(p));
        if (!back)
            return null;
        const [u, v] = apply(back, x, y);
        return apply(unitToQuad(p), u, v)[2] > 0.1 ? [u, v] : null;
    }

    // How long the plane's sides are on the screen, on average: what a pixel of
    // a widget lying on it is measured against.
    function planeSize(p: var): var {
        const side = (a, b) => Math.hypot(p[a][0] - p[b][0], p[a][1] - p[b][1]);
        return [Math.max(1, (side(0, 1) + side(3, 2)) / 2), Math.max(1, (side(0, 3) + side(1, 2)) / 2)];
    }

    // A w by h widget lying flat with its middle at (u, v), turned so many
    // degrees: where that middle is on the screen and where its corners are.
    // size is the plane's own when the widget was put there; measured against
    // that, it grows and shrinks with the grid. null beyond the horizon.
    function laid(p: var, u: real, v: real, w: real, h: real, size: var, turn: real): var {
        const m = unitToQuad(p);
        const [pw, ph] = size ?? planeSize(p);
        const c = Math.cos(turn * Math.PI / 180);
        const s = Math.sin(turn * Math.PI / 180);
        const quad = [[-w, -h], [w, -h], [w, h], [-w, h]].map(([x, y]) => apply(m, u + (x * c - y * s) / 2 / pw, v + (x * s + y * c) / 2 / ph));
        const middle = apply(m, u, v);
        if (middle[2] < 0.1 || quad.some(q => q[2] < 0.1) || !convex(quad, 100))
            return null;
        return {
            centre: [middle[0], middle[1]],
            quad: quad.map(q => [q[0], q[1]])
        };
    }

    // The same for a widget with a shape of its own on the plane: shape is how
    // far each of its corners is from (u, v), drawn so many times as big.
    function kept(p: var, u: real, v: real, shape: var, size: var, by: real, turn: real): var {
        const m = unitToQuad(p);
        const [pw, ph] = size ?? planeSize(p);
        const c = Math.cos(turn * Math.PI / 180);
        const s = Math.sin(turn * Math.PI / 180);
        const quad = shape.map(([du, dv]) => {
            const x = du * pw * by;
            const y = dv * ph * by;
            return apply(m, u + (x * c - y * s) / pw, v + (x * s + y * c) / ph);
        });
        if (quad.some(q => q[2] < 0.1) || !convex(quad, 100))
            return null;
        return {
            centre: [quad.reduce((sum, q) => sum + q[0], 0) / 4, quad.reduce((sum, q) => sum + q[1], 0) / 4],
            quad: quad.map(q => [q[0], q[1]])
        };
    }

    // The nearest place along a plane's axis where the middle or a side of
    // something this half wide meets one of the lines between cells.
    function toCell(t: real, half: real, cells: int, near: real): real {
        let off = near;
        let to = t;
        for (let k = 0; k <= cells; ++k) {
            for (const edge of [-half, 0, half]) {
                const d = k / cells - (t + edge);
                if (Math.abs(d) < off) {
                    off = Math.abs(d);
                    to = t + d;
                }
            }
        }
        return to;
    }

    // A plane round a set of points: the furthest out towards each corner, a
    // little further, or the box round them where those would leave some out.
    function around(all: var): var {
        const most = f => all.reduce((best, p) => f(p) > f(best) ? p : best);
        let quad = [most(p => -p[0] - p[1]), most(p => p[0] - p[1]), most(p => p[0] + p[1]), most(p => p[1] - p[0])];
        const holds = q => {
            const at = onPlane(quad, q[0], q[1]);
            return at !== null && at.every(t => t > -0.03 && t < 1.03);
        };
        if (!convex(quad, 100) || !all.every(holds)) {
            const b = bounds(all);
            quad = [[b.x, b.y], [b.x + b.width, b.y], [b.x + b.width, b.y + b.height], [b.x, b.y + b.height]];
        }
        const m = unitToQuad(quad);
        const wider = [[-0.04, -0.04], [1.04, -0.04], [1.04, 1.04], [-0.04, 1.04]].map(([u, v]) => apply(m, u, v));
        return wider.every(q => q[2] > 0.1) && convex(wider, 100) ? wider.map(q => [q[0], q[1]]) : quad;
    }

    // The grid point or line a point is near, of cols by rows on the four
    // points; null when it is near neither.
    function caught(p: var, cols: int, rows: int, x: real, y: real, atPoint: real, atLine: real): var {
        const m = unitToQuad(p);
        let best = null;
        let near = atPoint;
        for (let i = 0; i <= cols; ++i) {
            for (let j = 0; j <= rows; ++j) {
                const q = apply(m, i / cols, j / rows);
                const off = Math.hypot(q[0] - x, q[1] - y);
                if (off < near) {
                    near = off;
                    best = [q[0], q[1]];
                }
            }
        }
        if (best)
            return best;
        near = atLine;
        const along = (a, b) => {
            const dx = b[0] - a[0];
            const dy = b[1] - a[1];
            const t = Math.max(0, Math.min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / Math.max(1e-6, dx * dx + dy * dy)));
            const q = [a[0] + dx * t, a[1] + dy * t];
            const off = Math.hypot(q[0] - x, q[1] - y);
            if (off < near) {
                near = off;
                best = q;
            }
        };
        for (let i = 0; i <= cols; ++i)
            along(apply(m, i / cols, 0), apply(m, i / cols, 1));
        for (let j = 0; j <= rows; ++j)
            along(apply(m, 0, j / rows), apply(m, 1, j / rows));
        return best;
    }
}
