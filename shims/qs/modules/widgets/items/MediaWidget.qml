pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Shapes
import Quickshell.Services.Mpris
import Caelestia.Config
import Vaelestia
import qs.components
import qs.services
import qs.modules.widgets

// What is playing: cover, title, progress and buttons, tall or wide.
WidgetBase {
    id: root

    readonly property var player: Players.active
    readonly property bool wide: cfg.layout === "row"
    readonly property color accent: WidgetStyle.colour(cfg.accentColour)
    readonly property color ink: WidgetStyle.colour(cfg.textColour)
    readonly property string cover: player ? Players.getArtUrl(player) : ""
    readonly property bool pictured: cfg.art !== "none"
    readonly property real ownArt: wide ? Math.round(cfg.width * 0.32 * s) : cfg.width * s
    readonly property real buttonsLeast: (cfg.controls ? (cfg.extras ? 176 : 116) : 100) * s
    // The cover's box. Dragged wider or taller by a side it shows that much
    // more or less of the picture, cropped, never pulled out of shape.
    readonly property real artHeight: !pictured ? 0 : roomH <= 0 ? ownArt : wide ? Math.max(details.implicitHeight, roomH) : Math.max(40 * s, roomH - 10 * s - details.implicitHeight)
    readonly property real artWidth: !pictured ? 0 : !wide ? implicitWidth : Math.min(roomH > 0 ? artHeight : ownArt, Math.max(40 * s, implicitWidth - 14 * s - buttonsLeast))
    readonly property real detailsWidth: wide && pictured ? implicitWidth - artWidth - 14 * s : implicitWidth
    property real position

    blank: !player && cfg.hideIdle
    leastW: wide && pictured ? 54 * s + buttonsLeast : buttonsLeast
    leastH: details.implicitHeight + (wide || !pictured ? 0 : 50 * s)
    implicitWidth: roomW > 0 ? Math.max(leastW, roomW) : cfg.width * s
    implicitHeight: wide || !pictured ? Math.max(artHeight, details.implicitHeight, roomH) : artHeight + 10 * s + details.implicitHeight

    function time(seconds: real): string {
        if (!(seconds >= 0) || seconds > 359999)
            return "--:--";
        const h = Math.floor(seconds / 3600);
        const m = Math.floor(seconds % 3600 / 60);
        const sec = String(Math.floor(seconds % 60)).padStart(2, "0");
        return h ? `${h}:${String(m).padStart(2, "0")}:${sec}` : `${m}:${sec}`;
    }

    function sync(): void {
        position = player?.position ?? 0;
    }

    onPlayerChanged: sync()
    onCoverChanged: pop.restart()

    // ── Rust Edition (Settings > Experiments) ────────────────────────────────
    // How far the song is, as a bar and a time, is drawn by the other program,
    // where the ones here would have been.
    readonly property bool rust: RustEdition.media && !editing && cfg.progress && !blank

    onRustChanged: rust ? tell() : RustEdition.remove(uid)
    onPositionChanged: {
        if (rust)
            tell();
    }
    Component.onDestruction: RustEdition.remove(uid)

    function tell(): void {
        const at = RustEdition.place(root);
        if (!at) {
            RustEdition.remove(uid);
            return;
        }
        const origin = groove.mapToItem(root, 0, 0);
        const height = groove.height;
        const shapes = [RustEdition.box(origin.x, origin.y, Math.max(height, groove.width * bar.done), height, height / 2, accent)];
        // The time so far, at the bar's lower left.
        const font = elapsed.font;
        const stamp = [time(position), font.family, font.pixelSize, font.weight, font.italic, at.scale].join("/");
        if (clock?.stamp !== stamp || !RustEdition.holds(uid, clock.name)) {
            const row = Desktop.textRows(time(position), font, 0, Text.AlignLeft, at.scale, true).rows[0];
            const name = `t${++made}`;
            RustEdition.hold(uid, name, row.data);
            clock = {
                stamp,
                name,
                x: row.x,
                y: row.y,
                w: row.w,
                h: row.h
            };
        }
        const place = elapsed.mapToItem(root, 0, 0);
        shapes.push(RustEdition.picture(clock.name, place.x + clock.x, place.y + clock.y, clock.w, clock.h, Qt.alpha(ink, ink.a * elapsed.faint), []));
        RustEdition.scene(uid, at, cfg.shadow && cfg.background !== "card", live, shapes);
        RustEdition.keep(uid, [clock.name]);
    }

    // The picture of the time, and how many there have been.
    property var clock: null
    property int made

    // For the widget moving or fading, and the bar's hover.
    Connections {
        function onBeat(): void {
            root.tell();
        }

        target: WidgetStore
        enabled: root.rust
    }

    Anim {
        id: pop

        target: art
        property: "scale"
        from: 0.85
        to: 1
        type: Anim.FastSpatial
    }

    Connections {
        function onPositionChanged(): void {
            root.sync();
        }

        target: root.player
    }

    Timer {
        running: root.live && root.cfg.progress && (root.player?.isPlaying ?? false)
        interval: 500
        repeat: true
        triggeredOnStart: true
        onTriggered: root.sync()
    }

    ClipRect {
        id: art

        readonly property bool round: root.cfg.art === "circle"

        visible: root.pictured
        width: round ? Math.min(root.artWidth, root.artHeight) : root.artWidth
        height: round ? width : root.artHeight
        x: ((root.wide ? root.artWidth : root.width) - width) / 2
        y: root.wide ? (root.height - height) / 2 : (root.artHeight - height) / 2
        radius: round ? width / 2 : root.cfg.art === "square" ? 0 : Math.max(8, root.cfg.radius - root.cfg.padding + 4) * root.s

        Rectangle {
            anchors.fill: parent
            color: Qt.alpha(root.accent, 0.16)

            MaterialIcon {
                anchors.centerIn: parent
                visible: picture.status !== Image.Ready
                text: "music_note"
                color: root.accent
                fontStyle: Tokens.font.icon.size(Math.max(1, Math.min(art.width, art.height) * 0.22)).build()
            }

            Image {
                id: picture

                anchors.fill: parent
                source: root.cover
                asynchronous: true
                fillMode: Image.PreserveAspectCrop
                sourceSize.width: 1600 // as large as a widget gets; small art is not enlarged
                smooth: true
                mipmap: true
            }
        }
    }

    Column {
        id: details

        x: root.wide && root.pictured ? root.artWidth + 14 * root.s : 0
        y: !root.wide && root.pictured ? root.artHeight + 10 * root.s : (root.height - implicitHeight) / 2
        width: root.detailsWidth
        spacing: 2 * root.s

        WidgetText {
            width: parent.width
            cfg: root.cfg
            size: 18 * root.s
            elide: Text.ElideRight
            text: root.player?.trackTitle || "Nothing playing"
        }

        WidgetText {
            width: parent.width
            visible: root.cfg.artist
            cfg: root.cfg
            size: 13 * root.s
            weight: Math.min(500, root.cfg.weight)
            elide: Text.ElideRight
            opacity: 0.7
            text: root.player?.trackArtist || " "
        }

        Item {
            id: bar

            readonly property real length: root.player?.length ?? 0
            readonly property real done: length > 0 ? Math.max(0, Math.min(1, root.position / length)) : 0
            readonly property bool seekable: (root.player?.canSeek ?? false) && length > 0 && !root.editing

            visible: root.cfg.progress
            width: parent.width
            height: 30 * root.s

            Rectangle {
                id: groove

                y: 8 * root.s
                width: parent.width
                height: (seek.containsMouse ? 7 : 5) * root.s
                radius: height / 2
                color: Qt.alpha(root.ink, 0.18)

                Rectangle {
                    visible: !root.rust
                    width: root.rust ? 0 : Math.max(parent.height, parent.width * bar.done)
                    height: parent.height
                    radius: height / 2
                    color: root.accent
                }

                Behavior on height {
                    NumberAnimation {
                        duration: 120
                    }
                }
            }

            MouseArea {
                id: seek

                width: parent.width
                height: 20 * root.s
                enabled: bar.seekable
                hoverEnabled: enabled
                cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: event => {
                    root.position = Math.max(0, Math.min(1, event.x / width)) * bar.length;
                    root.player.position = root.position;
                }
            }

            WidgetText {
                id: elapsed

                readonly property real faint: 0.65

                anchors.bottom: parent.bottom
                cfg: root.cfg
                size: 11 * root.s
                weight: 500
                opacity: root.rust ? 0 : faint
                text: root.rust ? "0:00" : root.time(root.position)
            }

            WidgetText {
                anchors.bottom: parent.bottom
                anchors.right: parent.right
                cfg: root.cfg
                size: 11 * root.s
                weight: 500
                opacity: 0.65
                text: bar.length > 0 ? root.time(bar.length) : "--:--"
            }
        }

        Row {
            id: buttons

            visible: root.cfg.controls
            anchors.horizontalCenter: parent.horizontalCenter
            topPadding: 4 * root.s
            spacing: Math.max(0, Math.min(14 * root.s, (parent.width - (root.cfg.extras ? 176 : 116) * root.s) / 4))

            Control {
                visible: root.cfg.extras
                icon: "shuffle"
                lit: root.player?.shuffle ?? false
                usable: root.player?.shuffleSupported ?? false
                onPressed: root.player.shuffle = !root.player.shuffle
            }

            Control {
                icon: "skip_previous"
                usable: root.player?.canGoPrevious ?? false
                onPressed: root.player.previous()
            }

            Control {
                icon: root.player?.isPlaying ? "pause" : "play_arrow"
                main: true
                usable: root.player?.canTogglePlaying ?? false
                onPressed: root.player.togglePlaying()
            }

            Control {
                icon: "skip_next"
                usable: root.player?.canGoNext ?? false
                onPressed: root.player.next()
            }

            Control {
                visible: root.cfg.extras
                icon: root.player?.loopState === MprisLoopState.Track ? "repeat_one" : "repeat"
                lit: (root.player?.loopState ?? MprisLoopState.None) !== MprisLoopState.None
                usable: root.player?.loopSupported ?? false
                onPressed: {
                    const state = root.player.loopState;
                    root.player.loopState = state === MprisLoopState.None ? MprisLoopState.Playlist : state === MprisLoopState.Playlist ? MprisLoopState.Track : MprisLoopState.None;
                }
            }
        }
    }

    component Control: Rectangle {
        id: control

        property string icon
        property bool main
        property bool lit
        property bool usable: true

        signal pressed

        anchors.verticalCenter: parent.verticalCenter
        width: (main ? 40 : 30) * root.s
        height: width
        radius: width / 2
        color: main ? root.accent : area.containsMouse ? Qt.alpha(root.ink, 0.12) : "transparent"
        opacity: usable ? 1 : 0.35
        scale: area.pressed ? 0.84 : area.containsMouse && usable ? 1.12 : 1

        Behavior on scale {
            Anim {
                type: Anim.FastSpatial
            }
        }

        readonly property color inkHere: main ? Colours.palette.m3surface : lit ? root.accent : root.ink
        readonly property real iconSize: Math.max(1, (main ? 17 : 14) * root.s)

        Mark {
            id: mark

            anchors.centerIn: parent
            visible: control.icon in mark.shapes
            icon: control.icon
            colour: control.inkHere
            // An icon font's em, in pixels, for a size in points.
            em: control.iconSize * 4 / 3
        }

        // Shuffle and repeat: lines only, which the font draws well.
        MaterialIcon {
            anchors.centerIn: parent
            visible: !(control.icon in mark.shapes)
            text: control.icon
            fontStyle: Tokens.font.icon.size(control.iconSize).build()
            color: control.inkHere
            renderType: Text.QtRendering
        }

        MouseArea {
            id: area

            anchors.fill: parent
            enabled: control.usable && !root.editing
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: control.pressed()
        }
    }

    // Play, pause and skip, drawn as shapes: the icon font's filled ones are
    // two outlines on top of each other, which leaves holes and white seams
    // once a widget is stretched. On the font's 24 by 24 grid.
    component Mark: Item {
        id: mark

        property string icon
        property color colour
        property real em

        readonly property var shapes: ({
                play_arrow: {
                    path: "M 8 6.5 Q 8 5 9.27 5.81 L 17.73 11.19 Q 19 12 17.73 12.81 L 9.27 18.19 Q 8 19 8 17.5 Z",
                    bars: []
                },
                pause: {
                    path: "",
                    bars: [[6, 5, 4], [14, 5, 4]]
                },
                skip_next: {
                    path: "M 6 7.3 Q 6 6 7.06 6.75 L 13.44 11.25 Q 14.5 12 13.44 12.75 L 7.06 17.25 Q 6 18 6 16.7 Z",
                    bars: [[16, 6, 2]]
                },
                skip_previous: {
                    path: "M 18 7.3 Q 18 6 16.94 6.75 L 10.56 11.25 Q 9.5 12 10.56 12.75 L 16.94 17.25 Q 18 18 18 16.7 Z",
                    bars: [[6, 6, 2]]
                }
            })
        readonly property var shape: shapes[icon] ?? null

        width: em
        height: em

        Shape {
            anchors.fill: parent
            visible: (mark.shape?.path ?? "") !== ""
            preferredRendererType: Shape.CurveRenderer

            ShapePath {
                fillColor: mark.colour
                strokeWidth: -1
                scale: Qt.size(mark.em / 24, mark.em / 24)

                PathSvg {
                    path: mark.shape?.path ?? ""
                }
            }
        }

        Repeater {
            model: mark.shape?.bars ?? []

            Rectangle {
                required property var modelData

                x: modelData[0] * mark.em / 24
                y: modelData[1] * mark.em / 24
                width: modelData[2] * mark.em / 24
                height: (24 - 2 * modelData[1]) * mark.em / 24
                radius: mark.em / 24
                color: mark.colour
                antialiasing: true
            }
        }
    }
}
