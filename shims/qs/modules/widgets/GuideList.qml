pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.services
import qs.modules.widgets

// The perspective grids of a screen: making one, picking one, and their
// switches.
StyledRect {
    id: root

    required property string screenName
    // How tall it could be; less if it has less to show.
    property real room: 500
    readonly property var guides: WidgetStore.guidesOn(screenName)

    // One was made or picked: the list can close.
    signal picked

    width: 390
    height: Math.min(room, all.implicitHeight + Tokens.padding.large * 2)
    radius: Tokens.rounding.large
    color: Colours.palette.m3surfaceContainer

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onWheel: event => event.accepted = true
    }

    Flickable {
        id: scroll

        anchors.fill: parent
        anchors.margins: Tokens.padding.large
        contentWidth: width
        contentHeight: all.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        Column {
            id: all

            width: scroll.width
            spacing: Tokens.spacing.small

            StyledText {
                text: "New perspective grid"
                font: Tokens.font.title.medium
            }

            Flow {
                width: parent.width
                spacing: 6

                Repeater {
                    model: WidgetStore.guideShapes

                    Chip {
                        required property var modelData

                        label: modelData.name
                        onClicked: {
                            WidgetStore.guide = WidgetStore.addGuide(modelData.key, root.screenName, null);
                            root.picked();
                        }
                    }
                }
            }

            StyledText {
                width: parent.width
                wrapMode: Text.Wrap
                text: "Fit one to a wall or floor of your wallpaper. Widgets dragged over it then lie flat on it."
                color: Colours.palette.m3onSurfaceVariant
                topPadding: Tokens.padding.extraSmall
            }

            Repeater {
                model: root.guides.map(g => g.uid)

                StyledRect {
                    id: line

                    required property string modelData
                    required property int index
                    readonly property var guide: WidgetStore.guideEntry(modelData)
                    property real pop: 0

                    width: all.width
                    height: 46
                    radius: Tokens.rounding.medium
                    color: WidgetStore.guide === modelData ? Colours.palette.m3secondaryContainer : Colours.palette.m3surfaceContainerHighest
                    opacity: Math.min(1, pop)
                    transform: Translate {
                        x: (1 - line.pop) * -24
                    }

                    SequentialAnimation {
                        running: true

                        PauseAnimation {
                            duration: line.index * 30
                        }

                        Anim {
                            target: line
                            property: "pop"
                            to: 1
                            type: Anim.DefaultSpatial
                        }
                    }

                    StateLayer {
                        color: Colours.palette.m3onSurface
                        onClicked: {
                            if (!line.guide)
                                return;
                            line.guide.shown = true;
                            WidgetStore.guide = line.modelData;
                            root.picked();
                        }
                    }

                    MaterialIcon {
                        id: symbol

                        x: Tokens.padding.medium
                        anchors.verticalCenter: parent.verticalCenter
                        text: "view_in_ar"
                        color: line.guide ? WidgetStyle.colour(line.guide.colour) : Colours.palette.m3outline
                    }

                    StyledText {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: symbol.right
                        anchors.leftMargin: Tokens.spacing.medium
                        anchors.right: switches.left
                        elide: Text.ElideRight
                        text: WidgetStore.guideTitle(line.modelData)
                    }

                    Row {
                        id: switches

                        anchors.right: parent.right
                        anchors.rightMargin: Tokens.padding.small
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 4

                        Chip {
                            icon: line.guide?.shown ? "visibility" : "visibility_off"
                            base: "transparent"
                            onClicked: line.guide.shown = !line.guide.shown
                        }

                        // Widgets lie flat on it, or pass over it.
                        Chip {
                            icon: "layers"
                            base: "transparent"
                            active: line.guide?.lay ?? false
                            onClicked: line.guide.lay = !line.guide.lay
                        }

                        Chip {
                            icon: "delete"
                            base: "transparent"
                            danger: true
                            onClicked: WidgetStore.removeGuide(line.modelData)
                        }
                    }
                }
            }
        }
    }
}
