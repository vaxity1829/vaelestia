pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Effects
import Caelestia.Blobs
import Caelestia.Config
import qs.components
import qs.services

// A small screen that does the step's thing over and over: first with the mouse,
// then with the keys. Its frame and panels are the shell's own shapes and move
// on the shell's own curves, at a quarter of the size. `t` counts the seconds
// into a round and everything follows from it.
Item {
    id: root

    required property string scene
    property bool playing: true
    // Whether a tap of the Windows key opens the launcher.
    property bool winKey: true
    // What the launcher's actions start with.
    property string prefix: ">"
    property real t

    readonly property var pal: Colours.palette
    // How much bigger than 480 x 270 it is drawn.
    readonly property real zoom: Math.max(0.1, Math.min(width / 480, height / 270))

    // Each round is `len` seconds long, the keys from `turn` on. `path` is what
    // the pointer does, [when, x, y, held] on the 480 x 270 screen, held being
    // "left", "right" or "scroll". `presses` is [shown, down, up, caps] and
    // `say` the words from a time on; `top` and `keysTop` are where those go.
    // `glow` is [from, to, x, y, w, h] for the place to push the pointer into.
    readonly property var scripts: ({
            launcher: {
                len: 11.4,
                turn: 5.8,
                top: 12,
                keysTop: 12,
                path: [[0, 200, 150], [0.4, 200, 150], [1.3, 14, 17], [1.5, 14, 17, "left"], [1.8, 14, 17], [2.5, 14, 17], [3.2, 190, 170], [3.5, 190, 170, "left"], [3.8, 190, 170], [4.9, 200, 150]],
                say: [[0, "Click the logo on the bar"], [2.3, "Click an app"], [3.8, "It opens"], [5.8, root.winKey ? "Or tap the Windows key" : "Or press Ctrl, Alt and A"], [6.9, "Type to find it"], [8.3, "Enter opens it"]],
                presses: [[5.8, 6.2, 6.7, ["$win"]], [6.9, 7.2, 8, ["N", "O", "T"]], [8.3, 8.6, 9.1, ["Enter"]]]
            },
            dashboard: {
                len: 10,
                turn: 5.4,
                top: 238,
                keysTop: 238,
                path: [[0, 240, 170], [0.4, 240, 170], [1.45, 251, 2], [2.7, 251, 2], [3.3, 300, 60], [3.8, 300, 60], [4.5, 330, 200], [4.8, 330, 200], [5.4, 240, 170]],
                say: [[0, "Push the pointer to the top edge"], [2.3, "It stays while you are in it"], [4.2, "Move away and it goes"], [5.4, "Or press Ctrl, Alt and D"], [7.8, "The same keys close it"]],
                presses: [[5.4, 5.9, 6.5, ["Ctrl", "Alt", "D"]], [7.8, 8.3, 8.9, ["Ctrl", "Alt", "D"]]],
                glow: [[0.8, 2.2, 156, 0, 190, 6]]
            },
            sidebar: {
                len: 13.4,
                turn: 7.6,
                top: 12,
                keysTop: 12,
                shift: -50,
                path: [[0, 250, 150], [0.4, 250, 150], [1.3, 478, 52], [1.5, 478, 52, "left"], [2.4, 390, 52, "left"], [2.7, 390, 52], [3.4, 390, 52], [4, 200, 150], [4.3, 200, 150, "left"], [4.6, 200, 150], [5.35, 477, 267], [5.9, 477, 267], [6.35, 450, 238], [6.5, 450, 238, "left"], [6.75, 450, 238], [7.5, 250, 150]],
                say: [[0, "Press on the right edge and drag left"], [2, "Notifications and quick switches"], [3.5, "Click outside to close"], [4.9, "Bottom right corner: the switches alone"], [7.6, "Or press Ctrl, Alt and N"], [10.8, "Ctrl, Alt and U for the switches"]],
                presses: [[7.6, 8, 8.6, ["Ctrl", "Alt", "N"]], [9.7, 10.1, 10.5, ["Ctrl", "Alt", "N"]], [10.8, 11.3, 11.8, ["Ctrl", "Alt", "U"]], [12.2, 12.6, 13, ["Ctrl", "Alt", "U"]]],
                glow: [[0.7, 2.2, 474, 14, 6, 90], [4.9, 6, 452, 244, 26, 26]]
            },
            sound: {
                len: 11.6,
                turn: 7.6,
                top: 12,
                keysTop: 12,
                path: [[0, 240, 150], [0.4, 240, 150], [1.4, 477, 135], [2.1, 477, 135], [2.7, 452, 118], [2.9, 452, 118, "left"], [4, 452, 84, "left"], [4.2, 452, 84], [4.7, 452, 84], [5.2, 300, 150], [5.8, 14, 130], [6.1, 14, 130, "scroll"], [6.9, 14, 130], [7.5, 240, 150]],
                say: [[0, "Rest the pointer on the right edge"], [2.6, "Drag a slider"], [5.4, "Or scroll on the bar"], [7.6, "The volume keys show them too"]],
                presses: [[7.8, 8.2, 8.6, ["Vol +"]], [8.8, 9, 9.4, ["Vol +"]], [9.6, 9.8, 10.2, ["Vol +"]]],
                glow: [[0.8, 2.2, 474, 78, 6, 114]]
            },
            dock: {
                len: 12.6,
                turn: 8.2,
                top: 12,
                keysTop: 12,
                path: [[0, 240, 110], [0.4, 240, 110], [1.25, 251, 267], [1.8, 251, 267], [2.4, 229, 245], [2.6, 229, 245, "left"], [2.9, 229, 245], [3.7, 229, 245], [3.9, 229, 245, "left"], [4.2, 229, 245], [4.9, 229, 245], [5.1, 229, 245, "right"], [5.4, 229, 245], [6.2, 246, 192], [6.9, 246, 192], [7.8, 240, 110]],
                say: [[0, "Push the pointer to the bottom edge"], [2.1, "Click an icon to minimise it"], [3.6, "Click again to bring it back"], [4.9, "Right-click for more"], [8.2, "Alt and Tab switch between windows"], [10.3, "Win and Q close the one in front"]],
                presses: [[8.3, 8.7, 9.8, ["Alt", "Tab"]], [10.4, 10.8, 11.4, ["Win", "Q"]]],
                glow: [[0.7, 2, 156, 264, 190, 6]]
            },
            workspaces: {
                len: 12.6,
                turn: 5.8,
                top: 12,
                keysTop: 12,
                path: [[0, 190, 160], [0.4, 190, 160], [1.3, 14, 50], [1.55, 14, 50, "left"], [1.85, 14, 50], [3, 14, 50], [3.3, 14, 50, "scroll"], [4.1, 14, 50], [4.9, 190, 160]],
                say: [[0, "Click a workspace on the bar"], [3, "Or scroll the wheel over them"], [5.8, "Or Win and its number"], [9.2, "Add Shift to take the window along"]],
                presses: [[5.8, 6.1, 6.7, ["Win", "2"]], [7.2, 7.6, 8.1, ["Win", "1"]], [9.2, 9.5, 10.1, ["Win", "Shift", "2"]], [10.8, 11.2, 11.7, ["Win", "1"]]]
            },
            tiling: {
                len: 13.4,
                turn: 7.6,
                top: 238,
                keysTop: 238,
                path: [[0, 200, 150], [0.3, 200, 150], [0.9, 110, 26], [1.1, 110, 26, "left"], [2.4, 370, 44, "left"], [2.6, 370, 44], [3.3, 251, 135], [3.5, 251, 135, "left"], [4.2, 320, 135, "left"], [4.9, 251, 135, "left"], [5.1, 251, 135], [5.7, 370, 26], [5.9, 370, 26, "left"], [6.8, 151, 40, "left"], [7, 151, 40], [7.5, 200, 150]],
                say: [[0, "Drag a window by its title bar"], [1.9, "The others make room"], [3.2, "Drag the edge between two to resize"], [5.5, "Drag it back the same way"], [7.6, "Win, Shift and an arrow swap them"], [9.3, "Win, Alt and Space float one"], [11.9, "And swap them back"]],
                presses: [[7.6, 8, 8.6, ["Win", "Shift", "→"]], [9.3, 9.6, 10.1, ["Win", "Alt", "Space"]], [10.8, 11.2, 11.7, ["Win", "Alt", "Space"]], [11.9, 12.3, 12.8, ["Win", "Shift", "←"]]]
            },
            widgets: {
                len: 14.2,
                turn: 7.6,
                top: 238,
                keysTop: 12,
                path: [[0, 150, 190], [0.4, 150, 190], [1.3, 228, 80], [1.5, 228, 80, "right"], [1.8, 228, 80], [2.5, 270, 99], [2.7, 270, 99, "left"], [3, 270, 99], [3.7, 270, 126], [4, 270, 126, "left"], [5.2, 140, 82, "left"], [5.4, 140, 82], [6.6, 180, 170], [7.5, 150, 190]],
                say: [[0, "Right-click the desktop"], [1.9, "Click what to add"], [3.6, "Drag it where you want it"], [5.7, "Or lay one on a perspective grid"], [7.6, root.winKey ? `Or tap Win and type ${root.prefix}widgets` : `Or open the launcher and type ${root.prefix}widgets`], [11.2, "Edit mode. Ctrl and Z undoes"]],
                presses: [[7.6, 8, 8.5, ["$win"]], [8.7, 9, 10.3, [`${root.prefix}widgets`]], [10.4, 10.7, 11.1, ["Enter"]], [12.1, 12.5, 13, ["Ctrl", "Z"]]]
            },
            colours: {
                len: 13.4,
                turn: 7.4,
                top: 242,
                keysTop: 12,
                path: [[0, 150, 190], [0.4, 150, 190], [0.9, 126, 150], [1.1, 126, 150, "right"], [1.4, 126, 150], [2, 186, 220], [2.2, 186, 220, "left"], [2.5, 186, 220], [3.3, 246, 124], [3.6, 246, 124, "left"], [3.9, 246, 124], [4.6, 338, 124], [4.9, 338, 124, "left"], [5.2, 338, 124], [5.9, 378, 52], [6.2, 378, 52, "left"], [6.4, 378, 52], [7.3, 150, 190]],
                say: [[0, "Right-click the desktop"], [1.6, "Wallpaper & style"], [3.1, "Click a wallpaper"], [5.1, "The shell takes its colours"], [7.4, root.winKey ? `Or tap Win and type ${root.prefix}wallpaper` : `Or open the launcher and type ${root.prefix}wallpaper`], [10.3, "Arrows to browse, Enter to pick"]],
                presses: [[7.4, 7.8, 8.3, ["$win"]], [8.5, 8.8, 9.9, [`${root.prefix}wallpaper`]], [10.3, 10.7, 11.1, ["→"]], [11.4, 11.7, 12.1, ["Enter"]]]
            },
            settings: {
                len: 11.4,
                turn: 6.8,
                top: 244,
                keysTop: 244,
                shift: -40,
                path: [[0, 240, 140], [0.3, 240, 140], [1.15, 477, 267], [1.7, 477, 267], [2.25, 419, 238], [2.45, 419, 238, "left"], [2.7, 419, 238], [3.55, 359, 114], [3.75, 359, 114, "left"], [3.95, 359, 114], [4.55, 359, 154], [4.75, 359, 154, "left"], [4.95, 359, 154], [5.55, 392, 51], [5.75, 392, 51, "left"], [5.95, 392, 51], [6.6, 240, 140]],
                say: [[0, "Push into the bottom right corner"], [1.8, "Click the gear"], [2.9, "Change anything"], [6.8, "Or press Ctrl, Alt and S"]],
                presses: [[6.8, 7.2, 7.8, ["Ctrl", "Alt", "S"]]],
                glow: [[0.7, 2, 452, 244, 26, 26]]
            },
            power: {
                len: 12.2,
                turn: 7.6,
                top: 12,
                keysTop: 12,
                shift: -20,
                path: [[0, 200, 150], [0.4, 200, 150], [1.3, 14, 252], [1.5, 14, 252, "left"], [1.8, 14, 252], [2.3, 14, 252], [3.1, 446, 112], [3.9, 446, 112], [4.4, 250, 150], [4.55, 250, 150, "left"], [4.75, 250, 150], [5.3, 477, 135], [5.5, 477, 135, "left"], [6.1, 420, 135, "left"], [6.3, 420, 135], [6.9, 420, 135], [7.5, 200, 150]],
                say: [[0, "Click the power button on the bar"], [2.4, "These act as soon as you click them"], [4.1, "Click away to close it"], [5, "Or drag in from the right edge"], [7.6, "Or press Ctrl, Alt and X"], [9.1, "Arrows move, Enter picks"], [10.4, "The same keys close it"]],
                presses: [[7.6, 8, 8.5, ["Ctrl", "Alt", "X"]], [9.1, 9.4, 9.8, ["↓"]], [10.4, 10.8, 11.3, ["Ctrl", "Alt", "X"]]]
            }
        })
    readonly property var script: scripts[scene] ?? scripts.launcher
    readonly property bool keysWay: t >= script.turn
    readonly property string way: keysWay ? "keys" : "mouse"
    readonly property var cursor: place(t)
    // The keys being pressed, or last pressed.
    readonly property var press: {
        let found = null;
        if (keysWay)
            for (const p of script.presses)
                if (t >= p[0])
                    found = p;
        return found;
    }

    // ── What is up, and when ────────────────────────────────────────────────

    readonly property bool launcherUp: during("launcher", 1.6, 3.65) || during("launcher", 6.4, 8.9) || during("widgets", 8.5, 10.85) || during("colours", 8.25, 11.95)
    readonly property bool dashboardUp: during("dashboard", 1.4, 4.2) || during("dashboard", 6.25, 8.65)
    readonly property bool sidebarUp: during("sidebar", 1.8, 4.4) || during("sidebar", 8.35, 10.4)
    readonly property bool utilitiesUp: sidebarUp || during("sidebar", 5.35, 6.95) || during("sidebar", 11.65, 12.9) || during("settings", 1.2, 2.65)
    readonly property bool osdUp: during("sound", 1.35, 5.1) || during("sound", 6.15, 7.3) || during("sound", 8.25, 11)
    readonly property bool sessionUp: during("power", 1.55, 4.6) || during("power", 5.75, 7.2) || during("power", 8.3, 11.2)
    readonly property bool dockUp: during("dock", 1.25, 7.5)
    // The workspace showing, on the bar and on the desktop.
    readonly property int workspace: during("workspaces", 1.65, 3.5) || during("workspaces", 6.35, 7.9) || during("workspaces", 9.8, 11.5) ? 2 : 1

    // Where the volume has got to.
    readonly property real loudness: {
        if (scene !== "sound" || t < 2.9)
            return 0.35;
        if (t < 4)
            return 0.35 + 0.35 * Math.max(0, Math.min(1, (118 - cursor.y) / 34));
        if (t < 6.25)
            return 0.7;
        if (t < 6.55)
            return 0.8;
        if (t < 7.5)
            return 0.9;
        return t < 8.2 ? 0.45 : t < 9 ? 0.55 : t < 9.8 ? 0.65 : t < 11.1 ? 0.75 : 0.35;
    }
    // Which wallpaper is on, and the colour the shell takes from it.
    readonly property int pick: scene !== "colours" || t < 3.7 || t >= 10.85 ? 0 : t < 5 ? 1 : 2
    readonly property var walls: [pal.m3primary, Qt.hsla(0.07, 0.75, 0.68, 1), Qt.hsla(0.4, 0.45, 0.62, 1)]
    property color accent: walls[pick]
    readonly property color shellColour: mix(pal.m3surfaceContainer, accent, scene === "colours" ? 0.17 : 0)

    function during(name: string, from: real, to: real): bool {
        return scene === name && t >= from && t < to;
    }

    function part(from: real, to: real): real {
        const x = Math.max(0, Math.min(1, (t - from) / (to - from)));
        return x * x * (3 - 2 * x);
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
        return !keysWay && Math.abs(cursor.x - x) < 14 && Math.abs(cursor.y - y) < 14;
    }

    // Starts the round again from the mouse's part, or from the keys'.
    function jump(to: string): void {
        t = to === "keys" ? script.turn : 0;
    }

    onSceneChanged: t = 0

    FrameAnimation {
        running: root.playing
        onTriggered: root.t = (root.t + Math.min(0.05, frameTime)) % root.script.len
    }

    Behavior on accent {
        ColorAnimation {
            duration: 400
        }
    }

    // ── The shell's shapes ──────────────────────────────────────────────────

    // Drawn at its own size and shown through `shell` below: the shapes are
    // placed by where they are on screen, so nothing above them may scale them.
    Item {
        id: stage

        width: 480
        height: 270

        BlobGroup {
            id: blobs

            layered: true
            color: root.shellColour
            smoothing: 14
        }

        BlobInvertedRect {
            x: -50
            y: -50
            width: 580
            height: 370
            group: blobs
            radius: 14
            borderLeft: 78
            borderRight: 56
            borderTop: 56
            borderBottom: 56
        }

        Bg {
            id: launcherBg

            panel: launcherPanel
        }

        Bg {
            id: dashBg

            panel: dashPanel
        }

        Bg {
            id: sideBg

            panel: sidePanel
            amount: 0.03
        }

        Bg {
            id: utilsBg

            panel: utilsPanel
            amount: 0.12
        }

        Bg {
            id: osdBg

            panel: osdPanel
            amount: 0.25
        }

        Bg {
            id: sessionBg

            panel: sessionPanel
            amount: 0.2
        }

        Bg {
            id: dockBg

            panel: dockPanel
            amount: 0.04
        }
    }

    Item {
        id: screen

        anchors.centerIn: parent
        width: 480
        height: 270
        scale: root.zoom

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

        // What is on the desktop: windows and widgets, under the shell.
        Item {
            x: 28
            y: 6
            width: 446
            height: 258
            clip: true

            Loader {
                // In the little screen's own measures.
                x: -28
                y: -6
                width: 480
                height: 270
                sourceComponent: {
                    switch (root.scene) {
                    case "launcher":
                        return launcherDesk;
                    case "dock":
                        return dockDesk;
                    case "workspaces":
                        return workspacesDesk;
                    case "tiling":
                        return tilingDesk;
                    case "widgets":
                        return widgetsDesk;
                    case "colours":
                        return coloursDesk;
                    default:
                        return null;
                    }
                }
            }
        }

        // The frame and panels, cut to the screen's rounded corners.
        ShaderEffectSource {
            id: shell

            width: 480
            height: 270
            visible: false
            sourceItem: stage
            hideSource: true
            textureSize: Qt.size(Math.ceil(480 * root.zoom * 1.5), Math.ceil(270 * root.zoom * 1.5))
        }

        Rectangle {
            id: corners

            width: 480
            height: 270
            radius: 16
            visible: false
            layer.enabled: true
        }

        MultiEffect {
            width: 480
            height: 270
            source: shell
            maskEnabled: true
            maskSource: corners
        }

        // ── The bar ─────────────────────────────────────────────────────────

        Item {
            width: 28
            height: parent.height

            // The logo.
            Rectangle {
                x: 9
                y: 12
                width: 10
                height: 10
                radius: 5
                color: root.accent
                scale: root.over(14, 17) ? 1.6 : 1

                Behavior on scale {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }
            }

            // The workspaces, and the one in use.
            Rectangle {
                x: 7
                y: 30
                width: 14
                height: 66
                radius: 7
                color: root.pal.m3surfaceContainerHigh
            }

            Repeater {
                model: 5

                Rectangle {
                    required property int index

                    x: 11.5
                    y: 35 + index * 12.5
                    width: 5
                    height: 5
                    radius: 2.5
                    color: root.pal.m3outline
                }
            }

            Rectangle {
                x: 9
                y: 32.5 + (root.workspace - 1) * 12.5
                width: 10
                height: 10
                radius: 5
                color: root.accent

                Behavior on y {
                    Anim {
                        type: Anim.Emphasized
                    }
                }
            }

            Words {
                x: 14 - width / 2
                y: 168
                horizontalAlignment: Text.AlignHCenter
                text: "12\n45"
                color: root.pal.m3tertiary
                font: Tokens.font.label.small
            }

            Rectangle {
                x: 7
                y: 204
                width: 14
                height: 34
                radius: 7
                color: root.pal.m3surfaceContainerHigh

                MaterialIcon {
                    x: 7 - width / 2
                    y: 10 - height / 2
                    scale: 0.6
                    text: "wifi"
                    color: root.pal.m3secondary
                }

                MaterialIcon {
                    x: 7 - width / 2
                    y: 24 - height / 2
                    scale: 0.6
                    text: "volume_up"
                    color: root.pal.m3secondary
                }
            }

            MaterialIcon {
                x: 14 - width / 2
                y: 252 - height / 2
                scale: root.over(14, 252) ? 1 : 0.75
                text: "power_settings_new"
                color: root.pal.m3error

                Behavior on scale {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }
            }
        }

        // ── The panels ──────────────────────────────────────────────────────

        // Launcher: what is typed decides what it lists.
        Drawer {
            id: launcherPanel

            readonly property string typed: {
                if (root.scene === "launcher")
                    return root.t < 7.2 ? "" : "not".slice(0, 1 + Math.floor((root.t - 7.2) / 0.12));
                if (root.scene === "widgets")
                    return root.t < 9 ? "" : `${root.prefix}widgets`.slice(0, 1 + Math.floor((root.t - 9) / 0.13));
                if (root.scene === "colours")
                    return root.t < 8.8 ? "" : `${root.prefix}wallpaper`.slice(0, 1 + Math.floor((root.t - 8.8) / 0.1));
                return "";
            }
            readonly property var apps: {
                if (root.scene === "widgets")
                    return [["widgets", "Widgets"]];
                const all = [["public", "Browser"], ["folder", "Files"], ["description", "Notes"], ["terminal", "Terminal"]];
                return typed && root.scene === "launcher" ? [all[2]] : all;
            }
            readonly property bool papers: root.scene === "colours"
            readonly property int current: {
                for (let i = 0; i < apps.length; i++)
                    if (root.over(190, y + 20 + i * 24))
                        return i;
                return 0;
            }

            shown: root.launcherUp
            blob: launcherBg
            edge: "bottom"
            restX: 146
            restY: 264 - height
            width: 210
            height: papers ? 112 : apps.length * 24 + 42

            Behavior on height {
                Anim {}
            }

            Item {
                anchors.fill: parent
                clip: true

                Rectangle {
                    x: 8
                    y: 8 + launcherPanel.current * 24
                    width: parent.width - 16
                    height: 23
                    radius: 8
                    visible: !launcherPanel.papers
                    color: root.pal.m3secondaryContainer

                    Behavior on y {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }
                }

                Repeater {
                    model: launcherPanel.papers ? [] : launcherPanel.apps

                    Item {
                        id: app

                        required property int index
                        required property var modelData

                        x: 14
                        y: 8 + index * 24

                        MaterialIcon {
                            y: 12 - height / 2
                            scale: 0.8
                            text: app.modelData[0]
                            color: root.accent
                        }

                        Words {
                            x: 28
                            y: 12 - height / 2
                            text: app.modelData[1]
                            color: root.pal.m3onSurface
                            font: Tokens.font.label.medium
                        }
                    }
                }

                // The wallpapers to choose from.
                Repeater {
                    model: launcherPanel.papers ? 3 : 0

                    Thumb {
                        required property int index
                        readonly property bool chosen: index === (root.t < 10.85 ? 2 : 0)

                        x: 14 + index * 64
                        y: 20
                        width: 54
                        height: 46
                        tone: root.walls[index]
                        border.width: chosen ? 2 : 0
                        scale: chosen ? 1.14 : 0.92
                    }
                }

                // The search box.
                Rectangle {
                    x: 8
                    y: parent.height - 30
                    width: parent.width - 16
                    height: 22
                    radius: 11
                    color: root.pal.m3surfaceContainerHighest

                    MaterialIcon {
                        x: 6
                        y: 11 - height / 2
                        scale: 0.65
                        text: "search"
                        color: root.pal.m3onSurfaceVariant
                    }

                    Words {
                        x: 26
                        y: 11 - height / 2
                        text: launcherPanel.typed || "Type to search"
                        color: launcherPanel.typed ? root.pal.m3onSurface : root.pal.m3outline
                        font: Tokens.font.label.medium
                    }
                }
            }
        }

        // Dashboard.
        Drawer {
            id: dashPanel

            shown: root.dashboardUp
            blob: dashBg
            edge: "top"
            restX: 101
            restY: 6
            width: 300
            height: 118

            Repeater {
                model: ["dashboard", "queue_music", "speed", "cloud"]

                MaterialIcon {
                    required property int index
                    required property string modelData

                    x: 37.5 + index * 75 - width / 2
                    y: 13 - height / 2
                    scale: 0.7
                    text: modelData
                    fill: index === 0 ? 1 : 0
                    color: index === 0 ? root.accent : root.pal.m3onSurfaceVariant
                }
            }

            Rectangle {
                x: 24
                y: 24
                width: 27
                height: 2
                radius: 1
                color: root.accent
            }

            Tile {
                x: 8
                y: 32
                width: 82
                height: 78

                MaterialIcon {
                    x: 41 - width / 2
                    y: 24 - height / 2
                    text: "sunny"
                    fill: 1
                    color: root.pal.m3tertiary
                }

                Words {
                    x: 41 - width / 2
                    y: 44
                    text: "24°"
                    color: root.pal.m3onSurface
                    font: Tokens.font.title.small
                }
            }

            Tile {
                x: 96
                y: 32
                width: 116
                height: 78

                Grid {
                    anchors.centerIn: parent
                    columns: 7
                    spacing: 8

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
                x: 218
                y: 32
                width: 74
                height: 78

                Dab {
                    x: 19
                    y: 8
                    width: 36
                    height: 36
                    color: root.pal.m3secondaryContainer
                }

                MaterialIcon {
                    x: 37 - width / 2
                    y: 26 - height / 2
                    scale: 0.8
                    text: "music_note"
                    color: root.pal.m3onSecondaryContainer
                }

                Line {
                    x: 12
                    y: 52
                    width: 50
                }

                Line {
                    x: 12
                    y: 66
                    width: 50
                    opacity: 0.35
                }

                Line {
                    x: 12
                    y: 66
                    width: 14 + 36 * (root.t / root.script.len)
                    color: root.accent
                }
            }
        }

        // Notifications.
        Drawer {
            id: sidePanel

            shown: root.sidebarUp
            blob: sideBg
            edge: "right"
            restX: 334
            restY: 6
            width: 140
            height: 212

            Repeater {
                model: 3

                Tile {
                    required property int index

                    x: 8
                    y: 8 + index * 52
                    width: 124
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
                        width: 62
                    }

                    Line {
                        x: 36
                        y: 26
                        width: 78
                        opacity: 0.4
                    }
                }
            }
        }

        // Quick switches: Wi-Fi, Bluetooth, Settings and Do not disturb.
        Drawer {
            id: utilsPanel

            shown: root.utilitiesUp
            blob: utilsBg
            edge: "bottom"
            restX: 334
            restY: 212
            width: 140
            height: 52

            Repeater {
                model: ["wifi", "bluetooth", "settings", "do_not_disturb_on"]

                Rectangle {
                    id: toggle

                    required property int index
                    required property string modelData
                    readonly property bool on: index === 0 || (index === 3 && root.during("sidebar", 6.55, 7.3))

                    x: 10 + index * 31
                    y: 13
                    width: 27
                    height: 26
                    radius: on ? 8 : 13
                    color: on ? root.accent : root.pal.m3surfaceContainerHighest
                    scale: root.over(357.5 + index * 31, 238) ? 1.12 : 1

                    Behavior on radius {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    Behavior on scale {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    MaterialIcon {
                        anchors.centerIn: parent
                        scale: 0.75
                        text: toggle.modelData
                        color: toggle.on ? root.pal.m3onPrimary : root.pal.m3onSurface
                    }
                }
            }
        }

        // Volume and brightness.
        Drawer {
            id: osdPanel

            shown: root.osdUp
            blob: osdBg
            edge: "right"
            restX: 430
            restY: 60
            width: 44
            height: 150

            Repeater {
                model: 2

                Tile {
                    id: slider

                    required property int index
                    property real level: index === 1 ? 0.6 : root.loudness

                    x: 12
                    y: 10 + index * 68
                    width: 20
                    height: 62
                    radius: 10

                    // Held, it goes with the pointer; otherwise it glides.
                    Behavior on level {
                        enabled: !root.during("sound", 2.9, 4)

                        Anim {}
                    }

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

        // Power.
        Drawer {
            id: sessionPanel

            readonly property int chosen: root.keysWay ? (root.t < 9.4 ? 0 : 1) : root.over(446, 112) ? 1 : -1

            shown: root.sessionUp
            blob: sessionBg
            edge: "right"
            restX: 418
            restY: 32
            width: 56
            height: 206

            Repeater {
                model: ["logout", "power_settings_new", "bedtime", "cached"]

                Rectangle {
                    id: action

                    required property int index
                    required property string modelData
                    readonly property bool pointed: index === sessionPanel.chosen

                    x: 7
                    y: 8 + index * 49
                    width: 42
                    height: 42
                    radius: pointed ? 21 : 13
                    color: pointed ? root.accent : root.pal.m3surfaceContainerHighest

                    Behavior on radius {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    MaterialIcon {
                        anchors.centerIn: parent
                        text: action.modelData
                        color: action.pointed ? root.pal.m3onPrimary : root.pal.m3onSurface
                    }
                }
            }
        }

        // The mini taskbar.
        Drawer {
            id: dockPanel

            shown: root.dockUp
            blob: dockBg
            edge: "bottom"
            restX: 161
            restY: 226
            width: 180
            height: 38

            Repeater {
                model: ["public", "description", "folder", "terminal"]

                Item {
                    id: icon

                    required property int index
                    required property string modelData
                    // As the real one does: largest under the pointer.
                    readonly property real near: !root.keysWay && root.cursor.y > 220 ? Math.max(0, 1 - Math.abs(root.cursor.x - (185 + index * 44)) / 62) : 0
                    readonly property bool stowed: index === 1 && root.during("dock", 2.65, 4)
                    readonly property real side: 24 * (1 + 0.45 * near)

                    x: 24 + index * 44 - side / 2
                    y: dockPanel.height - 8 - side
                    width: side
                    height: side

                    Rectangle {
                        anchors.fill: parent
                        radius: width * 0.3
                        color: [root.pal.m3primaryContainer, root.pal.m3secondaryContainer, root.pal.m3tertiaryContainer, root.pal.m3surfaceContainerHighest][icon.index]
                        opacity: icon.stowed ? 0.5 : 1
                    }

                    MaterialIcon {
                        anchors.centerIn: parent
                        scale: icon.side / 30
                        text: icon.modelData
                        color: root.pal.m3onSurface
                        opacity: icon.stowed ? 0.5 : 1
                    }

                    // The dot under a window that is open.
                    Rectangle {
                        x: parent.width / 2 - width / 2
                        y: parent.height + 2
                        visible: icon.index < 2
                        width: icon.stowed ? 4 : 9
                        height: 3
                        radius: 1.5
                        color: root.accent

                        Behavior on width {
                            Anim {
                                type: Anim.FastSpatial
                            }
                        }
                    }
                }
            }
        }

        // What a right-click on a taskbar icon offers.
        PopMenu {
            x: 190
            y: 128
            shown: root.during("dock", 5.15, 7)
            entries: ["Minimise", "Float", "Move to", "Close window"]
            current: root.over(246, 192) ? 2 : -1
        }

        // The Settings window opens over the shell's panels, as a window does.
        Rectangle {
            id: prefs

            property real there: root.during("settings", 2.65, 5.85) || root.during("settings", 7.65, 10.6) ? 1 : 0

            x: 96
            y: 35
            width: 310
            height: 200
            radius: 16
            color: root.pal.m3surfaceContainer
            opacity: there
            visible: there > 0.001
            scale: 0.8 + 0.2 * there

            Behavior on there {
                Open {}
            }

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
                        readonly property bool on: index === 0 || (index === 1 && root.t > 3.8) || (index === 2 && root.t > 4.8)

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

            MaterialIcon {
                x: 296 - width / 2
                y: 16 - height / 2
                scale: 0.75
                text: "close"
                color: root.pal.m3onSurface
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
                opacity: on ? 0.65 + 0.35 * Math.sin((root.t - modelData[0]) * 9) : 0
            }
        }

        // ── The pointer ─────────────────────────────────────────────────────

        Item {
            anchors.fill: parent
            opacity: root.keysWay ? 0 : 1

            Behavior on opacity {
                Anim {
                    type: Anim.DefaultEffects
                }
            }

            // The ring of a click.
            Rectangle {
                readonly property var down: root.lastPress(root.t)
                readonly property real age: down && down[3] !== "scroll" ? (root.t - down[0]) / 0.45 : 1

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
                readonly property string held: root.cursor.held || root.place(root.t - 0.35).held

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
        }

        // ── What is happening ───────────────────────────────────────────────

        Rectangle {
            id: caption

            readonly property string words: {
                let now = "";
                for (const [from, text] of root.script.say)
                    if (root.t >= from)
                        now = text;
                return now;
            }
            readonly property var caps: (root.press?.[3] ?? []).reduce((all, cap) => all.concat(cap === "$win" ? (root.winKey ? ["Win"] : ["Ctrl", "Alt", "A"]) : [cap]), [])

            x: (screen.width - width) / 2 + (root.script.shift ?? 0)
            y: (root.keysWay ? root.script.keysTop : root.script.top) - 2
            width: line.implicitWidth + 20
            height: 26
            radius: 13
            color: root.pal.m3inverseSurface

            Row {
                id: line

                anchors.centerIn: parent
                spacing: 4

                MaterialIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    scale: 0.8
                    text: root.keysWay ? "keyboard" : "mouse"
                    fill: 1
                    color: root.pal.m3inverseOnSurface
                }

                // The keys, going down one after another and staying down.
                Repeater {
                    model: caption.caps

                    Rectangle {
                        id: cap

                        required property int index
                        required property string modelData
                        readonly property bool held: root.press !== null && root.t >= root.press[1] + index * 0.12 && root.t < root.press[2]

                        anchors.verticalCenter: parent.verticalCenter
                        anchors.verticalCenterOffset: held ? 1.5 : -0.5
                        width: Math.max(18, name.implicitWidth + 10)
                        height: 18
                        radius: 5
                        color: held ? root.accent : root.pal.m3inverseOnSurface
                        scale: held ? 0.94 : 1

                        // Plain, not faded: the letter has to change with its cap.
                        Text {
                            id: name

                            anchors.centerIn: parent
                            renderType: Text.QtRendering
                            text: cap.modelData
                            color: cap.held ? root.pal.m3onPrimary : root.pal.m3inverseSurface
                            font: Tokens.font.label.medium
                        }
                    }
                }

                Words {
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: 3
                    text: caption.words
                    color: root.pal.m3inverseOnSurface
                    font: Tokens.font.label.medium
                }
            }
        }
    }

    // ── Pieces ──────────────────────────────────────────────────────────────

    // The shell's text is drawn for its own size, which this picture is not at.
    component Words: StyledText {
        renderType: Text.QtRendering
    }

    // A panel's background, which the panel's contents wobble with.
    component Bg: BlobRect {
        required property Item panel
        property real amount: 0.1

        group: blobs
        x: panel.x
        y: panel.y
        implicitWidth: panel.width
        implicitHeight: panel.height
        radius: 14
        // The shell's own figure, made up for the screen being small.
        deformScale: amount * 4 / 10000
    }

    // A panel's contents, sliding out of an edge as the shell's panels do.
    component Drawer: Item {
        id: drawer

        property bool shown
        property string edge
        property real restX
        property real restY
        property var blob
        property real away: shown ? 0 : 1

        // Parked only just past the edge, as the real ones are: further out,
        // the shapes let the frame sink in over where they are.
        x: edge === "right" ? restX + (width + 4) * away : restX
        y: edge === "top" ? restY - (height + 4) * away : edge === "bottom" ? restY + (height + 4) * away : restY
        opacity: 1 - away
        visible: away < 0.999

        transform: Matrix4x4 {
            matrix: drawer.blob?.deformMatrix ?? Qt.matrix4x4()
        }

        Behavior on away {
            Anim {}
        }
    }

    // A menu, as the desktop's and the taskbar's are.
    component PopMenu: Rectangle {
        id: menu

        property bool shown
        property var entries: []
        property int current: -1
        property real there: shown ? 1 : 0
        property real widest: 0

        // As wide as its longest entry asks, whatever the font is.
        width: widest + 30
        height: entries.length * 24 + 10
        radius: 11
        color: root.pal.m3surfaceContainerHigh
        opacity: there
        visible: there > 0.001
        scale: 0.75 + 0.25 * there
        transformOrigin: Item.TopLeft

        Behavior on there {
            Anim {
                type: Anim.FastSpatial
            }
        }

        Repeater {
            model: menu.entries

            Rectangle {
                id: entry

                required property int index
                required property string modelData

                x: 5
                y: 5 + index * 24
                width: menu.width - 10
                height: 23
                radius: 7
                color: index === menu.current ? root.pal.m3secondaryContainer : "transparent"

                Words {
                    x: 9
                    anchors.verticalCenter: parent.verticalCenter
                    text: entry.modelData
                    color: root.pal.m3onSurface
                    font: Tokens.font.label.medium
                    onImplicitWidthChanged: menu.widest = Math.max(menu.widest, implicitWidth)
                    Component.onCompleted: menu.widest = Math.max(menu.widest, implicitWidth)
                }
            }
        }
    }

    component Tile: Rectangle {
        radius: 10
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

    component Thumb: Rectangle {
        id: paper

        property color tone

        radius: 10
        border.color: root.pal.m3onSurface
        gradient: Gradient {
            GradientStop {
                position: 0
                color: paper.tone
            }
            GradientStop {
                position: 1
                color: root.mix(root.pal.m3surfaceContainerLowest, paper.tone, 0.25)
            }
        }

        Behavior on scale {
            Anim {
                type: Anim.FastSpatial
            }
        }
    }

    // A window's move, on Caelestia's Hyprland curve.
    component Move: NumberAnimation {
        duration: 320
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.2, 0, 0, 1, 1, 1]
    }

    // A window opening or going away, on its other one.
    component Open: NumberAnimation {
        duration: 280
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.05, 0.7, 0.1, 1, 1, 1]
    }

    component Win: Rectangle {
        property bool current
        // The dot in its title bar, to tell one from another.
        property color mark: root.pal.m3outline
        property bool open: true
        property real there: open ? 1 : 0

        radius: 9
        color: root.pal.m3surface
        border.width: current ? 2 : 0
        border.color: root.accent
        opacity: there
        scale: 0.8 + 0.2 * there
        visible: there > 0.001

        Behavior on there {
            Open {}
        }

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
            width: Math.max(0, Math.min(46, parent.width - 32))
        }

        Line {
            x: 10
            y: 28
            width: Math.max(0, parent.width - 20)
            opacity: 0.4
        }

        Line {
            x: 10
            y: 39
            width: Math.max(0, (parent.width - 20) * 0.7)
            opacity: 0.4
        }
    }

    // ── What is on each desktop ─────────────────────────────────────────────

    Component {
        id: launcherDesk

        Item {
            Win {
                current: true
                x: 80
                y: 40
                width: 342
                height: 190
                mark: root.accent
                open: root.during("launcher", 3.65, 5.4) || root.during("launcher", 8.9, 10.9)
            }
        }
    }

    Component {
        id: dockDesk

        Item {
            id: tray

            // Alt and Tab bring the other window to the front; Win and Q then
            // close it, and the one left takes the room.
            readonly property bool swapped: root.during("dock", 9.8, 12.2)
            readonly property bool closed: root.during("dock", 11, 12.2)
            property real stow: root.during("dock", 2.65, 4) ? 1 : 0

            Behavior on stow {
                Open {
                    duration: 300
                }
            }

            Win {
                x: 36
                y: 40
                width: 211
                height: 178
                current: tray.swapped
                mark: root.pal.m3tertiary
                open: !tray.closed
            }

            Win {
                current: !tray.swapped
                x: (tray.closed ? 36 : 255) + (229 - 360) * tray.stow
                y: 40 + (245 - 129) * tray.stow
                width: tray.closed ? 430 : 211
                height: 178
                scale: 1 - 0.9 * tray.stow
                opacity: 1 - tray.stow
                mark: root.pal.m3secondary

                Behavior on x {
                    enabled: tray.stow === 0

                    Move {}
                }

                Behavior on width {
                    Move {}
                }
            }

            // Windows' own switcher, while Alt is held.
            Rectangle {
                x: 166
                y: 96
                width: 170
                height: 66
                radius: 12
                color: root.pal.m3surfaceContainerHigh
                visible: root.during("dock", 8.84, 9.8)

                Repeater {
                    model: 2

                    Rectangle {
                        required property int index

                        x: 10 + index * 80
                        y: 10
                        width: 70
                        height: 46
                        radius: 8
                        color: root.pal.m3surface
                        border.width: index === (root.t < 9.05 ? 0 : 1) ? 2 : 0
                        border.color: root.accent

                        Dab {
                            x: 6
                            y: 6
                            width: 8
                            height: 8
                            color: index === 0 ? root.pal.m3secondary : root.pal.m3tertiary
                        }

                        Line {
                            x: 8
                            y: 24
                            width: 48
                            opacity: 0.4
                        }
                    }
                }
            }
        }
    }

    Component {
        id: workspacesDesk

        Item {
            id: desks

            // Taken to the second workspace with Win, Shift and 2.
            readonly property bool carried: root.during("workspaces", 9.8, 12.2)
            property real shownAt: root.workspace

            Behavior on shownAt {
                Move {}
            }

            Win {
                current: true
                x: 36 + (1 - desks.shownAt) * 446
                y: 40
                width: desks.carried ? 430 : 211
                height: 216
                mark: root.accent

                Behavior on width {
                    Move {}
                }
            }

            // The one that can be taken along.
            Win {
                property real own: desks.carried ? 2 : 1

                current: desks.carried
                x: 255 + (own - desks.shownAt) * 446
                y: 40
                width: 211
                height: 216
                mark: root.pal.m3tertiary

                Behavior on own {
                    Move {}
                }
            }

            Win {
                current: !desks.carried
                x: 36 + (2 - desks.shownAt) * 446
                y: 40
                width: desks.carried ? 211 : 430
                height: 216
                mark: root.pal.m3secondary

                Behavior on width {
                    Move {}
                }
            }
        }
    }

    Component {
        id: tilingDesk

        Item {
            id: tiles

            readonly property bool resizing: root.during("tiling", 3.5, 5.1)
            // Where the two meet, following the edge while it is dragged.
            readonly property real split: resizing ? root.cursor.x : 251
            readonly property bool swapped: root.during("tiling", 1.75, 6.45) || root.during("tiling", 8.3, 12.55)
            readonly property bool floating: root.during("tiling", 9.84, 11.44)
            readonly property bool inHand: root.during("tiling", 1.1, 2.6) || root.during("tiling", 5.9, 7)

            // The one that makes room.
            Win {
                x: tiles.floating || tiles.swapped ? 36 : tiles.split + 4
                y: 14
                width: tiles.floating ? 430 : tiles.swapped ? tiles.split - 40 : 462 - tiles.split
                height: 242
                mark: root.pal.m3tertiary

                Behavior on x {
                    enabled: !tiles.resizing

                    Move {}
                }

                Behavior on width {
                    enabled: !tiles.resizing

                    Move {}
                }
            }

            // The one dragged: in the hand it goes where the pointer goes.
            Win {
                current: true
                mark: root.accent
                x: tiles.inHand ? root.cursor.x - (root.t < 4 ? 74 : 115) : tiles.floating ? 141 : tiles.swapped ? tiles.split + 4 : 36
                y: tiles.inHand ? root.cursor.y - 12 : tiles.floating ? 60 : 14
                width: tiles.floating ? 220 : tiles.swapped ? 462 - tiles.split : tiles.split - 40
                height: tiles.floating ? 150 : 242
                opacity: tiles.inHand ? 0.85 : 1
                scale: tiles.inHand ? 0.96 : 1

                Behavior on x {
                    enabled: !tiles.inHand && !tiles.resizing

                    Move {}
                }

                Behavior on y {
                    enabled: !tiles.inHand

                    Move {}
                }

                Behavior on width {
                    enabled: !tiles.resizing

                    Move {}
                }

                Behavior on height {
                    Move {}
                }
            }
        }
    }

    Component {
        id: widgetsDesk

        Item {
            id: desk

            readonly property bool editing: root.during("widgets", 11.1, 14)
            // The clock follows the pointer while it is dragged, stays where it
            // was let go, and goes back when that is undone.
            readonly property bool dragged: root.during("widgets", 4, 5.2)
            readonly property bool moved: root.during("widgets", 5.2, 12.62)
            readonly property bool there: root.during("widgets", 2.95, 14)

            // The grid of edit mode.
            Repeater {
                model: 140

                Rectangle {
                    required property int index

                    x: 52 + index % 14 * 30
                    y: 26 + Math.floor(index / 14) * 24
                    width: 2
                    height: 2
                    radius: 1
                    color: root.pal.m3onSurface
                    opacity: desk.editing ? 0.3 : 0
                }
            }

            Rectangle {
                x: desk.dragged ? root.cursor.x - 92 : desk.moved ? 48 : 178
                y: desk.dragged ? root.cursor.y - 38 : desk.moved ? 44 : 88
                width: 128
                height: 64
                radius: 16
                color: root.pal.m3surfaceContainer
                opacity: desk.there ? 1 : 0
                scale: desk.there ? 1 : 0.5

                Behavior on x {
                    enabled: !desk.dragged

                    Anim {}
                }

                Behavior on y {
                    enabled: !desk.dragged

                    Anim {}
                }

                Behavior on scale {
                    Anim {
                        type: Anim.FastSpatial
                    }
                }

                Words {
                    anchors.centerIn: parent
                    text: "12:45"
                    color: root.accent
                    font: Tokens.font.headline.medium
                }

                // Taken hold of: its frame and handles.
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -4
                    radius: 18
                    color: "transparent"
                    border.width: 1.5
                    border.color: root.accent
                    visible: desk.editing || desk.dragged

                    Repeater {
                        model: 4

                        Rectangle {
                            required property int index

                            x: index % 2 ? parent.width - 5 : -2
                            y: index < 2 ? -2 : parent.height - 5
                            width: 7
                            height: 7
                            radius: 3.5
                            color: root.accent
                        }
                    }
                }
            }

            // One laid along a wall.
            Rectangle {
                x: 346
                y: 66
                width: 104
                height: 110
                radius: 14
                color: root.pal.m3surfaceContainer
                opacity: root.during("widgets", 5.8, 14) ? 1 : 0
                transform: Rotation {
                    origin.x: 52
                    origin.y: 55
                    axis.x: 0
                    axis.y: 1
                    axis.z: 0
                    angle: -42 * root.part(6.1, 6.9)
                }

                Behavior on opacity {
                    Anim {
                        type: Anim.DefaultEffects
                    }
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

            Rectangle {
                x: 201
                y: desk.editing ? 14 : -30
                width: 100
                height: 22
                radius: 11
                color: root.pal.m3primaryContainer
                visible: y > -28

                Behavior on y {
                    Anim {}
                }

                Words {
                    anchors.centerIn: parent
                    text: "Editing  ·  Done"
                    color: root.pal.m3onPrimaryContainer
                    font: Tokens.font.label.medium
                }
            }

            PopMenu {
                x: 234
                y: 80
                shown: root.during("widgets", 1.55, 2.95)
                entries: ["Clock", "Lyrics", "Weather"]
                current: root.over(270, 99) ? 0 : -1
            }
        }
    }

    Component {
        id: coloursDesk

        Item {
            id: paint

            property real window: root.during("colours", 2.35, 6.3) ? 1 : 0

            Behavior on window {
                Open {}
            }

            Win {
                current: true
                x: 68
                y: 30
                width: 190
                height: 108
                mark: root.accent
            }

            Rectangle {
                x: 276
                y: 30
                width: 158
                height: 108
                radius: 14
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

            // Settings, on its wallpaper page.
            Rectangle {
                x: 98
                y: 36
                width: 300
                height: 150
                radius: 16
                color: root.shellColour
                opacity: paint.window
                visible: paint.window > 0.001
                scale: 0.8 + 0.2 * paint.window

                Words {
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
                    model: 3

                    Thumb {
                        required property int index

                        x: 16 + index * 92
                        y: 60
                        width: 80
                        height: 56
                        tone: root.walls[index]
                        scale: root.pick === index ? 1.08 : 0.94
                        border.width: root.pick === index ? 2 : 0
                    }
                }
            }

            PopMenu {
                x: 126
                y: 150
                shown: root.during("colours", 1.15, 2.35)
                entries: ["Add widget", "Edit widgets", "Wallpaper & style"]
                current: root.over(186, 220) ? 2 : -1
            }
        }
    }
}
