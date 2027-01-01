import QtQuick
import Caelestia.Config
import qs.components

// A Material symbol in a widget, at any size and smooth when stretched.
MaterialIcon {
    property real size: 14

    fontStyle: Tokens.font.icon.size(Math.max(1, size)).build()
    renderType: Text.QtRendering
    // The finest is kept for big ones: it costs some 30 MB more.
    renderTypeQuality: font.pixelSize > 44 ? Text.VeryHighRenderTypeQuality : Text.HighRenderTypeQuality
}
