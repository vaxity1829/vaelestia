import QtQuick
import qs.modules.widgets

// Text in a widget. Drawn from distance fields, so that it stays smooth when the
// widget is stretched.
Text {
    property var cfg
    property string face: WidgetStyle.family(cfg?.font, WidgetStyle.sans)
    property real size: 14
    property int weight: cfg?.weight ?? 500

    renderType: Text.QtRendering
    renderTypeQuality: Text.VeryHighRenderTypeQuality
    textFormat: Text.PlainText
    color: WidgetStyle.colour(cfg?.textColour ?? "onSurface")

    font.family: face
    font.pixelSize: Math.max(1, Math.round(size))
    font.weight: weight
    font.italic: cfg?.italic ?? false
    font.variableAxes: ({
            "wght": weight
        })
    font.features: ({
            "tnum": 1
        })
}
