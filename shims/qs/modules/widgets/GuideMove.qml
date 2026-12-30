import QtQuick
import qs.modules.widgets

// Under the widgets while editing: a click near a grid's edge picks it, and the
// picked one is dragged from anywhere inside it and sized by the wheel.
MouseArea {
    id: root

    required property string screenName
    readonly property var guides: WidgetStore.guidesOn(screenName).filter(g => g.shown)
    property var grab: null
    property bool hovering

    // What the grid has caught on while dragged; none clears them.
    signal guided(guides: var)

    function letGo(): void {
        grab = null;
        WidgetStore.busy = false;
        guided([]);
    }

    function pixels(g: var): var {
        return g.corners.map(p => [p[0] * width, p[1] * height]);
    }

    function nearEdge(g: var, x: real, y: real): bool {
        const q = pixels(g);
        return [0, 1, 2, 3].some(i => {
            const a = q[i];
            const b = q[(i + 1) % 4];
            const dx = b[0] - a[0];
            const dy = b[1] - a[1];
            const t = Math.max(0, Math.min(1, ((x - a[0]) * dx + (y - a[1]) * dy) / Math.max(1e-6, dx * dx + dy * dy)));
            return Math.hypot(a[0] + dx * t - x, a[1] + dy * t - y) < 9;
        });
    }

    // The grid a press at (x, y) takes hold of, or null.
    function under(x: real, y: real): var {
        const picked = WidgetStore.guideEntry(WidgetStore.guide);
        if (picked?.shown && (Quad.contains(pixels(picked), x, y) || nearEdge(picked, x, y)))
            return picked;
        return guides.slice().reverse().find(g => nearEdge(g, x, y)) ?? null;
    }

    hoverEnabled: true
    preventStealing: true
    cursorShape: hovering ? Qt.SizeAllCursor : Qt.ArrowCursor

    onPositionChanged: event => {
        if (!pressed) {
            const g = under(event.x, event.y);
            hovering = g !== null && !g.locked;
            return;
        }
        if (!grab)
            return;
        let dx = event.x - grab.x;
        let dy = event.y - grab.y;
        if (!grab.moved && Math.hypot(dx, dy) < 3)
            return;
        grab.moved = true;
        WidgetStore.busy = true;
        // Shift puts it anywhere at all.
        if (!(event.modifiers & Qt.ShiftModifier)) {
            const by = WidgetStore.catchGrid(grab.guide.uid, screenName, grab.corners.map(p => [p[0] * width + dx, p[1] * height + dy]), width, height);
            dx += by.dx;
            dy += by.dy;
            guided(by.guides);
        } else {
            guided([]);
        }
        grab.guide.corners = grab.corners.map(p => [p[0] + dx / width, p[1] + dy / height]);
    }
    onPressed: event => {
        // With Ctrl it is a box that picks widgets, grid under it or not.
        const g = event.modifiers & Qt.ControlModifier ? null : under(event.x, event.y);
        if (!g) {
            // Not ours: the desktop behind takes it.
            event.accepted = false;
            return;
        }
        WidgetStore.guide = g.uid;
        forceActiveFocus();
        grab = g.locked ? null : {
            guide: g,
            x: event.x,
            y: event.y,
            corners: g.corners
        };
    }
    onReleased: letGo()
    onCanceled: letGo()
    onWheel: event => {
        const g = WidgetStore.guideEntry(WidgetStore.guide);
        if (!g || g.locked || !g.shown || !Quad.contains(pixels(g), event.x, event.y)) {
            event.accepted = false;
            return;
        }
        const by = 1 + event.angleDelta.y / 120 * 0.04;
        const x = g.corners.reduce((sum, p) => sum + p[0], 0) / 4;
        const y = g.corners.reduce((sum, p) => sum + p[1], 0) / 4;
        g.corners = g.corners.map(p => [x + (p[0] - x) * by, y + (p[1] - y) * by]);
    }
}
