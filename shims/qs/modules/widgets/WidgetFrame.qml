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

    // ── Made wider or taller ─────────────────────────────────────────────────

    // What a side handle has made of it, in pixels; 0 where it is its own.
    readonly property real spanW: entry.span?.w > 0 ? entry.span.w * s : 0
    readonly property real spanH: entry.span?.h > 0 ? entry.span.h * s : 0
    readonly property real contentW: content.item?.implicitWidth ?? 0
    readonly property real contentH: content.item?.implicitHeight ?? 0
    // The least it can be squeezed to: its parts at their smallest, with a
    // sliver of padding left on a card and none where there is no card.
    readonly property real rim: cfg.background === "none" ? 0 : Math.min(pad, Math.round(8 * s))
    readonly property real leastW: Math.ceil(content.item?.leastW > 0 ? content.item.leastW : contentW) + 2 * rim
    readonly property real leastH: Math.ceil(content.item?.leastH > 0 ? content.item.leastH : contentH) + 2 * rim
    // The padding as it comes out: the parts take what room they can, and what
    // they cannot, or are squeezed past, is the padding's to give.
    readonly property real padX: spanW > 0 ? (width - contentW) / 2 : pad
    readonly property real padY: spanH > 0 ? (height - contentH) / 2 : pad

    // Its corners on the screen, where it belongs, and its size: what a resize
    // is measured from.
    function measure(): var {
        return {
            quad: quad.map(p => [p[0] + homeX, p[1] + homeY]),
            width,
            height
        };
    }

    // Makes it length wide or tall (0: its own) from one side (0 top, 1 right,
    // 2 bottom, 3 left), the other side staying where it is, on a grid and
    // stretched in perspective too. from: what measure() said before.
    function resize(side: int, length: real, from: var): void {
        const across = side % 2 === 1;
        const span = {
            w: entry.span?.w ?? 0,
            h: entry.span?.h ?? 0
        };
        span[across ? "w" : "h"] = length > 0 ? length / s : 0;
        direct = true;
        entry.span = span.w > 0 || span.h > 0 ? span : null;
        // As long as it came out, which its parts may have had a say in.
        const k = across ? width / from.width : height / from.height;
        const us = side === 1 ? [0, k] : side === 3 ? [1 - k, 1] : [0, 1];
        const vs = side === 2 ? [0, k] : side === 0 ? [1 - k, 1] : [0, 1];
        const m = Quad.unitToQuad(from.quad);
        const points = [[us[0], vs[0]], [us[1], vs[0]], [us[1], vs[1]], [us[0], vs[1]]].map(p => Quad.apply(m, p[0], p[1]));
        if (points.every(p => p[2] > 0.1))
            settle(points);
        direct = false;
    }

    // Puts it so that its corners are on these points of the screen, however it
    // lies: its size already being theirs.
    function settle(points: var): void {
        const stick = entry.stick;
        const g = stick ? WidgetStore.guideEntry(stick.guide) : null;
        if (g) {
            const plane = g.corners.map(p => [p[0] * areaWidth, p[1] * areaHeight]);
            const at = points.map(p => Quad.onPlane(plane, p[0], p[1]));
            if (at.some(p => p === null))
                return;
            const u = at.reduce((sum, p) => sum + p[0], 0) / 4;
            const v = at.reduce((sum, p) => sum + p[1], 0) / 4;
            if (stick.shape) {
                // Its own shape on the plane, kept in the plane's terms.
                const [pw, ph] = stick.size ?? Quad.planeSize(plane);
                const turn = (stick.turn ?? 0) * Math.PI / 180;
                const c = Math.cos(turn);
                const n = Math.sin(turn);
                const by = entry.size / stick.scale;
                entry.stick = Object.assign({}, stick, {
                    u,
                    v,
                    shape: at.map(p => {
                        const x = (p[0] - u) * pw;
                        const y = (p[1] - v) * ph;
                        return [(x * c + y * n) / pw / by, (y * c - x * n) / ph / by];
                    })
                });
            }
            lay(stick.guide, u, v, false);
            return;
        }
        const x = points.reduce((sum, p) => sum + p[0], 0) / 4;
        const y = points.reduce((sum, p) => sum + p[1], 0) / 4;
        entry.cx = x / areaWidth;
        entry.cy = y / areaHeight;
        if (WidgetStore.isShaped(entry.corners)) {
            const left = Math.round(place(x, width, areaWidth));
            const top = Math.round(place(y, height, areaHeight));
            entry.corners = Quad.offsets(points.map(p => [p[0] - left, p[1] - top]), width, height);
        }
    }

    // Its own size again, both ways.
    function unspan(): void {
        if (entry.span?.w > 0)
            resize(1, 0, measure());
        if (entry.span?.h > 0)
            resize(2, 0, measure());
    }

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
    // Being lined up: it glides there, on a grid too.
    property bool sliding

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
        gliding = glide || sliding;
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
    // widgets. With snapping it catches on the other widgets on that grid
    // (others: the frames there are), then on the grid's cells. null when no
    // grid takes it, else { guides }: the marks to draw, on the screen.
    function lieAt(x: real, y: real, snapping: bool, others: var, measuring: bool): var {
        const hit = under(x, y);
        if (!hit)
            return null;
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
        }
        const size = stick?.size ?? Quad.planeSize(hit.plane);
        const room = {
            x: 0,
            y: 0,
            w: size[0],
            h: size[1]
        };
        const peers = others ? others.map(f => f.planeBox(hit.grid.uid, size)).filter(b => b) : [];
        let caught = [false, false];
        if (snapping && others && WidgetStore.smart) {
            const by = Snap.move(boxAt(u, v, stick, size), peers, room, 10);
            u += (by.dx ?? 0) / size[0];
            v += (by.dy ?? 0) / size[1];
            caught = [by.dx !== null, by.dy !== null];
        }
        if (snapping && hit.grid.snap) {
            const by = toCells(u, v, stick, size, hit.grid);
            if (!caught[0])
                u += by[0];
            if (!caught[1])
                v += by[1];
        }
        // Locked to the grid it steps from line to line, and glides there.
        const steps = snapping && WidgetStore.grid && hit.grid.snap;
        const was = sliding;
        sliding = was || steps;
        const laid = lay(hit.grid.uid, u, v, !stick);
        sliding = was;
        if (!laid)
            return null;
        let guides = [];
        if (others) {
            const box = boxAt(u, v, entry.stick, size);
            if (snapping && WidgetStore.smart)
                guides = Snap.marks(box, peers, room);
            if (measuring)
                guides = guides.concat(Snap.distances(box, peers, room));
        }
        return {
            guides: onScreen(guides, hit.plane, size)
        };
    }

    // How far to move it from (u, v) on a grid for a side or its middle to meet
    // a line between cells: [du, dv]. Locked to the grid it always does, else
    // only from near by (nought otherwise). One with a shape of its own goes by
    // the box round that shape.
    function toCells(u: real, v: real, stick: var, size: var, grid: var): var {
        const shape = stick?.shape ? boxAt(u, v, stick, size) : null;
        const cu = shape ? (shape.x + shape.w / 2) / size[0] : u;
        const cv = shape ? (shape.y + shape.h / 2) / size[1] : v;
        const hu = (shape ? shape.w : width) / size[0] / 2;
        const hv = (shape ? shape.h : height) / size[1] / 2;
        const du = WidgetStore.grid ? 1 / grid.cols : 14 / size[0];
        const dv = WidgetStore.grid ? 1 / grid.rows : 14 / size[1];
        return [Quad.toCell(cu, hu, grid.cols, du) - cu, Quad.toCell(cv, hv, grid.rows, dv) - cv];
    }

    // ── For smart guides ─────────────────────────────────────────────────────

    // Glides by (dx, dy): on a grid's plane, in the pixels of a plane size long
    // and wide, or with no grid given on the screen, where one on a grid slides
    // along it or comes off its edge.
    function shift(guideUid: string, size: var, by: var): void {
        if (Math.abs(by.dx) < 0.5 && Math.abs(by.dy) < 0.5)
            return;
        sliding = true;
        if (guideUid) {
            lay(guideUid, entry.stick.u + by.dx / size[0], entry.stick.v + by.dy / size[1], true);
        } else {
            const x = homeX + width / 2 + by.dx;
            const y = homeY + height / 2 + by.dy;
            if (!entry.stick || !lieAt(x, y, false, null, false)) {
                comeOff();
                entry.cx = Math.max(0, Math.min(1, x / areaWidth));
                entry.cy = Math.max(0, Math.min(1, y / areaHeight));
            }
        }
        sliding = false;
    }

    // How much of each side of its box is not seen: with no card behind it,
    // the padding.
    readonly property real insetX: cfg.background === "none" ? Math.max(0, padX) : 0
    readonly property real insetY: cfg.background === "none" ? Math.max(0, padY) : 0

    // The box it is seen in, where it belongs on the screen.
    function screenBox(): var {
        if (!shaped)
            return {
                x: homeX + insetX,
                y: homeY + insetY,
                w: width - 2 * insetX,
                h: height - 2 * insetY
            };
        const b = Quad.bounds(quad.map(p => [p[0] + homeX, p[1] + homeY]));
        return {
            x: b.x,
            y: b.y,
            w: b.width,
            h: b.height
        };
    }

    // Its box on a grid's plane, in the pixels of a plane ref long and wide,
    // were its middle at (u, v) there. stick: how it lies, or null if not yet.
    function boxAt(u: real, v: real, stick: var, ref: var): var {
        const size = stick?.size ?? ref;
        const turn = (stick?.turn ?? 0) * Math.PI / 180;
        const c = Math.cos(turn);
        const s = Math.sin(turn);
        let points;
        if (stick?.shape) {
            const by = entry.size / stick.scale;
            points = stick.shape.map(([du, dv]) => [du * size[0] * by, dv * size[1] * by]);
        } else {
            const w = width / 2 - insetX;
            const h = height / 2 - insetY;
            points = [[-w, -h], [w, -h], [w, h], [-w, h]];
        }
        const us = points.map(([x, y]) => u + (x * c - y * s) / size[0]);
        const vs = points.map(([x, y]) => v + (x * s + y * c) / size[1]);
        return {
            x: Math.min(...us) * ref[0],
            y: Math.min(...vs) * ref[1],
            w: (Math.max(...us) - Math.min(...us)) * ref[0],
            h: (Math.max(...vs) - Math.min(...vs)) * ref[1]
        };
    }

    // The same where it lies now; null when it is not on that grid.
    function planeBox(guideUid: string, ref: var): var {
        const stick = entry.stick;
        return wanted && stick?.guide === guideUid ? boxAt(stick.u, stick.v, stick, ref) : null;
    }

    // Marks made on a plane, as they fall on the screen. plane: its corners in
    // screen pixels, size: the pixels the marks were measured in.
    function onScreen(guides: var, plane: var, size: var): var {
        const m = Quad.unitToQuad(plane);
        return guides.map(g => {
            const a = Quad.apply(m, g.x1 / size[0], g.y1 / size[1]);
            const b = Quad.apply(m, g.x2 / size[0], g.y2 / size[1]);
            return {
                kind: g.kind,
                x1: a[0],
                y1: a[1],
                x2: b[0],
                y2: b[1],
                label: g.label
            };
        });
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

    // (The small take-off keeps a whole number stored in parts from coming
    // back a pixel longer.)
    width: Math.max(1, Math.ceil((spanW > 0 ? Math.max(spanW, contentW) : contentW + 2 * pad) - 0.001))
    height: Math.max(1, Math.ceil((spanH > 0 ? Math.max(spanH, contentH) : contentH + 2 * pad) - 0.001))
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
        enabled: frame.settled && (!frame.direct || frame.sliding) && (!frame.held || WidgetStore.grid)

        Anim {
            type: Anim.FastSpatial
        }
    }

    Behavior on atY {
        enabled: frame.settled && (!frame.direct || frame.sliding) && (!frame.held || WidgetStore.grid)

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

                x: frame.bleed + (frame.spanW > 0 ? Math.round(frame.padX) : frame.pad)
                y: frame.bleed + (frame.spanH > 0 ? Math.round(frame.padY) : frame.pad)
                // One that is off costs nothing once it has gone.
                active: !frame.switchedOff || frame.presence > 0
                sourceComponent: frame.componentFor(frame.entry.type)
            }

            // The room its parts have, where a side handle has set it.
            Binding {
                target: content.item
                when: content.item !== null
                property: "roomW"
                value: frame.spanW > 0 ? Math.max(1, frame.spanW - 2 * frame.pad) : 0
            }

            Binding {
                target: content.item
                when: content.item !== null
                property: "roomH"
                value: frame.spanH > 0 ? Math.max(1, frame.spanH - 2 * frame.pad) : 0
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
