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
    readonly property real barWidth: Math.max(1, (implicitWidth - cfg.gap * s * (count - 1)) / count)

    implicitWidth: cfg.width * s
    implicitHeight: cfg.height * s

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
                const values = Audio.cava.values;
                if (!values?.length)
                    return 0;
                const at = Math.floor(index * values.length / root.count);
                return Math.max(0, Math.min(1, values[at] ?? 0));
            }
            // In edit mode a resting shape shows where the bars are.
            readonly property real shown: root.editing ? Math.max(level, 0.18 + 0.14 * Math.sin(index * 0.6)) : level

            x: index * (root.barWidth + root.cfg.gap * root.s)
            y: root.cfg.mirror ? (root.height - height) / 2 : root.height - height
            width: root.barWidth
            height: Math.max(Math.min(width, 4 * root.s), root.height * shown)
            radius: width / 2
            color: root.accent

            Behavior on height {
                NumberAnimation {
                    duration: 70
                }
            }
        }
    }
}
