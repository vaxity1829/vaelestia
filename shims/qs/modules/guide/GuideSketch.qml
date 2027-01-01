pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import qs.components
import qs.services

// A small screen on which a pointer does the step's thing, over and over, in the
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

    // What the pointer does in each picture. `path` is [when, x, y, held] on the
    // 480 x 270 screen, held being "left", "right" or "scroll". `say` is the
    // line under or over it from a time on, and `glow` is [from, to, x, y, w, h]
    // for the place to push the pointer into.
    readonly property var scripts: ({
            launcher: {
                ms: 6000,
                path: [[0, 200, 150], [0.06, 200, 150], [0.2, 14, 17], [0.23, 14, 17, "left"], [0.27, 14, 17], [0.48, 14, 17], [0.62, 251, 127], [0.66, 251, 127, "left"], [0.7, 251, 127], [0.88, 251, 127], [1, 200, 150]],
                say: [[0, "Click the logo"], [0.44, "Click an app, or type to find one"], [0.76, "There it is"]]
            },
            dashboard: {
                ms: 5600,
                capY: 238,
                path: [[0, 240, 170], [0.08, 240, 170], [0.3, 251, 2], [0.46, 251, 2], [0.58, 300, 54], [0.7, 300, 54], [0.84, 330, 190], [0.9, 330, 190], [1, 240, 170]],
                say: [[0, "Push the pointer to the top edge"], [0.46, "It stays while you are in it"], [0.72, "Move away and it goes"]],
                glow: [[0.14, 0.48, 156, 0, 190, 6]]
            },
            sidebar: {
                ms: 8400,
                capX: -40,
                path: [[0, 250, 150], [0.04, 250, 150], [0.15, 477, 56], [0.18, 477, 56, "left"], [0.32, 356, 56, "left"], [0.35, 356, 56], [0.46, 356, 56], [0.52, 200, 150], [0.54, 200, 150, "left"], [0.57, 200, 150], [0.62, 200, 150], [0.72, 476, 266], [0.79, 476, 266], [0.84, 370, 238], [0.86, 370, 238, "left"], [0.89, 370, 238], [1, 250, 150]],
                say: [[0, "Press on the right edge and drag left"], [0.35, "Notifications and quick switches"], [0.5, "Click outside to close"], [0.62, "Bottom right corner: the switches alone"]],
                glow: [[0.06, 0.3, 474, 14, 6, 90], [0.64, 0.82, 452, 244, 26, 26]]
            },
            sound: {
                ms: 6400,
                path: [[0, 240, 150], [0.06, 240, 150], [0.22, 477, 135], [0.38, 477, 135], [0.47, 452, 118], [0.5, 452, 118, "left"], [0.68, 452, 78, "left"], [0.71, 452, 78], [0.78, 452, 78], [0.88, 320, 150], [1, 240, 150]],
                say: [[0, "Rest the pointer on the right edge"], [0.42, "Drag a slider"]],
                glow: [[0.1, 0.38, 474, 78, 6, 114]]
            },
            dock: {
                ms: 7800,
                path: [[0, 240, 120], [0.06, 240, 120], [0.18, 251, 266], [0.28, 251, 266], [0.42, 271, 241], [0.46, 271, 241, "left"], [0.5, 271, 241], [0.64, 271, 241], [0.7, 231, 241], [0.73, 231, 241, "right"], [0.77, 231, 241], [0.9, 262, 206], [1, 240, 120]],
                say: [[0, "Push the pointer to the bottom edge"], [0.34, "Click an icon to minimise or bring back"], [0.66, "Right-click an icon for more"]],
                glow: [[0.08, 0.3, 156, 264, 190, 6]]
            },
            workspaces: {
                ms: 6800,
                path: [[0, 190, 160], [0.08, 190, 160], [0.2, 14, 50], [0.23, 14, 50, "left"], [0.27, 14, 50], [0.54, 14, 50], [0.58, 14, 50, "scroll"], [0.68, 14, 50], [0.82, 14, 50], [0.94, 190, 160], [1, 190, 160]],
                say: [[0, "Click a workspace on the bar"], [0.48, "Or scroll the wheel over them"]]
            },
            tiling: {
                ms: 9000,
                capY: 238,
                path: [[0, 200, 150], [0.04, 200, 150], [0.12, 110, 26], [0.15, 110, 26, "left"], [0.34, 370, 44, "left"], [0.37, 370, 44], [0.46, 251, 135], [0.49, 251, 135, "left"], [0.59, 320, 135, "left"], [0.69, 251, 135, "left"], [0.72, 251, 135], [0.79, 370, 26], [0.81, 370, 26, "left"], [0.93, 151, 40, "left"], [0.95, 151, 40], [1, 200, 150]],
                say: [[0, "Drag a window by its title bar"], [0.3, "The others make room"], [0.43, "Drag the edge between two to resize"], [0.75, "Drag it back the same way"]]
            },
            widgets: {
                ms: 7400,
                capY: 238,
                path: [[0, 150, 190], [0.06, 150, 190], [0.18, 228, 80], [0.2, 228, 80, "right"], [0.25, 228, 80], [0.35, 292, 99], [0.37, 292, 99, "left"], [0.41, 292, 99], [0.52, 270, 126], [0.58, 270, 126, "left"], [0.74, 112, 58, "left"], [0.77, 112, 58], [0.9, 180, 170], [1, 150, 190]],
                say: [[0, "Right-click the desktop"], [0.28, "Click what to add"], [0.52, "Drag it where you want it"], [0.8, "Or lay one on a perspective grid"]]
            },
            colours: {
                ms: 8400,
                capY: 242,
                path: [[0, 150, 190], [0.05, 150, 190], [0.13, 120, 150], [0.16, 120, 150, "right"], [0.2, 120, 150], [0.28, 186, 220], [0.31, 186, 220, "left"], [0.35, 186, 220], [0.45, 246, 124], [0.49, 246, 124, "left"], [0.53, 246, 124], [0.62, 338, 124], [0.65, 338, 124, "left"], [0.69, 338, 124], [0.8, 378, 52], [0.83, 378, 52, "left"], [0.86, 378, 52], [1, 150, 190]],
                say: [[0, "Right-click the desktop"], [0.23, "Wallpaper & style"], [0.4, "Click a wallpaper"], [0.69, "The shell takes its colours"]]
            },
            settings: {
                ms: 8000,
                capY: 244,
                capX: -40,
                path: [[0, 240, 140], [0.05, 240, 140], [0.18, 477, 266], [0.27, 477, 266], [0.34, 416, 238], [0.37, 416, 238, "left"], [0.41, 416, 238], [0.55, 359, 114], [0.58, 359, 114, "left"], [0.62, 359, 114], [0.7, 359, 154], [0.73, 359, 154, "left"], [0.77, 359, 154], [0.86, 359, 154], [1, 240, 140]],
                say: [[0, "Push into the bottom right corner"], [0.28, "Click the gear"], [0.48, "Change anything"]],
                glow: [[0.07, 0.3, 452, 244, 26, 26]]
            },
            power: {
                ms: 6600,
                capX: -20,
                path: [[0, 200, 150], [0.06, 200, 150], [0.21, 14, 252], [0.24, 14, 252, "left"], [0.28, 14, 252], [0.38, 14, 252], [0.54, 444, 110], [0.66, 444, 110], [0.76, 250, 150], [0.78, 250, 150, "left"], [0.82, 250, 150], [1, 200, 150]],
                say: [[0, "Click the power button on the bar"], [0.34, "These act as soon as you click them"], [0.68, "Click away to close it"]]
            }
        })
    readonly property var script: scripts[scene] ?? scripts.launcher
    readonly property var cursor: place(t)
    // How far along the other workspace is.
    readonly property real spaces: scene === "workspaces" ? part(0.26, 0.42) - part(0.6, 0.78) : 0

    function part(from: real, to: real): real {
        const x = Math.max(0, Math.min(1, (t - from) / (to - from)));
        return x * x * (3 - 2 * x);
    }

    // With the little overshoot the panels have.
    function spring(from: real, to: real): real {
        const x = Math.max(0, Math.min(1, (t - from) / (to - from))) - 1;
        return 1 + 2.4 * x * x * x + 1.4 * x * x;
    }

    function mix(a: color, b: color, by: real): color {
        return Qt.rgba(a.r + (b.r - a.r) * by, a.g + (b.g - a.g) * by, a.b + (b.b - a.b) * by, 1);
    }

    // The pointer at a time: where it is, and what it holds.
    function place(at: real): var {
        const path = script.path;
        let i = 0;
        while (i < path.length - 2 && path[i + 1][0] <= at)
            i++;
        const a = path[i];
        const b = path[i + 1];
        const u = Math.max(0, Math.min(1, (at - a[0]) / Math.max(0.001, b[0] - a[0])));
        const e = u * u * (3 - 2 * u);
        return {
            x: a[1] + (b[1] - a[1]) * e,
            y: a[2] + (b[2] - a[2]) * e,
            held: at < 0 ? "" : a[3] ?? ""
        };
    }

    // Where and when the button last went down, if it has this round.
    function lastPress(at: real): var {
        const path = script.path;
        let found = null;
        for (let i = 0; i < path.length && path[i][0] <= at; i++)
            if (path[i][3] && !(i > 0 && path[i - 1][3]))
                found = path[i];
        return found;
    }

    function over(x: real, y: real): bool {
        return Math.abs(cursor.x - x) < 11 && Math.abs(cursor.y - y) < 11;
    }

    // The colours scene goes round three wallpapers.
    readonly property color accent: {
        if (scene !== "colours")
            return pal.m3primary;
        const first = pal.m3primary;
        const second = Qt.hsla(0.07, 0.75, 0.68, 1);
        const third = Qt.hsla(0.4, 0.45, 0.62, 1);
        return mix(mix(mix(first, second, part(0.5, 0.58)), third, part(0.66, 0.74)), first, part(0.92, 0.99));
    }

    onSceneChanged: round.restart()

    NumberAnimation {
        id: round

        target: root
        property: "t"
        from: 0
        to: 1
        duration: root.script.ms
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

            // The logo.
            Rectangle {
                x: 9
                y: 12
                width: 10
                height: 10
                radius: 5
                color: root.accent
                scale: root.over(14, 17) ? 1.6 : 1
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
                y: 33 + 13 * root.spaces
                width: 8
                height: 8
                radius: 4
                color: root.accent
            }

            Rectangle {
                x: 8
                y: parent.height - 68
                width: 12
                height: 30
                radius: 6
                color: root.pal.m3surfaceContainerHighest
            }

            MaterialIcon {
                x: 14 - width / 2
                y: 252 - height / 2
                scale: root.over(14, 252) ? 1 : 0.75
                text: "power_settings_new"
                color: root.pal.m3error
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

        // Where to push.
        Repeater {
            model: root.script.glow ?? []

            Rectangle {
                required property var modelData
                readonly property bool on: root.t >= modelData[0] && root.t <= modelData[1]

                x: modelData[2]
                y: modelData[3]
                width: modelData[4]
                height: modelData[5]
                radius: Math.min(width, height) / 2
                color: root.accent
                opacity: on ? 0.65 + 0.35 * Math.sin((root.t - modelData[0]) * 60) : 0
            }
        }

        // ── The pointer ─────────────────────────────────────────────────────

        // The ring of a click.
        Rectangle {
            readonly property var down: root.lastPress(root.t)
            readonly property real age: down && down[3] !== "scroll" ? (root.t - down[0]) * root.script.ms / 450 : 1

            visible: age < 1
            x: (down?.[1] ?? 0) - width / 2
            y: (down?.[2] ?? 0) - height / 2
            width: 12 + 30 * age
            height: width
            radius: width / 2
            color: "transparent"
            border.width: 3
            border.color: root.pal.m3onSurface
            opacity: 1 - age
        }

        // The way dragged so far.
        Item {
            id: trail

            readonly property var down: root.lastPress(root.t)
            readonly property real dx: down ? root.cursor.x - down[1] : 0
            readonly property real dy: down ? root.cursor.y - down[2] : 0
            readonly property real length: Math.hypot(dx, dy)

            visible: down !== null && root.cursor.held !== "" && root.cursor.held !== "scroll" && length > 8
            x: down?.[1] ?? 0
            y: down?.[2] ?? 0

            Rectangle {
                y: -2
                width: trail.length
                height: 4
                radius: 2
                color: root.pal.m3onSurface
                opacity: 0.55
                transformOrigin: Item.Left
                rotation: Math.atan2(trail.dy, trail.dx) * 180 / Math.PI
            }

            Rectangle {
                x: -4
                y: -4
                width: 8
                height: 8
                radius: 4
                color: root.pal.m3onSurface
                opacity: 0.8
            }
        }

        Item {
            id: pointer

            // What is held now, or was a moment ago: long enough to be read.
            readonly property string held: root.cursor.held || root.place(root.t - 350 / root.script.ms).held

            x: root.cursor.x
            y: root.cursor.y

            Rectangle {
                x: -11
                y: -11
                width: 22
                height: 22
                radius: 11
                color: Qt.alpha(root.accent, 0.5)
                visible: root.cursor.held === "left" || root.cursor.held === "right"
            }

            MaterialIcon {
                x: -implicitWidth * 0.27
                y: -implicitHeight * 0.17
                scale: 1.25
                transformOrigin: Item.TopLeft
                text: "arrow_selector_tool"
                fill: 1
                color: root.pal.m3onSurface
                style: Text.Outline
                styleColor: root.pal.m3surface
            }

            // A mouse beside it, with the button in use lit. Kept on the
            // screen, whichever side of the pointer that takes.
            Rectangle {
                x: root.cursor.x > 440 || pointer.held === "right" ? -30 : 16
                y: root.cursor.y > 222 ? -36 : 10
                visible: pointer.held !== ""
                width: 18
                height: 26
                radius: 9
                color: root.pal.m3surface
                border.width: 1.5
                border.color: root.pal.m3onSurface

                Rectangle {
                    x: 2
                    y: 2
                    width: 6.5
                    height: 10
                    topLeftRadius: 7
                    color: pointer.held === "left" ? root.accent : root.pal.m3surfaceContainerHighest
                }

                Rectangle {
                    x: 9.5
                    y: 2
                    width: 6.5
                    height: 10
                    topRightRadius: 7
                    color: pointer.held === "right" ? root.accent : root.pal.m3surfaceContainerHighest
                }

                Rectangle {
                    x: 7.5
                    y: 3
                    width: 3
                    height: 8
                    radius: 1.5
                    color: pointer.held === "scroll" ? root.accent : root.pal.m3onSurface
                }

                MaterialIcon {
                    x: parent.width + 1
                    y: -1
                    visible: pointer.held === "scroll"
                    text: "unfold_more"
                    color: root.pal.m3onSurface
                    style: Text.Outline
                    styleColor: root.pal.m3surface
                }
            }
        }

        // What is happening, in a few words.
        Rectangle {
            id: caption

            readonly property string words: {
                let now = "";
                for (const [from, text] of root.script.say)
                    if (root.t >= from)
                        now = text;
                return now;
            }

            x: (screen.width - width) / 2 + (root.script.capX ?? 0)
            y: root.script.capY ?? 12
            width: line.implicitWidth + 24
            height: 22
            radius: 11
            color: root.pal.m3inverseSurface

            StyledText {
                id: line

                anchors.centerIn: parent
                text: caption.words
                color: root.pal.m3inverseOnSurface
                font: Tokens.font.label.medium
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
        // The dot in its title bar, to tell one from another.
        property color mark: root.pal.m3outline

        radius: 9
        color: root.pal.m3surface
        border.width: current ? 2 : 0
        border.color: root.accent

        Rectangle {
            x: 8
            y: 8
            width: 9
            height: 9
            radius: 4.5
            color: parent.mark
        }

        Line {
            x: 23
            y: 10
            width: Math.min(46, parent.width - 32)
        }

        Line {
            x: 10
            y: 28
            width: parent.width - 20
            opacity: 0.4
        }

        Line {
            x: 10
            y: 39
            width: (parent.width - 20) * 0.7
            opacity: 0.4
        }
    }

    // The quick switches: Wi-Fi, Bluetooth, Settings and Do not disturb.
    component Switches: Item {
        id: switches

        property bool quiet

        width: 150
        height: 52

        Repeater {
            model: ["wifi", "bluetooth", "settings", "do_not_disturb_on"]

            Rectangle {
                id: toggle

                required property int index
                required property string modelData
                readonly property bool on: index === 0 || (index === 1 && switches.quiet)

                x: 10 + index * 34
                y: 12
                width: 28
                height: 28
                radius: on ? 9 : 14
                color: on ? root.accent : root.pal.m3surfaceContainerHighest

                MaterialIcon {
                    anchors.centerIn: parent
                    scale: 0.75
                    text: toggle.modelData
                    color: toggle.on ? root.pal.m3onPrimary : root.pal.m3onSurface
                }
            }
        }
    }

    // ── Scenes ──────────────────────────────────────────────────────────────

    Component {
        id: launcher

        Item {
            Win {
                current: true
                x: 60
                y: 30
                width: 326
                height: 198
                mark: root.accent
                opacity: root.part(0.76, 0.84) - root.part(0.92, 0.98)
                scale: 0.85 + 0.15 * root.spring(0.76, 0.86)
            }

            Panel {
                x: (parent.width - width) / 2
                y: parent.height - height * (root.spring(0.26, 0.42) - root.part(0.72, 0.82))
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
                        color: index === 0 && root.t > 0.56 ? root.pal.m3secondaryContainer : "transparent"
                        opacity: root.part(0.3 + index * 0.03, 0.38 + index * 0.03)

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

                    Line {
                        x: 12
                        y: 10
                        width: 40
                        opacity: 0.5
                    }
                }
            }
        }
    }

    Component {
        id: dashboard

        Item {
            Panel {
                x: (parent.width - width) / 2
                y: -height + height * (root.spring(0.28, 0.46) - root.part(0.78, 0.88))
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
                        width: 50 * root.part(0.45, 0.8)
                        color: root.accent
                    }
                }
            }
        }
    }

    Component {
        id: sidebar

        Item {
            id: side

            // Out as far as the drag has pulled it, then the rest of the way.
            readonly property real open: {
                if (root.t < 0.18)
                    return 0;
                const pulled = Math.max(0, Math.min(1, (474 - root.cursor.x) / 150));
                if (root.t < 0.32)
                    return pulled;
                const from = (474 - 356) / 150;
                return from + (1 - from) * root.spring(0.32, 0.4) - root.part(0.56, 0.64);
            }

            Panel {
                x: parent.width - width * Math.max(0, side.open)
                width: 150
                height: parent.height

                Repeater {
                    model: 3

                    Tile {
                        required property int index

                        x: 10
                        y: 10 + index * 52
                        width: 130
                        height: 44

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

                Switches {
                    y: parent.height - height
                }
            }

            // The corner brings up the switches by themselves.
            Panel {
                x: parent.width - width
                y: parent.height - height * (root.spring(0.71, 0.8) - root.part(0.92, 0.98))
                width: 150
                height: 52
                visible: root.t > 0.7

                Switches {
                    quiet: root.t > 0.87
                }
            }
        }
    }

    Component {
        id: sound

        Item {
            Panel {
                x: parent.width - width * (root.spring(0.22, 0.38) - root.part(0.82, 0.9))
                y: (parent.height - height) / 2
                width: 44
                height: 168

                Repeater {
                    model: 2

                    Tile {
                        id: slider

                        required property int index
                        // The first goes with the pointer while it is held.
                        readonly property real level: index === 1 ? 0.65 : root.t < 0.5 ? 0.35 : root.t < 0.68 ? 0.35 + 0.5 * Math.max(0, Math.min(1, (118 - root.cursor.y) / 40)) : 0.85

                        x: 12
                        y: 12 + index * 76
                        width: 20
                        height: 68
                        radius: 10

                        Rectangle {
                            y: parent.height - height
                            width: parent.width
                            height: Math.max(width, parent.height * slider.level)
                            radius: 10
                            color: root.accent
                        }

                        MaterialIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            scale: 0.7
                            text: slider.index === 0 ? "volume_up" : "brightness_6"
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
            id: tray

            // The second window goes down to its icon, and comes back.
            readonly property real down: root.part(0.48, 0.58) - root.part(0.92, 0.99)

            Win {
                x: 14
                y: 14
                width: 204
                height: 190
                mark: root.pal.m3tertiary
            }

            Win {
                current: true
                x: 228 + 15 * tray.down
                y: 14 + 130 * tray.down
                width: 204
                height: 190
                scale: 1 - 0.9 * tray.down
                opacity: 1 - tray.down
                mark: root.pal.m3secondary
            }

            Panel {
                x: (parent.width - width) / 2
                y: parent.height - (height + 4) * (root.spring(0.17, 0.3) - root.part(0.93, 0.98))
                width: 176
                height: 38

                Repeater {
                    model: 4

                    Rectangle {
                        required property int index
                        // As the real one does: largest under the pointer.
                        readonly property real near: root.cursor.y > 215 ? Math.max(0, 1 - Math.abs(root.cursor.x - (191 + index * 40)) / 60) : 0
                        readonly property real side: 24 * (1 + 0.5 * near)

                        x: 16 + index * 40 + 12 - side / 2
                        y: parent.height - 7 - side
                        width: side
                        height: side
                        radius: 7
                        color: [root.accent, root.pal.m3tertiary, root.pal.m3secondary, root.pal.m3primaryContainer][index]
                    }
                }
            }

            // What a right-click on an icon offers.
            Panel {
                x: 150
                y: 118
                width: 112
                height: 92
                radius: 10
                color: root.pal.m3surfaceContainerHigh
                opacity: root.part(0.74, 0.79) - root.part(0.9, 0.94)
                visible: opacity > 0

                Repeater {
                    model: ["Minimise", "Float", "Move to", "Close window"]

                    StyledText {
                        required property int index
                        required property string modelData

                        x: 12
                        y: 7 + index * 21
                        text: modelData
                        color: root.pal.m3onSurface
                        font: Tokens.font.label.medium
                    }
                }
            }
        }
    }

    Component {
        id: workspaces

        Item {
            id: desks

            Win {
                current: true
                x: 10 - root.spaces * desks.width
                y: 34
                width: 208
                height: desks.height - 44
                mark: root.accent
            }

            Win {
                x: 228 - root.spaces * desks.width
                y: 34
                width: 208
                height: desks.height - 44
                mark: root.pal.m3tertiary
            }

            Win {
                current: true
                x: 10 + (1 - root.spaces) * desks.width
                y: 34
                width: desks.width - 20
                height: desks.height - 44
                mark: root.pal.m3secondary
            }
        }
    }

    Component {
        id: tiling

        Item {
            id: tiles

            // Where the two meet, following the edge while it is dragged.
            readonly property real split: root.t >= 0.49 && root.t < 0.72 ? root.cursor.x - 28 : 223
            readonly property real leftWidth: split - 12
            readonly property real rightX: split + 4
            readonly property real rightWidth: width - 8 - rightX
            // 0 with the first on the left, 1 once it has changed places.
            readonly property real swapped: root.part(0.23, 0.31) - root.part(0.87, 0.93)

            // The one that makes room.
            Win {
                x: tiles.rightX + (8 - tiles.rightX) * tiles.swapped
                y: 8
                width: tiles.rightWidth + (tiles.leftWidth - tiles.rightWidth) * tiles.swapped
                height: tiles.height - 16
                mark: root.pal.m3tertiary
            }

            // The one dragged: in the hand it goes where the pointer goes.
            Win {
                readonly property bool inHand: (root.t >= 0.15 && root.t < 0.37) || (root.t >= 0.81 && root.t < 0.95)

                current: true
                mark: root.accent
                x: {
                    if (root.t >= 0.15 && root.t < 0.37)
                        return root.cursor.x - 102;
                    if (root.t >= 0.37 && root.t < 0.43)
                        return 268 + (tiles.rightX - 268) * root.part(0.37, 0.43);
                    if (root.t >= 0.81 && root.t < 0.95)
                        return root.cursor.x - 143;
                    return tiles.swapped > 0.5 ? tiles.rightX : 8;
                }
                y: inHand ? root.cursor.y - 18 : 8
                width: tiles.swapped > 0.5 ? tiles.rightWidth : tiles.leftWidth
                height: tiles.height - 16
                opacity: inHand ? 0.85 : 1
                scale: inHand ? 0.96 : 1
            }
        }
    }

    Component {
        id: widgets

        Item {
            id: desk

            readonly property real gone: root.part(0.93, 0.99)
            // The clock follows the pointer while it is dragged, and stays.
            readonly property real movedX: root.t < 0.58 ? 0 : root.t < 0.77 ? root.cursor.x - 270 : -158
            readonly property real movedY: root.t < 0.58 ? 0 : root.t < 0.77 ? root.cursor.y - 126 : -68

            Panel {
                x: 206
                y: 74
                width: 118
                height: 92
                radius: 10
                transformOrigin: Item.TopLeft
                scale: 0.7 + 0.3 * root.spring(0.21, 0.3)
                opacity: root.part(0.21, 0.26) - root.part(0.41, 0.45)

                Repeater {
                    model: ["Clock", "Lyrics", "Weather"]

                    Tile {
                        id: choice

                        required property int index
                        required property string modelData

                        x: 6
                        y: 8 + index * 27
                        width: 106
                        height: 23
                        color: index === 0 && root.t > 0.33 ? root.pal.m3secondaryContainer : "transparent"

                        Dab {
                            x: 7
                            y: 7
                            width: 9
                            height: 9
                        }

                        StyledText {
                            x: 24
                            anchors.verticalCenter: parent.verticalCenter
                            text: choice.modelData
                            color: root.pal.m3onSurface
                            font: Tokens.font.label.medium
                        }
                    }
                }
            }

            Panel {
                x: 178 + desk.movedX
                y: 88 + desk.movedY
                width: 128
                height: 64
                scale: root.spring(0.42, 0.52)
                opacity: root.part(0.42, 0.46) - desk.gone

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
                opacity: root.part(0.8, 0.86) - desk.gone
                transform: Rotation {
                    origin.x: 52
                    origin.y: 55
                    axis.x: 0
                    axis.y: 1
                    axis.z: 0
                    angle: -42 * root.part(0.83, 0.91)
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
        }
    }

    Component {
        id: colours

        Item {
            id: paint

            readonly property int pick: root.t < 0.5 || root.t > 0.95 ? 0 : root.t < 0.66 ? 1 : 2
            readonly property real window: root.part(0.33, 0.4) - root.part(0.85, 0.9)

            Win {
                current: true
                x: 40
                y: 24
                width: 190
                height: 108
                mark: root.accent
            }

            Panel {
                x: 248
                y: 24
                width: 158
                height: 108
                color: root.mix(root.pal.m3surfaceContainer, root.accent, 0.14)

                Repeater {
                    model: 3

                    Rectangle {
                        required property int index

                        x: 14
                        y: 12 + index * 31
                        width: 130 - index * 24
                        height: 22
                        radius: 11
                        color: root.mix(root.pal.m3surfaceContainer, root.accent, 1 - index * 0.32)
                    }
                }
            }

            // The desktop's menu.
            Panel {
                x: 98
                y: 144
                width: 140
                height: 88
                radius: 10
                color: root.pal.m3surfaceContainerHigh
                transformOrigin: Item.TopLeft
                scale: 0.7 + 0.3 * root.spring(0.17, 0.25)
                opacity: root.part(0.17, 0.22) - root.part(0.34, 0.37)

                Repeater {
                    model: ["Add widget", "Edit widgets", "Wallpaper & style"]

                    Tile {
                        id: entry

                        required property int index
                        required property string modelData

                        x: 6
                        y: 6 + index * 26
                        width: 128
                        height: 24
                        color: index === 2 && root.t > 0.27 ? root.pal.m3secondaryContainer : "transparent"

                        StyledText {
                            x: 8
                            anchors.verticalCenter: parent.verticalCenter
                            text: entry.modelData
                            color: root.pal.m3onSurface
                            font: Tokens.font.label.medium
                        }
                    }
                }
            }

            // Settings, on its wallpaper page.
            Panel {
                x: 70
                y: 30
                width: 300
                height: 150
                opacity: paint.window
                visible: paint.window > 0
                scale: 0.85 + 0.15 * root.spring(0.33, 0.43)

                StyledText {
                    x: 16
                    y: 14
                    text: "Wallpaper & style"
                    color: root.pal.m3onSurface
                    font: Tokens.font.label.medium
                }

                MaterialIcon {
                    x: 280 - width / 2
                    y: 16 - height / 2
                    scale: 0.75
                    text: "close"
                    color: root.pal.m3onSurface
                }

                Repeater {
                    model: [root.pal.m3primary, Qt.hsla(0.07, 0.75, 0.68, 1), Qt.hsla(0.4, 0.45, 0.62, 1)]

                    Rectangle {
                        id: thumb

                        required property int index
                        required property color modelData

                        x: 16 + index * 92
                        y: 60
                        width: 80
                        height: 56
                        radius: 10
                        scale: paint.pick === index ? 1.08 : 0.94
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
            id: prefs

            readonly property real window: root.part(0.4, 0.47) - root.part(0.9, 0.97)

            Panel {
                x: parent.width - width
                y: parent.height - height * (root.spring(0.19, 0.29) - root.part(0.44, 0.52))
                width: 150
                height: 52

                Switches {}
            }

            Panel {
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2
                width: 310
                height: 200
                scale: 0.6 + 0.4 * root.spring(0.4, 0.52) - 0.1 * root.part(0.9, 0.97)
                opacity: prefs.window
                visible: prefs.window > 0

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
                            readonly property bool on: index === 0 || (index === 1 && root.t > 0.59) || (index === 2 && root.t > 0.74)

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
        }
    }

    Component {
        id: power

        Item {
            Panel {
                x: parent.width - width * (root.spring(0.26, 0.42) - root.part(0.8, 0.9))
                y: (parent.height - height) / 2
                width: 60
                height: 212

                Repeater {
                    model: ["logout", "power_settings_new", "bedtime", "cached"]

                    Rectangle {
                        id: action

                        required property int index
                        required property string modelData
                        readonly property bool pointed: index === 1 && root.over(444, 110)

                        x: 9
                        y: 10 + index * 50
                        width: 42
                        height: 42
                        radius: 14
                        color: pointed ? root.accent : root.pal.m3surfaceContainerHighest

                        MaterialIcon {
                            anchors.centerIn: parent
                            text: action.modelData
                            color: action.pointed ? root.pal.m3onPrimary : root.pal.m3onSurface
                        }
                    }
                }
            }
        }
    }
}
