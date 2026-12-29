pragma ComponentBehavior: Bound

// Quickshell.Widgets.IconImage: an image that can be sized through a single
// `implicitSize`. With implicitSize 0 it keeps the image's natural size.
import QtQuick

Item {
    id: root

    property alias source: image.source
    property alias asynchronous: image.asynchronous
    property alias fillMode: image.fillMode
    property alias sourceSize: image.sourceSize
    property alias mirror: image.mirror
    property alias mipmap: image.mipmap
    property alias status: image.status
    property alias progress: image.progress

    // Displayed size; 0 = the image's natural size.
    property real implicitSize: 0

    implicitWidth: implicitSize > 0 ? implicitSize : image.implicitWidth
    implicitHeight: implicitSize > 0 ? implicitSize : image.implicitHeight

    Image {
        id: image

        anchors.fill: parent
        fillMode: Image.PreserveAspectFit
        asynchronous: true
    }
}
