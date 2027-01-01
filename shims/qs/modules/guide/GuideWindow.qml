pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Wayland
import Caelestia.Config
import Vaelestia
import qs.components
import qs.components.containers
import qs.components.effects
import qs.services
import qs.modules.guide
import qs.modules.widgets

// The guide's window: over the whole screen, but only its card takes the mouse.
// The card is whole in the middle, and small in a corner while a step is tried.
StyledWindow {
    id: win

    readonly property bool folded: Guide.folded
    readonly property var step: Guide.step
    readonly property real fullWidth: Math.min(1000, width - 112)
    readonly property real fullHeight: Math.min(660, height - 48)
    readonly property real smallWidth: Math.min(392, width - 48)
    // How far it has been dragged from where it belongs.
    property real draggedX
    property real draggedY
    property bool placed

    readonly property real cardWidth: folded ? smallWidth : fullWidth
    readonly property real cardHeight: folded ? coach.implicitHeight : fullHeight
    // Small, it keeps to the corner away from what is being tried: right of the
    // bar, at the top, or at the foot when the top is what is tried.
    readonly property real homeX: folded ? 88 : (width - fullWidth) / 2
    readonly property real homeY: folded ? (step.low ? height - coach.implicitHeight - 40 : 36) : (height - fullHeight) / 2

    function drag(x: real, y: real): void {
        draggedX = Math.max(-homeX, Math.min(width - cardWidth - homeX, draggedX + x));
        draggedY = Math.max(-homeY, Math.min(height - cardHeight - homeY, draggedY + y));
    }

    name: "guide"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.exclusionMode: ExclusionMode.Ignore
    // Small, it never takes the keyboard from what is being tried.
    WlrLayershell.keyboardFocus: folded || Guide.closing ? WlrKeyboardFocus.None : WlrKeyboardFocus.OnDemand

    surfaceFormat.opaque: false

    anchors.top: true
    anchors.bottom: true
    anchors.left: true
    anchors.right: true

    mask: Region {
        x: card.x
        y: card.y
        width: card.width
        height: card.height
    }

    onFoldedChanged: {
        draggedX = 0;
        draggedY = 0;
    }
    // Where it first appears it has not travelled to.
    Component.onCompleted: Qt.callLater(() => placed = true)

    // The widgets' editor comes up over everything; the guide goes back on top.
    Connections {
        function onEditingChanged(): void {
            if (WidgetStore.editing)
                onTop.restart();
        }

        target: WidgetStore
    }

    Timer {
        id: onTop

        interval: 250
        onTriggered: win.stackOnTop()
    }

    BackdropBlur {
        anchors.fill: parent
        active: Colours.transparency.enabled && !Guide.closing
        shapes: [[card.x, card.y, card.width, card.height, card.radius]]
    }

    Item {
        id: lifted

        anchors.fill: parent
        opacity: Guide.closing || !win.placed ? 0 : 1

        Behavior on opacity {
            Anim {
                type: Anim.DefaultEffects
            }
        }

        Elevation {
            x: card.x
            y: card.y
            width: card.width
            height: card.height
            radius: card.radius
            level: 4
            scale: card.scale
        }

        StyledRect {
            id: card

            x: Math.round(win.homeX + win.draggedX)
            y: Math.round(win.homeY + win.draggedY)
            width: win.cardWidth
            height: win.cardHeight
            radius: Tokens.rounding.extraLarge
            color: Colours.tPalette.m3surfaceContainerLow
            clip: true
            scale: Guide.closing || !win.placed ? 0.94 : 1
            focus: !win.folded

            Keys.onRightPressed: Guide.forward()
            Keys.onReturnPressed: Guide.forward()
            Keys.onLeftPressed: Guide.go(Guide.index - 1)

            Behavior on x {
                enabled: win.placed && !mover.active

                Anim {}
            }

            Behavior on y {
                enabled: win.placed && !mover.active

                Anim {}
            }

            Behavior on width {
                enabled: win.placed

                Anim {}
            }

            Behavior on height {
                enabled: win.placed

                Anim {}
            }

            Behavior on scale {
                Anim {
                    type: Anim.FastSpatial
                }
            }

            GuideFull {
                width: win.fullWidth
                height: win.fullHeight
                radius: card.radius
                // Drawn only while it can be seen: its picture moves.
                live: !win.folded && !Guide.closing
                opacity: win.folded ? 0 : 1
                visible: opacity > 0

                Behavior on opacity {
                    Anim {
                        type: Anim.DefaultEffects
                    }
                }
            }

            GuideCoach {
                id: coach

                width: win.smallWidth
                opacity: win.folded ? 1 : 0
                visible: opacity > 0

                Behavior on opacity {
                    Anim {
                        type: Anim.DefaultEffects
                    }
                }
            }

            // Moved by its top strip, as Settings is; the close button is left
            // clear. Over no button: a drag handler can cancel a press under it.
            Item {
                width: card.width - 64
                height: win.folded ? 58 : 54

                DragHandler {
                    id: mover

                    property point last

                    target: null
                    onActiveChanged: last = Qt.point(0, 0)
                    onActiveTranslationChanged: {
                        if (!active)
                            return;
                        const now = activeTranslation;
                        win.drag(now.x - last.x, now.y - last.y);
                        last = Qt.point(now.x, now.y);
                    }
                }

                HoverHandler {
                    cursorShape: mover.active ? Qt.ClosedHandCursor : Qt.OpenHandCursor
                }
            }
        }
    }
}
