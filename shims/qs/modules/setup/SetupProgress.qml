import QtQuick
import Caelestia.Config
import qs.components

// A plain bar. A negative value means "no telling how far": a piece of it goes
// from end to end.
StyledRect {
    id: root

    property real value
    property color colour: "#ffb0ca"
    property color track: "#3c3235"
    property real sweep

    implicitHeight: 6
    radius: height / 2
    color: track
    clip: true

    StyledRect {
        x: root.value < 0 ? root.sweep * (root.width - width) : 0
        width: root.value < 0 ? root.width * 0.3 : Math.max(height, root.width * Math.min(1, root.value))
        height: parent.height
        radius: height / 2
        color: root.colour

        Behavior on width {
            Anim {
                type: Anim.DefaultEffects
            }
        }
    }

    SequentialAnimation on sweep {
        running: root.visible && root.value < 0
        loops: Animation.Infinite

        NumberAnimation {
            to: 1
            duration: 900
            easing.type: Easing.InOutSine
        }

        NumberAnimation {
            to: 0
            duration: 900
            easing.type: Easing.InOutSine
        }
    }
}
