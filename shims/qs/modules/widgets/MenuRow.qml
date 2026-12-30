import QtQuick
import Caelestia.Config
import qs.components
import qs.services

// One line of the desktop's menu.
StyledRect {
    id: root

    property string icon
    property string label
    property string hint
    property bool submenu
    property bool open // its submenu is showing
    property bool danger

    readonly property color ink: danger ? Colours.palette.m3error : open ? Colours.palette.m3onSecondaryContainer : Colours.palette.m3onSurface

    signal clicked
    signal entered

    // How far it has slid in: whole unless it is on its way.
    property real entrance: 1

    // One after another, by how far down it is.
    function arrive(): void {
        slide.stop();
        entrance = 0;
        wait.duration = Math.min(14, Math.round(y / Math.max(1, height))) * 18;
        slide.start();
    }

    opacity: Math.min(1, entrance)
    transform: Translate {
        x: (root.entrance - 1) * 16
    }

    Component.onCompleted: Qt.callLater(arrive)
    onVisibleChanged: {
        if (visible)
            Qt.callLater(arrive);
    }

    SequentialAnimation {
        id: slide

        PauseAnimation {
            id: wait
        }

        Anim {
            target: root
            property: "entrance"
            to: 1
            type: Anim.DefaultSpatial
        }
    }

    implicitWidth: 310 // room for a label and its hint
    implicitHeight: 38
    radius: Tokens.rounding.small
    color: open ? Colours.palette.m3secondaryContainer : "transparent"
    scale: touch.pressed ? 0.95 : 1

    Behavior on scale {
        Anim {
            type: Anim.FastSpatial
        }
    }

    StateLayer {
        id: touch

        color: root.ink
        onClicked: root.clicked()
        onEntered: root.entered()
    }

    MaterialIcon {
        id: symbol

        x: Tokens.padding.medium
        anchors.verticalCenter: parent.verticalCenter
        text: root.icon
        color: root.danger ? root.ink : Colours.palette.m3onSurfaceVariant
    }

    StyledText {
        anchors.verticalCenter: parent.verticalCenter
        anchors.left: symbol.right
        anchors.leftMargin: Tokens.spacing.medium
        text: root.label
        color: root.ink
    }

    StyledText {
        anchors.verticalCenter: parent.verticalCenter
        anchors.right: parent.right
        anchors.rightMargin: Tokens.padding.medium
        visible: !root.submenu
        text: root.hint
        color: Colours.palette.m3outline
        font: Tokens.font.label.small
    }

    MaterialIcon {
        anchors.verticalCenter: parent.verticalCenter
        anchors.right: parent.right
        anchors.rightMargin: Tokens.padding.small
        visible: root.submenu
        text: "chevron_right"
        color: root.ink
    }
}
