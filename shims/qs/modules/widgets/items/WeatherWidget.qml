pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.I18n
import qs.services
import qs.modules.widgets

// Now, and the days to come.
WidgetBase {
    id: root

    readonly property color accent: WidgetStyle.colour(cfg.accentColour)
    readonly property var days: (Weather.forecast ?? []).slice(0, cfg.days)

    // Taller or shorter, the space between its parts takes it up.
    readonly property var parts: [head, cfg.details ? feels : null, cfg.days > 0 && days.length > 0 ? ahead : null].filter(p => p)
    readonly property real ownHeight: parts.reduce((sum, p) => sum + p.implicitHeight, 0) + 12 * s * (parts.length - 1)
    readonly property real extra: roomH > 0 ? roomH - ownHeight : 0

    leastW: Math.max(150, 44 * days.length) * s
    leastH: ownHeight - 10 * s * (parts.length - 1)
    implicitWidth: roomW > 0 ? Math.max(leastW, roomW) : cfg.width * s
    implicitHeight: roomH > 0 ? Math.max(leastH, roomH) : ownHeight

    Component.onCompleted: Weather.reload()

    Timer {
        running: root.live
        interval: 900000
        repeat: true
        onTriggered: Weather.reload()
    }

    Column {
        id: all

        width: parent.width
        y: root.parts.length > 1 ? 0 : Math.max(0, root.extra / 2)
        spacing: Math.max(2 * root.s, 12 * root.s + root.extra / Math.max(1, root.parts.length - 1))

        Row {
            id: head

            width: parent.width
            spacing: 14 * root.s

            WidgetIcon {
                id: sky

                anchors.verticalCenter: parent.verticalCenter
                text: Weather.icon
                color: root.accent
                size: 44 * root.s
            }

            Column {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - sky.width - head.spacing

                WidgetText {
                    cfg: root.cfg
                    size: 36 * root.s
                    text: Weather.temp
                }

                WidgetText {
                    width: parent.width
                    cfg: root.cfg
                    size: 14 * root.s
                    weight: 500
                    elide: Text.ElideRight
                    text: Weather.description
                }

                WidgetText {
                    width: parent.width
                    visible: root.cfg.city && text !== ""
                    cfg: root.cfg
                    size: 12 * root.s
                    weight: 500
                    opacity: 0.65
                    elide: Text.ElideRight
                    text: Weather.city
                }
            }
        }

        WidgetText {
            id: feels

            width: parent.width
            visible: root.cfg.details
            cfg: root.cfg
            size: 12 * root.s
            weight: 500
            opacity: 0.75
            elide: Text.ElideRight
            text: `Feels like ${Weather.feelsLike} · Humidity ${Weather.humidity}%`
        }

        Row {
            id: ahead

            width: parent.width
            visible: root.cfg.days > 0 && root.days.length > 0

            Repeater {
                model: root.days

                Column {
                    id: day

                    required property var modelData
                    required property int index

                    width: parent.width / Math.max(1, root.days.length)
                    spacing: 3 * root.s

                    WidgetText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        cfg: root.cfg
                        size: 12 * root.s
                        weight: 600
                        text: day.index === 0 ? "Today" : Tr.formatDateTime(new Date(day.modelData.date), "ddd")
                    }

                    WidgetIcon {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: day.modelData.icon
                        color: root.accent
                        size: 18 * root.s
                    }

                    WidgetText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        cfg: root.cfg
                        size: 11 * root.s
                        weight: 500
                        opacity: 0.75
                        text: `${Weather.formatTemp(day.modelData.maxTempC, true)} ${Weather.formatTemp(day.modelData.minTempC, true)}`
                    }
                }
            }
        }
    }
}
