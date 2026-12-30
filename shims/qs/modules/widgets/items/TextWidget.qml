import QtQuick
import qs.modules.widgets

// Whatever the user types: a note, a greeting, a quote.
WidgetBase {
    id: root

    // Widened, the words have that much to run across; heightened, only the
    // padding grows.
    leastW: Math.min(label.implicitWidth, 40 * s)
    leastH: label.height
    implicitWidth: roomW > 0 ? Math.max(leastW, roomW) : Math.min(cfg.width * s, label.implicitWidth)
    implicitHeight: label.height

    WidgetText {
        id: label

        width: root.width
        cfg: root.cfg
        size: root.cfg.fontSize * root.s
        wrapMode: Text.Wrap
        horizontalAlignment: root.cfg.align === "left" ? Text.AlignLeft : root.cfg.align === "right" ? Text.AlignRight : Text.AlignHCenter
        text: root.cfg.text || (root.editing ? "Type something in its settings" : "")
        opacity: root.cfg.text ? 1 : 0.5
    }
}
