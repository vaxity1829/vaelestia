pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Hyprland
import Quickshell.Widgets
import Caelestia.Config
import qs.components
import qs.components.effects
import qs.services

// What a right click on one of the mini taskbar's icons offers. It keeps what it
// last showed while it fades away.
Elevation {
    id: root

    property bool shown
    property var target // the window's HyprlandToplevel
    property var info: ({})

    readonly property string address: target?.lastIpcObject.address ?? ""
    readonly property bool minimized: target?.lastIpcObject.hidden ?? false
    readonly property int workspace: target?.lastIpcObject.workspace?.id ?? 0

    signal done

    function open(toplevel: var): void {
        target = toplevel;
        info = Hyprland.describeWindow(toplevel.lastIpcObject.address);
        shown = true;
    }

    // Each closes the menu before it acts: what acts may take the window away.
    function run(action: string, argument: int): void {
        const at = address;
        done();
        Hyprland.windowAction(at, action, argument);
    }

    function dispatch(action: string): void {
        const at = address;
        done();
        Hypr.dispatch(`${action} address:${at}`);
    }

    visible: opacity > 0
    enabled: shown
    opacity: shown ? 1 : 0
    scale: shown ? 1 : 0.85
    transformOrigin: Item.Bottom
    radius: Tokens.rounding.large
    level: 3

    implicitWidth: Math.max(220, column.implicitWidth + Tokens.padding.extraSmall * 2)
    implicitHeight: column.implicitHeight + Tokens.padding.extraSmall * 2
    width: implicitWidth
    height: implicitHeight

    Behavior on opacity {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Behavior on scale {
        Anim {
            type: Anim.FastSpatial
        }
    }

    StyledRect {
        anchors.fill: parent
        radius: root.radius
        color: Colours.palette.m3surfaceContainer
    }

    // A click between the items stays in the menu.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
    }

    ColumnLayout {
        id: column

        anchors.fill: parent
        anchors.margins: Tokens.padding.extraSmall
        spacing: 0

        // Which app and which of its windows.
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: Tokens.padding.small
            spacing: Tokens.spacing.small

            IconImage {
                implicitSize: 28
                source: root.target ? `image://icon/${root.target.lastIpcObject.exe ?? ""}` : ""
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                StyledText {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 240
                    text: root.info.appName ?? ""
                    elide: Text.ElideRight
                    color: Colours.palette.m3onSurface
                    font: Tokens.font.body.builders.medium.weight(Font.DemiBold).build()
                }

                StyledText {
                    Layout.fillWidth: true
                    Layout.maximumWidth: 240
                    visible: text !== "" && text !== (root.info.appName ?? "")
                    text: root.target?.lastIpcObject.title ?? ""
                    elide: Text.ElideRight
                    color: Colours.palette.m3onSurfaceVariant
                    font: Tokens.font.body.small
                }
            }
        }

        Separator {}

        Entry {
            visible: root.info.canLaunch ?? false
            icon: "add"
            text: qsTr("New window")
            onPicked: root.run("new", 0)
        }

        Entry {
            icon: root.minimized ? "open_in_full" : "remove"
            text: root.minimized ? qsTr("Restore") : qsTr("Minimise")
            onPicked: root.dispatch(root.minimized ? "focuswindow" : "minimizewindow")
        }

        Entry {
            visible: (root.info.canMaximize ?? false) && !root.minimized
            icon: root.info.maximized ? "close_fullscreen" : "fullscreen"
            text: root.info.maximized ? qsTr("Restore size") : qsTr("Maximise")
            onPicked: root.run("maximize", 0)
        }

        Entry {
            visible: (root.info.tiled ?? false) || (root.info.floating ?? false)
            icon: root.info.floating ? "grid_view" : "picture_in_picture"
            text: root.info.floating ? qsTr("Tile") : qsTr("Float")
            onPicked: root.run("float", 0)
        }

        // The workspaces, the window's own filled in.
        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: Tokens.padding.medium
            Layout.rightMargin: Tokens.padding.small
            Layout.topMargin: Tokens.padding.extraSmall
            Layout.bottomMargin: Tokens.padding.extraSmall
            spacing: Tokens.spacing.extraSmall

            MaterialIcon {
                text: "move_item"
                color: Colours.palette.m3onSurfaceVariant
            }

            StyledText {
                Layout.fillWidth: true
                Layout.leftMargin: Tokens.spacing.extraSmall
                Layout.rightMargin: Tokens.spacing.small
                text: qsTr("Move to")
                color: Colours.palette.m3onSurface
            }

            Repeater {
                model: Config.bar.workspaces.shown

                StyledRect {
                    id: chip

                    required property int index
                    readonly property bool here: index + 1 === root.workspace

                    implicitWidth: 26
                    implicitHeight: 26
                    radius: Tokens.rounding.full
                    color: here ? Colours.palette.m3primary : Colours.palette.m3surfaceContainerHighest

                    StyledText {
                        anchors.centerIn: parent
                        text: chip.index + 1
                        color: chip.here ? Colours.palette.m3onPrimary : Colours.palette.m3onSurface
                        font: Tokens.font.body.small
                    }

                    StateLayer {
                        radius: parent.radius
                        color: chip.here ? Colours.palette.m3onPrimary : Colours.palette.m3onSurface
                        disabled: !root.shown || chip.here
                        onClicked: root.run("workspace", chip.index + 1)
                    }
                }
            }
        }

        Entry {
            visible: root.info.canReveal ?? false
            icon: "folder_open"
            text: qsTr("Open file location")
            onPicked: root.run("reveal", 0)
        }

        Separator {}

        Entry {
            icon: "close"
            text: qsTr("Close window")
            colour: Colours.palette.m3error
            onPicked: root.dispatch("closewindow")
        }

        Entry {
            visible: (root.info.count ?? 0) > 1
            icon: "cancel_presentation"
            text: qsTr("Close all %1 windows").arg(root.info.count ?? 0)
            colour: Colours.palette.m3error
            onPicked: root.run("closeall", 0)
        }
    }

    component Separator: StyledRect {
        Layout.fillWidth: true
        Layout.leftMargin: Tokens.padding.small
        Layout.rightMargin: Tokens.padding.small
        Layout.topMargin: Tokens.padding.extraSmall
        Layout.bottomMargin: Tokens.padding.extraSmall
        implicitHeight: 1
        color: Colours.palette.m3outlineVariant
    }

    component Entry: StyledRect {
        id: entry

        required property string icon
        required property string text
        property color colour: Colours.palette.m3onSurface

        signal picked

        Layout.fillWidth: true
        implicitWidth: line.implicitWidth + Tokens.padding.medium * 2
        implicitHeight: line.implicitHeight + Tokens.padding.small * 2
        radius: Tokens.rounding.medium

        StateLayer {
            radius: parent.radius
            color: entry.colour
            disabled: !root.shown
            onClicked: entry.picked()
        }

        RowLayout {
            id: line

            anchors.fill: parent
            anchors.leftMargin: Tokens.padding.medium
            anchors.rightMargin: Tokens.padding.medium
            spacing: Tokens.spacing.small

            MaterialIcon {
                text: entry.icon
                color: entry.colour === Colours.palette.m3onSurface ? Colours.palette.m3onSurfaceVariant : entry.colour
            }

            StyledText {
                Layout.fillWidth: true
                text: entry.text
                color: entry.colour
            }
        }
    }
}
