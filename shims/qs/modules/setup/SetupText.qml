import QtQuick
import Caelestia.Config

Text {
    required property var theme

    color: theme.m3onSurface
    font: Tokens.font.body.medium
    textFormat: Text.PlainText
    renderType: Text.NativeRendering
}
