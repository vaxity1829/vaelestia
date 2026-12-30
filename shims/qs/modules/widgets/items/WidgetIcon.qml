import QtQuick
import Caelestia.Config
import qs.components

// A Material symbol in a widget, at any size and smooth when stretched.
MaterialIcon {
    property real size: 14

    fontStyle: Tokens.font.icon.size(Math.max(1, size)).build()
    renderType: Text.QtRendering
    renderTypeQuality: Text.VeryHighRenderTypeQuality
}
