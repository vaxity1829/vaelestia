pragma ComponentBehavior: Bound

// Quickshell.Widgets.ClippingWrapperRectangle: a rectangle whose children are
// clipped to its rounded shape. Qt's plain `clip` only cuts to the square
// bounds, so the children are composited through a rounded mask layer.
import QtQuick
import QtQuick.Effects

Rectangle {
    id: root

    default property alias content: content.data
    readonly property Item child: content.children[0] ?? null

    // As in Quickshell, the wrapper takes its child's size and the child fills it.
    implicitWidth: child?.implicitWidth ?? 0
    implicitHeight: child?.implicitHeight ?? 0

    onChildChanged: {
        if (child)
            child.anchors.fill = content;
    }

    Item {
        id: content

        anchors.fill: parent

        layer.enabled: root.radius > 0
        layer.effect: MultiEffect {
            maskEnabled: true
            maskSource: mask
        }
    }

    Item {
        id: mask

        anchors.fill: parent
        visible: false

        layer.enabled: true
        layer.smooth: true

        Rectangle {
            anchors.fill: parent
            radius: root.radius
            color: "black"
        }
    }
}
