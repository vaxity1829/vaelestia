pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Services
import Vaelestia
import qs.components
import qs.components.controls
import qs.services
import qs.modules.widgets

// How busy the computer is: rings, or bars with the figures.
WidgetBase {
    id: root

    readonly property color accent: WidgetStyle.colour(cfg.accentColour)
    readonly property color ink: WidgetStyle.colour(cfg.textColour)
    readonly property bool rings: cfg.style !== "bars"
    readonly property var shown: ["cpu", "memory", "gpu", "disk"].filter(k => cfg[k] && (k !== "gpu" || Gpu.type !== GpuType.None))

    function reading(key: string): real {
        const v = key === "cpu" ? Cpu.percentage : key === "memory" ? Memory.percentage : key === "gpu" ? Gpu.percentage : Storage.percentage;
        return v >= 0 ? Math.min(1, v) : 0;
    }

    // What is drawn: eased towards the readings on the widgets' beat. They
    // change every second, and springs would redraw the screen for most of it.
    property var drawn: ({})

    function value(key: string): real {
        return drawn[key] ?? 0;
    }

    Connections {
        function onBeat(): void {
            const next = {};
            let moved = false;
            for (const key of root.shown) {
                const from = root.value(key);
                const to = root.reading(key);
                next[key] = Math.abs(to - from) < 0.005 ? to : from + (to - from) * 0.3;
                moved = moved || next[key] !== from;
            }
            if (moved)
                root.drawn = next;
            if (root.rust)
                root.tell();
        }

        target: WidgetStore
        enabled: root.live || root.rust
    }

    // ── Rust Edition (Settings > Experiments) ────────────────────────────────
    // The gauges and figures that move are drawn by the other program, where
    // the ones here would have been, which stand still and unseen.
    readonly property bool rust: RustEdition.system && !editing
    // Pictures of the figures met so far, and what they were made for.
    property var figures: ({})
    property string madeFor

    onRustChanged: rust ? tell() : drop()
    Component.onDestruction: RustEdition.remove(uid)

    function drop(): void {
        figures = {};
        RustEdition.remove(uid);
    }

    // The picture of a figure, its top left where `x` and `y` put it; `lean` 0
    // has x at its left, 0.5 at its middle, 1 at its right.
    function figure(value: real, x: real, y: real, lean: real, scale: real): var {
        const text = `${Math.round(value * 100)}%`;
        let made = figures[text];
        if (!made || !RustEdition.holds(uid, text)) {
            const drawn = Desktop.textRows(text, pen.font, 0, Text.AlignLeft, scale, true);
            const row = drawn.rows[0];
            RustEdition.hold(uid, text, row.data);
            made = figures[text] = {
                width: drawn.width,
                x: row.x,
                y: row.y,
                w: row.w,
                h: row.h
            };
        }
        return RustEdition.picture(text, x - made.width * lean + made.x, y + made.y, made.w, made.h, ink, []);
    }

    function tell(): void {
        const at = RustEdition.place(root);
        if (!at) {
            drop();
            return;
        }
        const font = pen.font;
        const stamp = [font.family, font.pixelSize, font.weight, font.italic, at.scale].join("/");
        if (stamp !== madeFor) {
            RustEdition.forget(uid);
            figures = {};
            madeFor = stamp;
        }
        const shapes = [];
        const track = Qt.alpha(ink, 0.16);
        const gauges = rings ? circles : meters;
        for (let i = 0; i < gauges.count; ++i) {
            const item = gauges.itemAt(i);
            if (!item)
                continue;
            const v = value(item.modelData);
            if (rings) {
                // As CircularProgress draws it: what is left of the track, what
                // is done, and a dot where the track ends.
                const size = ringFit.size, stroke = size * 6 / 62, radius = (size - stroke) / 2;
                const centre = item.gauge.mapToItem(root, size / 2, size / 2);
                const done = Math.max(1 / 360, Math.min(1, v));
                const gap = (Tokens.spacing.small + stroke) / (radius || 1) * 180 / Math.PI;
                const left = Math.max(1 / 360, 360 * (1 - done) - 2 * gap);
                const part = Math.min(1, left);
                const end = (270 - gap) * Math.PI / 180;
                const dot = part * Math.min(4, stroke);
                shapes.push(RustEdition.arc(centre.x, centre.y, radius, part * stroke, -90 + 360 * done + gap, left, Qt.alpha(ink, track.a * part)));
                shapes.push(RustEdition.arc(centre.x, centre.y, radius, stroke, -90, 360 * done, accent));
                shapes.push(RustEdition.box(centre.x + radius * Math.cos(end) - dot / 2, centre.y + radius * Math.sin(end) - dot / 2, dot, dot, dot / 2, Qt.alpha(accent, part)));
                const label = item.figure.mapToItem(root, item.figure.width / 2, 0);
                shapes.push(figure(v, label.x, label.y, 0.5, at.scale));
            } else {
                const bar = item.track.mapToItem(root, 0, 0);
                const height = item.track.height;
                shapes.push(RustEdition.box(bar.x, bar.y, Math.max(height, item.track.width * v), height, height / 2, accent));
                const label = item.figure.mapToItem(root, item.figure.width, 0);
                shapes.push(figure(v, label.x, label.y, 1, at.scale));
            }
        }
        RustEdition.scene(uid, at, cfg.shadow && cfg.background !== "card", live, shapes);
    }

    WidgetText {
        id: pen

        visible: false
        cfg: root.cfg
        size: (root.rings ? 12 : 13) * root.s
    }

    function icon(key: string): string {
        return ({
                cpu: "memory",
                memory: "memory_alt",
                gpu: "developer_board",
                disk: "hard_disk"
            })[key];
    }

    function label(key: string): string {
        return ({
                cpu: "CPU",
                memory: "Memory",
                gpu: "GPU",
                disk: "Disks"
            })[key];
    }

    // Dragged by a side, the rings and meters take the room: rings spread out,
    // shrink, or stack up where that lets them be bigger; bars lengthen,
    // thicken and spread.
    readonly property int count: Math.max(1, shown.length)
    readonly property real netH: cfg.network ? small.implicitHeight + 12 * s : 0
    readonly property real ringLabel: small.implicitHeight + 4 * s
    readonly property real ownRings: count * 62 * s + (count - 1) * 14 * s
    readonly property var ringFit: {
        const gap = 14 * s;
        const clamp = (d, most) => Math.max(28 * s, Math.min(most, d));
        const W = roomW > 0 ? roomW : ownRings;
        if (roomH <= 0)
            return {
                cols: count,
                size: clamp((W - (count - 1) * gap) / count, 62 * s)
            };
        let best = null;
        for (let cols = count; cols >= 1; --cols) {
            const rows = Math.ceil(count / cols);
            const d = Math.min((W - (cols - 1) * gap) / cols, (roomH - netH - (rows - 1) * gap) / rows - ringLabel);
            if (!best || d > best.size + 1)
                best = {
                    cols,
                    size: d
                };
        }
        return {
            cols: best.cols,
            size: clamp(best.size, 150 * s)
        };
    }
    readonly property int ringRows: Math.ceil(count / ringFit.cols)
    readonly property real ownBars: count * (large.implicitHeight + 10 * s) + (count - 1) * 10 * s + netH
    readonly property real extra: roomH > 0 ? roomH - ownBars : 0
    readonly property real thick: 6 * s + Math.min(8 * s, Math.max(0, extra * 0.3 / count))

    // The spaces between rings and between meters, and how big all of it comes
    // out: worked out, not read from the layouts, which run a frame late while
    // a side drag asks at once.
    readonly property real ringSpace: Math.max(14 * s, ((roomW > 0 ? roomW : ownRings) - ringFit.cols * ringFit.size) / ringFit.cols)
    readonly property real ringDrop: ringRows > 1 ? Math.max(14 * s, (roomH - netH - ringRows * (ringFit.size + ringLabel)) / ringRows) : 0
    readonly property real barSpace: Math.max(2 * s, 10 * s + (extra - count * (thick - 6 * s)) / Math.max(1, count - 1))
    readonly property real ringsWide: ringFit.cols * ringFit.size + (ringFit.cols - 1) * ringSpace
    readonly property real tall: rings ? ringRows * (ringFit.size + ringLabel) + (ringRows - 1) * ringDrop + netH : count * (large.implicitHeight + 4 * s + thick) + (count - 1) * barSpace + netH

    leastW: !rings ? 120 * s : roomH > 0 ? 28 * s : count * 28 * s + (count - 1) * 14 * s
    leastH: rings ? 28 * s + ringLabel + netH : ownBars - (count - 1) * 8 * s
    implicitWidth: !rings ? roomW > 0 ? Math.max(leastW, roomW) : 240 * s : Math.max(ringsWide, roomW > 0 ? Math.max(leastW, roomW) : Math.max(ownRings, cfg.network ? net.implicitWidth : 0))
    implicitHeight: roomH > 0 ? Math.max(leastH, roomH, tall) : tall

    // Heights of the two sizes of text, to lay the room out by.
    WidgetText {
        id: small

        visible: false
        cfg: root.cfg
        size: 12 * root.s
        text: "0%"
    }

    WidgetText {
        id: large

        visible: false
        cfg: root.cfg
        size: 13 * root.s
        text: "0%"
    }

    Loader {
        active: root.live && root.cfg.cpu

        sourceComponent: Item {
            ServiceRef {
                service: Cpu
            }
        }
    }

    Loader {
        active: root.live && root.cfg.memory

        sourceComponent: Item {
            ServiceRef {
                service: Memory
            }
        }
    }

    Loader {
        active: root.live && root.cfg.gpu

        sourceComponent: Item {
            ServiceRef {
                service: Gpu
            }
        }
    }

    Loader {
        active: root.live && root.cfg.disk

        sourceComponent: Item {
            ServiceRef {
                service: Storage
            }
        }
    }

    Loader {
        active: root.live && root.cfg.network

        sourceComponent: Item {
            ServiceRef {
                service: NetworkUsage
            }
        }
    }

    Column {
        id: all

        y: Math.max(0, (root.height - implicitHeight) / 2)
        width: root.width
        spacing: 12 * root.s

        Grid {
            visible: root.rings
            anchors.horizontalCenter: parent.horizontalCenter
            columns: root.ringFit.cols
            columnSpacing: root.ringSpace
            rowSpacing: root.ringDrop

            Repeater {
                id: circles

                model: root.rings ? root.shown : []

                Column {
                    id: ring

                    required property string modelData
                    property alias gauge: progress
                    property alias figure: percent

                    width: root.ringFit.size
                    spacing: 4 * root.s

                    CircularProgress {
                        id: progress

                        anchors.horizontalCenter: parent.horizontalCenter
                        implicitSize: root.ringFit.size
                        strokeWidth: root.ringFit.size * 6 / 62
                        value: root.rust ? 0 : root.value(ring.modelData)

                        fgColour: root.rust ? "transparent" : root.accent
                        bgColour: root.rust ? "transparent" : Qt.alpha(root.ink, 0.16)

                        WidgetIcon {
                            anchors.centerIn: parent
                            text: root.icon(ring.modelData)
                            color: root.accent
                            size: root.ringFit.size * 18 / 62
                        }
                    }

                    WidgetText {
                        id: percent

                        anchors.horizontalCenter: parent.horizontalCenter
                        cfg: root.cfg
                        size: 12 * root.s
                        opacity: root.rust ? 0 : 1
                        text: root.rust ? "100%" : `${Math.round(root.value(ring.modelData) * 100)}%`
                    }
                }
            }
        }

        Column {
            visible: !root.rings
            spacing: root.barSpace

            Repeater {
                id: meters

                model: root.rings ? [] : root.shown

                Column {
                    id: meter

                    required property string modelData
                    property alias track: groove
                    property alias figure: share

                    width: root.roomW > 0 ? root.width : 240 * root.s
                    spacing: 4 * root.s

                    Item {
                        width: parent.width
                        height: name.implicitHeight

                        WidgetText {
                            id: name

                            cfg: root.cfg
                            size: 13 * root.s
                            text: root.label(meter.modelData)
                        }

                        WidgetText {
                            id: share

                            anchors.right: parent.right
                            cfg: root.cfg
                            size: 13 * root.s
                            opacity: root.rust ? 0 : 1
                            text: root.rust ? "100%" : `${Math.round(root.value(meter.modelData) * 100)}%`
                        }
                    }

                    Rectangle {
                        id: groove

                        width: parent.width
                        height: root.thick
                        radius: height / 2
                        color: Qt.alpha(root.ink, 0.16)

                        Rectangle {
                            visible: !root.rust
                            width: root.rust ? 0 : Math.max(parent.height, parent.width * root.value(meter.modelData))
                            height: parent.height
                            radius: height / 2
                            color: root.accent
                        }
                    }
                }
            }
        }

        Row {
            id: net

            visible: root.cfg.network
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 14 * root.s

            WidgetText {
                cfg: root.cfg
                size: 12 * root.s
                weight: 500
                text: `↓ ${Units.formatBytes(NetworkUsage.downloadSpeed ?? 0, true)}`
            }

            WidgetText {
                cfg: root.cfg
                size: 12 * root.s
                weight: 500
                text: `↑ ${Units.formatBytes(NetworkUsage.uploadSpeed ?? 0, true)}`
            }
        }
    }
}
