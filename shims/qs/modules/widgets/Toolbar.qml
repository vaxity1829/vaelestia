pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.services
import qs.modules.widgets

// The bar of edit mode: adding, the list, the grids, Free Transform, done. It
// is dragged by its background to wherever it is not in the way.
Item {
    id: root

    required property string screenName
    required property real areaWidth
    required property real areaHeight
    // The panel beside the bar: "add", "list", "guides" or neither.
    property string open
    property real shown: 0
    property bool held
    property bool settled
    // Out of the way while something on the screen is dragged.
    property real ducked: WidgetStore.busy && !held ? 0.22 : 1

    readonly property var place: WidgetStore.barPlace
    // Its panels hang below it in the top half of the screen, above otherwise.
    readonly property bool below: y < areaHeight / 2

    function toggle(panel: string): void {
        open = open === panel ? "" : panel;
    }

    width: bar.width
    height: bar.height
    x: Math.max(8, Math.min(areaWidth - width - 8, (place?.x ?? areaWidth / 2) - width / 2))
    y: Math.max(8, Math.min(areaHeight - height - 8, place?.y ?? Tokens.padding.extraLarge))
    opacity: Math.min(1, shown) * ducked
    transform: Translate {
        y: (root.shown - 1) * 90
    }

    Component.onCompleted: {
        shown = 1;
        Qt.callLater(() => settled = true);
    }

    Behavior on shown {
        Anim {
            type: Anim.DefaultSpatial
        }
    }

    Behavior on ducked {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Behavior on x {
        enabled: root.settled && !root.held

        Anim {
            type: Anim.DefaultSpatial
        }
    }

    Behavior on y {
        enabled: root.settled && !root.held

        Anim {
            type: Anim.DefaultSpatial
        }
    }

    StyledRect {
        id: bar

        width: buttons.implicitWidth + Tokens.padding.medium * 2
        height: buttons.implicitHeight + Tokens.padding.medium * 2
        radius: Tokens.rounding.full
        color: Colours.palette.m3surfaceContainer
        // Grows a little while it is carried.
        scale: root.held ? 1.04 : 1

        Behavior on width {
            Anim {
                type: Anim.FastSpatial
            }
        }

        Behavior on scale {
            Anim {
                type: Anim.FastSpatial
            }
        }

        // Its background, to drag it by; a double click sends it home.
        MouseArea {
            property point from
            property point origin

            anchors.fill: parent
            cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
            preventStealing: true
            onPressed: event => {
                from = mapToItem(root.parent, event.x, event.y);
                origin = Qt.point(root.x + root.width / 2, root.y);
            }
            onPositionChanged: event => {
                if (!pressed)
                    return;
                const at = mapToItem(root.parent, event.x, event.y);
                if (!root.held && Math.hypot(at.x - from.x, at.y - from.y) < 4)
                    return;
                root.held = true;
                WidgetStore.barPlace = {
                    x: origin.x + at.x - from.x,
                    y: origin.y + at.y - from.y
                };
            }
            onReleased: root.held = false
            onCanceled: root.held = false
            onDoubleClicked: WidgetStore.barPlace = null
        }

        Row {
            id: buttons

            anchors.centerIn: parent
            spacing: Tokens.spacing.small

            Chip {
                icon: "add"
                label: "Add widget"
                active: root.open === "add"
                onClicked: root.toggle("add")
            }

            Chip {
                icon: "widgets"
                label: "My widgets"
                active: root.open === "list"
                onClicked: root.toggle("list")
            }

            Chip {
                icon: "transform"
                label: "Free transform"
                active: WidgetStore.freeTransform
                onClicked: WidgetStore.toggleFree()
            }

            Chip {
                icon: "view_in_ar"
                label: "Perspective"
                active: root.open === "guides"
                onClicked: root.toggle("guides")
            }

            Chip {
                icon: "align_horizontal_center"
                label: "Smart guides"
                active: WidgetStore.smart
                onClicked: WidgetStore.smart = !WidgetStore.smart
            }

            Chip {
                icon: WidgetStore.grid ? "grid_on" : "grid_off"
                label: "Lock to grid"
                active: WidgetStore.grid
                onClicked: WidgetStore.grid = !WidgetStore.grid
            }

            // How fine the grid is: each click the next size.
            Chip {
                visible: WidgetStore.grid
                label: `${WidgetStore.gridSize} px`
                onClicked: WidgetStore.gridSize = WidgetStore.gridSizes[(WidgetStore.gridSizes.indexOf(WidgetStore.gridSize) + 1) % WidgetStore.gridSizes.length]
            }

            Chip {
                icon: "undo"
                opacity: WidgetStore.canUndo ? 1 : 0.38
                onClicked: WidgetStore.undo()
            }

            Chip {
                icon: "redo"
                opacity: WidgetStore.canRedo ? 1 : 0.38
                onClicked: WidgetStore.redo()
            }

            Chip {
                icon: "check"
                label: "Done"
                base: Colours.palette.m3secondaryContainer
                onClicked: WidgetStore.done()
            }
        }
    }

    Item {
        id: hanging

        anchors.horizontalCenter: parent.horizontalCenter
        y: root.below ? root.height + Tokens.spacing.small : -height - Tokens.spacing.small
        readonly property bool several: WidgetStore.picked.length > 1

        width: Math.max(add.width, list.width, grids.width, hintBox.width, group.width, arrange.width)
        height: root.open === "add" ? add.height : root.open === "list" ? list.height : root.open === "guides" ? grids.height : several ? group.height + Tokens.spacing.small + arrange.height : hintBox.height

        Panel {
            id: add

            anchors.horizontalCenter: parent.horizontalCenter
            wanted: root.open === "add"
            width: kinds.width + Tokens.padding.medium * 2
            height: kinds.height + Tokens.padding.medium * 2

            StyledRect {
                anchors.fill: parent
                radius: Tokens.rounding.large
                color: Colours.palette.m3surfaceContainer

                MouseArea {
                    anchors.fill: parent
                }

                Grid {
                    id: kinds

                    anchors.centerIn: parent
                    columns: 3
                    spacing: Tokens.spacing.small

                    Repeater {
                        model: WidgetCatalog.order

                        StyledRect {
                            id: kind

                            required property string modelData
                            required property int index
                            readonly property var info: WidgetCatalog.types[modelData]
                            property real pop: 0

                            width: 108
                            height: 78
                            radius: Tokens.rounding.medium
                            color: Colours.palette.m3surfaceContainerHighest
                            scale: (0.6 + 0.4 * pop) * (press.pressed ? 0.92 : 1)
                            opacity: Math.min(1, pop)

                            // One after another.
                            SequentialAnimation {
                                running: add.wanted

                                PropertyAction {
                                    target: kind
                                    property: "pop"
                                    value: 0
                                }

                                PauseAnimation {
                                    duration: kind.index * 30
                                }

                                Anim {
                                    target: kind
                                    property: "pop"
                                    to: 1
                                    type: Anim.FastSpatial
                                }
                            }

                            Column {
                                anchors.centerIn: parent
                                spacing: 6

                                MaterialIcon {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: kind.info.icon
                                    color: Colours.palette.m3primary
                                    fontStyle: Tokens.font.icon.medium
                                }

                                StyledText {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    text: kind.info.name
                                }
                            }

                            StateLayer {
                                id: press

                                color: Colours.palette.m3onSurface
                                onClicked: {
                                    WidgetStore.selected = WidgetStore.add(kind.modelData, root.screenName, 0.5, 0.5);
                                    root.open = "";
                                }
                            }
                        }
                    }
                }
            }
        }

        Panel {
            id: list

            anchors.horizontalCenter: parent.horizontalCenter
            wanted: root.open === "list"
            width: widgets.width
            height: widgets.height

            WidgetList {
                id: widgets

                room: Math.max(240, root.areaHeight - 200)
            }
        }

        Panel {
            id: grids

            anchors.horizontalCenter: parent.horizontalCenter
            wanted: root.open === "guides"
            width: guideList.width
            height: guideList.height

            GuideList {
                id: guideList

                screenName: root.screenName
                room: Math.max(240, root.areaHeight - 200)
                onPicked: root.open = ""
            }
        }

        // What to do with several at once.
        StyledRect {
            id: group

            anchors.horizontalCenter: parent.horizontalCenter
            visible: root.open === "" && hanging.several
            width: actions.implicitWidth + Tokens.padding.medium * 2
            height: actions.implicitHeight + Tokens.padding.small * 2
            radius: Tokens.rounding.full
            color: Colours.palette.m3surfaceContainer
            onVisibleChanged: {
                if (visible)
                    popped.restart();
            }

            Anim {
                id: popped

                target: group
                property: "scale"
                from: 0.7
                to: 1
                type: Anim.FastSpatial
            }

            MouseArea {
                anchors.fill: parent
            }

            Row {
                id: actions

                readonly property bool locked: WidgetStore.picked.every(uid => WidgetStore.entries[uid]?.locked)

                anchors.centerIn: parent
                spacing: Tokens.spacing.small

                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Tokens.padding.small
                    text: `${WidgetStore.picked.length} picked`
                }

                Chip {
                    icon: "view_in_ar"
                    label: "Put in a grid"
                    onClicked: WidgetStore.framing(root.screenName, WidgetStore.picked.slice())
                }

                Chip {
                    icon: "crop_free"
                    label: "Flat"
                    onClicked: WidgetStore.flattenMany(WidgetStore.picked)
                }

                Chip {
                    icon: "delete"
                    label: "Remove"
                    danger: true
                    onClicked: WidgetStore.removeMany(WidgetStore.picked)
                }

                Chip {
                    icon: "visibility_off"
                    label: "Turn off"
                    onClicked: WidgetStore.setOffMany(WidgetStore.picked, true)
                }

                Chip {
                    icon: actions.locked ? "lock_open" : "lock"
                    label: actions.locked ? "Unlock" : "Lock"
                    onClicked: WidgetStore.lockMany(WidgetStore.picked, !actions.locked)
                }

                Chip {
                    icon: "close"
                    onClicked: WidgetStore.picked = []
                }
            }
        }

        // Lining several up and spacing them evenly, under what to do with them.
        StyledRect {
            id: arrange

            anchors.horizontalCenter: parent.horizontalCenter
            y: group.height + Tokens.spacing.small
            visible: group.visible
            width: ways.implicitWidth + Tokens.padding.medium * 2
            height: ways.implicitHeight + Tokens.padding.small * 2
            radius: Tokens.rounding.full
            color: Colours.palette.m3surfaceContainer
            scale: group.scale

            MouseArea {
                anchors.fill: parent
            }

            Row {
                id: ways

                anchors.centerIn: parent
                spacing: Tokens.spacing.small

                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Tokens.padding.small
                    text: "Align"
                }

                Repeater {
                    model: [["left", "align_horizontal_left"], ["centre", "align_horizontal_center"], ["right", "align_horizontal_right"], ["top", "align_vertical_top"], ["middle", "align_vertical_center"], ["bottom", "align_vertical_bottom"]]

                    Chip {
                        required property var modelData

                        icon: modelData[1]
                        onClicked: WidgetStore.arranging(modelData[0])
                    }
                }

                StyledText {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Tokens.padding.small
                    text: "Space evenly"
                }

                Repeater {
                    model: [["across", "horizontal_distribute"], ["down", "vertical_distribute"]]

                    Chip {
                        required property var modelData

                        // It takes three to have gaps to even out.
                        opacity: WidgetStore.picked.length > 2 ? 1 : 0.38
                        icon: modelData[1]
                        onClicked: WidgetStore.arranging(modelData[0])
                    }
                }
            }
        }

        StyledRect {
            id: hintBox

            anchors.horizontalCenter: parent.horizontalCenter
            visible: root.open === "" && !hanging.several
            width: hint.implicitWidth + Tokens.padding.medium * 2
            height: hint.implicitHeight + Tokens.padding.extraSmall * 2
            radius: Tokens.rounding.full
            color: Colours.palette.m3surfaceContainer

            StyledText {
                id: hint

                anchors.centerIn: parent
                color: Colours.palette.m3onSurfaceVariant
                readonly property var entry: WidgetStore.entry(WidgetStore.selected)

                text: WidgetStore.guide ? "Pull corners or sides onto the wallpaper · drag inside to move · they catch on the screen grid and each other · Shift to not catch" : !entry ? "Click a widget to set it up · drag a box or Ctrl+click to pick several · Ctrl+Z undoes" : entry.stick ? "On a grid: drag to slide it, or off it to flatten it · corner to resize, side to widen or heighten · Shift also takes it off · Alt shows distances" : WidgetStore.freeTransform ? "Drag a corner or side to stretch · the knob turns it · Flat undoes it" : "Drag to move · corner to resize, side to widen or heighten · Shift for free placing · Alt shows distances"
            }
        }
    }

    // Springs open under the bar, and folds away.
    component Panel: Item {
        property bool wanted
        property real grown: wanted ? 1 : 0

        visible: grown > 0.01
        opacity: Math.min(1, grown)
        scale: 0.85 + 0.15 * grown
        transformOrigin: root.below ? Item.Top : Item.Bottom
        y: root.below ? 0 : hanging.height - height

        Behavior on grown {
            Anim {
                type: Anim.FastSpatial
            }
        }
    }
}
