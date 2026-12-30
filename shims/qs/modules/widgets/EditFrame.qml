pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import qs.components
import qs.services
import qs.modules.widgets

// In edit mode, over a widget: its outline, dragging it about, and the wheel
// to size it.
Item {
    id: root

    required property WidgetFrame target
    // The screen's other widgets, to line up with.
    property var others: []
    readonly property bool current: WidgetStore.chosen.includes(target.uid)
    readonly property var q: target.outline

    // Where to draw the lines it has snapped to, or -1.
    signal snapped(x: real, y: real)

    // Where the middle goes along one axis: level with another widget or the
    // screen's middle when near one, else onto the grid.
    function align(mid: real, half: real, room: real, marks: var): var {
        let near = 8;
        let to = mid;
        let line = -1;
        const offer = (mark, edge) => {
            const off = mark - (mid + edge);
            if (Math.abs(off) < near) {
                near = Math.abs(off);
                to = mid + off;
                line = mark;
            }
        };
        offer(room / 2, 0);
        for (const mark of marks) {
            offer(mark, -half);
            offer(mark, 0);
            offer(mark, half);
        }
        if (line < 0 && WidgetStore.grid) {
            const step = WidgetStore.gridSize;
            // By the side towards the screen's own edge, so margins match. The
            // grid runs out from the middle, the same on both sides.
            const side = mid <= room / 2 ? -half : half;
            to = room / 2 + Math.round((mid + side - room / 2) / step) * step - side;
        }
        const kept = Math.max(half, Math.min(room - half, to));
        return [kept, kept === to ? line : -1];
    }

    anchors.fill: parent
    visible: target.wanted
    opacity: 0

    Component.onCompleted: opacity = 1

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: root.current ? Colours.palette.m3primary : Qt.alpha(Colours.palette.m3onSurface, 0.55)
            strokeWidth: root.current ? 2 : 1
            strokeStyle: root.current ? ShapePath.SolidLine : ShapePath.DashLine
            dashPattern: [5, 4]
            fillColor: area.containsMouse || root.current ? Qt.alpha(Colours.palette.m3primary, 0.07) : "transparent"
            joinStyle: ShapePath.RoundJoin

            PathPolyline {
                path: [Qt.point(root.q[0][0], root.q[0][1]), Qt.point(root.q[1][0], root.q[1][1]), Qt.point(root.q[2][0], root.q[2][1]), Qt.point(root.q[3][0], root.q[3][1]), Qt.point(root.q[0][0], root.q[0][1])]
            }
        }
    }

    MouseArea {
        id: area

        readonly property rect bounds: Quad.bounds(root.q)
        property var grab: null

        function letGo(): void {
            for (const m of grab?.group ?? [])
                m.frame.held = false;
            grab = null;
            root.target.held = false;
            WidgetStore.busy = false;
            root.snapped(-1, -1);
        }

        x: bounds.x
        y: bounds.y
        width: bounds.width
        height: bounds.height
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: true
        preventStealing: true
        cursorShape: root.target.entry.locked ? Qt.ArrowCursor : Qt.SizeAllCursor

        onPressed: event => {
            const at = mapToItem(root, event.x, event.y);
            // The corner of the box beside a stretched widget is not the widget.
            if (!Quad.contains(root.q, at.x, at.y)) {
                event.accepted = false;
                return;
            }
            root.forceActiveFocus();
            if (event.button === Qt.LeftButton && (event.modifiers & Qt.ControlModifier)) {
                WidgetStore.pick(root.target.uid);
                return;
            }
            // One of a group keeps the group, to drag it or act on it.
            const grouped = WidgetStore.picked.includes(root.target.uid);
            if (!grouped)
                WidgetStore.selected = root.target.uid;
            if (event.button === Qt.RightButton) {
                WidgetStore.openMenu(root.target.screenName, at.x, at.y, root.target.uid);
                return;
            }
            // From where it belongs, whether or not it has got there.
            grab = {
                x: at.x,
                y: at.y,
                midX: root.target.homeX + root.target.width / 2,
                midY: root.target.homeY + root.target.height / 2,
                others: root.others.filter(f => f !== root.target && f.wanted && !(grouped && WidgetStore.picked.includes(f.uid))),
                group: grouped ? root.others.filter(f => WidgetStore.picked.includes(f.uid) && !f.entry.locked).map(f => ({
                            frame: f,
                            midX: f.homeX + f.width / 2,
                            midY: f.homeY + f.height / 2
                        })) : null
            };
        }
        onPositionChanged: event => {
            const entry = root.target.entry;
            if (!grab || entry.locked || !(pressedButtons & Qt.LeftButton))
                return;
            const at = mapToItem(root, event.x, event.y);
            const wide = root.target.areaWidth;
            const high = root.target.areaHeight;
            // A click that wobbles is not a drag.
            if (!grab.moved && Math.hypot(at.x - grab.x, at.y - grab.y) < 3)
                return;
            grab.moved = true;
            root.target.held = true;
            WidgetStore.busy = true;
            const halfW = root.target.width / 2;
            const halfH = root.target.height / 2;
            let x = grab.midX + at.x - grab.x;
            let y = grab.midY + at.y - grab.y;
            let lineX = -1;
            let lineY = -1;
            const free = event.modifiers & Qt.ShiftModifier;
            if (!free && !grab.group && root.target.lieAt(x, y, true)) {
                root.snapped(-1, -1);
                return;
            }
            if (!grab.group)
                root.target.comeOff();
            // Shift puts it anywhere at all.
            if (free) {
                x = Math.max(halfW, Math.min(wide - halfW, x));
                y = Math.max(halfH, Math.min(high - halfH, y));
            } else {
                const across = [];
                const down = [];
                for (const f of grab.others) {
                    across.push(f.homeX, f.homeX + f.width / 2, f.homeX + f.width);
                    down.push(f.homeY, f.homeY + f.height / 2, f.homeY + f.height);
                }
                [x, lineX] = root.align(x, halfW, wide, across);
                [y, lineY] = root.align(y, halfH, high, down);
            }
            if (grab.group) {
                // As far as the one held has gone, all of them.
                for (const m of grab.group) {
                    m.frame.held = true;
                    const toX = m.midX + x - grab.midX;
                    const toY = m.midY + y - grab.midY;
                    // Over a grid it lies on it; off them all it comes out flat.
                    if (!free && m.frame.lieAt(toX, toY, false))
                        continue;
                    m.frame.comeOff();
                    m.frame.entry.cx = Math.max(0, Math.min(1, toX / wide));
                    m.frame.entry.cy = Math.max(0, Math.min(1, toY / high));
                }
            } else {
                entry.cx = Math.max(0, Math.min(1, x / wide));
                entry.cy = Math.max(0, Math.min(1, y / high));
            }
            root.snapped(lineX, lineY);
        }
        onReleased: {
            // A click on one of a group, not a drag, picks just that one.
            if (grab?.group && !grab.moved)
                WidgetStore.selected = root.target.uid;
            letGo();
        }
        onCanceled: letGo()
        onWheel: event => {
            const entry = root.target.entry;
            const at = mapToItem(root, event.x, event.y);
            if (entry.locked || !Quad.contains(root.q, at.x, at.y)) {
                event.accepted = false;
                return;
            }
            // Over one of a group, the wheel sizes them all.
            const grouped = WidgetStore.picked.includes(root.target.uid);
            if (!grouped)
                WidgetStore.selected = root.target.uid;
            for (const uid of grouped ? WidgetStore.picked : [root.target.uid]) {
                const e = WidgetStore.entry(uid);
                if (e && !e.locked)
                    e.size = Math.max(0.3, Math.min(4, Math.round((e.size + event.angleDelta.y / 120 * 0.05) * 100) / 100));
            }
        }
    }
}
