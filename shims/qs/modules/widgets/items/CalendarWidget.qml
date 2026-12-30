pragma ComponentBehavior: Bound

import QtQuick
import qs.services
import qs.modules.widgets

// This month, today ringed.
WidgetBase {
    id: root

    readonly property color accent: WidgetStyle.colour(cfg.accentColour)
    readonly property real cell: cfg.cell * s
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

    implicitWidth: cell * 7
    implicitHeight: all.implicitHeight

    Column {
        id: all

        spacing: 4 * root.s

        WidgetText {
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

                    width: root.cell
                    height: root.cell * 0.7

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

                    width: root.cell
                    height: root.cell

                    Rectangle {
                        anchors.centerIn: parent
                        visible: date.now
                        width: parent.width * 0.86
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
