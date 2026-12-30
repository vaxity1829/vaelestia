pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import Caelestia.I18n
import Caelestia.Services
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

    function value(key: string): real {
        const v = key === "cpu" ? Cpu.percentage : key === "memory" ? Memory.percentage : key === "gpu" ? Gpu.percentage : Storage.percentage;
        return v >= 0 ? Math.min(1, v) : 0;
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

    implicitWidth: rings ? Math.max(all.implicitWidth, cfg.network ? net.implicitWidth : 0) : 240 * s
    implicitHeight: all.implicitHeight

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

        spacing: 12 * root.s

        Row {
            visible: root.rings
            spacing: 14 * root.s

            Repeater {
                model: root.rings ? root.shown : []

                Column {
                    id: ring

                    required property string modelData

                    spacing: 4 * root.s

                    CircularProgress {
                        anchors.horizontalCenter: parent.horizontalCenter
                        implicitSize: 62 * root.s
                        strokeWidth: 6 * root.s
                        value: root.value(ring.modelData)

                        Behavior on value {
                            Anim {
                                type: Anim.DefaultSpatial
                            }
                        }

                        fgColour: root.accent
                        bgColour: Qt.alpha(root.ink, 0.16)

                        WidgetIcon {
                            anchors.centerIn: parent
                            text: root.icon(ring.modelData)
                            color: root.accent
                            size: 18 * root.s
                        }
                    }

                    WidgetText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        cfg: root.cfg
                        size: 12 * root.s
                        text: `${Math.round(root.value(ring.modelData) * 100)}%`
                    }
                }
            }
        }

        Column {
            visible: !root.rings
            spacing: 10 * root.s

            Repeater {
                model: root.rings ? [] : root.shown

                Column {
                    id: meter

                    required property string modelData

                    width: 240 * root.s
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
                            anchors.right: parent.right
                            cfg: root.cfg
                            size: 13 * root.s
                            text: `${Math.round(root.value(meter.modelData) * 100)}%`
                        }
                    }

                    Rectangle {
                        width: parent.width
                        height: 6 * root.s
                        radius: height / 2
                        color: Qt.alpha(root.ink, 0.16)

                        Rectangle {
                            width: Math.max(parent.height, parent.width * root.value(meter.modelData))
                            height: parent.height
                            radius: height / 2
                            color: root.accent

                            Behavior on width {
                                Anim {
                                    type: Anim.DefaultSpatial
                                }
                            }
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
