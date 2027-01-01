pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Caelestia.Config
import Caelestia.Windows
import qs.components
import qs.components.controls
import qs.services
import qs.modules.guide
import qs.modules.nexus.common

// The whole card, laid out as the Settings window is: the steps down the left,
// the one being read beside them.
Item {
    id: root

    required property real radius
    // Whether its sketch should be moving.
    required property bool live
    readonly property var step: Guide.step
    readonly property real navWidth: Math.min(228, Math.round(width * 0.24))
    readonly property bool low: height < 600
    // Which way the picture is showing: "mouse", "keys", or "" with no picture.
    readonly property string way: preview.item?.way ?? ""

    // ── The steps ───────────────────────────────────────────────────────────

    ColumnLayout {
        x: Tokens.padding.medium
        y: Tokens.padding.medium
        width: root.navWidth
        height: root.height - Tokens.padding.medium * 2
        spacing: Tokens.spacing.medium

        RowLayout {
            Layout.leftMargin: Tokens.padding.medium
            Layout.topMargin: Tokens.padding.small
            spacing: Tokens.spacing.medium

            Logo {
                Layout.preferredWidth: 34
                Layout.preferredHeight: 24
            }

            StyledText {
                text: "Guide"
                font: Tokens.font.title.large
            }
        }

        ListView {
            id: list

            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            spacing: Tokens.spacing.extraSmall / 2
            model: Guide.steps.length
            currentIndex: Guide.index
            highlightFollowsCurrentItem: false
            onCurrentIndexChanged: positionViewAtIndex(currentIndex, ListView.Contain)

            delegate: StyledRect {
                id: item

                required property int index
                readonly property var entry: Guide.steps[index]
                readonly property bool current: index === Guide.index
                readonly property real own: current ? height / 2 : -1

                width: list.width
                implicitHeight: Math.max(30, Math.min(42, Math.floor((list.height - 24) / Guide.steps.length)))
                color: current ? Colours.palette.m3secondaryContainer : Colours.tPalette.m3surfaceContainerHigh
                topLeftRadius: own >= 0 ? own : index === 0 ? Tokens.rounding.large : Tokens.rounding.extraSmall
                topRightRadius: topLeftRadius
                bottomLeftRadius: own >= 0 ? own : index === Guide.steps.length - 1 ? Tokens.rounding.large : Tokens.rounding.extraSmall
                bottomRightRadius: bottomLeftRadius

                Behavior on topLeftRadius {
                    Anim {
                        type: Anim.DefaultEffects
                    }
                }

                Behavior on bottomLeftRadius {
                    Anim {
                        type: Anim.DefaultEffects
                    }
                }

                StateLayer {
                    anchors.fill: parent
                    topLeftRadius: item.topLeftRadius
                    topRightRadius: item.topRightRadius
                    bottomLeftRadius: item.bottomLeftRadius
                    bottomRightRadius: item.bottomRightRadius
                    onClicked: Guide.go(item.index)
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Tokens.padding.medium
                    anchors.rightMargin: Tokens.padding.medium
                    spacing: Tokens.spacing.medium

                    MaterialIcon {
                        text: item.entry.icon
                        fill: item.current ? 1 : 0
                        color: item.current ? Colours.palette.m3primary : Colours.palette.m3onSurfaceVariant
                    }

                    StyledText {
                        Layout.fillWidth: true
                        text: item.entry.label
                        font: Tokens.font.body.small
                        elide: Text.ElideRight
                    }

                    MaterialIcon {
                        visible: Guide.tried[item.entry.id] ?? false
                        text: "check"
                        color: Colours.palette.m3primary
                    }
                }
            }
        }
    }

    // ── The page ────────────────────────────────────────────────────────────

    StyledRect {
        id: page

        anchors.fill: parent
        anchors.margins: Tokens.padding.medium
        anchors.leftMargin: root.navWidth + Tokens.padding.medium * 2
        radius: root.radius - Tokens.padding.medium / 2
        color: Colours.tPalette.m3surface

        ColumnLayout {
            id: column

            anchors.fill: parent
            anchors.margins: root.low ? Tokens.padding.large : Tokens.padding.extraLarge
            spacing: root.low ? Tokens.spacing.small : Tokens.spacing.medium

            // The picture of it.
            StyledRect {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumHeight: 120
                radius: Tokens.rounding.extraLarge
                color: Colours.tPalette.m3surfaceContainerLow
                clip: true

                Loader {
                    id: preview

                    anchors.fill: parent
                    anchors.margins: Tokens.padding.medium
                    sourceComponent: root.step.id === "welcome" || root.step.id === "done" ? emblem : sketch
                }

                Component {
                    id: sketch

                    GuideSketch {
                        scene: root.step.id
                        playing: root.live
                        winKey: Guide.winKey
                        prefix: Guide.prefix
                    }
                }

                Component {
                    id: emblem

                    Item {
                        AnimatedLogo {
                            anchors.centerIn: parent
                            scale: Math.min(2, parent.height / implicitHeight * 0.7)
                        }
                    }
                }
            }

            StyledText {
                Layout.fillWidth: true
                Layout.topMargin: Tokens.spacing.small
                text: root.step.title
                font: Tokens.font.headline.medium
                elide: Text.ElideRight
            }

            StyledText {
                Layout.fillWidth: true
                // Room for three lines, so the buttons do not move from step
                // to step.
                Layout.minimumHeight: Math.max(implicitHeight, metrics.height * 3)
                text: root.step.body
                color: Colours.palette.m3onSurfaceVariant
                font: Tokens.font.body.medium
                wrapMode: Text.WordWrap

                FontMetrics {
                    id: metrics

                    font: Tokens.font.body.medium
                }
            }

            // The two ways, side by side with their names; the one the picture
            // is showing is lit, and a name plays its part from the start.
            RowLayout {
                Layout.fillWidth: true
                visible: (root.step.mouse?.length ?? 0) > 0
                spacing: Tokens.spacing.medium

                WayTag {
                    way: "mouse"
                    icon: "mouse"
                    text: "Mouse"
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing.small

                    Repeater {
                        model: root.step.mouse ?? []

                        MouseHint {
                            required property var modelData

                            icon: modelData.icon
                            text: modelData.text
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.minimumHeight: 26
                spacing: Tokens.spacing.medium

                WayTag {
                    visible: root.step.keys.length > 0
                    way: "keys"
                    icon: "keyboard"
                    text: "Keys"
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: Tokens.spacing.large

                    Repeater {
                        model: root.step.keys

                        KeyCaps {
                            required property var modelData

                            caps: modelData.caps
                            text: modelData.text
                        }
                    }
                }
            }

            // Trying it: do it yourself, or be shown.
            RowLayout {
                Layout.fillWidth: true
                Layout.preferredHeight: 40
                spacing: Tokens.spacing.small

                IconTextButton {
                    visible: root.step.done !== undefined
                    icon: "touch_app"
                    text: "Try it"
                    horizontalPadding: Tokens.padding.large
                    onClicked: Guide.folded = true
                }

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

                MaterialIcon {
                    Layout.leftMargin: Tokens.spacing.small
                    visible: Guide.tried[root.step.id] ?? false
                    text: "check_circle"
                    fill: 1
                    color: Colours.palette.m3primary
                }

                StyledText {
                    visible: Guide.tried[root.step.id] ?? false
                    text: "Tried"
                    color: Colours.palette.m3primary
                    font: Tokens.font.label.large
                }

                Item {
                    Layout.fillWidth: true
                }

                // The one setting that belongs to this step.
                Repeater {
                    model: root.step.option ? [root.step.option] : []

                    RowLayout {
                        id: option

                        required property var modelData

                        spacing: Tokens.spacing.small

                        StyledText {
                            text: option.modelData.text
                            color: Colours.palette.m3onSurfaceVariant
                            font: Tokens.font.label.large
                        }

                        StyledSwitch {
                            checked: Guide.options[option.modelData.key] ?? option.modelData.fallback
                            onToggled: WinShell.set(option.modelData.key, checked)
                        }
                    }
                }
            }

            StyledRect {
                Layout.fillWidth: true
                Layout.topMargin: Tokens.spacing.extraSmall
                implicitHeight: 1
                color: Colours.palette.m3outlineVariant
            }

            // Moving about.
            Item {
                Layout.fillWidth: true
                implicitHeight: 40

                TextButton {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !Guide.last
                    type: TextButton.Text
                    text: "Skip guide"
                    onClicked: Guide.close()
                }

                Row {
                    anchors.centerIn: parent
                    spacing: Tokens.spacing.extraSmall

                    Repeater {
                        model: Guide.steps.length

                        StyledRect {
                            id: dot

                            required property int index

                            width: index === Guide.index ? 18 : 6
                            height: 6
                            radius: Tokens.rounding.full
                            color: index === Guide.index ? Colours.palette.m3primary : Colours.palette.m3outlineVariant

                            Behavior on width {
                                Anim {
                                    type: Anim.FastSpatial
                                }
                            }
                        }
                    }
                }

                Row {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Tokens.spacing.small

                    TextButton {
                        visible: Guide.index > 0
                        type: TextButton.Tonal
                        text: "Back"
                        horizontalPadding: Tokens.padding.large
                        onClicked: Guide.go(Guide.index - 1)
                    }

                    IconTextButton {
                        icon: Guide.last ? "check" : "arrow_forward"
                        text: Guide.last ? "Finish" : Guide.index === 0 ? "Start" : "Next"
                        horizontalPadding: Tokens.padding.large
                        onClicked: Guide.forward()
                    }
                }
            }
        }

        IconButton {
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: Tokens.padding.small
            icon: "close"
            type: IconButton.Text
            inactiveOnColour: hovered ? Colours.palette.m3error : Colours.palette.m3onSurfaceVariant
            onClicked: Guide.close()
        }
    }

    component WayTag: StyledRect {
        id: tag

        required property string way
        required property string icon
        required property string text
        readonly property bool on: root.way === way

        Layout.alignment: Qt.AlignTop
        Layout.preferredWidth: 88
        implicitHeight: 26
        radius: Tokens.rounding.full
        color: on ? Colours.palette.m3primary : Colours.tPalette.m3surfaceContainerHigh

        Row {
            anchors.centerIn: parent
            spacing: Tokens.spacing.extraSmall

            MaterialIcon {
                anchors.verticalCenter: parent.verticalCenter
                text: tag.icon
                fill: tag.on ? 1 : 0
                color: tag.on ? Colours.palette.m3onPrimary : Colours.palette.m3onSurfaceVariant
            }

            StyledText {
                anchors.verticalCenter: parent.verticalCenter
                text: tag.text
                color: tag.on ? Colours.palette.m3onPrimary : Colours.palette.m3onSurfaceVariant
                font: Tokens.font.label.medium
            }
        }

        StateLayer {
            radius: tag.radius
            disabled: root.way === ""
            onClicked: preview.item?.jump(tag.way)
        }
    }

    // Each step comes in from the side.
    Connections {
        function onIndexChanged(): void {
            arrive.restart();
        }

        target: Guide
    }

    ParallelAnimation {
        id: arrive

        Anim {
            target: column
            property: "opacity"
            from: 0
            to: 1
            type: Anim.DefaultEffects
        }

        Anim {
            target: slide
            property: "x"
            from: 24
            to: 0
        }
    }

    Translate {
        id: slide

        Component.onCompleted: column.transform = slide
    }
}
