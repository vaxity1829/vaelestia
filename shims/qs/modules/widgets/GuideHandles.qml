pragma ComponentBehavior: Bound

import QtQuick
import qs.services
import qs.modules.widgets

// The picked grid's knobs: a corner goes where it is dragged, a side takes its
// two, the middle takes all four and the knob above turns it. Corners catch on
// the screen's edges and middle and on other grids' corners.
Item {
    id: root

    required property var guide
    readonly property var q: guide.corners.map(p => [p[0] * width, p[1] * height])
    readonly property point middle: Qt.point((q[0][0] + q[1][0] + q[2][0] + q[3][0]) / 4, (q[0][1] + q[1][1] + q[2][1] + q[3][1]) / 4)
    property var start: null

    // A corner has caught here.
    signal caught(x: real, y: real)

    anchors.fill: parent
    visible: guide.shown && !guide.locked && !guide.leaving

    function grab(x: real, y: real): void {
        start = {
            x,
            y,
            quad: q.map(p => [p[0], p[1]]),
            cx: middle.x,
            cy: middle.y
        };
        WidgetStore.busy = true;
    }

    function letGo(): void {
        start = null;
        WidgetStore.busy = false;
    }

    // Points that would fold the grid over are not taken.
    function put(points: var): void {
        if (Quad.convex(points, 400))
            guide.corners = points.map(p => [p[0] / width, p[1] / height]);
    }

    function catchAt(x: real, y: real): var {
        for (const g of WidgetStore.guidesOn(guide.screen)) {
            if (g.uid === guide.uid || !g.shown)
                continue;
            for (const c of g.corners)
                if (Math.hypot(c[0] * width - x, c[1] * height - y) < 14)
                    return [c[0] * width, c[1] * height];
        }
        const near = (v, marks) => marks.find(m => Math.abs(m - v) < 10) ?? v;
        const at = [near(x, [0, width / 2, width]), near(y, [0, height / 2, height])];
        return at[0] !== x || at[1] !== y ? at : null;
    }

    function move(which: var, x: real, y: real, loose: bool): void {
        if (!start)
            return;
        const points = start.quad.map(p => [p[0], p[1]]);
        for (const i of which) {
            points[i][0] += x - start.x;
            points[i][1] += y - start.y;
            const hit = loose ? null : catchAt(points[i][0], points[i][1]);
            if (hit) {
                points[i] = [hit[0], hit[1]];
                if (which.length === 1 && start.on !== `${hit}`) {
                    start.on = `${hit}`;
                    caught(hit[0], hit[1]);
                }
            }
        }
        put(points);
    }

    function turn(x: real, y: real): void {
        if (!start)
            return;
        const angle = Math.atan2(y - start.cy, x - start.cx) - Math.atan2(start.y - start.cy, start.x - start.cx);
        const s = Math.sin(angle);
        const c = Math.cos(angle);
        put(start.quad.map(p => {
            const dx = p[0] - start.cx;
            const dy = p[1] - start.cy;
            return [start.cx + dx * c - dy * s, start.cy + dx * s + dy * c];
        }));
    }

    // Sides.
    Repeater {
        model: 4

        Handle {
            id: side

            required property int index

            space: root
            small: true
            at: {
                const a = root.q[index];
                const b = root.q[(index + 1) % 4];
                return Qt.point((a[0] + b[0]) / 2, (a[1] + b[1]) / 2);
            }
            onGrabbed: (x, y) => root.grab(x, y)
            onDragged: (x, y, modifiers) => root.move([side.index, (side.index + 1) % 4], x, y, modifiers & Qt.ShiftModifier)
            onDropped: root.letGo()
        }
    }

    // Corners.
    Repeater {
        model: 4

        Handle {
            id: corner

            required property int index

            space: root
            square: true
            cursor: Qt.CrossCursor
            at: Qt.point(root.q[index][0], root.q[index][1])
            onGrabbed: (x, y) => root.grab(x, y)
            onDragged: (x, y, modifiers) => root.move([corner.index], x, y, modifiers & Qt.ShiftModifier)
            onDropped: root.letGo()
        }
    }

    Handle {
        space: root
        icon: "open_with"
        at: root.middle
        onGrabbed: (x, y) => root.grab(x, y)
        onDragged: (x, y) => root.move([0, 1, 2, 3], x, y, true)
        onDropped: root.letGo()
    }

    Handle {
        space: root
        icon: "rotate_right"
        cursor: Qt.CrossCursor
        at: Qt.point((root.q[0][0] + root.q[1][0]) / 2, (root.q[0][1] + root.q[1][1]) / 2 - 34)
        onGrabbed: (x, y) => root.grab(x, y)
        onDragged: (x, y) => root.turn(x, y)
        onDropped: root.letGo()
    }
}
