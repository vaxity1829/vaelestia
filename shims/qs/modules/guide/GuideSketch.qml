pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.services

// A small screen on which the step's thing happens, over and over, in the
// shell's own colours. `t` runs from 0 to 1 once a round and everything is
// placed from it.
Item {
    id: root

    required property string scene
    property bool playing: true
    property real t

    readonly property var pal: Colours.palette
    // The part of the little screen inside the shell's frame.
    readonly property real wide: 446
    readonly property real tall: 258

    function part(from: real, to: real): real {
        const x = Math.max(0, Math.min(1, (t - from) / (to - from)));
        return x * x * (3 - 2 * x);
    }

    // With the little overshoot the panels have.
    function spring(from: real, to: real): real {
        const x = Math.max(0, Math.min(1, (t - from) / (to - from))) - 1;
        return 1 + 2.4 * x * x * x + 1.4 * x * x;
    }

    // Comes, stays, goes.
    function shown(from: real, to: real): real {
        return spring(from, to) - part(0.86, 0.96);
    }

    function mix(a: color, b: color, by: real): color {
        return Qt.rgba(a.r + (b.r - a.r) * by, a.g + (b.g - a.g) * by, a.b + (b.b - a.b) * by, 1);
    }

    // The colours scene goes round three wallpapers.
    readonly property color accent: {
        if (scene !== "colours")
            return pal.m3primary;
        const first = pal.m3primary;
        const second = Qt.hsla(0.07, 0.75, 0.68, 1);
        const third = Qt.hsla(0.4, 0.45, 0.62, 1);
        return mix(mix(mix(first, second, part(0.28, 0.36)), third, part(0.58, 0.66)), first, part(0.9, 0.98));
    }

    onSceneChanged: round.restart()

    NumberAnimation {
        id: round

        target: root
        property: "t"
        from: 0
        to: 1
        duration: 4600
        loops: Animation.Infinite
        running: root.playing
    }

    Item {
        id: screen

        anchors.centerIn: parent
        width: 480
        height: 270
        scale: Math.min(root.width / width, root.height / height)

        // The wallpaper.
        Rectangle {
            anchors.fill: parent
            radius: 16
            gradient: Gradient {
                GradientStop {
                    position: 0
                    color: root.mix(root.pal.m3surfaceContainerHighest, root.accent, 0.45)
                }
                GradientStop {
                    position: 1
                    color: root.mix(root.pal.m3surfaceContainerLowest, root.accent, 0.12)
                }
            }
        }

        // The shell's frame and bar.
        Rectangle {
            anchors.fill: parent
            radius: 16
            color: "transparent"
            border.width: 6
            border.color: root.pal.m3surfaceContainer
        }

        Rectangle {
            width: 28
            height: parent.height
            radius: 12
            color: root.pal.m3surfaceContainer

            Rectangle {
                x: 9
                y: 12
                width: 10
                height: 10
                radius: 5
                color: root.accent
            }

            Repeater {
                model: 3

                Rectangle {
                    required property int index

                    x: 11
                    y: 34 + index * 13
                    width: 6
                    height: 6
                    radius: 3
                    color: root.pal.m3outline
                }
            }

            // The workspace in use.
            Rectangle {
                x: 10
                y: 33 + (root.scene === "workspaces" ? 13 * (root.part(0.28, 0.42) - root.part(0.7, 0.84)) : 0)
                width: 8
                height: 8
                radius: 4
                color: root.accent
            }

            Rectangle {
                x: 8
                y: parent.height - 42
                width: 12
                height: 30
                radius: 6
                color: root.pal.m3surfaceContainerHighest
            }
        }

        Item {
            id: area

            x: 28
            y: 6
            width: root.wide
            height: root.tall
            clip: true

            Loader {
                anchors.fill: parent
                sourceComponent: {
                    switch (root.scene) {
                    case "launcher":
                        return launcher;
                    case "dashboard":
                        return dashboard;
                    case "sidebar":
                        return sidebar;
                    case "sound":
                        return sound;
                    case "dock":
                        return dock;
                    case "workspaces":
                        return workspaces;
                    case "tiling":
                        return tiling;
                    case "widgets":
                        return widgets;
                    case "colours":
                        return colours;
                    case "settings":
                        return settings;
                    case "power":
                        return power;
                    default:
                        return null;
                    }
                }
            }
        }
    }

    // ── Pieces ──────────────────────────────────────────────────────────────

    component Panel: Rectangle {
        radius: 14
        color: root.pal.m3surfaceContainer
    }

    component Tile: Rectangle {
        radius: 8
        color: root.pal.m3surfaceContainerHighest
    }

    component Line: Rectangle {
        height: 5
        radius: 2.5
        color: root.pal.m3outline
    }

    component Dab: Rectangle {
        radius: width / 2
        color: root.accent
    }

    component Win: Rectangle {
        property bool current

        radius: 9
        color: root.pal.m3surface
        border.width: current ? 2 : 0
        border.color: root.accent

        Line {
            x: 10
            y: 10
            width: Math.min(46, parent.width - 20)
        }

        Line {
            x: 10
            y: 24
            width: parent.width - 20
            opacity: 0.4
        }

        Line {
            x: 10
            y: 35
            width: (parent.width - 20) * 0.7
            opacity: 0.4
        }
    }

    component Pointer: MaterialIcon {
        z: 10
        text: "arrow_selector_tool"
        fill: 1
        color: root.pal.m3onSurface
        style: Text.Outline
        styleColor: root.pal.m3surface
    }

    component Key: Rectangle {
        property alias text: label.text

        width: label.implicitWidth + 18
        height: 22
        radius: 6
        color: root.pal.m3secondaryContainer

        StyledText {
            id: label

            anchors.centerIn: parent
            color: root.pal.m3onSecondaryContainer
            font: Tokens.font.label.medium
        }
    }

    // ── Scenes ──────────────────────────────────────────────────────────────

    Component {
        id: launcher

        Item {
            Key {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 40
                text: "Win"
                scale: 1 - 0.18 * (root.part(0.08, 0.14) - root.part(0.16, 0.24))
            }

            Panel {
                x: (parent.width - width) / 2
                y: parent.height - height * root.shown(0.2, 0.4)
                width: 210
                height: 158

                Repeater {
                    model: 4

                    Tile {
                        id: app

                        required property int index

                        x: 10
                        y: 10 + index * 27
                        width: 190
                        height: 23
                        color: index === 0 ? root.pal.m3secondaryContainer : "transparent"
                        opacity: root.part(0.3 + index * 0.04, 0.4 + index * 0.04)

                        Dab {
                            x: 6
                            y: 4
                            width: 15
                            height: 15
                            opacity: 1 - app.index * 0.18
                        }

                        Line {
                            x: 28
                            y: 9
                            width: 110 - app.index * 16
                        }
                    }
                }

                Tile {
                    x: 10
                    y: 124
                    width: 190
                    height: 24
                    radius: 12

                    // Typing.
                    Line {
                        x: 12
                        y: 10
                        width: 56 * root.part(0.45, 0.65)
                        color: root.pal.m3onSurface
                    }
                }
            }
        }
    }

    Component {
        id: dashboard

        Item {
            Pointer {
                x: 220
                y: 150 - 150 * root.part(0.06, 0.28)
            }

            Panel {
                x: (parent.width - width) / 2
                y: -height + height * root.shown(0.28, 0.48)
                width: 296
                height: 112

                Tile {
                    x: 10
                    y: 10
                    width: 78
                    height: 92

                    Dab {
                        x: 12
                        y: 14
                        width: 22
                        height: 22
                        color: root.pal.m3tertiary
                    }

                    Line {
                        x: 12
                        y: 50
                        width: 50
                    }

                    Line {
                        x: 12
                        y: 64
                        width: 34
                        opacity: 0.5
                    }
                }

                Tile {
                    x: 96
                    y: 10
                    width: 104
                    height: 92

                    Grid {
                        anchors.centerIn: parent
                        columns: 7
                        spacing: 7

                        Repeater {
                            model: 35

                            Rectangle {
                                required property int index

                                width: 6
                                height: 6
                                radius: 3
                                color: index === 16 ? root.accent : root.pal.m3outlineVariant
                            }
                        }
                    }
                }

                Tile {
                    x: 208
                    y: 10
                    width: 78
                    height: 92

                    Dab {
                        x: 19
                        y: 10
                        width: 40
                        height: 40
                        color: root.pal.m3secondaryContainer
                    }

                    Line {
                        x: 14
                        y: 60
                        width: 50
                    }

                    Line {
                        x: 14
                        y: 76
                        width: 50 * root.part(0.45, 0.85)
                        color: root.accent
                    }
                }
            }
        }
    }

    Component {
        id: sidebar

        Item {
            Panel {
                x: parent.width - width * root.shown(0.14, 0.34)
                width: 150
                height: parent.height

                Repeater {
                    model: 3

                    Tile {
                        required property int index

                        x: 10 + 40 * (1 - root.part(0.3 + index * 0.1, 0.42 + index * 0.1))
                        y: 10 + index * 52
                        width: 130
                        height: 44
                        opacity: root.part(0.3 + index * 0.1, 0.42 + index * 0.1)

                        Dab {
                            x: 8
                            y: 12
                            width: 20
                            height: 20
                        }

                        Line {
                            x: 36
                            y: 13
                            width: 70
                        }

                        Line {
                            x: 36
                            y: 26
                            width: 84
                            opacity: 0.4
                        }
                    }
                }

                Repeater {
                    model: 4

                    Rectangle {
                        required property int index

                        x: 10 + index * 34
                        y: parent.height - 40
                        width: 28
                        height: 28
                        radius: on ? 9 : 14
                        color: on ? root.accent : root.pal.m3surfaceContainerHighest

                        readonly property bool on: index === 0 || (index === 2 && root.t > 0.66)
                    }
                }
            }
        }
    }

    Component {
        id: sound

        Item {
            Pointer {
                x: 220 + 208 * root.part(0.06, 0.3)
                y: 120
            }

            Panel {
                x: parent.width - width * root.shown(0.28, 0.46)
                y: (parent.height - height) / 2
                width: 44
                height: 168

                Repeater {
                    model: 2

                    Tile {
                        required property int index
                        readonly property real level: index === 0 ? 0.3 + 0.5 * root.part(0.5, 0.72) : 0.65

                        x: 12
                        y: 12 + index * 76
                        width: 20
                        height: 68
                        radius: 10

                        Rectangle {
                            y: parent.height - height
                            width: parent.width
                            height: Math.max(width, parent.height * parent.level)
                            radius: 10
                            color: root.accent
                        }

                        MaterialIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            scale: 0.7
                            text: parent.index === 0 ? "volume_up" : "brightness_6"
                            color: root.pal.m3onPrimary
                        }
                    }
                }
            }
        }
    }

    Component {
        id: dock

        Item {
            id: bar

            readonly property real px: 220 - 40 * root.part(0.1, 0.3) + 100 * root.part(0.46, 0.76)

            Win {
                x: 14
                y: 14
                width: 204
                height: 190
            }

            Win {
                current: true
                x: 228
                y: 14
                width: 204
                height: 190
            }

            Pointer {
                x: bar.px
                y: 130 + 110 * root.part(0.06, 0.3)
            }

            Panel {
                x: (parent.width - width) / 2
                y: parent.height - (height + 4) * root.shown(0.28, 0.46)
                width: 176
                height: 38

                Repeater {
                    model: 4

                    Rectangle {
                        required property int index
                        // As the real one does: largest under the pointer.
                        readonly property real near: Math.max(0, 1 - Math.abs(bar.px - (135 + 20 + index * 40)) / 60)
                        readonly property real side: 24 * (1 + 0.6 * near * root.part(0.3, 0.46))

                        x: 16 + index * 40 + 12 - side / 2
                        y: parent.height - 7 - side
                        width: side
                        height: side
                        radius: 7
                        color: [root.accent, root.pal.m3tertiary, root.pal.m3secondary, root.pal.m3primaryContainer][index]
                    }
                }
            }
        }
    }

    Component {
        id: workspaces

        Item {
            id: spaces

            readonly property real at: root.part(0.28, 0.42) - root.part(0.7, 0.84)

            Win {
                current: true
                x: 10 - spaces.at * spaces.width
                y: 10
                width: 208
                height: parent.height - 20
            }

            Win {
                x: 228 - spaces.at * spaces.width
                y: 10
                width: 208
                height: parent.height - 20
            }

            Win {
                current: true
                x: 10 + (1 - spaces.at) * spaces.width
                y: 10
                width: parent.width - 20
                height: parent.height - 20
            }

            Row {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 100
                spacing: 5
                opacity: root.part(0.14, 0.22) - root.part(0.46, 0.54) + root.part(0.58, 0.66) - root.part(0.88, 0.96)

                Key {
                    text: "Win"
                }

                Key {
                    text: root.t < 0.55 ? "2" : "1"
                }
            }
        }
    }

    Component {
        id: tiling

        Item {
            id: tiles

            readonly property real two: root.part(0.18, 0.32) - root.part(0.86, 0.96)
            readonly property real three: root.part(0.46, 0.6) - root.part(0.78, 0.88)
            readonly property real aw: width - 16 - two * (width - 16) / 2

            Win {
                current: tiles.two < 0.5
                x: 8
                y: 8
                width: tiles.aw
                height: tiles.height - 16
            }

            Win {
                current: tiles.two >= 0.5 && tiles.three < 0.5
                x: 16 + tiles.aw
                y: 8
                width: Math.max(0, tiles.width - x - 8)
                height: tiles.height - 16 - tiles.three * (tiles.height - 16) / 2
                visible: width > 24
                opacity: tiles.two
            }

            Win {
                current: tiles.three >= 0.5
                x: 16 + tiles.aw
                y: tiles.height - 8 - height
                width: Math.max(0, tiles.width - x - 8)
                height: Math.max(0, tiles.three * (tiles.height - 16) / 2 - 8)
                visible: height > 24
                opacity: tiles.three
            }
        }
    }

    Component {
        id: widgets

        Item {
            id: desk

            readonly property real drag: root.part(0.62, 0.76)
            readonly property real gone: root.part(0.92, 1)

            // The right click.
            Rectangle {
                readonly property real ring: root.part(0.2, 0.3)

                x: 200 - width / 2
                y: 70 - height / 2
                width: 40 * ring
                height: width
                radius: width / 2
                color: "transparent"
                border.width: 2
                border.color: root.pal.m3onSurface
                opacity: ring < 1 ? ring : 0
            }

            Panel {
                x: 206
                y: 74
                width: 118
                height: 92
                radius: 10
                transformOrigin: Item.TopLeft
                scale: 0.7 + 0.3 * root.spring(0.22, 0.32)
                opacity: root.part(0.22, 0.28) - root.part(0.42, 0.46)

                Repeater {
                    model: 3

                    Tile {
                        required property int index

                        x: 6
                        y: 8 + index * 27
                        width: 106
                        height: 23
                        color: index === 0 && root.t > 0.34 ? root.pal.m3secondaryContainer : "transparent"

                        Dab {
                            x: 7
                            y: 7
                            width: 9
                            height: 9
                        }

                        Line {
                            x: 24
                            y: 9
                            width: 62 - parent.index * 12
                        }
                    }
                }
            }

            // A clock, then dragged to the corner.
            Panel {
                x: 178 - 158 * desk.drag
                y: 88 - 68 * desk.drag
                width: 128
                height: 64
                scale: root.spring(0.46, 0.56)
                opacity: root.part(0.46, 0.5) - desk.gone

                StyledText {
                    anchors.centerIn: parent
                    text: "12:45"
                    color: root.accent
                    font: Tokens.font.headline.medium
                }
            }

            // One laid along a wall.
            Panel {
                x: 318
                y: 60
                width: 104
                height: 110
                opacity: root.part(0.78, 0.86) - desk.gone
                transform: Rotation {
                    origin.x: 52
                    origin.y: 55
                    axis.x: 0
                    axis.y: 1
                    axis.z: 0
                    angle: -42 * root.part(0.8, 0.9)
                }

                Grid {
                    anchors.centerIn: parent
                    columns: 5
                    spacing: 10

                    Repeater {
                        model: 25

                        Rectangle {
                            required property int index

                            width: 7
                            height: 7
                            radius: 3.5
                            color: index === 12 ? root.accent : root.pal.m3outline
                        }
                    }
                }
            }

            Pointer {
                x: t1 + t2 + t3
                y: u1 + u2 + u3

                readonly property real t1: 120 + 80 * root.part(0.04, 0.2)
                readonly property real u1: 150 - 80 * root.part(0.04, 0.2)
                readonly property real t2: 40 * (root.part(0.3, 0.38) - root.part(0.5, 0.6))
                readonly property real u2: 22 * (root.part(0.3, 0.38) - root.part(0.5, 0.6)) + 46 * root.part(0.5, 0.6)
                readonly property real t3: -158 * desk.drag
                readonly property real u3: -68 * desk.drag
            }
        }
    }

    Component {
        id: colours

        Item {
            id: paint

            readonly property int pick: root.t < 0.32 || root.t > 0.94 ? 0 : root.t < 0.62 ? 1 : 2

            Win {
                current: true
                x: 40
                y: 20
                width: 190
                height: 130
            }

            Panel {
                x: 248
                y: 20
                width: 158
                height: 130
                color: root.mix(root.pal.m3surfaceContainer, root.accent, 0.14)

                Repeater {
                    model: 3

                    Rectangle {
                        required property int index

                        x: 14
                        y: 16 + index * 36
                        width: 130 - index * 24
                        height: 26
                        radius: 13
                        color: root.mix(root.pal.m3surfaceContainer, root.accent, 1 - index * 0.32)
                    }
                }
            }

            // The wallpapers to choose from.
            Panel {
                x: (parent.width - width) / 2
                y: parent.height - height - 10
                width: 252
                height: 72

                Repeater {
                    model: [root.pal.m3primary, Qt.hsla(0.07, 0.75, 0.68, 1), Qt.hsla(0.4, 0.45, 0.62, 1)]

                    Rectangle {
                        id: thumb

                        required property int index
                        required property color modelData

                        x: 10 + index * 80
                        y: 10
                        width: 72
                        height: 52
                        radius: 10
                        scale: paint.pick === index ? 1.08 : 0.92
                        border.width: paint.pick === index ? 2 : 0
                        border.color: root.pal.m3onSurface
                        gradient: Gradient {
                            GradientStop {
                                position: 0
                                color: thumb.modelData
                            }
                            GradientStop {
                                position: 1
                                color: root.mix(root.pal.m3surfaceContainerLowest, thumb.modelData, 0.25)
                            }
                        }

                        Behavior on scale {
                            Anim {
                                type: Anim.FastSpatial
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: settings

        Item {
            Panel {
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2
                width: 310
                height: 200
                scale: 0.6 + 0.4 * root.spring(0.1, 0.3) - 0.1 * root.part(0.9, 0.98)
                opacity: root.part(0.1, 0.18) - root.part(0.9, 0.98)

                Repeater {
                    model: 5

                    Tile {
                        required property int index

                        x: 10
                        y: 12 + index * 36
                        width: 86
                        height: 30
                        radius: index === 1 ? 15 : 8
                        color: index === 1 ? root.pal.m3secondaryContainer : root.pal.m3surfaceContainerHighest

                        Dab {
                            x: 9
                            y: 10
                            width: 10
                            height: 10
                        }

                        Line {
                            x: 28
                            y: 13
                            width: 42
                        }
                    }
                }

                Rectangle {
                    x: 108
                    y: 10
                    width: 192
                    height: 180
                    radius: 12
                    color: root.pal.m3surface

                    Repeater {
                        model: 4

                        Tile {
                            id: row

                            required property int index
                            readonly property bool on: index === 0 || (index === 1 && root.t > 0.46) || (index === 2 && root.t > 0.68)

                            x: 10
                            y: 12 + index * 40
                            width: 172
                            height: 34

                            Line {
                                x: 12
                                y: 15
                                width: 74 - row.index * 8
                            }

                            Rectangle {
                                x: 128
                                y: 8
                                width: 34
                                height: 18
                                radius: 9
                                color: row.on ? root.accent : root.pal.m3outlineVariant

                                Rectangle {
                                    x: row.on ? 19 : 3
                                    y: 3
                                    width: 12
                                    height: 12
                                    radius: 6
                                    color: row.on ? root.pal.m3onPrimary : root.pal.m3outline

                                    Behavior on x {
                                        Anim {
                                            type: Anim.FastSpatial
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            Pointer {
                x: 280 + 60 * (1 - root.part(0.3, 0.42))
                y: 82 + 40 * root.part(0.56, 0.66)
                opacity: root.part(0.28, 0.34) - root.part(0.86, 0.92)
            }
        }
    }

    Component {
        id: power

        Item {
            Pointer {
                x: 220 + 206 * root.part(0.06, 0.28) - 20 * root.part(0.5, 0.64)
                y: 120 - 42 * root.part(0.5, 0.64)
            }

            Panel {
                x: parent.width - width * root.shown(0.26, 0.44)
                y: (parent.height - height) / 2
                width: 60
                height: 212

                Repeater {
                    model: ["logout", "power_settings_new", "bedtime", "cached"]

                    Rectangle {
                        required property int index
                        required property string modelData

                        x: 9
                        y: 10 + index * 50
                        width: 42
                        height: 42
                        radius: 14
                        color: index === 1 && root.t > 0.62 ? root.accent : root.pal.m3surfaceContainerHighest

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: parent.modelData
                            color: parent.index === 1 && root.t > 0.62 ? root.pal.m3onPrimary : root.pal.m3onSurface
                        }
                    }
                }
            }
        }
    }
}
