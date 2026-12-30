pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import qs.components
import qs.services

// The marks of smart guides, on the screen: lines through what is level (dashed
// for the middle of the screen or a grid), bars across equal gaps and sizes
// with their lengths, and distances.
Item {
    id: root

    property var guides: []

    // The marks of these kinds, the measured ones with a tick across each end.
    function paths(kinds: var): var {
        const out = [];
        for (const g of guides) {
            if (!kinds.includes(g.kind))
                continue;
            out.push([Qt.point(g.x1, g.y1), Qt.point(g.x2, g.y2)]);
            if (g.label === "")
                continue;
            const length = Math.max(1, Math.hypot(g.x2 - g.x1, g.y2 - g.y1));
            const nx = -(g.y2 - g.y1) / length * 5;
            const ny = (g.x2 - g.x1) / length * 5;
            out.push([Qt.point(g.x1 - nx, g.y1 - ny), Qt.point(g.x1 + nx, g.y1 + ny)]);
            out.push([Qt.point(g.x2 - nx, g.y2 - ny), Qt.point(g.x2 + nx, g.y2 + ny)]);
        }
        return out;
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer

        ShapePath {
            strokeColor: Colours.palette.m3tertiary
            strokeWidth: 1.5
            fillColor: "transparent"

            PathMultiline {
                paths: root.paths(["line", "gap", "size"])
            }
        }

        ShapePath {
            strokeColor: Colours.palette.m3tertiary
            strokeWidth: 1
            strokeStyle: ShapePath.DashLine
            dashPattern: [6, 4]
            fillColor: "transparent"

            PathMultiline {
                paths: root.paths(["centre"])
            }
        }

        ShapePath {
            strokeColor: Colours.palette.m3primary
            strokeWidth: 1.5
            fillColor: "transparent"

            PathMultiline {
                paths: root.paths(["measure"])
            }
        }
    }

    Repeater {
        model: root.guides.filter(g => g.label !== "")

        Rectangle {
            id: tag

            required property var modelData
            readonly property bool measured: modelData.kind === "measure"
            readonly property real length: Math.max(1, Math.hypot(modelData.x2 - modelData.x1, modelData.y2 - modelData.y1))
            // Beside a short bar, not over it.
            readonly property real aside: length < 48 ? 15 : 0
            readonly property bool flat: Math.abs(modelData.x2 - modelData.x1) >= Math.abs(modelData.y2 - modelData.y1)

            x: Math.round((modelData.x1 + modelData.x2) / 2 - width / 2 + (flat ? 0 : aside + (aside ? width / 2 - 6 : 0)))
            y: Math.round((modelData.y1 + modelData.y2) / 2 - height / 2 - (flat ? aside : 0))
            width: text.implicitWidth + 10
            height: text.implicitHeight + 2
            radius: height / 2
            color: measured ? Colours.palette.m3primary : Colours.palette.m3tertiary

            StyledText {
                id: text

                anchors.centerIn: parent
                text: tag.modelData.label
                color: tag.measured ? Colours.palette.m3onPrimary : Colours.palette.m3onTertiary
                font.pointSize: 8
            }
        }
    }
}
