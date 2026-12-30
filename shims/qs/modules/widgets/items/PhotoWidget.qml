import QtQuick
import qs.components
import qs.services
import qs.modules.widgets

// A picture, animated ones included.
WidgetBase {
    id: root

    readonly property real own: picture.implicitWidth > 0 ? picture.implicitWidth / picture.implicitHeight : 4 / 3
    readonly property real ratio: cfg.shape === "circle" ? 1 : cfg.ratio === "own" ? own : Number(cfg.ratio) || 1

    // Widened or heightened it shows more of the picture one way, cropped, not
    // pulled out of shape.
    leastW: 40 * s
    leastH: 40 * s
    implicitWidth: roomW > 0 ? Math.max(leastW, roomW) : cfg.width * s
    implicitHeight: roomH > 0 ? Math.max(leastH, roomH) : cfg.width * s / ratio

    function url(path: string): url {
        return path ? Qt.url(`file:///${encodeURI(path.replace(/\\/g, "/").replace(/^\/+/, "")).replace(/#/g, "%23").replace(/\?/g, "%3F")}`) : "";
    }

    ClipRect {
        anchors.fill: parent
        radius: root.cfg.shape === "circle" ? width / 2 : root.cfg.shape === "square" ? 0 : root.cfg.radius * root.s

        AnimatedImage {
            id: picture

            anchors.fill: parent
            source: root.url(root.cfg.path)
            playing: root.live
            asynchronous: true
            fillMode: AnimatedImage.PreserveAspectCrop
            smooth: true
            mipmap: true
        }

        Rectangle {
            anchors.fill: parent
            visible: picture.status !== AnimatedImage.Ready
            color: Qt.alpha(Colours.palette.m3surfaceContainerHigh, 0.9)

            Column {
                anchors.centerIn: parent
                width: parent.width * 0.9
                spacing: 6 * root.s

                WidgetIcon {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "add_photo_alternate"
                    color: Colours.palette.m3primary
                    size: 30 * root.s
                }

                WidgetText {
                    width: parent.width
                    cfg: root.cfg
                    size: 13 * root.s
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: root.cfg.path ? "That picture can't be opened" : "Choose a picture in its settings"
                }
            }
        }
    }
}
