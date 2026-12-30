pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.components.controls
import qs.services
import qs.modules.widgets

// A colour: one of the theme's, which follow the wallpaper, or one mixed here.
Column {
    id: root

    property string label
    property string value
    property bool mixing

    readonly property color shown: WidgetStyle.colour(value)
    readonly property var choices: WidgetStyle.roles.concat(["white", "black"])

    signal picked(value: string)

    function mix(h: real, s: real, v: real): void {
        picked(String(Qt.hsva(h, s, v, 1)));
    }

    spacing: Tokens.spacing.small

    Item {
        width: parent.width
        height: 26

        StyledText {
            anchors.verticalCenter: parent.verticalCenter
            text: root.label
        }

        StyledRect {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 52
            height: 24
            radius: Tokens.rounding.full
            color: root.shown
            border.width: 1
            border.color: Colours.palette.m3outlineVariant

            StateLayer {
                color: Colours.palette.m3onSurface
                onClicked: root.mixing = !root.mixing
            }
        }
    }

    Flow {
        width: parent.width
        spacing: 7

        Repeater {
            model: root.choices

            StyledRect {
                id: swatch

                required property string modelData
                readonly property bool chosen: root.value === modelData

                width: 22
                height: 22
                radius: chosen ? Tokens.rounding.small : width / 2
                color: WidgetStyle.colour(modelData)
                border.width: chosen ? 3 : 1
                border.color: chosen ? Colours.palette.m3primary : Colours.palette.m3outlineVariant

                StateLayer {
                    color: Colours.palette.m3onSurface
                    onClicked: root.picked(swatch.modelData)
                }
            }
        }

        StyledRect {
            width: 22
            height: 22
            radius: width / 2
            color: "transparent"
            border.width: 1
            border.color: Colours.palette.m3outline

            MaterialIcon {
                anchors.centerIn: parent
                text: "palette"
                color: Colours.palette.m3onSurfaceVariant
            }

            StateLayer {
                color: Colours.palette.m3onSurface
                onClicked: root.mixing = !root.mixing
            }
        }
    }

    Loader {
        width: parent.width
        active: root.mixing
        visible: active

        sourceComponent: Column {
            id: mixer

            // Kept here: a grey has no hue of its own to come back to.
            property real hue: Math.max(0, root.shown.hsvHue)
            property real sat: root.shown.hsvSaturation
            property real val: root.shown.hsvValue

            spacing: Tokens.spacing.small

            Repeater {
                model: ["Hue", "Strength", "Light"]

                Row {
                    id: channel

                    required property string modelData
                    required property int index

                    spacing: Tokens.spacing.small

                    StyledText {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 62
                        text: channel.modelData
                        color: Colours.palette.m3onSurfaceVariant
                    }

                    StyledSlider {
                        anchors.verticalCenter: parent.verticalCenter
                        implicitWidth: mixer.width - 62 - Tokens.spacing.small
                        implicitHeight: 12
                        value: channel.index === 0 ? mixer.hue : channel.index === 1 ? mixer.sat : mixer.val
                        onInteraction: v => {
                            if (channel.index === 0)
                                mixer.hue = v;
                            else if (channel.index === 1)
                                mixer.sat = v;
                            else
                                mixer.val = v;
                            root.mix(mixer.hue, mixer.sat, mixer.val);
                        }
                    }
                }
            }

            StyledTextField {
                width: parent.width
                verticalPadding: Tokens.padding.small
                placeholderText: "Hex, e.g. #b4a7ff"
                text: root.value.startsWith("#") ? root.value : ""
                onTextEdited: {
                    if (/^#([0-9a-fA-F]{6}|[0-9a-fA-F]{8})$/.test(text))
                        root.picked(text);
                }
            }

            width: parent?.width ?? 0
        }
    }
}
