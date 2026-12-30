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

    // The marks of what it has caught on, to draw; none clears them.
    signal snapped(guides: var)

    // Where the middle goes along one axis when no smart guide holds it: onto
    // the grid.
    function onGrid(mid: real, half: real, room: real): real {
        if (!WidgetStore.grid)
            return mid;
        const step = WidgetStore.gridSize;
        // By the side towards the screen's own edge, so margins match. The
        // grid runs out from the middle, the same on both sides.
        const side = mid <= room / 2 ? -half : half;
        return room / 2 + Math.round((mid + side - room / 2) / step) * step - side;
    }

    // The box round several.
    function around(boxes: var): var {
        const left = Math.min(...boxes.map(b => b.x));
        const top = Math.min(...boxes.map(b => b.y));
        return {
            x: left,
            y: top,
            w: Math.max(...boxes.map(b => b.x + b.w)) - left,
            h: Math.max(...boxes.map(b => b.y + b.h)) - top
        };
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
            root.snapped([]);
        }

        // Where a group all on one grid can slide on it together: null when
        // the widgets held are not all on the grid of the one grabbed.
        function footing(held: var, at: var): var {
            const stick = root.target.entry.stick;
            const guide = stick ? WidgetStore.guideEntry(stick.guide) : null;
            if (!guide || !held.length || !held.every(f => f.entry.stick?.guide === stick.guide))
                return null;
            const plane = guide.corners.map(p => [p[0] * root.target.areaWidth, p[1] * root.target.areaHeight]);
            const size = stick.size ?? Quad.planeSize(plane);
            const from = Quad.onPlane(plane, at.x, at.y);
            return from ? {
                grid: guide,
                plane,
                size,
                from,
                lead: held.indexOf(root.target),
                // One turned off can be picked too: it has no box.
                boxes: held.map(f => f.planeBox(guide.uid, size)).filter(b => b),
                at: held.map(f => [f.entry.stick.u, f.entry.stick.v])
            } : null;
        }

        // Slides them by as far as the mouse has gone on the grid, catching as
        // one. False when any would leave it: then each goes by itself.
        function slide(at: var, measuring: bool): bool {
            const on = grab.on;
            const now = Quad.onPlane(on.plane, at.x, at.y);
            if (!now || !now.every(t => t >= 0 && t <= 1))
                return false;
            const [w, h] = on.size;
            const room = {
                x: 0,
                y: 0,
                w,
                h
            };
            let du = now[0] - on.from[0];
            let dv = now[1] - on.from[1];
            const whole = () => root.around(on.boxes.map(b => ({
                            x: b.x + du * w,
                            y: b.y + dv * h,
                            w: b.w,
                            h: b.h
                        })));
            const peers = grab.others.map(f => f.planeBox(on.grid.uid, on.size)).filter(b => b);
            const by = WidgetStore.smart ? Snap.move(whole(), peers, room, 10) : {
                dx: null,
                dy: null
            };
            du += (by.dx ?? 0) / w;
            dv += (by.dy ?? 0) / h;
            if (on.grid.snap && on.lead >= 0) {
                const [u, v] = on.at[on.lead];
                const cells = root.target.toCells(u + du, v + dv, root.target.entry.stick, on.size, on.grid);
                if (by.dx === null)
                    du += cells[0];
                if (by.dy === null)
                    dv += cells[1];
            }
            const goes = on.at.map(([u, v]) => [u + du, v + dv]);
            if (!goes.every(p => p.every(t => t >= 0 && t <= 1)))
                return false;
            grab.group.forEach((m, i) => {
                m.frame.held = true;
                m.frame.sliding = WidgetStore.grid && on.grid.snap;
                m.frame.lay(on.grid.uid, goes[i][0], goes[i][1], false);
                m.frame.sliding = false;
            });
            let guides = WidgetStore.smart ? Snap.marks(whole(), peers, room) : [];
            if (measuring)
                guides = guides.concat(Snap.distances(whole(), peers, room));
            root.snapped(root.target.onScreen(guides, on.plane, on.size));
            return true;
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
            const midX = root.target.homeX + root.target.width / 2;
            const midY = root.target.homeY + root.target.height / 2;
            const held = grouped ? root.others.filter(f => WidgetStore.picked.includes(f.uid) && !f.entry.locked) : [];
            // What is snapped, from the middle of the one held: the box round
            // all that are, or its own shape. One on a grid comes off it flat,
            // and has no shape to keep.
            const box = held.length ? root.around(held.filter(f => f.wanted).map(f => f.screenBox())) :root.target.entry.stick ? null : root.target.screenBox();
            grab = {
                x: at.x,
                y: at.y,
                midX,
                midY,
                box: box ? {
                    x: box.x - midX,
                    y: box.y - midY,
                    w: box.w,
                    h: box.h
                } : null,
                on: footing(held, at),
                others: root.others.filter(f => f !== root.target && f.wanted && !(grouped && WidgetStore.picked.includes(f.uid))),
                group: grouped ? held.map(f => ({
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
            const free = event.modifiers & Qt.ShiftModifier;
            const measuring = event.modifiers & Qt.AltModifier;
            if (!free && grab.on && slide(at, measuring))
                return;
            if (!free && !grab.group) {
                const laid = root.target.lieAt(x, y, true, grab.others, measuring);
                if (laid) {
                    root.snapped(laid.guides);
                    return;
                }
            }
            if (!grab.group)
                root.target.comeOff();
            const room = {
                x: 0,
                y: 0,
                w: wide,
                h: high
            };
            const peers = grab.others.map(f => f.screenBox());
            const insetX = root.target.insetX;
            const insetY = root.target.insetY;
            const shape = grab.box ?? {
                x: insetX - halfW,
                y: insetY - halfH,
                w: 2 * (halfW - insetX),
                h: 2 * (halfH - insetY)
            };
            const boxAt = (mx, my) => ({
                    x: mx + shape.x,
                    y: my + shape.y,
                    w: shape.w,
                    h: shape.h
                });
            // Shift puts it anywhere at all.
            if (!free) {
                const by = WidgetStore.smart ? Snap.move(boxAt(x, y), peers, room, 8) : {
                    dx: null,
                    dy: null
                };
                x = by.dx !== null ? x + by.dx : root.onGrid(x, halfW, wide);
                y = by.dy !== null ? y + by.dy : root.onGrid(y, halfH, high);
            }
            x = Math.max(halfW, Math.min(wide - halfW, x));
            y = Math.max(halfH, Math.min(high - halfH, y));
            // Flat marks would be wrong for any that lies on a grid.
            let lying = false;
            if (grab.group) {
                // As far as the one held has gone, all of them.
                for (const m of grab.group) {
                    m.frame.held = true;
                    const toX = m.midX + x - grab.midX;
                    const toY = m.midY + y - grab.midY;
                    // Over a grid it lies on it; off them all it comes out flat.
                    if (!free && m.frame.lieAt(toX, toY, false, null, false)) {
                        lying = true;
                        continue;
                    }
                    m.frame.comeOff();
                    m.frame.entry.cx = Math.max(0, Math.min(1, toX / wide));
                    m.frame.entry.cy = Math.max(0, Math.min(1, toY / high));
                }
            } else {
                entry.cx = Math.max(0, Math.min(1, x / wide));
                entry.cy = Math.max(0, Math.min(1, y / high));
            }
            const now = boxAt(x, y);
            let guides = !free && WidgetStore.smart ? Snap.marks(now, peers, room) : [];
            if (measuring)
                guides = guides.concat(Snap.distances(now, peers, room));
            root.snapped(lying ? [] : guides);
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
