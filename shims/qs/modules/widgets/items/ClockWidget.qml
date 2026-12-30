pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.services
import qs.modules.widgets

WidgetBase {
    id: root

    readonly property bool twelve: cfg.hours === "12" || (cfg.hours === "system" && Units.twelveHourClock)
    readonly property string hour: String(twelve ? (Time.hours % 12 || 12) : Time.hours).padStart(2, "0")
    readonly property string minute: String(Time.minutes).padStart(2, "0")
    readonly property string second: String(Time.seconds).padStart(2, "0")
    readonly property string suffix: twelve ? (Time.hours < 12 ? "AM" : "PM") : ""
    readonly property string date: Time.format(cfg.dateFormat === "custom" ? cfg.customFormat || "dddd, d MMMM" : cfg.dateFormat)
    readonly property string face: WidgetStyle.family(cfg.font, WidgetStyle.clockFace)
    readonly property int across: cfg.align === "left" ? Text.AlignLeft : cfg.align === "right" ? Text.AlignRight : Text.AlignHCenter

    implicitWidth: loader.item?.implicitWidth ?? 0
    implicitHeight: loader.item?.implicitHeight ?? 0

    Loader {
        id: loader

        sourceComponent: root.cfg.style === "inline" ? inLine : root.cfg.style === "column" ? column : stacked
    }

    component Figure: WidgetText {
        id: figure

        // Springs up into place when what it says changes.
        property bool rolls
        property bool seen

        cfg: root.cfg
        face: root.face
        transform: Translate {
            id: roll
        }

        Component.onCompleted: seen = true
        onTextChanged: {
            if (rolls && seen)
                change.restart();
        }

        ParallelAnimation {
            id: change

            Anim {
                target: roll
                property: "y"
                from: figure.height * 0.22
                to: 0
                type: Anim.DefaultSpatial
            }

            Anim {
                target: figure
                property: "opacity"
                from: 0
                to: 1
                type: Anim.SlowEffects
            }
        }
    }

    // Hours over minutes, the date under them.
    Component {
        id: stacked

        Item {
            implicitWidth: Math.max(hours.implicitWidth, minutes.implicitWidth, seconds.visible ? seconds.implicitWidth : 0, day.visible ? day.implicitWidth : 0)
            implicitHeight: digits.implicitHeight

            Column {
                id: digits

                width: parent.implicitWidth
                spacing: -30 * root.s

                Figure {
                    id: hours

                    width: parent.width
                    horizontalAlignment: root.across
                    rolls: true
                    text: root.hour
                    size: 104 * root.s
                    color: WidgetStyle.colour(root.cfg.hourColour)
                }

                Figure {
                    id: minutes

                    width: parent.width
                    horizontalAlignment: root.across
                    rolls: true
                    text: root.minute
                    size: 104 * root.s
                }

                Figure {
                    id: seconds

                    width: parent.width
                    horizontalAlignment: root.across
                    visible: root.cfg.seconds
                    topPadding: 24 * root.s
                    text: root.second
                    size: 40 * root.s
                    color: WidgetStyle.colour(root.cfg.hourColour)
                }

                Figure {
                    id: day

                    width: parent.width
                    horizontalAlignment: root.across
                    visible: root.cfg.date || root.suffix
                    topPadding: (seconds.visible ? 26 : 34) * root.s
                    text: [root.suffix, root.cfg.date ? root.date : ""].filter(t => t).join(" · ")
                    size: 18 * root.s
                    weight: Math.min(600, root.cfg.weight)
                    color: WidgetStyle.colour(root.cfg.dateColour)
                }
            }
        }
    }

    Component {
        id: inLine

        Item {
            implicitWidth: Math.max(line.implicitWidth, day.visible ? day.implicitWidth : 0)
            implicitHeight: all.implicitHeight

            Column {
                id: all

                width: parent.implicitWidth
                spacing: -6 * root.s

                Row {
                    id: line

                    x: root.cfg.align === "left" ? 0 : root.cfg.align === "right" ? parent.width - width : (parent.width - width) / 2

                    Figure {
                        id: h

                        rolls: true
                        text: root.hour
                        size: 84 * root.s
                        color: WidgetStyle.colour(root.cfg.hourColour)
                    }

                    Figure {
                        text: ":"
                        size: 84 * root.s
                        color: WidgetStyle.colour(root.cfg.dateColour)
                    }

                    Figure {
                        rolls: true
                        text: root.minute
                        size: 84 * root.s
                    }

                    Figure {
                        anchors.baseline: h.baseline
                        visible: root.cfg.seconds
                        leftPadding: 6 * root.s
                        text: root.second
                        size: 34 * root.s
                        color: WidgetStyle.colour(root.cfg.dateColour)
                    }

                    Figure {
                        anchors.baseline: h.baseline
                        visible: root.suffix !== ""
                        leftPadding: 8 * root.s
                        text: root.suffix
                        size: 24 * root.s
                        color: WidgetStyle.colour(root.cfg.dateColour)
                    }
                }

                Figure {
                    id: day

                    width: parent.width
                    horizontalAlignment: root.across
                    visible: root.cfg.date
                    text: root.date
                    size: 20 * root.s
                    weight: Math.min(600, root.cfg.weight)
                    color: WidgetStyle.colour(root.cfg.dateColour)
                }
            }
        }
    }

    // As the shell's own desktop clock sets it out.
    Component {
        id: column

        Row {
            spacing: 18 * root.s

            Row {
                anchors.verticalCenter: parent.verticalCenter

                Figure {
                    id: h

                    rolls: true
                    text: root.hour
                    size: 76 * root.s
                    color: WidgetStyle.colour(root.cfg.hourColour)
                }

                Figure {
                    text: ":"
                    size: 76 * root.s
                    color: WidgetStyle.colour(root.cfg.dateColour)
                }

                Figure {
                    rolls: true
                    text: root.minute
                    size: 76 * root.s
                }

                Figure {
                    anchors.baseline: h.baseline
                    visible: root.cfg.seconds || root.suffix !== ""
                    leftPadding: 8 * root.s
                    text: [root.cfg.seconds ? root.second : "", root.suffix].filter(t => t).join(" ")
                    size: 22 * root.s
                    color: WidgetStyle.colour(root.cfg.dateColour)
                }
            }

            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: 4 * root.s
                height: side.implicitHeight * 0.85
                radius: width / 2
                color: WidgetStyle.colour(root.cfg.hourColour)
                opacity: 0.8
            }

            Column {
                id: side

                anchors.verticalCenter: parent.verticalCenter

                Figure {
                    text: Time.format("MMMM").toUpperCase()
                    size: 17 * root.s
                    font.letterSpacing: 4 * root.s
                    color: WidgetStyle.colour(root.cfg.dateColour)
                }

                Figure {
                    text: Time.format("dd")
                    size: 34 * root.s
                    color: WidgetStyle.colour(root.cfg.hourColour)
                }

                Figure {
                    text: Time.format("dddd")
                    size: 17 * root.s
                    weight: 500
                    color: WidgetStyle.colour(root.cfg.dateColour)
                }
            }
        }
    }
}
