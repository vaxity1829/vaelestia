import QtQuick
import Caelestia.Config
import qs.components
import qs.services

// A small button of the editor: an icon, a word, or both.
StyledRect {
    id: root

    property string icon
    property string label
    property bool active
    property bool danger
    property color base: Colours.palette.m3surfaceContainerHighest

    readonly property color ink: active ? Colours.palette.m3onPrimary : danger ? Colours.palette.m3error : Colours.palette.m3onSurface

    signal clicked

    implicitWidth: label ? row.implicitWidth + Tokens.padding.medium * 2 : implicitHeight
    implicitHeight: 32
    // Not rounding.full: springing from that huge number overshoots below zero.
    radius: active ? Tokens.rounding.small : height / 2
    color: active ? Colours.palette.m3primary : base
    // Squashes under a press and springs back.
    scale: touch.pressed ? 0.9 : 1

    Behavior on scale {
        Anim {
            type: Anim.FastSpatial
        }
    }

    Behavior on radius {
        Anim {
            type: Anim.FastSpatial
        }
    }

    StateLayer {
        id: touch

        color: root.ink
        onClicked: root.clicked()
    }

    Row {
        id: row

        anchors.centerIn: parent
        spacing: 6

        MaterialIcon {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.icon !== ""
            text: root.icon
            color: root.ink
        }

        StyledText {
            anchors.verticalCenter: parent.verticalCenter
            visible: root.label !== ""
            text: root.label
            color: root.ink
        }
    }
}
