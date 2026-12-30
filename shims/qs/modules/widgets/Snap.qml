pragma Singleton

// Smart guides, as design tools have them: where a moved or sized box should
// catch (lined up with another, the middle or a margin, the same gap as
// others), and the marks that say why. A box is { x, y, w, h } in any flat
// space: the screen, or the plane of a perspective grid.
import QtQuick
import Quickshell

Singleton {
    id: root

    // Two places this close are the same place.
    readonly property real same: 0.6

    // Further in from a side than this much of the space is not a margin.
    readonly property real marginMost: 0.15

    // A box seen along one axis (0 across, 1 down): a and s are where it starts
    // and how long it is along it, b and t the same the other way.
    function along(box: var, axis: int): var {
        return axis === 0 ? {
            a: box.x,
            s: box.w,
            b: box.y,
            t: box.h
        } : {
            a: box.y,
            s: box.h,
            b: box.x,
            t: box.w
        };
    }

    // Side by side along the axis: they overlap the other way.
    function meet(p: var, q: var): bool {
        return p.b < q.b + q.t - root.same && q.b < p.b + p.t - root.same;
    }

    // Whether something lies between the end of p and the start of q.
    function parted(all: var, p: var, q: var): bool {
        return all.some(k => k !== p && k !== q && meet(k, p) && meet(k, q) && k.a < q.a - root.same && k.a + k.s > p.a + p.s + root.same);
    }

    // The empty stretches between neighbours along an axis: { gap, i, j, axis,
    // from, to, at }, i and j their places in boxes, at where a mark of it goes.
    function gaps(boxes: var, axis: int): var {
        const all = boxes.map(box => along(box, axis));
        const found = [];
        all.forEach((p, i) => all.forEach((q, j) => {
                    const gap = q.a - (p.a + p.s);
                    if (i === j || gap < 1 || !meet(p, q) || parted(all, p, q))
                        return;
                    found.push({
                        gap,
                        i,
                        j,
                        axis,
                        from: p.a + p.s,
                        to: q.a,
                        at: (Math.max(p.b, q.b) + Math.min(p.b + p.t, q.b + q.t)) / 2
                    });
                }));
        return found;
    }

    // How far to move along an axis to catch on the nearest thing within reach,
    // or null. Of two as near, the lower rank wins.
    function nearest(box: var, others: var, room: var, axis: int, reach: real): var {
        const m = along(box, axis);
        const r = along(room, axis);
        const all = others.map(o => along(o, axis));
        let best = null;
        const offer = (by, rank) => {
            const off = Math.abs(by);
            if (off > reach)
                return;
            if (!best || off < best.off - 0.25 || (off < best.off + 0.25 && rank < best.rank))
                best = {
                    by,
                    off,
                    rank
                };
        };
        const mine = [m.a, m.a + m.s / 2, m.a + m.s];
        // A side or the middle of another: like with like first.
        for (const o of all) {
            const theirs = [o.a, o.a + o.s / 2, o.a + o.s];
            theirs.forEach((t, i) => mine.forEach((p, j) => offer(t - p, i === j ? 0 : i !== 1 && j !== 1 ? 1 : 4)));
        }
        // The middle and the sides of the space.
        offer(r.a + r.s / 2 - mine[1], 0);
        offer(r.a - m.a, 2);
        offer(r.a + r.s - mine[2], 2);
        // As far in from a side as another is.
        for (const o of all) {
            for (const margin of [o.a - r.a, r.a + r.s - o.a - o.s]) {
                if (margin < 1 || margin > r.s * root.marginMost)
                    continue;
                offer(r.a + margin - m.a, 3);
                offer(r.a + r.s - margin - mine[2], 3);
            }
        }
        const row = all.filter(o => meet(m, o));
        // Halfway between two, the same gap on both sides.
        for (const p of row) {
            for (const q of row) {
                const space = q.a - (p.a + p.s);
                if (p !== q && space > m.s + 1 && !parted(row, p, q))
                    offer(p.a + p.s + (space - m.s) / 2 - m.a, 0);
            }
        }
        // A gap there already is, beside one of them: first one that runs the
        // same way, then one that runs the other.
        [axis, 1 - axis].forEach((way, n) => {
            for (const g of gaps(others, way)) {
                for (const o of row) {
                    offer(o.a + o.s + g.gap - m.a, 1 + n);
                    offer(o.a - g.gap - m.s - m.a, 1 + n);
                }
            }
        });
        return best ? best.by : null;
    }

    // Where a box being moved catches: { dx, dy }, each null when nothing does.
    function move(box: var, others: var, room: var, reach: real): var {
        const dx = nearest(box, others, room, 0, reach);
        // Down is worked out from where it will be across, so that a row found
        // that way counts.
        const moved = {
            x: box.x + (dx ?? 0),
            y: box.y,
            w: box.w,
            h: box.h
        };
        const dy = nearest(moved, others, room, 1, reach);
        return {
            dx: dx ?? nearest({
                x: box.x,
                y: box.y + (dy ?? 0),
                w: box.w,
                h: box.h
            }, others, room, 0, reach),
            dy
        };
    }

    // One edge of a box dragged along an axis (end: the far one, else the
    // near): how far to move it to catch on another's side or middle, a side
    // or the middle of the space, or to make it as long as another. null when
    // nothing is within reach.
    function edge(box: var, axis: int, end: bool, others: var, room: var, reach: real): var {
        const m = along(box, axis);
        const r = along(room, axis);
        const at = end ? m.a + m.s : m.a;
        const fixed = end ? m.a : m.a + m.s;
        let best = null;
        const offer = (to, rank) => {
            const by = to - at;
            const off = Math.abs(by);
            // Not so far that it turns inside out.
            if (off > reach || (end ? to - fixed : fixed - to) < 1)
                return;
            if (!best || off < best.off - 0.25 || (off < best.off + 0.25 && rank < best.rank))
                best = {
                    by,
                    off,
                    rank
                };
        };
        for (const o of others.map(o => along(o, axis))) {
            offer(fixed + (end ? o.s : -o.s), 0);
            offer(o.a, 1);
            offer(o.a + o.s, 1);
            offer(o.a + o.s / 2, 3);
        }
        offer(r.a, 2);
        offer(r.a + r.s, 2);
        offer(r.a + r.s / 2, 2);
        return best ? best.by : null;
    }

    // Points of a perspective grid being moved together, on the screen: how far
    // to move them for one to catch, { dx, dy, x, y }, x and y the line caught
    // on each way (null where the screen's own grid took it, or nothing did).
    // corners: other grids' corners, met both ways at once. step: the screen
    // grid's pitch from the middle, 0 with it off.
    function pinned(points: var, corners: var, step: real, w: real, h: real, reach: real): var {
        let meet = null;
        for (const p of points) {
            for (const c of corners) {
                const off = Math.hypot(c[0] - p[0], c[1] - p[1]);
                if (off < (meet?.off ?? reach * 1.4))
                    meet = {
                        dx: c[0] - p[0],
                        dy: c[1] - p[1],
                        x: c[0],
                        y: c[1],
                        off
                    };
            }
        }
        if (meet)
            return meet;
        const way = axis => {
            const room = axis === 0 ? w : h;
            const marks = [0, room / 2, room].concat(corners.map(c => c[axis]));
            let by = null;
            let line = null;
            for (const p of points) {
                for (const mark of marks) {
                    const d = mark - p[axis];
                    if (Math.abs(d) <= reach && (by === null || Math.abs(d) < Math.abs(by))) {
                        by = d;
                        line = mark;
                    }
                }
            }
            if (by !== null || step <= 0)
                return [by ?? 0, line];
            // As widgets do: the one out towards the screen's own edge takes
            // the grid, so margins match.
            const lead = points.reduce((best, p) => Math.abs(p[axis] - room / 2) > Math.abs(best[axis] - room / 2) ? p : best)[axis];
            return [room / 2 + Math.round((lead - room / 2) / step) * step - lead, null];
        };
        const [dx, x] = way(0);
        const [dy, y] = way(1);
        return {
            dx,
            dy,
            x,
            y
        };
    }

    // How far each of several boxes moves to line them up: { dx, dy } each.
    // "left", "centre", "right", "top", "middle" and "bottom" put that side or
    // middle level with the box round them all; "across" and "down" make the
    // gaps between them equal, the two at the ends staying where they are.
    function arranged(boxes: var, how: string): var {
        const axis = ["left", "centre", "right", "across"].includes(how) ? 0 : 1;
        const all = boxes.map(box => along(box, axis));
        const from = Math.min(...all.map(o => o.a));
        const to = Math.max(...all.map(o => o.a + o.s));
        let by = all.map(() => 0);
        if (how === "across" || how === "down") {
            // Two have only the one gap.
            if (all.length > 2) {
                const order = all.map((o, i) => i).sort((i, j) => all[i].a + all[i].s / 2 - all[j].a - all[j].s / 2);
                const first = all[order[0]];
                const last = all[order[order.length - 1]];
                const gap = (last.a + last.s - first.a - all.reduce((sum, o) => sum + o.s, 0)) / (all.length - 1);
                let at = first.a;
                for (const i of order) {
                    by[i] = at - all[i].a;
                    at += all[i].s + gap;
                }
            }
        } else {
            by = all.map(o => how === "left" || how === "top" ? from - o.a : how === "right" || how === "bottom" ? to - o.a - o.s : (from + to) / 2 - o.a - o.s / 2);
        }
        return by.map(d => axis === 0 ? {
                dx: d,
                dy: 0
            } : {
                dx: 0,
                dy: d
            });
    }

    // A mark from (a1, b1) to (a2, b2), given along and across an axis.
    function segment(kind: string, axis: int, a1: real, b1: real, a2: real, b2: real, label: string): var {
        return axis === 0 ? {
            kind,
            x1: a1,
            y1: b1,
            x2: a2,
            y2: b2,
            label
        } : {
            kind,
            x1: b1,
            y1: a1,
            x2: b2,
            y2: a2,
            label
        };
    }

    // The lines a box sits on: { kind: "line" | "centre", ... }.
    function lines(box: var, others: var, room: var): var {
        const out = [];
        for (const axis of [0, 1]) {
            const m = along(box, axis);
            const r = along(room, axis);
            const all = others.map(o => along(o, axis));
            const mine = [m.a, m.a + m.s / 2, m.a + m.s];
            mine.forEach((at, n) => {
                const level = all.filter(o => [o.a, o.a + o.s / 2, o.a + o.s].some(t => Math.abs(t - at) < root.same));
                const middle = n === 1 && Math.abs(at - (r.a + r.s / 2)) < root.same;
                if (middle)
                    out.push(segment("centre", axis, at, r.b, at, r.b + r.t, ""));
                else if (level.length)
                    out.push(segment("line", axis, at, Math.min(m.b, ...level.map(o => o.b)), at, Math.max(m.b + m.t, ...level.map(o => o.b + o.t)), ""));
            });
        }
        return out;
    }

    // The gaps a box has made equal, to each other or to ones elsewhere, and
    // margins it shares: { kind: "gap", ..., label: its length }.
    function spacing(box: var, others: var, room: var): var {
        const boxes = others.concat([box]);
        const own = others.length;
        const all = gaps(boxes, 0).concat(gaps(boxes, 1));
        const shown = new Set();
        const out = [];
        const show = g => {
            const key = `${g.axis}:${g.from.toFixed(1)}:${g.to.toFixed(1)}:${g.at.toFixed(1)}`;
            if (shown.has(key))
                return;
            shown.add(key);
            out.push(segment("gap", g.axis, g.from, g.at, g.to, g.at, `${Math.round(g.gap)}`));
        };
        for (const mine of all.filter(g => g.i === own || g.j === own)) {
            const equal = all.filter(g => Math.abs(g.gap - mine.gap) < root.same);
            if (equal.length > 1)
                equal.forEach(show);
        }
        for (const axis of [0, 1]) {
            const m = along(box, axis);
            const r = along(room, axis);
            const all2 = others.map(o => along(o, axis));
            const margins = o => [[r.a, o.a], [o.a + o.s, r.a + r.s]];
            for (const [from, to] of margins(m)) {
                if (to - from < 1 || to - from > r.s * root.marginMost)
                    continue;
                for (const o of all2) {
                    for (const [a, b] of margins(o)) {
                        // Level with it: the line already says so.
                        if (Math.abs(b - a - (to - from)) >= root.same || Math.abs(a - from) < root.same)
                            continue;
                        show({
                            axis,
                            from,
                            to,
                            gap: to - from,
                            at: m.b + m.t / 2
                        });
                        show({
                            axis,
                            from: a,
                            to: b,
                            gap: b - a,
                            at: o.b + o.t / 2
                        });
                    }
                }
            }
        }
        return out;
    }

    function marks(box: var, others: var, room: var): var {
        return lines(box, others, room).concat(spacing(box, others, room));
    }

    // A box k times as big, about its middle.
    function grown(box: var, k: real): var {
        return {
            x: box.x + box.w * (1 - k) / 2,
            y: box.y + box.h * (1 - k) / 2,
            w: box.w * k,
            h: box.h * k
        };
    }

    // A box being sized about its middle to k times itself: k, or the nearby
    // one that gives it another's width or height, or puts a side on a line.
    function size(box: var, k: real, others: var, room: var, reach: real): real {
        let best = null;
        const offer = (to, off, rank) => {
            if (to > 0 && off <= reach && (!best || off < best.off - 0.25 || (off < best.off + 0.25 && rank < best.rank)))
                best = {
                    to,
                    off,
                    rank
                };
        };
        for (const o of others) {
            offer(o.w / box.w, Math.abs(o.w - box.w * k), 0);
            offer(o.h / box.h, Math.abs(o.h - box.h * k), 0);
        }
        for (const axis of [0, 1]) {
            const m = along(box, axis);
            const middle = m.a + m.s / 2;
            for (const o of others.concat([room])) {
                const there = along(o, axis);
                for (const line of [there.a, there.a + there.s / 2, there.a + there.s]) {
                    const half = Math.abs(line - middle);
                    offer(2 * half / m.s, Math.abs(half - m.s * k / 2), 1);
                }
            }
        }
        return best ? best.to : k;
    }

    // Marks for a sized box: a bar over it and over each as wide or as tall.
    function sizes(box: var, others: var): var {
        const out = [];
        for (const axis of [0, 1]) {
            const m = along(box, axis);
            const equal = others.map(o => along(o, axis)).filter(o => Math.abs(o.s - m.s) < 1.5);
            if (!equal.length)
                continue;
            // One number on all: rounding can leave them a pixel apart.
            const length = `${Math.round(equal[0].s)}`;
            for (const o of equal.concat([m]))
                out.push(segment("size", axis, o.a, o.b - 10, o.a + o.s, o.b - 10, length));
        }
        return out;
    }

    // How far a box is from what is next to it each way: a neighbour, or the
    // side of the space.
    function distances(box: var, others: var, room: var): var {
        const out = [];
        for (const axis of [0, 1]) {
            const m = along(box, axis);
            const r = along(room, axis);
            const row = others.map(o => along(o, axis)).filter(o => meet(m, o));
            const before = Math.max(r.a, ...row.map(o => o.a + o.s).filter(e => e <= m.a + root.same));
            const after = Math.min(r.a + r.s, ...row.map(o => o.a).filter(e => e >= m.a + m.s - root.same));
            const at = m.b + m.t / 2;
            if (m.a - before >= 1)
                out.push(segment("measure", axis, before, at, m.a, at, `${Math.round(m.a - before)}`));
            if (after - m.a - m.s >= 1)
                out.push(segment("measure", axis, m.a + m.s, at, after, at, `${Math.round(after - m.a - m.s)}`));
        }
        return out;
    }
}
