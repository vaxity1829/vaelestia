pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import qs.components
import qs.services
import qs.modules.widgets
import qs.modules.widgets.items

// One widget on the screen: its background, its shadow, the four corners it is
// stretched to, and the way it arrives, moves and leaves.
Item {
    id: frame

    required property var entry
    required property string screenName
    required property real areaWidth
    required property real areaHeight
    property bool live: true
    // Being dragged about, which lifts it; or pulled by a handle.
    property bool held
    property bool shaping
    // Its place in the queue when they all come in at the start.
    property int turn

    readonly property string uid: entry.uid
    readonly property var cfg: WidgetCatalog.config(entry.type, entry.settings)
    readonly property real s: entry.size
    readonly property real pad: Math.round(cfg.padding * s)
    // Room around it in what is drawn to a texture, for shadows and overhangs.
    readonly property real bleed: 40

    // ── Where it is ──────────────────────────────────────────────────────────

    // Its middle is kept as given, but the widget on the screen: one added at
    // the edge does not hang off it. homeX is where it is going, atX how far
    // it has got.
    property real atX: entry.cx
    property real atY: entry.cy
    readonly property real homeX: Math.round(place(entry.cx * areaWidth, width, areaWidth))
    readonly property real homeY: Math.round(place(entry.cy * areaHeight, height, areaHeight))

    function place(middle: real, size: real, room: real): real {
        const from = middle - size / 2;
        return size < room ? Math.max(0, Math.min(room - size, from)) : from;
    }

    // ── Its shape ────────────────────────────────────────────────────────────

    // A new shape is passed through rather than jumped to.
    property var cornersWere: null
    property var cornersAre: null
    property real morph: 1
    readonly property var corners: morph === 1 ? entry.corners : blend(cornersWere, cornersAre, morph)

    function blend(a: var, b: var, t: real): var {
        const flat = [[0, 0], [0, 0], [0, 0], [0, 0]];
        const to = b ?? flat;
        return (a ?? flat).map((p, i) => [p[0] + (to[i][0] - p[0]) * t, p[1] + (to[i][1] - p[1]) * t]);
    }

    // Its corners, from its own top left.
    readonly property var quad: Quad.points(corners, width, height)
    readonly property bool shaped: corners !== null && corners.some(c => Math.abs(c[0]) > 0.0005 || Math.abs(c[1]) > 0.0005)
    // The same corners on the screen.
    readonly property var outline: quad.map(p => [p[0] + x, p[1] + y])

    // How much bigger than itself the shape draws it, at its least and most.
    readonly property var stretch: {
        const side = (a, b) => Math.hypot(quad[a][0] - quad[b][0], quad[a][1] - quad[b][1]);
        const all = [side(0, 1) / width, side(3, 2) / width, side(0, 3) / height, side(1, 2) / height];
        return [Math.min(...all), Math.max(...all)];
    }
    // Texture pixels per pixel of the widget: a little more than it covers on
    // the screen, in steps so that a drag does not remake it at every move.
    readonly property real detail: Math.ceil(Math.max(1, stretch[1] * 1.6) * 4) / 4

    // ── Lying on a grid ──────────────────────────────────────────────────────

    readonly property var plane: entry.stick ? WidgetStore.guides[entry.stick.guide] ?? null : null
    // As text: the same corners read again must not count as a change, or laying
    // (which rewrites the stick that the plane is read from) never ends.
    readonly property string planeShape: plane ? JSON.stringify(plane.corners) : ""
    // Its shape and place are being worked out, not glided between; but the
    // first time onto a grid the shape does glide.
    property bool direct
    property bool gliding

    // Lays it flat on the grid with its middle at (u, v) there. False when the
    // grid is gone, or that is past its horizon.
    function lay(guideUid: string, u: real, v: real, glide: bool): bool {
        const g = WidgetStore.guideEntry(guideUid);
        if (!g)
            return false;
        const plane = g.corners.map(p => [p[0] * areaWidth, p[1] * areaHeight]);
        const stayed = entry.stick?.guide === guideUid;
        const size = stayed && entry.stick.size ? entry.stick.size : Quad.planeSize(plane);
        const turn = entry.stick?.turn ?? 0;
        // One with a shape of its own on this grid keeps it.
        const own = stayed ? entry.stick.shape ?? null : null;
        const r = own ? Quad.kept(plane, u, v, own, size, entry.size / entry.stick.scale, turn) : Quad.laid(plane, u, v, width, height, size, turn);
        if (!r)
            return false;
        const left = Math.round(place(r.centre[0], width, areaWidth));
        const top = Math.round(place(r.centre[1], height, areaHeight));
        const shape = Quad.offsets(r.quad.map(p => [p[0] - left, p[1] - top]), width, height);
        const before = entry.stick ? entry.stick.before : entry.corners;
        const stick = {
            guide: guideUid,
            u,
            v,
            size,
            turn,
            before
        };
        if (own) {
            stick.shape = own;
            stick.scale = entry.stick.scale;
        }
        direct = true;
        gliding = glide;
        // Only what differs is written: an unchanged widget is left alone.
        if (JSON.stringify(entry.stick) !== JSON.stringify(stick))
            entry.stick = stick;
        entry.cx = r.centre[0] / areaWidth;
        entry.cy = r.centre[1] / areaHeight;
        if (JSON.stringify(entry.corners) !== JSON.stringify(shape))
            entry.corners = shape;
        direct = false;
        gliding = false;
        return true;
    }

    // The grid that takes widgets under (x, y), the one it is on before any
    // other and then the last made, and where on it that is.
    function under(x: real, y: real): var {
        const take = g => {
            const plane = g.corners.map(p => [p[0] * areaWidth, p[1] * areaHeight]);
            const at = Quad.onPlane(plane, x, y);
            return at && at.every(t => t >= 0 && t <= 1) ? {
                grid: g,
                plane,
                at
            } : null;
        };
        const mine = entry.stick ? WidgetStore.guideEntry(entry.stick.guide) : null;
        const still = mine ? take(mine) : null;
        if (still)
            return still;
        let found = null;
        for (const g of WidgetStore.guidesOn(screenName)) {
            if (g.lay && g.shown)
                found = take(g) ?? found;
        }
        return found;
    }

    // Lays it with its middle at (x, y) of the screen, if a grid there takes
    // widgets; with snapping, onto that grid's cells. False when none does.
    function lieAt(x: real, y: real, snapping: bool): bool {
        const hit = under(x, y);
        if (!hit)
            return false;
        const stick = entry.stick?.guide === hit.grid.uid ? entry.stick : null;
        let [u, v] = hit.at;
        if (stick?.shape) {
            // By as far as it has been moved: its middle on the screen is not
            // quite (u, v) on the plane.
            const now = Quad.onPlane(hit.plane, entry.cx * areaWidth, entry.cy * areaHeight);
            if (now) {
                u = stick.u + u - now[0];
                v = stick.v + v - now[1];
            }
        } else if (snapping && hit.grid.snap) {
            const [pw, ph] = stick?.size ?? Quad.planeSize(hit.plane);
            u = Quad.toCell(u, width / pw / 2, hit.grid.cols, 10 / pw);
            v = Quad.toCell(v, height / ph / 2, hit.grid.rows, 10 / ph);
        }
        return lay(hit.grid.uid, u, v, !stick);
    }

    // Dragged off every grid it comes out flat: the perspective was the grid's.
    function comeOff(): void {
        if (!entry.stick)
            return;
        entry.stick = null;
        entry.corners = null;
    }

    // Its corners on the screen where it belongs, as fractions of the screen.
    function standing(): var {
        return Quad.points(entry.corners, width, height).map(p => [(p[0] + homeX) / areaWidth, (p[1] + homeY) / areaHeight]);
    }

    // Made part of a grid in the shape it has. plane is the grid's corners and
    // points the widget's, both as fractions of the screen.
    function pin(guideUid: string, plane: var, points: var): void {
        const pixels = q => q.map(p => [p[0] * areaWidth, p[1] * areaHeight]);
        const grid = pixels(plane);
        const at = pixels(points).map(p => Quad.onPlane(grid, p[0], p[1]));
        if (at.some(p => p === null))
            return;
        const u = at.reduce((sum, p) => sum + p[0], 0) / 4;
        const v = at.reduce((sum, p) => sum + p[1], 0) / 4;
        entry.stick = {
            guide: guideUid,
            u,
            v,
            size: Quad.planeSize(grid),
            turn: 0,
            before: null,
            shape: at.map(p => [p[0] - u, p[1] - v]),
            scale: entry.size
        };
    }

    // Off the grid again, in the shape it had before.
    function unlay(): void {
        const before = entry.stick?.before ?? null;
        entry.stick = null;
        entry.corners = before;
    }

    // The grid moved, or the widget's own size did.
    function relay(): void {
        if (settled && entry.stick && plane)
            lay(entry.stick.guide, entry.stick.u, entry.stick.v, false);
    }

    // Turned round where it lies.
    function turnOnPlane(degrees: real): void {
        if (!entry.stick)
            return;
        entry.stick = Object.assign({}, entry.stick, {
            turn: degrees
        });
        relay();
    }

    // Later, not from inside the change: laying writes what plane is read from.
    onPlaneShapeChanged: Qt.callLater(relay)
    onWidthChanged: Qt.callLater(relay)
    onHeightChanged: Qt.callLater(relay)
    onSChanged: Qt.callLater(relay)

    // ── Going with a grid it stands on ───────────────────────────────────────

    // Where its corners were, as fractions of the screen, when the grid under
    // its middle began to change: { guide, points }.
    property var ridden: null

    Connections {
        function onGridGripped(guideUid: string, from: var): void {
            frame.ridden = null;
            // One lying on a grid follows it by itself.
            if (!frame.settled || frame.switchedOff || frame.entry.stick || frame.entry.locked)
                return;
            const g = WidgetStore.guideEntry(guideUid);
            if (!g || WidgetStore.screenOf(g) !== frame.screenName)
                return;
            const points = frame.standing();
            const at = Quad.onPlane(from, points.reduce((sum, p) => sum + p[0], 0) / 4, points.reduce((sum, p) => sum + p[1], 0) / 4);
            if (at && at[0] >= 0 && at[0] <= 1 && at[1] >= 0 && at[1] <= 1)
                frame.ridden = {
                    guide: guideUid,
                    points
                };
        }

        // From its first move on it lies on the grid, in the shape it had there,
        // and follows it like any other that does.
        function onGridMoved(guideUid: string, from: var, to: var): void {
            const r = frame.ridden;
            if (r?.guide !== guideUid || frame.entry.stick)
                return;
            frame.pin(guideUid, from, r.points);
            frame.relay();
        }
        target: WidgetStore
    }

    // ── Whether it is there ──────────────────────────────────────────────────

    readonly property bool blank: content.item?.blank ?? false
    readonly property bool gone: blank && !WidgetStore.editing
    readonly property bool switchedOff: entry.off || WidgetStore.allOff || entry.leaving
    readonly property bool wanted: !gone && !switchedOff
    property real presence: 0
    property bool settled // it has arrived: changes from now on are animated

    function show(): void {
        arrive.stop();
        arrive.to = wanted ? 1 : 0;
        arrive.type = wanted ? Anim.DefaultSpatial : Anim.StandardSmall;
        arrive.start();
    }

    onWantedChanged: {
        if (settled)
            show();
    }

    readonly property rect hitRect: {
        if (!wanted)
            return Qt.rect(0, 0, 0, 0);
        const b = Quad.bounds(outline);
        return Qt.rect(b.x, b.y, b.width, b.height);
    }

    property real lift: held ? 1.05 : 1

    width: Math.max(1, Math.ceil((content.item?.implicitWidth ?? 0) + 2 * pad))
    height: Math.max(1, Math.ceil((content.item?.implicitHeight ?? 0) + 2 * pad))
    x: Math.round(place(atX * areaWidth, width, areaWidth))
    y: Math.round(place(atY * areaHeight, height, areaHeight))
    visible: presence > 0.001
    opacity: Math.max(0, Math.min(1, presence))
    scale: (0.6 + 0.4 * presence) * lift

    Component.onCompleted: {
        cornersAre = entry.corners;
        // Set once: the queue's order changing later is not a second arrival.
        entrance.interval = 30 + Math.min(turn, 10) * 70;
        entrance.start();
    }

    Behavior on atX {
        enabled: frame.settled && !frame.direct && (!frame.held || WidgetStore.grid)

        Anim {
            type: Anim.FastSpatial
        }
    }

    Behavior on atY {
        enabled: frame.settled && !frame.direct && (!frame.held || WidgetStore.grid)

        Anim {
            type: Anim.FastSpatial
        }
    }

    Behavior on lift {
        Anim {
            type: Anim.FastSpatial
        }
    }

    Connections {
        function onCornersChanged(): void {
            const from = frame.morph === 1 ? frame.cornersAre : frame.blend(frame.cornersWere, frame.cornersAre, frame.morph);
            frame.cornersAre = frame.entry.corners;
            const followed = frame.direct && !frame.gliding;
            // On its way already: it carries on, to where it is now headed.
            if (followed && reshape.running)
                return;
            reshape.stop();
            // Dragged corners follow the pointer; presets and Flat glide.
            if (frame.shaping || followed || !frame.settled) {
                frame.morph = 1;
                return;
            }
            frame.cornersWere = from;
            frame.morph = 0;
            reshape.start();
        }

        target: frame.entry
    }

    Anim {
        id: reshape

        target: frame
        property: "morph"
        from: 0
        to: 1
    }

    Anim {
        id: arrive

        target: frame
        property: "presence"
    }

    Timer {
        id: entrance

        onTriggered: {
            frame.settled = true;
            // Anything that asked it to lie down before now was not heard.
            frame.relay();
            frame.show();
        }
    }

    Item {
        id: body

        x: -frame.bleed
        y: -frame.bleed
        width: frame.width + 2 * frame.bleed
        height: frame.height + 2 * frame.bleed

        // Drawn flat into a texture, finer than it will be seen, and that is
        // what gets stretched. Mipmaps soften everything, so they are only for
        // a shape squeezed far more on one side than the other.
        layer.enabled: frame.shaped
        layer.smooth: true
        layer.mipmap: frame.stretch[1] > 2.5 * frame.stretch[0]
        layer.textureSize: {
            const ratio = frame.detail * Screen.devicePixelRatio;
            const fit = Math.min(ratio, 4096 / Math.max(width, height));
            return Qt.size(Math.ceil(width * fit), Math.ceil(height * fit));
        }

        transform: Matrix4x4 {
            matrix: frame.shaped ? Quad.matrix(frame.bleed, frame.bleed, frame.width, frame.height, frame.quad.map(p => [p[0] + frame.bleed, p[1] + frame.bleed])) : Qt.matrix4x4()
        }

        RectangularShadow {
            visible: frame.cfg.background === "card" && frame.cfg.shadow
            x: frame.bleed
            y: frame.bleed
            width: frame.width
            height: frame.height
            radius: card.radius
            blur: 26 + (frame.lift - 1) * 300
            spread: -2
            offset: Qt.vector2d(0, 7 + (frame.lift - 1) * 180)
            color: Qt.rgba(0, 0, 0, 0.42 * frame.cfg.bgOpacity)
        }

        Rectangle {
            id: card

            visible: frame.cfg.background !== "none"
            x: frame.bleed
            y: frame.bleed
            width: frame.width
            height: frame.height
            radius: Math.min(frame.cfg.radius * frame.s, width / 2, height / 2)
            color: frame.cfg.background === "card" ? Qt.alpha(WidgetStyle.colour(frame.cfg.bgColour), frame.cfg.bgOpacity) : "transparent"
            border.width: frame.cfg.background === "outline" ? Math.max(1, 2 * frame.s) : 0
            border.color: Qt.alpha(WidgetStyle.colour(frame.cfg.outlineColour), frame.cfg.bgOpacity)
        }

        // Right click for its menu. Under the widget, whose own buttons take
        // the left.
        MouseArea {
            x: frame.bleed
            y: frame.bleed
            width: frame.width
            height: frame.height
            acceptedButtons: Qt.RightButton
            onClicked: event => {
                const at = mapToItem(null, event.x, event.y);
                WidgetStore.openMenu(frame.screenName, at.x, at.y, frame.uid);
            }
        }

        Item {
            id: holder

            anchors.fill: parent

            // What is not on a card gets a shadow of its own, to be read over
            // any wallpaper.
            layer.enabled: frame.cfg.shadow && frame.cfg.background !== "card"
            layer.textureSize: frame.shaped ? body.layer.textureSize : Qt.size(0, 0)
            layer.smooth: true
            layer.effect: MultiEffect {
                autoPaddingEnabled: false
                shadowEnabled: true
                shadowColor: "#000000"
                shadowOpacity: 0.55
                shadowBlur: 0.45
                blurMax: 24
                shadowVerticalOffset: 2
            }

            Loader {
                id: content

                x: frame.bleed + frame.pad
                y: frame.bleed + frame.pad
                // One that is off costs nothing once it has gone.
                active: !frame.switchedOff || frame.presence > 0
                sourceComponent: frame.componentFor(frame.entry.type)
            }
        }
    }

    function componentFor(type: string): Component {
        return ({
                clock: clockPart,
                lyrics: lyricsPart,
                media: mediaPart,
                weather: weatherPart,
                system: systemPart,
                calendar: calendarPart,
                visualiser: visualiserPart,
                text: textPart,
                photo: photoPart
            })[type] ?? null;
    }

    Component {
        id: clockPart

        ClockWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: lyricsPart

        LyricsWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: mediaPart

        MediaWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: weatherPart

        WeatherWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: systemPart

        SystemWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: calendarPart

        CalendarWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: visualiserPart

        VisualiserWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: textPart

        TextWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }

    Component {
        id: photoPart

        PhotoWidget {
            cfg: frame.cfg
            s: frame.s
            live: frame.live && frame.wanted
            editing: WidgetStore.editing
            uid: frame.uid
        }
    }
}
