import QtQuick
import qs.components
import qs.services

// A knob to take hold of: a corner, a side, or one with a picture on it.
Rectangle {
    id: handle

    property point at
    property bool small
    property bool square
    // A short bar lying along a side, at that side's slant in degrees.
    property bool bar
    property real slant
    property string icon
    property int cursor: Qt.SizeAllCursor
    // Where the positions it reports are measured from.
    required property Item space

    property bool arrived

    signal grabbed(x: real, y: real)
    signal dragged(x: real, y: real, modifiers: int)
    signal dropped
    signal twice

    // Pops in, and swells under the pointer.
    scale: !arrived ? 0 : grip.pressed || grip.containsMouse ? 1.3 : 1
    Component.onCompleted: arrived = true

    Behavior on scale {
        Anim {
            type: Anim.FastSpatial
        }
    }

    Behavior on color {
        CAnim {}
    }

    x: at.x - width / 2
    y: at.y - height / 2
    width: icon ? 26 : bar ? 24 : small ? 11 : 17
    height: bar ? 9 : width
    rotation: slant
    radius: square ? 4 : height / 2
    color: grip.pressed || grip.containsMouse ? Colours.palette.m3primary : Colours.palette.m3surface
    border.color: Colours.palette.m3primary
    border.width: 2

    MaterialIcon {
        anchors.centerIn: parent
        visible: handle.icon !== ""
        text: handle.icon
        color: grip.pressed || grip.containsMouse ? Colours.palette.m3onPrimary : Colours.palette.m3primary
    }

    MouseArea {
        id: grip

        anchors.fill: parent
        anchors.margins: -7
        hoverEnabled: true
        preventStealing: true
        cursorShape: handle.cursor
        onPressed: event => {
            const p = mapToItem(handle.space, event.x, event.y);
            handle.grabbed(p.x, p.y);
        }
        onPositionChanged: event => {
            if (!pressed)
                return;
            const p = mapToItem(handle.space, event.x, event.y);
            handle.dragged(p.x, p.y, event.modifiers);
        }
        onReleased: handle.dropped()
        onCanceled: handle.dropped()
        onDoubleClicked: handle.twice()
    }
}
