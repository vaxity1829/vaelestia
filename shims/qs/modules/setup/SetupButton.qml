import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components

// A pill that squares up while pressed, as the shell's buttons do.
StyledRect {
    id: root

    required property var theme
    property alias text: label.text
    property string icon
    property bool filled
    property bool disabled
    // Red: for what takes something away.
    property bool danger
    readonly property color foreground: disabled ? Qt.alpha(theme.m3onSurface, 0.38) : danger ? theme.m3onErrorContainer : filled ? theme.m3onPrimary : theme.m3onSecondaryContainer

    signal clicked

    implicitWidth: Math.max(96, content.implicitWidth + Tokens.padding.large * 2)
    implicitHeight: 40
    radius: layer.pressed ? Tokens.rounding.medium : height / 2
    color: disabled ? Qt.alpha(theme.m3onSurface, 0.12) : danger ? theme.m3errorContainer : filled ? theme.m3primary : theme.m3secondaryContainer

    Behavior on radius {
        Anim {
            type: Anim.FastSpatial
        }
    }

    SetupStateLayer {
        id: layer

        color: root.foreground
        disabled: root.disabled
        onClicked: root.clicked()
    }

    RowLayout {
        id: content

        anchors.centerIn: parent
        spacing: Tokens.spacing.small

        SetupIcon {
            visible: root.icon
            theme: root.theme
            color: root.foreground
            text: root.icon
        }

        SetupText {
            id: label

            theme: root.theme
            color: root.foreground
        }
    }
}
