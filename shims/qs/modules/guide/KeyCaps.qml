pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components
import qs.services

// Some keys pressed together, and what they do.
RowLayout {
    id: root

    required property var caps
    property string text

    spacing: Tokens.spacing.extraSmall

    Repeater {
        model: root.caps

        StyledRect {
            id: cap

            required property string modelData

            implicitWidth: Math.max(implicitHeight, name.implicitWidth + Tokens.padding.small * 2)
            implicitHeight: name.implicitHeight + Tokens.padding.extraSmall * 2
            radius: Tokens.rounding.small
            color: Colours.palette.m3secondaryContainer

            StyledText {
                id: name

                anchors.centerIn: parent
                text: cap.modelData
                color: Colours.palette.m3onSecondaryContainer
                font: Tokens.font.label.medium
            }
        }
    }

    StyledText {
        Layout.leftMargin: Tokens.spacing.extraSmall
        visible: root.text
        text: root.text
        color: Colours.palette.m3onSurfaceVariant
        font: Tokens.font.label.medium
    }
}
