pragma ComponentBehavior: Bound

import QtQuick
import qs.components
import qs.services
import qs.modules.widgets

// The selected widget's handles. A corner resizes it; in Free Transform each
// corner goes where it is dragged, a side takes its two with it, and the knob
// above turns the whole of it.
Item {
    id: root

    required property WidgetFrame target
    readonly property var q: target.outline
    readonly property bool free: WidgetStore.freeTransform
    // As things were when a handle was taken hold of.
    property var start: null

    // A corner has caught on a grid here.
    signal caught(x: real, y: real)

    anchors.fill: parent
    visible: !target.entry.locked && target.wanted

    function letGo(): void {
        start = null;
        target.shaping = false;
        WidgetStore.busy = false;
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
            top: target.y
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
            const hit = loose ? null : WidgetStore.catchPoint(target.screenName, start.left + points[i][0], start.top + points[i][1], target.areaWidth, target.areaHeight);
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

    function scale(x: real, y: real): void {
        if (!start)
            return;
        WidgetStore.busy = true;
        const from = Math.hypot(start.x - start.midX, start.y - start.midY);
        const to = Math.hypot(x - start.midX, y - start.midY);
        target.entry.size = Math.max(0.3, Math.min(4, start.size * to / Math.max(1, from)));
    }

    function turn(x: real, y: real, loose: bool): void {
        if (!start)
            return;
        takeOff();
        WidgetStore.busy = true;
        const cx = start.left + start.centreX;
        const cy = start.top + start.centreY;
        let angle = Math.atan2(y - cy, x - cx) - Math.atan2(start.y - cy, start.x - cx);
        // Settles square when nearly there.
        const top = [start.quad[1][0] - start.quad[0][0], start.quad[1][1] - start.quad[0][1]];
        const now = Math.atan2(top[1], top[0]) + angle;
        const near = Math.round(now / (Math.PI / 2)) * (Math.PI / 2);
        if (!loose && Math.abs(now - near) < 0.035)
            angle += near - now;
        const s = Math.sin(angle);
        const c = Math.cos(angle);
        shape(start.quad.map(p => {
            const dx = p[0] - start.centreX;
            const dy = p[1] - start.centreY;
            return [start.centreX + dx * c - dy * s, start.centreY + dx * s + dy * c];
        }));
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
            onDragged: (x, y, modifiers) => root.free ? root.move([corner.index], x, y, modifiers & Qt.ShiftModifier) : root.scale(x, y)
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
