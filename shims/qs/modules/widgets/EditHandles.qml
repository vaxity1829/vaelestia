pragma ComponentBehavior: Bound

import QtQuick
import qs.components
import qs.services
import qs.modules.widgets

// The selected widget's handles. A corner resizes it, and a side widens or
// heightens it, its type staying the size it is; in Free Transform each corner
// goes where it is dragged, a side takes its two with it, and the knob above
// turns the whole of it.
Item {
    id: root

    required property WidgetFrame target
    readonly property var q: target.outline
    readonly property bool free: WidgetStore.freeTransform
    // As things were when a handle was taken hold of.
    property var start: null

    // A corner has caught on a grid here.
    signal caught(x: real, y: real)
    // The smart guides' marks while sizing; none clears them.
    signal guided(guides: var)
    // The screen's widgets, to match and line up with.
    property var others: []

    anchors.fill: parent
    visible: !target.entry.locked && target.wanted

    function letGo(): void {
        start = null;
        target.shaping = false;
        WidgetStore.busy = false;
        guided([]);
    }

    // What sizing can catch on, in the space the widget is in: its grid's
    // plane, or the screen.
    function around(): var {
        const rest = others.filter(f => f !== target && f.wanted);
        const stick = target.entry.stick;
        const guide = stick ? WidgetStore.guideEntry(stick.guide) : null;
        if (guide) {
            const plane = guide.corners.map(p => [p[0] * target.areaWidth, p[1] * target.areaHeight]);
            const size = stick.size ?? Quad.planeSize(plane);
            return {
                box: target.planeBox(stick.guide, size),
                peers: rest.map(f => f.planeBox(stick.guide, size)).filter(b => b),
                room: {
                    x: 0,
                    y: 0,
                    w: size[0],
                    h: size[1]
                },
                plane,
                size
            };
        }
        return {
            box: target.screenBox(),
            peers: rest.map(f => f.screenBox()),
            room: {
                x: 0,
                y: 0,
                w: target.areaWidth,
                h: target.areaHeight
            },
            plane: null
        };
    }

    // A dragged corner catches on another widget's corner.
    function onCorner(x: real, y: real): var {
        let near = 10;
        let best = null;
        for (const f of others) {
            if (f === target || !f.wanted)
                continue;
            for (const p of f.outline) {
                const off = Math.hypot(p[0] - x, p[1] - y);
                if (off < near) {
                    near = off;
                    best = [p[0], p[1]];
                }
            }
        }
        return best;
    }

    function grab(x: real, y: real): void {
        target.shaping = true;
        const corners = target.quad.map(p => [p[0], p[1]]);
        start = {
            x,
            y,
            quad: corners,
            size: target.entry.size,
            width: target.width,
            height: target.height,
            midX: target.x + target.width / 2,
            midY: target.y + target.height / 2,
            centreX: (corners[0][0] + corners[1][0] + corners[2][0] + corners[3][0]) / 4,
            centreY: (corners[0][1] + corners[1][1] + corners[2][1] + corners[3][1]) / 4,
            left: target.x,
            top: target.y,
            near: around()
        };
    }

    // Corners that would fold the widget over are not taken.
    function shape(points: var): void {
        if (!Quad.convex(points, 250))
            return;
        target.entry.corners = Quad.offsets(points, start.width, start.height);
    }

    // Shaped by hand, it is its own and no longer the grid's.
    function takeOff(): void {
        if (target.entry.stick)
            target.entry.stick = null;
    }

    function move(which: var, x: real, y: real, loose: bool): void {
        if (!start)
            return;
        takeOff();
        WidgetStore.busy = true;
        const points = start.quad.map(p => [p[0], p[1]]);
        for (const i of which) {
            points[i][0] += x - start.x;
            points[i][1] += y - start.y;
            const px = start.left + points[i][0];
            const py = start.top + points[i][1];
            const hit = loose ? null : (WidgetStore.smart ? onCorner(px, py) : null) ?? WidgetStore.catchPoint(target.screenName, px, py, target.areaWidth, target.areaHeight);
            if (hit) {
                points[i] = [hit[0] - start.left, hit[1] - start.top];
                // Once, as it arrives.
                if (start.on !== `${i}:${hit[0]},${hit[1]}`) {
                    start.on = `${i}:${hit[0]},${hit[1]}`;
                    caught(hit[0], hit[1]);
                }
            }
        }
        shape(points);
    }

    function scale(x: real, y: real, loose: bool): void {
        if (!start)
            return;
        WidgetStore.busy = true;
        const from = Math.hypot(start.x - start.midX, start.y - start.midY);
        const to = Math.hypot(x - start.midX, y - start.midY);
        const clamp = v => Math.max(0.3, Math.min(4, v));
        let size = clamp(start.size * to / Math.max(1, from));
        const near = start.near;
        let guides = [];
        // To another's width or height, or a side onto a line.
        if (!loose && WidgetStore.smart && near.box) {
            size = clamp(start.size * Snap.size(near.box, size / start.size, near.peers, near.room, 8));
            const box = Snap.grown(near.box, size / start.size);
            guides = Snap.sizes(box, near.peers).concat(Snap.lines(box, near.peers, near.room));
            if (near.plane)
                guides = target.onScreen(guides, near.plane, near.size);
        }
        target.entry.size = size;
        guided(guides);
    }

    // ── One way only ─────────────────────────────────────────────────────────

    // As things were when a side was taken hold of: what resize() measures
    // from, where the pointer was on the widget, and what there is to catch on.
    function grabSide(x: real, y: real): void {
        target.shaping = true;
        const from = target.measure();
        const back = Quad.invert(Quad.unitToQuad(from.quad));
        const near = around();
        start = {
            from,
            back,
            at: back ? Quad.apply(back, x, y) : null,
            near,
            // Edges mean nothing to a box round a turned or hand-shaped widget.
            square: near.plane ? (target.entry.stick.turn ?? 0) % 180 === 0 : !target.shaped
        };
    }

    // Where the dragged edge of the box catches: how far to move it, or null.
    function catchSide(box: var, axis: int, end: bool, near: var): var {
        const by = WidgetStore.smart ? Snap.edge(box, axis, end, near.peers, near.room, 8) : null;
        if (by !== null)
            return by;
        const at = axis === 0 ? end ? box.x + box.w : box.x : end ? box.y + box.h : box.y;
        // Onto a line between a grid's cells, or one of the screen's grid.
        if (near.plane) {
            const guide = WidgetStore.guideEntry(target.entry.stick.guide);
            if (!guide?.snap)
                return null;
            const size = near.size[axis];
            const to = Quad.toCell(at / size, 0, axis === 0 ? guide.cols : guide.rows, 14 / size);
            return to === at / size ? null : to * size - at;
        }
        if (!WidgetStore.grid)
            return null;
        const mid = (axis === 0 ? near.room.w : near.room.h) / 2;
        return mid + Math.round((at - mid) / WidgetStore.gridSize) * WidgetStore.gridSize - at;
    }

    // side: 0 top, 1 right, 2 bottom, 3 left.
    function stretch(side: int, x: real, y: real, loose: bool): void {
        if (!start?.at)
            return;
        const at = Quad.apply(start.back, x, y);
        if (at[2] <= 0.1)
            return;
        const across = side % 2 === 1;
        const end = side === 1 || side === 2;
        const own = across ? start.from.width : start.from.height;
        const moved = (at[across ? 0 : 1] - start.at[across ? 0 : 1]) * (end ? 1 : -1);
        // A click on a side leaves it be.
        if (!start.moved && Math.abs(moved * own) < 2)
            return;
        start.moved = true;
        WidgetStore.busy = true;
        const least = across ? target.leastW : target.leastH;
        const most = across ? target.areaWidth : target.areaHeight;
        const clamp = v => Math.max(least, Math.min(most, v));
        let length = clamp(own * (1 + moved));
        const near = start.near;
        const catching = !loose && start.square && near.box;
        const axis = across ? 0 : 1;
        if (catching) {
            // The box as it would be, the far edge where it was.
            const inset = across ? target.insetX : target.insetY;
            const seen = axis === 0 ? near.box.w : near.box.h;
            const rate = seen / Math.max(1, own - 2 * inset);
            const size = seen + (length - own) * rate;
            const shift = end ? 0 : seen - size;
            const box = {
                x: near.box.x + (across ? shift : 0),
                y: near.box.y + (across ? 0 : shift),
                w: across ? size : near.box.w,
                h: across ? near.box.h : size
            };
            const by = catchSide(box, axis, end, near);
            if (by !== null)
                length = clamp(length + (end ? by : -by) / rate);
        }
        target.resize(side, length, start.from);
        let guides = [];
        if (catching && WidgetStore.smart) {
            const rest = around();
            if (rest.box) {
                guides = Snap.sizes(rest.box, rest.peers).concat(Snap.lines(rest.box, rest.peers, rest.room));
                if (rest.plane)
                    guides = target.onScreen(guides, rest.plane, rest.size);
            }
        }
        guided(guides);
    }

    function turn(x: real, y: real, loose: bool): void {
        if (!start)
            return;
        takeOff();
        WidgetStore.busy = true;
        const cx = start.left + start.centreX;
        const cy = start.top + start.centreY;
        let angle = Math.atan2(y - cy, x - cx) - Math.atan2(start.y - cy, start.x - cx);
        // Settles when nearly square, at an eighth of a turn, or at the slant
        // of another widget.
        const slant = q => Math.atan2(q[1][1] - q[0][1], q[1][0] - q[0][0]);
        const now = slant(start.quad) + angle;
        let near = 0.035;
        let settled = null;
        let like = null;
        const offer = (to, side) => {
            const off = Math.atan2(Math.sin(to - now), Math.cos(to - now));
            if (!loose && Math.abs(off) < near) {
                near = Math.abs(off);
                settled = off;
                like = side;
            }
        };
        offer(Math.round(now / (Math.PI / 4)) * (Math.PI / 4), null);
        if (WidgetStore.smart) {
            for (const f of others) {
                if (f !== target && f.wanted)
                    offer(slant(f.outline), f.outline);
            }
        }
        angle += settled ?? 0;
        const s = Math.sin(angle);
        const c = Math.cos(angle);
        const points = start.quad.map(p => {
            const dx = p[0] - start.centreX;
            const dy = p[1] - start.centreY;
            return [start.centreX + dx * c - dy * s, start.centreY + dx * s + dy * c];
        });
        shape(points);
        // Says the angle it has settled at, along the sides that now agree.
        const bar = (a, b, label) => ({
                kind: "size",
                x1: a[0],
                y1: a[1],
                x2: b[0],
                y2: b[1],
                label
            });
        const guides = [];
        if (settled !== null) {
            const label = `${Math.round(Math.atan2(Math.sin(now + settled), Math.cos(now + settled)) * 180 / Math.PI)}°`;
            const at = points.map(p => [p[0] + start.left, p[1] + start.top]);
            guides.push(bar(at[0], at[1], label));
            if (like)
                guides.push(bar(like[0], like[1], label));
        }
        guided(guides);
    }

    // Sides.
    Repeater {
        model: root.free ? 4 : 0

        Handle {
            id: side

            required property int index

            space: root
            onGrabbed: (x, y) => root.grab(x, y)
            onDropped: root.letGo()
            at: {
                const a = root.q[index];
                const b = root.q[(index + 1) % 4];
                return Qt.point((a[0] + b[0]) / 2, (a[1] + b[1]) / 2);
            }
            small: true
            onDragged: (x, y, modifiers) => root.move([side.index, (side.index + 1) % 4], x, y, modifiers & Qt.ShiftModifier)
        }
    }

    // Sides that widen or heighten it. Double click for its own size again.
    Repeater {
        model: root.free ? 0 : 4

        Handle {
            id: edge

            required property int index
            readonly property var a: root.q[index]
            readonly property var b: root.q[(index + 1) % 4]

            space: root
            bar: true
            slant: {
                const degrees = Math.atan2(b[1] - a[1], b[0] - a[0]) * 180 / Math.PI;
                // Along the line, whichever way round it is read.
                return degrees > 90 ? degrees - 180 : degrees < -90 ? degrees + 180 : degrees;
            }
            // Not on a side too short to hold it clear of the corners.
            visible: Math.hypot(b[0] - a[0], b[1] - a[1]) > 48
            cursor: index % 2 === 0 ? Qt.SizeVerCursor : Qt.SizeHorCursor
            at: Qt.point((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            onGrabbed: (x, y) => root.grabSide(x, y)
            onDragged: (x, y, modifiers) => root.stretch(edge.index, x, y, modifiers & Qt.ShiftModifier)
            onDropped: root.letGo()
            onTwice: {
                const across = edge.index % 2 === 1;
                if (root.target.entry.span?.[across ? "w" : "h"] > 0)
                    root.target.resize(edge.index, 0, root.target.measure());
            }
        }
    }

    // Corners.
    Repeater {
        model: 4

        Handle {
            id: corner

            required property int index

            space: root
            onGrabbed: (x, y) => root.grab(x, y)
            onDropped: root.letGo()
            at: Qt.point(root.q[index][0], root.q[index][1])
            square: root.free
            cursor: index % 2 === 0 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor
            onDragged: (x, y, modifiers) => root.free ? root.move([corner.index], x, y, modifiers & Qt.ShiftModifier) : root.scale(x, y, modifiers & Qt.ShiftModifier)
        }
    }

    // The knob that turns it.
    Item {
        visible: root.free

        readonly property point base: Qt.point((root.q[0][0] + root.q[1][0]) / 2, (root.q[0][1] + root.q[1][1]) / 2)
        // Out from the top side, at right angles to it.
        readonly property point out: {
            const dx = root.q[1][0] - root.q[0][0];
            const dy = root.q[1][1] - root.q[0][1];
            const length = Math.max(1, Math.hypot(dx, dy));
            return Qt.point(base.x + dy / length * 34, base.y - dx / length * 34);
        }

        Rectangle {
            x: parent.base.x
            y: parent.base.y - 1
            width: Math.hypot(parent.out.x - parent.base.x, parent.out.y - parent.base.y)
            height: 2
            color: Colours.palette.m3primary
            transformOrigin: Item.Left
            rotation: Math.atan2(parent.out.y - parent.base.y, parent.out.x - parent.base.x) * 180 / Math.PI
        }

        Handle {
            space: root
            onGrabbed: (x, y) => root.grab(x, y)
            onDropped: root.letGo()
            at: parent.out
            icon: "rotate_right"
            cursor: Qt.CrossCursor
            onDragged: (x, y, modifiers) => root.turn(x, y, modifiers & Qt.ShiftModifier)
        }
    }
}
