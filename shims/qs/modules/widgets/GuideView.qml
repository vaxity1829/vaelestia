pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import qs.components
import qs.services
import qs.modules.widgets

// A perspective grid as drawn: it unfolds from its middle, glides to a new
// shape, and folds away when it goes.
Item {
    id: root

    required property var guide
    property bool editing

    readonly property bool picked: editing && WidgetStore.guide === guide.uid
    readonly property bool wanted: !guide.leaving && guide.shown && (editing || guide.keep)
    property real presence: wanted ? 1 : 0

    // Its corners as fractions of the screen: the ones it is leaving, and how
    // far it has got towards the ones it has.
    property var from: null
    property real morph: 1
    property var to: guide.corners
    readonly property var quad: {
        const a = from ?? to;
        return to.map((p, i) => [(a[i][0] + (p[0] - a[i][0]) * morph) * width, (a[i][1] + (p[1] - a[i][1]) * morph) * height]);
    }
    readonly property var shown: quad.map(p => Qt.point(p[0], p[1]))
    readonly property var m: Quad.unitToQuad(quad)
    readonly property color ink: WidgetStyle.colour(guide.colour)

    function at(u: real, v: real): point {
        const p = Quad.apply(m, u, v);
        return Qt.point(p[0], p[1]);
    }

    // Folded up at the middle of the given corners.
    function folded(points: var): var {
        const x = points.reduce((sum, p) => sum + p[0], 0) / 4;
        const y = points.reduce((sum, p) => sum + p[1], 0) / 4;
        return points.map(p => [x + (p[0] - x) * 0.3, y + (p[1] - y) * 0.3]);
    }

    function glide(start: var): void {
        reshape.stop();
        from = start;
        morph = 0;
        reshape.start();
    }

    // The straight lines of one set, across the cells or down them. Past the
    // grid they stop short of the horizon.
    function lines(cells: int, down: bool, far: bool): var {
        const out = [];
        for (let i = 0; i <= cells; ++i) {
            const t = i / cells;
            let low = far ? -4 : 0;
            let high = far ? 5 : 1;
            const fixed = down ? m[7] * t : m[6] * t;
            const along = down ? m[6] : m[7];
            if (Math.abs(along) > 1e-9) {
                const limit = (0.15 - 1 - fixed) / along;
                if (along > 0)
                    low = Math.max(low, limit);
                else
                    high = Math.min(high, limit);
            }
            if (low < high)
                out.push(down ? [at(low, t), at(high, t)] : [at(t, low), at(t, high)]);
        }
        return out;
    }

    readonly property var inner: {
        if (guide.style === "outline")
            return [];
        if (guide.style === "dots") {
            const out = [];
            for (let i = 0; i <= guide.cols; ++i) {
                for (let j = 0; j <= guide.rows; ++j) {
                    const p = at(i / guide.cols, j / guide.rows);
                    out.push([p, Qt.point(p.x + 0.1, p.y)]);
                }
            }
            return out;
        }
        return lines(guide.cols, false, false).concat(lines(guide.rows, true, false));
    }
    readonly property var outer: guide.extend && guide.style !== "dots" ? lines(guide.cols, false, true).concat(lines(guide.rows, true, true)) : []

    anchors.fill: parent
    opacity: Math.max(0, Math.min(1, presence))
    visible: opacity > 0.001

    Component.onCompleted: {
        to = guide.corners;
        glide(folded(to));
    }

    onWantedChanged: {
        if (wanted)
            glide(folded(to));
    }

    Behavior on presence {
        Anim {
            type: Anim.DefaultEffects
        }
    }

    Connections {
        function onCornersChanged(): void {
            const now = root.quad.map(p => [p[0] / root.width, p[1] / root.height]);
            root.to = root.guide.corners;
            reshape.stop();
            // Pulled by hand it follows; a preset glides.
            if (WidgetStore.busy) {
                root.morph = 1;
                root.from = null;
            } else {
                root.glide(now);
            }
        }

        function onLeavingChanged(): void {
            if (root.guide.leaving) {
                const now = root.to;
                root.to = root.folded(now);
                root.glide(now);
            }
        }

        target: root.guide
    }

    Anim {
        id: reshape

        target: root
        property: "morph"
        from: 0
        to: 1
        type: Anim.DefaultSpatial
    }

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        opacity: root.picked ? Math.min(1, root.guide.strength + 0.25) : root.guide.strength

        // Where its lines run on to.
        ShapePath {
            strokeColor: Qt.alpha(root.ink, 0.35)
            strokeWidth: root.guide.line
            fillColor: "transparent"

            PathMultiline {
                paths: root.outer
            }
        }

        ShapePath {
            strokeColor: root.ink
            strokeWidth: root.guide.style === "dots" ? root.guide.line * 3 : root.guide.line
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap

            PathMultiline {
                paths: root.inner
            }
        }

        ShapePath {
            strokeColor: root.ink
            strokeWidth: root.guide.line + (root.picked ? 1.5 : 0.5)
            fillColor: root.picked ? Qt.alpha(root.ink, 0.06) : "transparent"
            joinStyle: ShapePath.RoundJoin

            PathPolyline {
                path: [root.shown[0], root.shown[1], root.shown[2], root.shown[3], root.shown[0]]
            }
        }
    }
}
