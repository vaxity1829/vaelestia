pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Config
import Vaelestia
import qs.components
import qs.components.containers
import qs.services
import qs.modules.widgets

// A screen's widgets: a see-through window lying on the desktop, under the apps.
// In edit mode it comes to the front and takes the mouse everywhere.
StyledWindow {
    id: win

    readonly property bool editing: WidgetStore.editing
    readonly property int count: WidgetStore.countOn(screen.name)
    // A window is over the whole screen: nothing here needs to move.
    property bool covered
    // The widgets there at the start have come in, one after another.
    property bool introduced
    // The frames there are, by widget.
    property var frames: ({})
    property int framesRevision
    readonly property var hitRects: {
        framesRevision;
        return Object.values(frames).map(f => f.hitRect).filter(r => r.width > 0);
    }
    readonly property var current: {
        framesRevision;
        return frames[WidgetStore.selected] ?? null;
    }

    function track(uid: string, frame: var): void {
        frames[uid] = frame;
        framesRevision++;
    }

    // Only its own: undoing can make another for the same widget first.
    function untrack(uid: string, frame: var): void {
        if (frames[uid] !== frame)
            return;
        delete frames[uid];
        framesRevision++;
    }

    // The widgets a box dragged over the screen touches.
    function within(box: rect): var {
        return Object.values(frames).filter(f => {
            const r = f.hitRect;
            return r.width > 0 && r.x < box.x + box.width && r.x + r.width > box.x && r.y < box.y + box.height && r.y + r.height > box.y;
        }).map(f => f.uid);
    }

    // Grids that stay on the desktop after editing.
    readonly property int keptGuides: WidgetStore.guidesOn(screen.name).filter(g => g.keep && g.shown).length

    name: "widgets"
    visible: WidgetStore.loaded && (count > 0 || editing || keptGuides > 0)
    WlrLayershell.layer: editing && !WidgetStore.choosing ? WlrLayer.Overlay : WlrLayer.Bottom
    WlrLayershell.exclusionMode: ExclusionMode.Ignore
    WlrLayershell.keyboardFocus: editing ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.None
    mask: editing ? null : widgetsOnly

    surfaceFormat.opaque: false

    anchors.top: true
    anchors.bottom: true
    anchors.left: true
    anchors.right: true

    Region {
        id: widgetsOnly

        rects: win.hitRects
    }

    Timer {
        running: WidgetStore.loaded
        interval: 1500
        onTriggered: win.introduced = true
    }

    Timer {
        running: win.visible && !win.editing
        interval: 1000
        repeat: true
        triggeredOnStart: true
        onTriggered: win.covered = Desktop.covered(win.screen.x, win.screen.y)
    }

    Connections {
        // On their grid when all lie on one, else as they stand on the screen.
        function onArranging(how: string): void {
            const held = WidgetStore.picked.map(uid => win.frames[uid]).filter(f => f && f.wanted && !f.entry.locked);
            if (held.length < 2)
                return;
            const stick = held[0].entry.stick;
            const guide = stick && held.every(f => f.entry.stick?.guide === stick.guide) ? WidgetStore.guideEntry(stick.guide) : null;
            const size = guide ? stick.size ?? Quad.planeSize(guide.corners.map(p => [p[0] * win.width, p[1] * win.height])) : null;
            const moves = Snap.arranged(held.map(f => guide ? f.planeBox(guide.uid, size) : f.screenBox()), how);
            // What came before stays a step of its own.
            WidgetStore.commit();
            held.forEach((f, i) => f.shift(guide?.uid ?? "", size, moves[i]));
        }

        function onFraming(screen: string, uids: var): void {
            if (screen !== win.screen.name)
                return;
            const frames = uids.map(uid => win.frames[uid]).filter(f => f && f.wanted && !f.entry.locked);
            if (!frames.length)
                return;
            const corners = frames.map(f => f.standing());
            const pixels = corners.reduce((all, q) => all.concat(q.map(p => [p[0] * win.width, p[1] * win.height])), []);
            const plane = Quad.around(pixels).map(p => [p[0] / win.width, p[1] / win.height]);
            const uid = WidgetStore.addGuide("flat", screen, plane);
            WidgetStore.guideEntry(uid).name = "My widgets";
            frames.forEach((f, i) => f.pin(uid, plane, corners[i]));
            if (win.editing)
                WidgetStore.guide = uid;
        }

        target: WidgetStore
    }

    // Behind the widgets: a shade while editing, and the menu where the mask's
    // boxes take in more than a stretched widget.
    Rectangle {
        anchors.fill: parent
        color: win.editing ? Qt.alpha("#000000", 0.28) : "transparent"

        Behavior on color {
            CAnim {}
        }

        // While editing, a box dragged over empty space picks what it touches;
        // with Ctrl, on top of what was picked.
        MouseArea {
            id: behind

            property var from: null
            property var kept: []
            property rect box

            function stop(): void {
                if (!from)
                    return;
                from = null;
                box = Qt.rect(0, 0, 0, 0);
                WidgetStore.busy = false;
                WidgetStore.group(WidgetStore.chosen);
            }

            anchors.fill: parent
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onPressed: event => {
                keys.forceActiveFocus();
                const adds = event.button === Qt.LeftButton && (event.modifiers & Qt.ControlModifier);
                kept = adds ? WidgetStore.chosen.slice() : [];
                if (!adds) {
                    WidgetStore.selected = "";
                    WidgetStore.picked = [];
                }
                WidgetStore.guide = "";
                if (event.button === Qt.RightButton)
                    WidgetStore.openMenu(win.screen.name, event.x, event.y, "");
                else if (win.editing)
                    from = Qt.point(event.x, event.y);
            }
            onPositionChanged: event => {
                if (!from || (box.width === 0 && Math.hypot(event.x - from.x, event.y - from.y) < 5))
                    return;
                box = Qt.rect(Math.min(from.x, event.x), Math.min(from.y, event.y), Math.max(1, Math.abs(event.x - from.x)), Math.max(1, Math.abs(event.y - from.y)));
                WidgetStore.busy = true;
                const inside = win.within(box);
                WidgetStore.selected = "";
                WidgetStore.picked = kept.concat(inside.filter(uid => !kept.includes(uid)));
            }
            onReleased: stop()
            onCanceled: stop()
        }
    }

    // The grid they lock to, behind them.
    Item {
        id: lattice

        readonly property int step: WidgetStore.gridSize
        readonly property int across: Math.floor(width / 2 / step)
        readonly property int down: Math.floor(height / 2 / step)

        anchors.fill: parent
        opacity: win.editing && WidgetStore.grid ? 1 : 0
        visible: opacity > 0

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Repeater {
            model: lattice.visible ? lattice.across * 2 + 1 : 0

            Rectangle {
                required property int index

                x: Math.round(lattice.width / 2 + (index - lattice.across) * lattice.step)
                width: 1
                height: lattice.height
                color: Qt.alpha(Colours.palette.m3onSurface, index === lattice.across ? 0.24 : 0.1)
            }
        }

        Repeater {
            model: lattice.visible ? lattice.down * 2 + 1 : 0

            Rectangle {
                required property int index

                y: Math.round(lattice.height / 2 + (index - lattice.down) * lattice.step)
                width: lattice.width
                height: 1
                color: Qt.alpha(Colours.palette.m3onSurface, index === lattice.down ? 0.24 : 0.1)
            }
        }
    }

    // Perspective grids, under the widgets.
    Repeater {
        model: WidgetStore.guideModel

        Loader {
            id: drawn

            required property string uid
            readonly property var guide: WidgetStore.guides[uid]

            anchors.fill: parent
            active: guide !== undefined && WidgetStore.screenOf(guide) === win.screen.name && (win.editing || guide.keep)

            sourceComponent: GuideView {
                guide: drawn.guide
                editing: win.editing
            }
        }
    }

    Repeater {
        model: WidgetStore.model

        Loader {
            id: slot

            required property string uid
            required property int index
            readonly property var entry: WidgetStore.entries[uid]

            active: entry !== undefined && WidgetStore.screenOf(entry) === win.screen.name

            sourceComponent: WidgetFrame {
                id: frame

                entry: slot.entry
                screenName: win.screen.name
                areaWidth: win.width
                areaHeight: win.height
                live: !win.covered || win.editing
                turn: win.introduced ? 0 : slot.index

                Component.onCompleted: win.track(slot.uid, frame)
                Component.onDestruction: win.untrack(slot.uid, frame)
            }
        }
    }

    // ── Edit mode ────────────────────────────────────────────────────────────

    // The editor sits inside this, so that keys pressed on anything in it that
    // has no use for them end up here.
    Item {
        id: keys

        anchors.fill: parent
        focus: true

        // By pixels, from where the widget belongs.
        function nudge(dx: int, dy: int): void {
            for (const uid of WidgetStore.chosen) {
                const frame = win.frames[uid];
                if (!frame || frame.entry.locked)
                    continue;
                // One on a grid slides along it, or comes off its edge.
                const x = frame.homeX + frame.width / 2 + dx;
                const y = frame.homeY + frame.height / 2 + dy;
                if (frame.entry.stick && frame.lieAt(x, y, false, null, false))
                    continue;
                frame.comeOff();
                if (dx)
                    frame.entry.cx = Math.max(0, Math.min(1, x / win.width));
                if (dy)
                    frame.entry.cy = Math.max(0, Math.min(1, y / win.height));
            }
        }

        Keys.onPressed: event => {
            const entry = WidgetStore.entry(WidgetStore.selected);
            const grid = WidgetStore.guideEntry(WidgetStore.guide);
            const shift = event.modifiers & Qt.ShiftModifier;
            const ctrl = event.modifiers & Qt.ControlModifier;
            // A grid square at a time, and Shift for the fine step; without
            // the grid the other way about.
            const step = WidgetStore.grid ? shift ? 1 : WidgetStore.gridSize : shift ? 10 : 1;
            if (!win.editing)
                return;
            const many = WidgetStore.picked.length > 1;
            if (event.key === Qt.Key_Escape) {
                if (WidgetStore.chosen.length || WidgetStore.guide) {
                    WidgetStore.selected = "";
                    WidgetStore.picked = [];
                    WidgetStore.guide = "";
                } else
                    WidgetStore.done();
            } else if (Window.activeFocusItem?.cursorPosition !== undefined) {
                return; // the keys are for a text box
            } else if (ctrl && (event.key === Qt.Key_Y || (shift && event.key === Qt.Key_Z))) {
                WidgetStore.redo();
            } else if (ctrl && event.key === Qt.Key_Z) {
                WidgetStore.undo();
            } else if (ctrl && event.key === Qt.Key_A) {
                WidgetStore.group(Object.values(win.frames).filter(f => f.wanted).map(f => f.uid));
            } else if (many && event.key === Qt.Key_Delete) {
                WidgetStore.removeMany(WidgetStore.picked);
            } else if (many && ctrl && event.key === Qt.Key_D) {
                WidgetStore.group(WidgetStore.picked.map(uid => WidgetStore.duplicate(uid)));
            } else if (grid && ctrl && event.key === Qt.Key_D) {
                WidgetStore.guide = WidgetStore.duplicateGuide(grid.uid);
            } else if (grid && event.key === Qt.Key_Delete) {
                WidgetStore.removeGuide(grid.uid);
            } else if (grid && !grid.locked && [Qt.Key_Left, Qt.Key_Right, Qt.Key_Up, Qt.Key_Down].includes(event.key)) {
                const by = shift ? 10 : 1;
                const dx = event.key === Qt.Key_Left ? -by : event.key === Qt.Key_Right ? by : 0;
                const dy = event.key === Qt.Key_Up ? -by : event.key === Qt.Key_Down ? by : 0;
                grid.corners = grid.corners.map(p => [p[0] + dx / win.width, p[1] + dy / win.height]);
            } else if (!entry && !many) {
                return; // nothing picked
            } else if (entry && ctrl && event.key === Qt.Key_D) {
                WidgetStore.selected = WidgetStore.duplicate(entry.uid);
            } else if (entry && event.key === Qt.Key_Delete) {
                WidgetStore.remove(entry.uid);
            } else if (event.key === Qt.Key_Left) {
                nudge(-step, 0);
            } else if (event.key === Qt.Key_Right) {
                nudge(step, 0);
            } else if (event.key === Qt.Key_Up) {
                nudge(0, -step);
            } else if (event.key === Qt.Key_Down) {
                nudge(0, step);
            } else {
                return;
            }
            event.accepted = true;
        }

        Loader {
            anchors.fill: parent
            active: win.editing

            sourceComponent: Item {
                id: editor

                // The smart guides' marks, while something is being moved or sized.
                property var guides: []

                Component.onCompleted: {
                    keys.forceActiveFocus();
                    win.stackOnTop();
                }

                // Where a corner has just caught.
                function ping(x: real, y: real): void {
                    mark.x = x - mark.width / 2;
                    mark.y = y - mark.height / 2;
                    pinged.restart();
                }

                GuideMove {
                    anchors.fill: parent
                    screenName: win.screen.name
                    onGuided: guides => editor.guides = guides
                }

                Repeater {
                    model: WidgetStore.model

                    Loader {
                        id: over

                        required property string uid
                        readonly property var frame: {
                            win.framesRevision;
                            return win.frames[uid] ?? null;
                        }

                        anchors.fill: parent
                        active: frame !== null

                        sourceComponent: EditFrame {
                            target: over.frame
                            others: {
                                win.framesRevision;
                                return Object.values(win.frames);
                            }
                            onSnapped: guides => editor.guides = guides
                        }
                    }
                }

                Loader {
                    anchors.fill: parent
                    active: win.current !== null

                    sourceComponent: EditHandles {
                        target: win.current
                        others: {
                            win.framesRevision;
                            return Object.values(win.frames);
                        }
                        onCaught: (x, y) => editor.ping(x, y)
                        onGuided: guides => editor.guides = guides
                    }
                }

                Loader {
                    id: knobs

                    // Only while the grid is this screen's own.
                    readonly property var guide: {
                        const g = WidgetStore.guideEntry(WidgetStore.guide);
                        return g && WidgetStore.screenOf(g) === win.screen.name ? g : null;
                    }

                    anchors.fill: parent
                    active: guide !== null

                    sourceComponent: GuideHandles {
                        guide: knobs.guide
                        onCaught: (x, y) => editor.ping(x, y)
                        onGuided: guides => editor.guides = guides
                    }
                }

                SnapGuides {
                    anchors.fill: parent
                    guides: editor.guides
                }

                // The box being dragged to pick several.
                Rectangle {
                    visible: behind.box.width > 0
                    x: behind.box.x
                    y: behind.box.y
                    width: behind.box.width
                    height: behind.box.height
                    radius: Tokens.rounding.small
                    color: Qt.alpha(Colours.palette.m3primary, 0.12)
                    border.color: Colours.palette.m3primary
                    border.width: 1.5
                }

                // A ring closing on the spot.
                Rectangle {
                    id: mark

                    width: 34
                    height: width
                    radius: width / 2
                    color: "transparent"
                    border.color: Colours.palette.m3primary
                    border.width: 2
                    opacity: 0

                    ParallelAnimation {
                        id: pinged

                        Anim {
                            target: mark
                            property: "scale"
                            from: 1.6
                            to: 0.4
                            type: Anim.DefaultSpatial
                        }

                        SequentialAnimation {
                            PropertyAction {
                                target: mark
                                property: "opacity"
                                value: 1
                            }

                            PauseAnimation {
                                duration: 220
                            }

                            Anim {
                                target: mark
                                property: "opacity"
                                to: 0
                                type: Anim.DefaultEffects
                            }
                        }
                    }
                }

                Toolbar {
                    screenName: win.screen.name
                    areaWidth: editor.width
                    areaHeight: editor.height
                }

                // Down the side away from the widget, unless it has been moved.
                // It stays on the last one picked while it slides out.
                Loader {
                    id: widgetPanel

                    readonly property var now: win.current
                    property var last: null
                    property string lastUid
                    // Chosen when a widget is picked, and changed only once the
                    // widget comes near: laying or nudging it must not flip it.
                    property int side: 1
                    readonly property real across: now?.entry.cx ?? 0.5

                    onAcrossChanged: {
                        if (across > 0.66)
                            side = -1;
                        else if (across < 0.34)
                            side = 1;
                    }

                    onNowChanged: {
                        if (now) {
                            if (now.uid !== lastUid)
                                side = now.entry.cx > 0.55 ? -1 : 1;
                            last = now;
                            lastUid = now.uid;
                            active = true;
                        }
                    }

                    anchors.fill: parent
                    active: false

                    // In an Item: the Loader would force its own size on the panel.
                    sourceComponent: Item {
                        Inspector {
                            wanted: widgetPanel.now !== null
                            uid: widgetPanel.lastUid
                            frame: widgetPanel.last
                            screenName: win.screen.name
                            areaWidth: editor.width
                            areaHeight: editor.height
                            side: widgetPanel.side
                            onGone: widgetPanel.active = false
                        }
                    }
                }

                Loader {
                    id: gridPanel

                    readonly property var now: knobs.guide && !knobs.guide.leaving ? knobs.guide : null
                    property var last: null
                    property string lastUid

                    onNowChanged: {
                        if (now) {
                            last = now;
                            lastUid = now.uid;
                            active = true;
                        }
                    }

                    anchors.fill: parent
                    active: false

                    sourceComponent: Item {
                        GuideInspector {
                            wanted: gridPanel.now !== null
                            uid: gridPanel.lastUid
                            areaWidth: editor.width
                            areaHeight: editor.height
                            side: {
                                const c = gridPanel.last?.corners;
                                return c && (c[0][0] + c[1][0] + c[2][0] + c[3][0]) / 4 > 0.5 ? -1 : 1;
                            }
                            onGone: gridPanel.active = false
                        }
                    }
                }
            }
        }
    }
}
