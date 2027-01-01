pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import qs.components
import qs.components.controls
import qs.services
import qs.modules.guide

// The guide made small while a step is tried: what to do, and whether it has
// been done.
Item {
    id: root

    readonly property var step: Guide.step
    readonly property bool done: Guide.tried[step.id] ?? false

    implicitHeight: column.implicitHeight + Tokens.padding.large * 2

    ColumnLayout {
        id: column

        x: Tokens.padding.large
        y: Tokens.padding.large
        width: root.width - Tokens.padding.large * 2
        spacing: Tokens.spacing.medium

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing.medium

            StyledRect {
                implicitWidth: 38
                implicitHeight: 38
                radius: Tokens.rounding.full
                color: root.done ? Colours.palette.m3primary : Colours.palette.m3secondaryContainer

                MaterialIcon {
                    anchors.centerIn: parent
                    text: root.done ? "check" : root.step.icon
                    fill: 1
                    color: root.done ? Colours.palette.m3onPrimary : Colours.palette.m3onSecondaryContainer
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 0

                StyledText {
                    Layout.fillWidth: true
                    text: root.step.title
                    font: Tokens.font.title.small
                    wrapMode: Text.WordWrap
                }

                StyledText {
                    text: `Step ${Guide.index + 1} of ${Guide.steps.length}`
                    color: Colours.palette.m3onSurfaceVariant
                    font: Tokens.font.label.small
                }
            }

            IconButton {
                icon: "close"
                type: IconButton.Text
                inactiveOnColour: hovered ? Colours.palette.m3error : Colours.palette.m3onSurfaceVariant
                onClicked: Guide.close()
            }
        }

        StyledText {
            Layout.fillWidth: true
            text: root.done ? "That is it. Carry on when you are ready." : root.step.coach ?? ""
            font: Tokens.font.body.medium
            wrapMode: Text.WordWrap
        }

        Flow {
            Layout.fillWidth: true
            visible: (root.step.keys?.length ?? 0) > 0
            spacing: Tokens.spacing.medium

            StyledText {
                text: "Or with keys"
                color: Colours.palette.m3outline
                font: Tokens.font.label.medium
                height: 22
                verticalAlignment: Text.AlignVCenter
            }

            Repeater {
                model: root.step.keys

                KeyCaps {
                    required property var modelData

                    caps: modelData.caps
                    text: modelData.text
                }
            }
        }

        Flow {
            Layout.fillWidth: true
            visible: (root.step.show?.length ?? 0) > 0
            spacing: Tokens.spacing.small

            Repeater {
                model: root.step.show ?? []

                IconTextButton {
                    required property var modelData

                    type: IconTextButton.Tonal
                    icon: modelData.icon
                    text: modelData.text
                    onClicked: Guide.demonstrate(modelData.what)
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: Tokens.spacing.small

            TextButton {
                type: TextButton.Text
                text: "Back to guide"
                onClicked: Guide.folded = false
            }

            Item {
                Layout.fillWidth: true
            }

            IconTextButton {
                type: root.done ? IconTextButton.Filled : IconTextButton.Tonal
                icon: "arrow_forward"
                text: "Next"
                horizontalPadding: Tokens.padding.large
                onClicked: Guide.forward()
            }
        }
    }
}
