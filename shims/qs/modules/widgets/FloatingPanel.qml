pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.services
import qs.modules.widgets

// A settings panel floating over the screen: dragged by its title, sized by its
// sides and lower corners, folded to the title, and left where it was put. A
// double click on the title sends it back to its usual place.
StyledRect {
    id: root

    property string icon
    property string title
    // The screen it is on.
    required property real areaWidth
    required property real areaHeight
    // Which side it takes while it has not been moved: -1 left, 1 right.
    property int side: 1
    // How tall what is in it would be.
    property real contentHeight
    default property alias body: holder.data
    // False once there is nothing to show: it slides out, then says so.
    property bool wanted: true
    signal gone

    readonly property var place: WidgetStore.panelPlace
    readonly property bool moved: place?.x !== undefined
    readonly property bool folded: place?.folded ?? false
    // Being dragged or sized: it follows the pointer and nothing else.
    property bool held
    property bool settled
    property real shown: 0
    // Out of the way while something on the screen is dragged.
    property real ducked: WidgetStore.busy && !held ? 0.22 : 1

    readonly property real minWidth: 280
    readonly property real maxWidth: Math.max(minWidth, Math.min(720, areaWidth - 16))
    readonly property real headRoom: head.height + Tokens.padding.large * 2
    readonly property real fitHeight: headRoom + contentHeight + Tokens.spacing.medium
    readonly property real tall: folded ? headRoom : Math.min(fitHeight, place?.h ?? areaHeight - 140)

    function within(v: real, low: real, high: real): real {
        return Math.max(low, Math.min(high, v));
    }

    function keep(changes: var): void {
        WidgetStore.panelPlace = Object.assign({}, WidgetStore.panelPlace ?? {}, changes);
    }

    // Back to choosing its own side.
    function release(): void {
        WidgetStore.panelPlace = folded ? {
            folded: true
        } : null;
    }

    // Something else is shown in it: a nudge, to show the settings changed.
    function nudge(): void {
        pop.restart();
    }

    width: within(place?.w ?? 340, minWidth, maxWidth)
    x: moved ? within(place.x, 8, areaWidth - width - 8) : side < 0 ? 72 : areaWidth - width - 72
    y: moved ? within(place.y, 8, areaHeight - headRoom - 8) : Math.max(110, (areaHeight - tall) / 2)
    height: Math.max(headRoom, Math.min(tall, areaHeight - 8 - y))
    radius: Tokens.rounding.large
    color: Colours.palette.m3surfaceContainer
    opacity: Math.min(1, shown) * ducked
    transform: Translate {
        x: (1 - root.shown) * root.side * 90
    }

    enabled: wanted
    onShownChanged: {
        if (!wanted && shown < 0.02)
            Qt.callLater(gone);
    }

    Component.onCompleted: {
        shown = Qt.binding(() => wanted ? 1 : 0);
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

    Behavior on height {
        enabled: root.settled && !root.held

        Anim {
            type: Anim.DefaultSpatial
        }
    }

    Anim {
        id: pop

        target: root
        property: "scale"
        from: 0.96
        to: 1
        type: Anim.FastSpatial
    }

    // Clicks and the wheel stop here.
    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.AllButtons
        onPressed: root.forceActiveFocus()
        onWheel: event => event.accepted = true
    }

    // The title, to drag it by.
    MouseArea {
        property point from
        property point origin

        width: parent.width
        height: root.headRoom - Tokens.spacing.small
        cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor
        preventStealing: true
        onPressed: event => {
            from = mapToItem(root.parent, event.x, event.y);
            origin = Qt.point(root.x, root.y);
        }
        onPositionChanged: event => {
            if (!pressed)
                return;
            const at = mapToItem(root.parent, event.x, event.y);
            if (!root.held && Math.hypot(at.x - from.x, at.y - from.y) < 4)
                return;
            root.held = true;
            root.keep({
                x: origin.x + at.x - from.x,
                y: origin.y + at.y - from.y
            });
        }
        onReleased: {
            if (!root.held)
                return;
            root.held = false;
            // Near a side of the screen it settles against it.
            if (root.x < 48)
                root.keep({
                    x: 12
                });
            else if (root.x > root.areaWidth - root.width - 48)
                root.keep({
                    x: root.areaWidth - root.width - 12
                });
        }
        onCanceled: root.held = false
        onDoubleClicked: root.release()
    }

    Item {
        id: head

        x: Tokens.padding.large
        y: Tokens.padding.large
        width: parent.width - x * 2
        height: 32

        MaterialIcon {
            id: kind

            anchors.verticalCenter: parent.verticalCenter
            text: root.icon
            color: Colours.palette.m3primary
        }

        StyledText {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: kind.right
            anchors.leftMargin: Tokens.spacing.medium
            anchors.right: buttons.left
            anchors.rightMargin: Tokens.spacing.small
            elide: Text.ElideRight
            text: root.title
            font: Tokens.font.title.medium
        }

        Row {
            id: buttons

            anchors.right: parent.right
            spacing: 2

            // Only once it has been moved: let it choose its side again.
            Chip {
                visible: root.moved
                icon: "keep_off"
                base: "transparent"
                onClicked: root.release()
            }

            Chip {
                icon: root.folded ? "expand_more" : "expand_less"
                base: "transparent"
                onClicked: root.keep({
                    folded: !root.folded
                })
            }

            Chip {
                icon: "close"
                base: "transparent"
                onClicked: {
                    WidgetStore.selected = "";
                    WidgetStore.guide = "";
                }
            }
        }
    }

    Item {
        id: holder

        anchors.fill: parent
        anchors.margins: Tokens.padding.large
        anchors.topMargin: head.y + head.height + Tokens.spacing.medium
        clip: true
        opacity: root.folded ? 0 : 1
        visible: opacity > 0

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    // ── Its edges ────────────────────────────────────────────────────────────

    Grip {
        dx: -1
        x: -4
        y: root.headRoom
        width: 12
        height: parent.height - root.headRoom - 18
    }

    Grip {
        dx: 1
        x: parent.width - 8
        y: root.headRoom
        width: 12
        height: parent.height - root.headRoom - 18
    }

    Grip {
        dy: 1
        x: 18
        y: parent.height - 8
        width: parent.width - 36
        height: 12
    }

    Grip {
        dx: -1
        dy: 1
        x: -4
        y: parent.height - 18
        width: 22
        height: 22
    }

    Grip {
        dx: 1
        dy: 1
        x: parent.width - 18
        y: parent.height - 18
        width: 22
        height: 22
    }

    component Grip: MouseArea {
        id: grip

        // Which side it pulls: -1 left, 1 right, and 1 for the bottom.
        property int dx
        property int dy
        property point from
        property rect origin

        visible: !root.folded
        hoverEnabled: true
        preventStealing: true
        cursorShape: dx && dy ? dx > 0 ? Qt.SizeFDiagCursor : Qt.SizeBDiagCursor : dx ? Qt.SizeHorCursor : Qt.SizeVerCursor
        onPressed: event => {
            from = mapToItem(root.parent, event.x, event.y);
            origin = Qt.rect(root.x, root.y, root.width, root.height);
            root.held = true;
            root.keep({
                x: origin.x,
                y: origin.y
            });
        }
        onPositionChanged: event => {
            if (!pressed)
                return;
            const at = mapToItem(root.parent, event.x, event.y);
            const changes = {};
            if (dx) {
                const w = root.within(origin.width + dx * (at.x - from.x), root.minWidth, root.maxWidth);
                changes.w = w;
                changes.x = dx < 0 ? origin.x + origin.width - w : origin.x;
            }
            if (dy)
                changes.h = root.within(origin.height + at.y - from.y, 160, root.areaHeight - 8 - origin.y);
            root.keep(changes);
        }
        onReleased: root.held = false
        onCanceled: root.held = false

        // The corners show what they are; a side lights up under the pointer.
        Rectangle {
            anchors.centerIn: parent
            visible: !(grip.dx && grip.dy)
            width: grip.dx ? 4 : 48
            height: grip.dx ? 48 : 4
            radius: 2
            color: Colours.palette.m3primary
            opacity: grip.containsMouse || grip.pressed ? 1 : 0
            scale: grip.containsMouse || grip.pressed ? 1 : 0.3

            Behavior on opacity {
                Anim {
                    type: Anim.DefaultEffects
                }
            }

            Behavior on scale {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }

        MaterialIcon {
            anchors.centerIn: parent
            visible: grip.dx !== 0 && grip.dy !== 0
            text: "drag_handle"
            rotation: grip.dx * -45
            color: grip.containsMouse || grip.pressed ? Colours.palette.m3primary : Colours.palette.m3outline
            scale: grip.containsMouse || grip.pressed ? 1.2 : 0.8

            Behavior on scale {
                Anim {
                    type: Anim.FastSpatial
                }
            }
        }
    }
}
