// Windows stand-in for upstream modules/windowinfo, which needs Hyprland window
// capture and dispatchers: a preview of the window, and what can be done to it.
import QtQuick
import QtQuick.Layouts
import Quickshell
import Quickshell.Wayland
import Quickshell.Widgets
import Caelestia.Config
import Caelestia.I18n
import qs.components
import qs.components.controls
import qs.services

Item {
    id: root

    required property ShellScreen screen
    required property var client

    readonly property string address: client?.lastIpcObject.address ?? ""

    implicitWidth: layout.implicitWidth + Tokens.padding.large * 2
    implicitHeight: layout.implicitHeight + Tokens.padding.large * 2

    ColumnLayout {
        id: layout

        anchors.centerIn: parent
        spacing: Tokens.spacing.medium

        ClippingWrapperRectangle {
            Layout.alignment: Qt.AlignHCenter
            color: "transparent"
            radius: Tokens.rounding.medium

            ScreencopyView {
                captureSource: root.client?.wayland ?? null
                live: visible
                constraintSize.width: root.screen.width * 0.4
                constraintSize.height: root.screen.height * 0.4
            }
        }

        StyledText {
            Layout.maximumWidth: root.screen.width * 0.4
            Layout.alignment: Qt.AlignHCenter
            text: root.client?.title ?? Tr.tr("No window is focused")
            font: Tokens.font.body.medium
            elide: Text.ElideRight
        }

        StyledText {
            Layout.alignment: Qt.AlignHCenter
            text: root.client?.lastIpcObject.class ?? ""
            color: Colours.palette.m3onSurfaceVariant
        }

        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: Tokens.spacing.medium
            visible: root.address !== ""

            TextButton {
                text: Tr.tr("Switch to window")
                onClicked: Hypr.dispatch(`focuswindow address:${root.address}`)
            }

            TextButton {
                text: Tr.tr("Close window")
                onClicked: Hypr.dispatch(`closewindow address:${root.address}`)
            }
        }
    }
}