pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import Caelestia.Services
import Vaelestia
import qs.services
import qs.modules.widgets

// Bars moving with what is playing.
WidgetBase {
    id: root

    readonly property color accent: WidgetStyle.colour(cfg.accentColour)
    readonly property int count: cfg.bars
    // Squeezed, the gaps give way before the bars do.
    readonly property real gap: Math.min(cfg.gap * s, implicitWidth / count / 2)
    readonly property real barWidth: Math.max(1, (implicitWidth - gap * (count - 1)) / count)

    leastW: 80 * s
    leastH: 30 * s
    implicitWidth: roomW > 0 ? Math.max(leastW, roomW) : cfg.width * s
    implicitHeight: roomH > 0 ? Math.max(leastH, roomH) : cfg.height * s

    // The sound as it was on the last beat, not at every change: the bars fall
    // smoothly already, and an animation each would draw at the screen's rate.
    property var values: []

    // Rust Edition draws the bars instead (Settings > Experiments), except while
    // editing, where they are dragged about and drawn here.
    readonly property bool rust: RustEdition.visualiser && !editing

    // Tells it where the bars go and how they look.
    function tell(): void {
        const at = Desktop.onScreen(root);
        if (!at.length) {
            RustEdition.remove(uid);
            return;
        }
        const corners = at.slice(2).map(v => v.toFixed(1)).join(" ");
        const shadow = cfg.shadow && cfg.background !== "card";
        RustEdition.put(uid, "w", [at[0], corners, width, height, count, gap, barWidth, 4 * s, +cfg.mirror, String(accent), +shadow, at[1].toFixed(3), +live, GlobalConfig.services.visualiserBars].join(" "));
    }

    onRustChanged: rust ? tell() : RustEdition.remove(uid)
    Component.onDestruction: {
        if (rust)
            RustEdition.remove(uid);
    }

    Connections {
        function onBeat(): void {
            if (root.rust)
                root.tell();
            else
                root.values = Audio.cava.values;
        }

        target: WidgetStore
        enabled: root.live || root.rust
    }

    onLiveChanged: {
        if (rust)
            tell();
    }

    Loader {
        id: listening

        active: root.live && !root.rust

        sourceComponent: Item {
            ServiceRef {
                service: Audio.cava
            }
        }
    }

    Repeater {
        model: root.rust ? 0 : root.count

        Rectangle {
            id: bar

            required property int index
            readonly property real level: {
                const values = root.values;
                if (!values?.length)
                    return 0;
                const at = Math.floor(index * values.length / root.count);
                return Math.max(0, Math.min(1, values[at] ?? 0));
            }
            // In edit mode a resting shape shows where the bars are.
            readonly property real shown: root.editing ? Math.max(level, 0.18 + 0.14 * Math.sin(index * 0.6)) : level

            x: index * (root.barWidth + root.gap)
            y: root.cfg.mirror ? (root.height - height) / 2 : root.height - height
            width: root.barWidth
            height: Math.max(Math.min(width, 4 * root.s), root.height * shown)
            radius: width / 2
            color: root.accent
        }
    }
}
