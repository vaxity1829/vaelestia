pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components
import qs.services

// One thing the mouse does: a picture of the move and a few words.
StyledRect {
    id: root

    required property string icon
    required property string text

    implicitWidth: row.implicitWidth + Tokens.padding.medium * 2
    implicitHeight: row.implicitHeight + Tokens.padding.extraSmall * 2
    radius: Tokens.rounding.full
    color: Colours.palette.m3primaryContainer

    RowLayout {
        id: row

        anchors.centerIn: parent
        spacing: Tokens.spacing.extraSmall

        MaterialIcon {
            text: root.icon
            fill: 1
            color: Colours.palette.m3onPrimaryContainer
        }

        StyledText {
            text: root.text
            color: Colours.palette.m3onPrimaryContainer
            font: Tokens.font.label.large
        }
    }
}
