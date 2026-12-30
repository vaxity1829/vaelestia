import QtQuick
import qs.modules.widgets

// Whatever the user types: a note, a greeting, a quote.
WidgetBase {
    id: root

    implicitWidth: Math.min(cfg.width * s, label.implicitWidth)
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
