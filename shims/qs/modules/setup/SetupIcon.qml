import QtQuick
import Caelestia.Config

// A Material Symbol, by name.
SetupText {
    property real fill
    property int size: 18

    font: Tokens.font.icon.size(size).fill(fill.toFixed(1)).build()
}
