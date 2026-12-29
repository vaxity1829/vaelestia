import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components

// A line with a switch; anywhere on it will flip it. It does not change
// itself: whoever holds the choice answers toggled().
Item {
    id: root

    required property var theme
    property string icon
    property string title
    property string detail
    property bool checked
    property bool locked // as another choice requires

    signal toggled(value: bool)

    Layout.fillWidth: true
    implicitHeight: detail ? 58 : 42

    SetupStateLayer {
        radius: Tokens.rounding.medium
        color: root.theme.m3onSurface
        disabled: root.locked
        onClicked: root.toggled(!root.checked)
    }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: Tokens.padding.medium
        anchors.rightMargin: Tokens.padding.medium
        spacing: Tokens.spacing.medium

        // Squares up when off, rounds off when on.
        StyledRect {
            implicitWidth: 30
            implicitHeight: 30
            radius: root.checked ? width / 2 : Tokens.rounding.small
            color: root.checked ? root.theme.m3secondaryContainer : root.theme.m3surfaceContainerHighest

            Behavior on radius {
                Anim {
                    type: Anim.DefaultSpatial
                }
            }

            Behavior on color {
                CAnim {}
            }

            SetupIcon {
                anchors.centerIn: parent
                theme: root.theme
                color: root.checked ? root.theme.m3onSecondaryContainer : root.theme.m3onSurfaceVariant
                text: root.icon
                fill: root.checked ? 1 : 0
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            spacing: 0

            SetupText {
                Layout.fillWidth: true
                theme: root.theme
                text: root.title
                elide: Text.ElideRight
            }

            SetupText {
                visible: root.detail !== ""
                Layout.fillWidth: true
                theme: root.theme
                color: root.theme.m3onSurfaceVariant
                text: root.detail
                font: Tokens.font.body.small
                elide: Text.ElideRight
            }
        }

        SetupSwitch {
            theme: root.theme
            checked: root.checked
            disabled: root.locked
            onToggled: root.toggled(checked)
        }
    }
}
