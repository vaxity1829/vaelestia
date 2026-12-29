// Windows copy of qml/modules/background/Visualiser.qml with its own bars:
// restyled, and much cheaper to draw.
pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Quickshell
import Caelestia.Config
import Caelestia.Services
import qs.components
import qs.services

Item {
    id: root

    required property ShellScreen screen
    required property Item wallpaper

    readonly property bool shouldBeActive: Config.background.visualiser.enabled && (!Config.background.visualiser.autoHide || (Hypr.monitorFor(screen)?.activeWorkspace?.toplevels?.values.every(t => t.lastIpcObject?.floating) ?? true))
    property real offset: shouldBeActive ? 0 : screen.height * 0.2

    opacity: shouldBeActive ? 1 : 0

    Loader {
        asynchronous: true
        anchors.fill: parent
        active: root.opacity > 0 && Config.background.visualiser.blur

        sourceComponent: MultiEffect {
            source: root.wallpaper
            maskSource: wrapper
            maskEnabled: true
            blurEnabled: true
            blur: 1
            blurMax: 32
            autoPaddingEnabled: false
        }
    }

    Item {
        id: wrapper

        anchors.fill: parent
        layer.enabled: true

        Loader {
            asynchronous: true
            anchors.fill: parent
            anchors.topMargin: root.offset
            anchors.bottomMargin: -root.offset

            active: root.opacity > 0

            sourceComponent: Item {
                ServiceRef {
                    service: Audio.cava
                }

                Item {
                    id: bars

                    // Read once per frame, not once per bar.
                    readonly property var levels: Audio.cava.values
                    readonly property int count: GlobalConfig.services.visualiserBars
                    readonly property real slot: width / (count * 2)
                    readonly property real barWidth: Math.max(1, slot - Tokens.spacing.extraSmall * Config.background.visualiser.spacing)

                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: parent.height * 0.34
                    anchors.margins: Config.border.thickness
                    anchors.leftMargin: (ShellState.componentsFor(root.screen)?.bar?.exclusiveZone ?? 0) + Tokens.spacing.small * Config.background.visualiser.spacing

                    Gradient {
                        id: barGradient

                        GradientStop {
                            position: 0
                            color: Qt.alpha(Colours.palette.m3primary, 0.8)
                        }
                        GradientStop {
                            position: 1
                            color: Qt.alpha(Colours.palette.m3inversePrimary, 0.45)
                        }
                    }

                    // One run across the width, lows on the left and highs on
                    // the right, with a bar between each pair of measurements.
                    Repeater {
                        model: bars.count * 2

                        Rectangle {
                            required property int index
                            readonly property real place: index * (bars.count - 1) / (bars.count * 2 - 1)
                            readonly property real level: {
                                const low = Math.floor(place);
                                const from = bars.levels[low] ?? 0;
                                return from + ((bars.levels[low + 1] ?? from) - from) * (place - low);
                            }

                            x: index * bars.slot + (bars.slot - width) / 2
                            y: bars.height - height
                            width: bars.barWidth
                            height: Math.min(1, level) * bars.height
                            visible: height >= 1
                            topLeftRadius: width / 2
                            topRightRadius: width / 2
                            gradient: barGradient
                        }
                    }

                    Behavior on anchors.leftMargin {
                        Anim {}
                    }
                }
            }
        }
    }
    Behavior on offset {
        Anim {}
    }

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }
}
