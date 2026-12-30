pragma ComponentBehavior: Bound

import QtQuick
import qs.services
import qs.modules.widgets

// This month, today ringed.
WidgetBase {
    id: root

    readonly property color accent: WidgetStyle.colour(cfg.accentColour)
    readonly property real ownCell: cfg.cell * s
    // Dragged wider or taller by a side, the days take the room; the figures
    // go by the shorter way.
    readonly property int weeks: cells.length / 7
    readonly property real above: cfg.heading ? heading.implicitHeight + 4 * s : 0
    readonly property real cellW: roomW > 0 ? Math.max(20 * s, roomW / 7) : ownCell
    readonly property real cellH: roomH > 0 ? Math.max(20 * s, (roomH - above - 4 * s) / (weeks + 0.7)) : ownCell
    readonly property real cell: Math.min(cellW, cellH)
    // Only as often as the day changes.
    readonly property string day: Time.format("yyyy-MM-dd")
    readonly property date today: {
        const [y, m, d] = day.split("-").map(Number);
        return new Date(y, m - 1, d);
    }
    readonly property int first: cfg.monday ? 1 : 0
    readonly property var cells: {
        const year = today.getFullYear();
        const month = today.getMonth();
        const lead = (new Date(year, month, 1).getDay() - first + 7) % 7;
        const count = new Date(year, month + 1, 0).getDate();
        return Array.from({
            length: Math.ceil((lead + count) / 7) * 7
        }, (_, i) => new Date(year, month, i - lead + 1));
    }

    leastW: Math.max(140 * s, cfg.heading ? heading.implicitWidth : 0)
    leastH: above + 4 * s + (weeks + 0.7) * 20 * s
    // Worked out, not read from the column: that lays itself out a frame late,
    // and a side drag asks at once how long it came out.
    implicitWidth: cellW * 7
    implicitHeight: above + 4 * s + (weeks + 0.7) * cellH

    Column {
        id: all

        spacing: 4 * root.s

        WidgetText {
            id: heading

            visible: root.cfg.heading
            leftPadding: 6 * root.s
            bottomPadding: 4 * root.s
            cfg: root.cfg
            size: 18 * root.s
            color: root.accent
            text: Qt.locale().toString(root.today, "MMMM yyyy")
        }

        Row {
            Repeater {
                model: 7

                Item {
                    id: name

                    required property int index

                    width: root.cellW
                    height: root.cellH * 0.7

                    WidgetText {
                        anchors.centerIn: parent
                        cfg: root.cfg
                        size: root.cell * 0.3
                        opacity: 0.6
                        text: Qt.locale().dayName((name.index + root.first) % 7, Locale.ShortFormat).slice(0, 2)
                    }
                }
            }
        }

        Grid {
            columns: 7

            Repeater {
                model: root.cells

                Item {
                    id: date

                    required property var modelData
                    readonly property bool now: modelData.getTime() === root.today.getTime()
                    readonly property bool here: modelData.getMonth() === root.today.getMonth()

                    width: root.cellW
                    height: root.cellH

                    Rectangle {
                        anchors.centerIn: parent
                        visible: date.now
                        width: root.cell * 0.86
                        height: width
                        radius: width / 2
                        color: root.accent
                    }

                    WidgetText {
                        anchors.centerIn: parent
                        cfg: root.cfg
                        size: root.cell * 0.36
                        color: date.now ? Colours.palette.m3surface : WidgetStyle.colour(root.cfg.textColour)
                        opacity: date.here ? 1 : 0.3
                        text: date.modelData.getDate()
                    }
                }
            }
        }
    }
}
