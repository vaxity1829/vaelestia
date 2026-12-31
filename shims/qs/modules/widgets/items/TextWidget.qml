import QtQuick
import qs.modules.widgets

// Whatever the user types: a note, a greeting, a quote.
WidgetBase {
    id: root

    // Widened, the words have that much to run across; heightened, only the
    // padding grows.
    // No narrower than its longest word, which would come apart into letters.
    leastW: Math.min(label.implicitWidth, Math.ceil(words.contentWidth))
    leastH: label.height
    implicitWidth: roomW > 0 ? Math.max(leastW, roomW) : Math.min(cfg.width * s, label.implicitWidth)
    implicitHeight: label.height

    // Never seen: with no room at all, only breaking between words, it comes
    // out exactly as wide as the longest of them.
    WidgetText {
        id: words

        visible: false
        width: 1
        cfg: label.cfg
        size: label.size
        wrapMode: Text.WordWrap
        text: label.text
    }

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
