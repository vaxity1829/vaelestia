pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.components.controls
import qs.services
import qs.modules.widgets

// Every widget there is, each with its own switch, and one for the lot.
StyledRect {
    id: root

    // How tall it could be; less if it has less to show.
    property real room: 500
    readonly property bool allLocked: WidgetStore.ids.length > 0 && WidgetStore.ids.every(uid => WidgetStore.entries[uid]?.locked)
    readonly property bool allTicked: WidgetStore.ids.length > 0 && WidgetStore.ids.every(uid => WidgetStore.chosen.includes(uid))

    width: 360
    height: Math.min(room, all.implicitHeight + Tokens.padding.large * 2)
    radius: Tokens.rounding.large
    color: Colours.palette.m3surfaceContainer

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: event => event.accepted = true
    }

    Flickable {
        id: scroll

        anchors.fill: parent
        anchors.margins: Tokens.padding.large
        contentWidth: width
        contentHeight: all.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: all

            width: scroll.width
            spacing: Tokens.spacing.small

            Item {
                width: parent.width
                height: 34

                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Show widgets"
                    font: Tokens.font.title.medium
                }

                StyledSwitch {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    checked: !WidgetStore.allOff
                    onToggled: WidgetStore.allOff = !checked
                }
            }

            StyledText {
                visible: WidgetStore.ids.length === 0
                text: "No widgets yet: Add widget puts one on the desktop."
                width: parent.width
                wrapMode: Text.Wrap
                color: Colours.palette.m3onSurfaceVariant
            }

            Repeater {
                model: WidgetStore.ids

                StyledRect {
                    id: line

                    required property string modelData
                    required property int index
                    readonly property var entry: WidgetStore.entries[modelData] ?? null
                    readonly property bool on: !(entry?.off ?? true)
                    property real pop: 0

                    width: all.width
                    height: 46
                    radius: Tokens.rounding.medium
                    color: WidgetStore.selected === modelData ? Colours.palette.m3secondaryContainer : Colours.palette.m3surfaceContainerHighest
                    opacity: Math.min(1, pop)
                    transform: Translate {
                        x: (1 - line.pop) * -24
                    }

                    SequentialAnimation {
                        running: true

                        PauseAnimation {
                            duration: line.index * 30
                        }

                        Anim {
                            target: line
                            property: "pop"
                            to: 1
                            type: Anim.DefaultSpatial
                        }
                    }

                    // A click on the line picks the widget, turning it on first.
                    StateLayer {
                        color: Colours.palette.m3onSurface
                        onClicked: {
                            if (!line.entry)
                                return;
                            WidgetStore.allOff = false;
                            line.entry.off = false;
                            WidgetStore.selected = line.modelData;
                        }
                    }

                    // Ticked, it is one of those the buttons below act on.
                    MaterialIcon {
                        id: tick

                        readonly property bool ticked: WidgetStore.chosen.includes(line.modelData)

                        x: Tokens.padding.medium
                        anchors.verticalCenter: parent.verticalCenter
                        text: ticked ? "check_circle" : "radio_button_unchecked"
                        color: ticked ? Colours.palette.m3primary : Colours.palette.m3outline
                        fill: ticked ? 1 : 0

                        MouseArea {
                            anchors.fill: parent
                            anchors.margins: -10
                            cursorShape: Qt.PointingHandCursor
                            onClicked: WidgetStore.pick(line.modelData)
                        }
                    }

                    MaterialIcon {
                        id: symbol

                        anchors.left: tick.right
                        anchors.leftMargin: Tokens.spacing.medium
                        anchors.verticalCenter: parent.verticalCenter
                        text: line.entry ? WidgetCatalog.types[line.entry.type].icon : ""
                        color: line.on ? Colours.palette.m3primary : Colours.palette.m3outline
                    }

                    StyledText {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: symbol.right
                        anchors.leftMargin: Tokens.spacing.medium
                        text: WidgetStore.title(line.modelData)
                        color: line.on ? Colours.palette.m3onSurface : Colours.palette.m3outline
                    }

                    MaterialIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.right: toggle.left
                        anchors.rightMargin: Tokens.spacing.medium
                        visible: line.entry?.locked ?? false
                        text: "lock"
                        color: Colours.palette.m3outline
                    }

                    StyledSwitch {
                        id: toggle

                        anchors.right: parent.right
                        anchors.rightMargin: Tokens.padding.medium
                        anchors.verticalCenter: parent.verticalCenter
                        checked: line.on
                        onToggled: WidgetStore.setOff(line.modelData, !checked)
                    }
                }
            }

            Flow {
                width: parent.width
                visible: WidgetStore.ids.length > 0
                topPadding: Tokens.padding.small
                spacing: 6

                Chip {
                    icon: root.allTicked ? "deselect" : "select_all"
                    label: root.allTicked ? "Pick none" : "Pick all"
                    onClicked: WidgetStore.group(root.allTicked ? [] : WidgetStore.ids.slice())
                }

                Chip {
                    visible: WidgetStore.chosen.length > 0
                    icon: "delete"
                    label: `Remove ${WidgetStore.chosen.length}`
                    danger: true
                    onClicked: WidgetStore.removeMany(WidgetStore.chosen)
                }

                Chip {
                    visible: WidgetStore.chosen.length > 0
                    icon: "visibility_off"
                    label: `Turn off ${WidgetStore.chosen.length}`
                    onClicked: WidgetStore.setOffMany(WidgetStore.chosen, true)
                }

                Chip {
                    icon: root.allLocked ? "lock_open" : "lock"
                    label: root.allLocked ? "Unlock all" : "Lock all"
                    onClicked: WidgetStore.lockAll(!root.allLocked)
                }
            }
        }
    }
}
