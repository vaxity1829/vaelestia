pragma ComponentBehavior: Bound

import QtQuick
import qs.services
import qs.modules.widgets

// The picked grid's knobs: a corner goes where it is dragged, a side takes its
// two, the middle takes all four and the knob above turns it. What is moved
// catches on the screen's grid, edges and middle and on other grids.
Item {
    id: root

    required property var guide
    readonly property var q: guide.corners.map(p => [p[0] * width, p[1] * height])
    readonly property point middle: Qt.point((q[0][0] + q[1][0] + q[2][0] + q[3][0]) / 4, (q[0][1] + q[1][1] + q[2][1] + q[3][1]) / 4)
    property var start: null

    // A corner has caught here.
    signal caught(x: real, y: real)
    // What it has caught on while dragged; none clears them.
    signal guided(guides: var)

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
        guided([]);
    }

    // Points that would fold the grid over are not taken.
    function put(points: var): void {
        if (Quad.convex(points, 400))
            guide.corners = points.map(p => [p[0] / width, p[1] / height]);
    }

    function move(which: var, x: real, y: real, loose: bool): void {
        if (!start)
            return;
        const points = start.quad.map(p => [p[0], p[1]]);
        for (const i of which) {
            points[i][0] += x - start.x;
            points[i][1] += y - start.y;
        }
        if (!loose) {
            // All that move go the same way, so a side keeps its slant.
            const by = WidgetStore.catchGrid(guide.uid, guide.screen, which.map(i => points[i]), width, height);
            for (const i of which) {
                points[i][0] += by.dx;
                points[i][1] += by.dy;
            }
            guided(by.guides);
            const key = by.guides.map(g => `${g.x1},${g.y1}`).join(" ");
            if (which.length === 1 && key && start.on !== key)
                caught(points[which[0]][0], points[which[0]][1]);
            start.on = key;
        } else {
            guided([]);
        }
        put(points);
    }

    function turn(x: real, y: real, loose: bool): void {
        if (!start)
            return;
        let angle = Math.atan2(y - start.cy, x - start.cx) - Math.atan2(start.y - start.cy, start.x - start.cx);
        // Settles when its top side is nearly level or at an eighth of a turn.
        const now = Math.atan2(start.quad[1][1] - start.quad[0][1], start.quad[1][0] - start.quad[0][0]) + angle;
        const off = Math.round(now / (Math.PI / 4)) * (Math.PI / 4) - now;
        if (!loose && Math.abs(off) < 0.035)
            angle += off;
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
        onDragged: (x, y, modifiers) => root.move([0, 1, 2, 3], x, y, modifiers & Qt.ShiftModifier)
        onDropped: root.letGo()
    }

    Handle {
        space: root
        icon: "rotate_right"
        cursor: Qt.CrossCursor
        at: Qt.point((root.q[0][0] + root.q[1][0]) / 2, (root.q[0][1] + root.q[1][1]) / 2 - 34)
        onGrabbed: (x, y) => root.grab(x, y)
        onDragged: (x, y, modifiers) => root.turn(x, y, modifiers & Qt.ShiftModifier)
        onDropped: root.letGo()
    }
}
