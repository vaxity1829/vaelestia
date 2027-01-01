pragma Singleton
pragma ComponentBehavior: Bound

// The desktop's widgets: what there is, where, how each is set up, and keeping
// all of it in widgets.json beside the shell's other settings.
import QtQuick
import Quickshell
import Quickshell.Io
import qs.services
import qs.utils

Singleton {
    id: root

    // Edit mode, the widget being edited, and whether its corners move freely.
    property bool editing
    property string selected
    // Several picked at once, to be moved, put away or removed together.
    property var picked: []
    // What is picked, one or several.
    readonly property var chosen: picked.length ? picked : selected ? [selected] : []
    property bool freeTransform
    // Asked for with nothing picked: the next widget picked gets it.
    property bool freeArmed
    // Where the settings panel and the bar were put, and the panel's size:
    // null for their usual places.
    property var panelPlace: null
    property var barPlace: null
    // Something is being dragged over the screen: the panels get out of its way.
    property bool busy

    // Perspective grids, for laying widgets onto what the wallpaper shows.
    property var guides: ({})
    property int guideRevision
    readonly property ListModel guideModel: ListModel {}
    property string guide // the one being set up
    // As fractions of the screen, clockwise from the top left.
    readonly property var guideShapes: [
        {
            key: "flat",
            name: "Flat",
            cols: 8,
            rows: 6,
            corners: [[0.3, 0.28], [0.7, 0.28], [0.7, 0.72], [0.3, 0.72]]
        },
        {
            key: "floor",
            name: "Floor",
            cols: 10,
            rows: 6,
            corners: [[0.34, 0.6], [0.66, 0.6], [0.94, 0.95], [0.06, 0.95]]
        },
        {
            key: "ceiling",
            name: "Ceiling",
            cols: 10,
            rows: 6,
            corners: [[0.06, 0.05], [0.94, 0.05], [0.66, 0.4], [0.34, 0.4]]
        },
        {
            key: "left",
            name: "Left wall",
            cols: 6,
            rows: 8,
            corners: [[0.05, 0.1], [0.38, 0.27], [0.38, 0.73], [0.05, 0.9]]
        },
        {
            key: "right",
            name: "Right wall",
            cols: 6,
            rows: 8,
            corners: [[0.62, 0.27], [0.95, 0.1], [0.95, 0.9], [0.62, 0.73]]
        }
    ]
    // The open desktop menu: { screen, x, y, uid }, or null.
    property var menu: null
    // A file is being chosen: the editor gets out of the dialog's way.
    property bool choosing

    // Dragged widgets lock to a grid, this many pixels apart.
    property bool grid: true
    property int gridSize: 40
    // Smart guides: widgets catch on each other's sides, gaps and sizes.
    property bool smart: true
    readonly property var gridSizes: [20, 40, 80]
    // Every widget put away at once, without losing any.
    property bool allOff
    // Undo: what there was before each step, the oldest first; and what was
    // undone, the next to come back last.
    readonly property int historyLimit: 50
    property var past: []
    property var future: []
    property var present: null // { key, state }
    property bool restoring
    readonly property bool canUndo: past.length > 0
    readonly property bool canRedo: future.length > 0

    // A change to a grid under way, { uid, from }: what was on it goes along.
    property var gripped: null
    signal gridGripped(guideUid: string, from: var)
    signal gridMoved(guideUid: string, from: var, to: var)
    // Those widgets of a screen are to have a perspective grid put round them.
    signal framing(screen: string, uids: var)

    property bool loaded
    property int revision // goes up when widgets come, go or change screen
    property var entries: ({})
    readonly property ListModel model: ListModel {}

    // Whatever keeps moving on the desktop moves on this one beat, thirty times
    // a second. A window is drawn whole when anything in it changes, and at the
    // screen's rate while something animates: with animations and timers of
    // their own the widgets had the whole screen redrawn 135 times a second.
    signal beat

    Timer {
        interval: 33
        repeat: true
        running: root.model.count > 0
        onTriggered: root.beat()
    }

    // In the order they were made, which raising and lowering leaves alone.
    readonly property var ids: {
        revision;
        return Object.keys(entries).filter(uid => !entries[uid].leaving).sort();
    }

    onGridChanged: save()
    onGridSizeChanged: save()
    onSmartChanged: save()
    onAllOffChanged: save()
    onPanelPlaceChanged: save()
    onBarPlaceChanged: save()

    // A widget that was reshaped comes back in Free Transform; a flat one does
    // not, unless it was asked for first. One lying on a grid is slid and sized
    // along it instead.
    onSelectedChanged: {
        const e = entry(selected);
        if (!e) {
            freeTransform = freeArmed;
            return;
        }
        picked = [];
        guide = "";
        freeTransform = (isShaped(e.corners) && !e.stick) || freeArmed;
        freeArmed = false;
    }

    // Where a dragged corner catches, in the screen's pixels: a point or line
    // of a perspective grid, or a crossing of the flat one. null when none.
    function catchPoint(screen: string, x: real, y: real, w: real, h: real): var {
        for (const g of guidesOn(screen)) {
            if (!g.shown || !g.snap)
                continue;
            const hit = Quad.caught(g.corners.map(p => [p[0] * w, p[1] * h]), g.cols, g.rows, x, y, 14, 8);
            if (hit)
                return hit;
        }
        if (grid) {
            const gx = w / 2 + Math.round((x - w / 2) / gridSize) * gridSize;
            const gy = h / 2 + Math.round((y - h / 2) / gridSize) * gridSize;
            if (Math.hypot(gx - x, gy - y) < 8)
                return [gx, gy];
        }
        return null;
    }

    // How a perspective grid being moved catches: points are the ones moving,
    // on a screen w by h. { dx, dy } to move them by, and the guides to draw.
    function catchGrid(guideUid: string, screen: string, points: var, w: real, h: real): var {
        const corners = smart ? guidesOn(screen).filter(g => g.uid !== guideUid && g.shown).reduce((all, g) => all.concat(g.corners.map(c => [c[0] * w, c[1] * h])), []) : [];
        const by = Snap.pinned(points, corners, grid ? gridSize : 0, w, h, smart ? 10 : 0);
        const guides = [];
        if (by.x !== null)
            guides.push({
                kind: by.x === w / 2 ? "centre" : "line",
                x1: by.x,
                y1: 0,
                x2: by.x,
                y2: h,
                label: ""
            });
        if (by.y !== null)
            guides.push({
                kind: by.y === h / 2 ? "centre" : "line",
                x1: 0,
                y1: by.y,
                x2: w,
                y2: by.y,
                label: ""
            });
        return {
            dx: by.dx,
            dy: by.dy,
            guides
        };
    }

    onGuideChanged: {
        if (guide) {
            selected = "";
            picked = [];
            freeTransform = false;
        }
    }

    function isShaped(corners: var): bool {
        return !!corners && corners.some(c => Math.abs(c[0]) > 0.0005 || Math.abs(c[1]) > 0.0005);
    }

    function toggleFree(): void {
        freeTransform = !freeTransform;
        freeArmed = freeTransform && !selected;
    }

    function entry(uid: string): var {
        return entries[uid] ?? null;
    }

    // "Clock", or "Clock 2" where there is more than one.
    function title(uid: string): string {
        const e = entry(uid);
        if (!e)
            return "";
        const name = WidgetCatalog.types[e.type].name;
        const same = ids.filter(id => entries[id].type === e.type);
        return same.length > 1 ? `${name} ${same.indexOf(uid) + 1}` : name;
    }

    // The screen a widget is drawn on: its own, or the first if that is gone.
    function screenOf(e: var): string {
        return Screens.screens.some(s => s.name === e.screen) ? e.screen : Screens.screens[0]?.name ?? "";
    }

    function countOn(screen: string): int {
        revision; // recount on change
        let n = 0;
        for (let i = 0; i < model.count; ++i)
            if (screenOf(entries[model.get(i).uid]) === screen)
                ++n;
        return n;
    }

    function insert(data: var): var {
        const e = entryComponent.createObject(root, data);
        entries[e.uid] = e;
        model.append({
            uid: e.uid
        });
        revision++;
        return e;
    }

    function newUid(): string {
        return "w" + Date.now().toString(36) + Math.floor(Math.random() * 1e6).toString(36);
    }

    // x and y are where its middle goes, as fractions of the screen.
    function add(type: string, screen: string, x: real, y: real): string {
        if (!WidgetCatalog.types[type])
            return "";
        allOff = false;
        const e = insert({
            uid: newUid(),
            type,
            screen,
            cx: Math.max(0, Math.min(1, x)),
            cy: Math.max(0, Math.min(1, y))
        });
        save();
        return e.uid;
    }

    function indexOf(uid: string): int {
        for (let i = 0; i < model.count; ++i)
            if (model.get(i).uid === uid)
                return i;
        return -1;
    }

    // As widgets.json has it.
    function record(e: var): var {
        return JSON.parse(JSON.stringify({
            uid: e.uid,
            type: e.type,
            screen: e.screen,
            x: e.cx,
            y: e.cy,
            size: e.size,
            span: e.span,
            corners: e.corners,
            stick: e.stick,
            locked: e.locked,
            off: e.off,
            settings: e.settings
        }));
    }

    function restoreRecord(w: var): var {
        return insert({
            uid: w.uid,
            type: w.type,
            screen: w.screen ?? "",
            cx: w.x ?? 0.5,
            cy: w.y ?? 0.5,
            size: w.size ?? 1,
            span: w.span ?? null,
            corners: w.corners ?? null,
            stick: w.stick ?? null,
            locked: w.locked ?? false,
            off: w.off ?? false,
            settings: w.settings ?? {}
        });
    }

    function remove(uid: string): void {
        const e = entry(uid);
        if (!e || e.leaving)
            return;
        if (selected === uid)
            selected = "";
        if (picked.includes(uid))
            group(picked.filter(id => id !== uid));
        e.leaving = true; // it shrinks away first
        revision++;
        save();
        sweeper.restart();
    }

    // Drops those that have finished leaving.
    function sweep(): void {
        for (let i = guideModel.count - 1; i >= 0; --i) {
            const uid = guideModel.get(i).uid;
            const g = guides[uid];
            if (!g.leaving)
                continue;
            guideModel.remove(i);
            delete guides[uid];
            g.destroy(1000);
        }
        guideRevision++;
        for (let i = model.count - 1; i >= 0; --i) {
            const uid = model.get(i).uid;
            const e = entries[uid];
            if (!e.leaving)
                continue;
            model.remove(i);
            delete entries[uid];
            e.destroy(1000); // once what drew it has gone
        }
        revision++;
    }

    function removeMany(uids: var): void {
        const all = uids.slice();
        picked = [];
        selected = "";
        for (const uid of all)
            remove(uid);
    }

    function setOffMany(uids: var, off: bool): void {
        const all = uids.slice();
        if (off) {
            picked = [];
            selected = "";
        }
        for (const uid of all)
            setOff(uid, off);
    }

    function lockMany(uids: var, locked: bool): void {
        for (const uid of uids)
            if (entries[uid])
                entries[uid].locked = locked;
    }

    // Line the picked up, or space them evenly (see Snap.arranged). The layer
    // of each screen does it: it has the widgets as they stand.
    signal arranging(how: string)

    // These and no others: one is selected, more are a group.
    function group(uids: var): void {
        guide = "";
        if (uids.length < 2) {
            picked = [];
            selected = uids[0] ?? "";
            return;
        }
        selected = "";
        picked = uids.slice();
    }

    // Ctrl+click: into the group, or out of it.
    function pick(uid: string): void {
        group(chosen.includes(uid) ? chosen.filter(id => id !== uid) : chosen.concat([uid]));
    }

    // ── Undo ─────────────────────────────────────────────────────────────────

    // What a step is made of. Where the panels are is not.
    function state(): var {
        const widgets = [];
        for (let i = 0; i < model.count; ++i) {
            const e = entries[model.get(i).uid];
            if (!e.leaving)
                widgets.push(record(e));
        }
        return {
            widgets,
            guides: guidesKept(),
            allOff
        };
    }

    // Where a widget on a grid is follows from the grid and its own size, so a
    // change to only that (a longer song title) is not a step.
    function keyOf(s: var): string {
        return JSON.stringify([s.widgets.map(w => w.stick ? Object.assign({}, w, {
                    x: 0,
                    y: 0,
                    corners: null
                }) : w), s.guides, s.allOff]);
    }

    function commit(): void {
        historyTimer.stop();
        const now = state();
        const key = keyOf(now);
        if (present && key !== present.key) {
            past = past.slice(Math.max(0, past.length - historyLimit + 1)).concat([present]);
            future = [];
        }
        present = {
            key,
            state: now
        };
    }

    function undo(): void {
        if (!loaded || busy)
            return;
        if (historyTimer.running)
            commit();
        if (!past.length)
            return;
        const to = past[past.length - 1];
        past = past.slice(0, -1);
        future = future.concat([present]);
        step(to);
    }

    function redo(): void {
        if (!loaded || busy)
            return;
        if (historyTimer.running)
            commit();
        if (!future.length)
            return;
        const to = future[future.length - 1];
        future = future.slice(0, -1);
        past = past.concat([present]);
        step(to);
    }

    function equal(a: var, b: var): bool {
        return JSON.stringify(a) === JSON.stringify(b);
    }

    // Changes what there is into what there was, in place, so that it glides.
    function step(to: var): void {
        const s = JSON.parse(JSON.stringify(to.state));
        restoring = true;
        gripped = null;
        for (const data of s.guides) {
            const g = guides[data.uid];
            if (!g) {
                insertGuide(data);
                continue;
            }
            g.leaving = false;
            for (const key in data)
                if (key !== "uid" && !equal(g[key], data[key]))
                    g[key] = data[key];
        }
        for (const uid in guides)
            if (!s.guides.some(g => g.uid === uid))
                guides[uid].leaving = true;
        for (const w of s.widgets) {
            const e = entries[w.uid];
            if (!e) {
                restoreRecord(w);
                continue;
            }
            e.leaving = false;
            const values = {
                screen: w.screen,
                size: w.size,
                span: w.span ?? null,
                stick: w.stick,
                corners: w.corners,
                cx: w.x,
                cy: w.y,
                locked: w.locked,
                off: w.off,
                settings: w.settings
            };
            for (const key in values)
                if (!equal(e[key], values[key]))
                    e[key] = values[key];
        }
        for (const uid in entries)
            if (!s.widgets.some(w => w.uid === uid))
                entries[uid].leaving = true;
        // Which is in front of which.
        s.widgets.forEach((w, i) => {
            const at = indexOf(w.uid);
            if (at !== i)
                model.move(at, i, 1);
        });
        allOff = s.allOff;

        const here = uid => entries[uid] !== undefined && !entries[uid].leaving;
        if (selected && !here(selected))
            selected = "";
        picked = picked.filter(here);
        if (guide && (!guides[guide] || guides[guide].leaving))
            guide = "";
        revision++;
        guideRevision++;
        present = {
            key: keyOf(state()),
            state: to.state
        };
        restoring = false;
        sweeper.restart();
        save();
    }

    // ── Going with a grid ────────────────────────────────────────────────────

    // A grid's corners have changed. Which widgets are on it is settled when a
    // change begins, so that one dragged across others does not gather them up.
    function follow(g: var, was: var): void {
        if (!loaded || restoring || !was || !g.carry)
            return;
        if (gripped?.uid !== g.uid) {
            gripped = {
                uid: g.uid,
                from: was
            };
            gridGripped(g.uid, was);
        }
        letting.restart();
        gridMoved(g.uid, gripped.from, g.corners);
    }

    // Shaped by hand and on no grid: those a grid can be put round.
    function loose(screen: string): var {
        return ids.filter(uid => {
            const e = entries[uid];
            return e && !e.off && !e.stick && !e.locked && isShaped(e.corners) && screenOf(e) === screen;
        });
    }

    // Back to plain upright rectangles, off any grid.
    function flattenMany(uids: var): void {
        for (const uid of uids) {
            const e = entries[uid];
            if (e && !e.locked) {
                e.stick = null;
                e.corners = null;
            }
        }
        save();
    }

    function setOff(uid: string, off: bool): void {
        const e = entry(uid);
        if (!e)
            return;
        if (off && selected === uid)
            selected = "";
        e.off = off;
    }

    function lockAll(locked: bool): void {
        for (const uid of ids)
            entries[uid].locked = locked;
    }

    function duplicate(uid: string): string {
        const e = entry(uid);
        if (!e)
            return "";
        const w = record(e);
        w.uid = newUid();
        w.x = Math.min(1, w.x + 0.03);
        w.y = Math.min(1, w.y + 0.03);
        w.locked = false;
        w.off = false;
        w.stick = null; // or it would land on the one it came from
        allOff = false;
        const copy = restoreRecord(w);
        save();
        return copy.uid;
    }

    // In front of the other widgets.
    function raise(uid: string): void {
        const i = indexOf(uid);
        if (i < 0 || i === model.count - 1)
            return;
        model.move(i, model.count - 1, 1);
        save();
    }

    function lower(uid: string): void {
        const i = indexOf(uid);
        if (i <= 0)
            return;
        model.move(i, 0, 1);
        save();
    }

    function set(uid: string, key: string, value: var): void {
        const e = entry(uid);
        if (!e)
            return;
        const next = Object.assign({}, e.settings);
        next[key] = value;
        e.settings = next;
    }

    function resetSettings(uid: string): void {
        const e = entry(uid);
        if (!e)
            return;
        e.settings = {};
        e.size = 1;
        e.span = null;
        e.stick = null;
        e.corners = null;
    }

    // ── Perspective grids ────────────────────────────────────────────────────

    function guideEntry(uid: string): var {
        return guides[uid] ?? null;
    }

    // The grids of a screen, in the order they were made.
    function guidesOn(screen: string): var {
        guideRevision;
        const out = [];
        for (let i = 0; i < guideModel.count; ++i) {
            const g = guides[guideModel.get(i).uid];
            if (g && !g.leaving && screenOf(g) === screen)
                out.push(g);
        }
        return out;
    }

    function guideTitle(uid: string): string {
        guideRevision;
        const g = guideEntry(uid);
        if (!g)
            return "";
        const same = Object.values(guides).filter(o => !o.leaving && o.name === g.name).map(o => o.uid).sort();
        return same.length > 1 ? `${g.name} ${same.indexOf(uid) + 1}` : g.name;
    }

    function insertGuide(data: var): var {
        const g = guideComponent.createObject(root, data);
        guides[g.uid] = g;
        guideModel.append({
            uid: g.uid
        });
        guideRevision++;
        return g;
    }

    // key is one of guideShapes; corners replaces its shape where given.
    function addGuide(key: string, screen: string, corners: var): string {
        const shape = guideShapes.find(s => s.key === key) ?? guideShapes[0];
        const g = insertGuide({
            uid: "g" + newUid(),
            screen,
            name: corners ? "Grid" : shape.name,
            corners: JSON.parse(JSON.stringify(corners ?? shape.corners)),
            cols: corners ? 6 : shape.cols,
            rows: corners ? 6 : shape.rows
        });
        save();
        return g.uid;
    }

    function guideRecord(g: var): var {
        return JSON.parse(JSON.stringify({
            uid: g.uid,
            screen: g.screen,
            name: g.name,
            corners: g.corners,
            cols: g.cols,
            rows: g.rows,
            style: g.style,
            colour: g.colour,
            strength: g.strength,
            line: g.line,
            extend: g.extend,
            snap: g.snap,
            lay: g.lay,
            shown: g.shown,
            keep: g.keep,
            locked: g.locked,
            carry: g.carry
        }));
    }

    function duplicateGuide(uid: string): string {
        const g = guideEntry(uid);
        if (!g)
            return "";
        const data = guideRecord(g);
        data.uid = "g" + newUid();
        data.locked = false;
        data.corners = data.corners.map(p => [p[0] + 0.03, p[1] + 0.03]);
        const copy = insertGuide(data);
        save();
        return copy.uid;
    }

    function removeGuide(uid: string): void {
        const g = guideEntry(uid);
        if (!g || g.leaving)
            return;
        if (guide === uid)
            guide = "";
        // What lay on it keeps its shape.
        for (const id of ids)
            if (entries[id].stick?.guide === uid)
                entries[id].stick = null;
        g.leaving = true; // it folds away first
        guideRevision++;
        save();
        sweeper.restart();
    }

    // At a point of a screen; uid is the widget clicked, if one was.
    function openMenu(screen: string, x: real, y: real, uid: string): void {
        menu = {
            screen,
            x,
            y,
            uid
        };
    }

    function edit(uid: string): void {
        menu = null;
        editing = true;
        if (uid)
            selected = uid;
    }

    function select(uid: string): void {
        selected = uid;
        if (!uid)
            guide = "";
    }

    function done(): void {
        editing = false;
        freeTransform = false;
        choosing = false;
        freeArmed = false;
        busy = false;
        selected = "";
        picked = [];
        guide = "";
    }

    function save(): void {
        if (!loaded)
            return;
        saveTimer.restart();
        if (!restoring)
            historyTimer.restart();
    }

    function serialise(): string {
        const s = state();
        return JSON.stringify({
            version: 1,
            grid: {
                on: grid,
                size: gridSize
            },
            smart,
            allOff,
            panel: panelPlace,
            toolbar: barPlace,
            widgets: s.widgets,
            guides: s.guides
        }, null, 2);
    }

    function guidesKept(): var {
        const out = [];
        for (let i = 0; i < guideModel.count; ++i) {
            const g = guides[guideModel.get(i).uid];
            if (!g.leaving)
                out.push(guideRecord(g));
        }
        return out;
    }

    function read(text: string): void {
        if (loaded)
            return;
        try {
            const data = JSON.parse(text);
            grid = data.grid?.on ?? true;
            gridSize = gridSizes.includes(data.grid?.size) ? data.grid.size : 40;
            smart = data.smart ?? true;
            allOff = data.allOff ?? false;
            panelPlace = data.panel ?? null;
            barPlace = data.toolbar ?? null;
            for (const g of data.guides ?? [])
                if (g.uid && g.corners?.length === 4 && !guides[g.uid])
                    insertGuide(g);
            for (const w of data.widgets ?? [])
                if (WidgetCatalog.types[w.type] && w.uid && !entries[w.uid])
                    restoreRecord(w);
        } catch (error) {
            // Kept aside, not written over.
            console.warn("Widgets: widgets.json cannot be read:", error);
            spoiled.setText(text);
        }
        loaded = true;
        commit(); // where undoing ends
    }

    // No widgets.json: nothing has ever been set up here, so it starts with a
    // few. One that is there is left as it is, with widgets in it or with none.
    function welcome(): void {
        read(defaults.layout);
        save();
    }

    WidgetDefaults {
        id: defaults
    }

    FileView {
        id: storage

        path: `${Paths.config}/widgets.json`
        onLoaded: root.read(text())
        onLoadFailed: error => {
            if (error === FileViewError.FileNotFound) {
                root.welcome();
            } else {
                root.loaded = true;
                root.commit();
            }
        }
    }

    FileView {
        id: spoiled

        path: `${Paths.config}/widgets.json.bad`
        printErrors: false
    }

    Timer {
        id: saveTimer

        interval: 400
        onTriggered: storage.setText(root.serialise())
    }

    // Changes close together are one step, and so is a drag, however long.
    Timer {
        id: historyTimer

        interval: 400
        onTriggered: {
            if (root.busy)
                restart();
            else
                root.commit();
        }
    }

    // Some way after the last change, a grid lets go of what went with it.
    Timer {
        id: letting

        interval: 500
        onTriggered: {
            if (root.busy)
                restart();
            else
                root.gripped = null;
        }
    }

    Timer {
        id: sweeper

        interval: 350
        onTriggered: root.sweep()
    }

    Component.onDestruction: {
        if (saveTimer.running)
            storage.setText(serialise());
    }

    Component {
        id: entryComponent

        QtObject {
            required property string uid
            required property string type
            property string screen
            property real cx: 0.5
            property real cy: 0.5
            property real size: 1
            // Made wider or taller than it comes by a side handle: { w, h } of
            // the whole of it at size 1, 0 where it is its own.
            property var span: null
            property var corners: null
            // Lying on a perspective grid: { guide, u, v, before }, or null.
            property var stick: null
            property bool locked
            property bool off // kept, but not shown
            property bool leaving // removed, on its way out
            property var settings: ({})

            onScreenChanged: {
                root.revision++;
                root.save();
            }
            onCxChanged: root.save()
            onCyChanged: root.save()
            onSizeChanged: root.save()
            onSpanChanged: root.save()
            onCornersChanged: root.save()
            onStickChanged: root.save()
            onLockedChanged: root.save()
            onOffChanged: root.save()
            onSettingsChanged: root.save()
        }
    }

    Component {
        id: guideComponent

        QtObject {
            required property string uid
            property string screen
            property string name: "Grid"
            property var corners: null
            property int cols: 8
            property int rows: 6
            property string style: "lines" // or "dots", "outline"
            property string colour: "primary"
            property real strength: 0.7
            property real line: 1.5
            property bool extend // its lines run on past it
            property bool snap: true // corners catch on its lines
            property bool lay: true // widgets dragged over it lie flat on it
            property bool shown: true
            property bool keep // drawn outside edit mode too
            property bool locked
            property bool carry: true // what is on it goes where it goes
            property bool leaving
            property var was: null // its corners before the last change

            Component.onCompleted: was = corners
            onScreenChanged: root.save()
            onNameChanged: root.save()
            onCornersChanged: {
                root.follow(this, was);
                was = corners;
                root.save();
            }
            onCarryChanged: root.save()
            onColsChanged: root.save()
            onRowsChanged: root.save()
            onStyleChanged: root.save()
            onColourChanged: root.save()
            onStrengthChanged: root.save()
            onLineChanged: root.save()
            onExtendChanged: root.save()
            onSnapChanged: root.save()
            onLayChanged: root.save()
            onShownChanged: {
                root.guideRevision++;
                root.save();
            }
            onKeepChanged: {
                root.guideRevision++;
                root.save();
            }
            onLockedChanged: root.save()
        }
    }
}
