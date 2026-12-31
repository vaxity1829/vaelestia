pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Services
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

    Connections {
        function onBeat(): void {
            root.values = Audio.cava.values;
        }

        target: WidgetStore
        enabled: root.live
    }

    Loader {
        id: listening

        active: root.live

        sourceComponent: Item {
            ServiceRef {
                service: Audio.cava
            }
        }
    }

    Repeater {
        model: root.count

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
