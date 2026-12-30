pragma ComponentBehavior: Bound

import QtQuick
import Quickshell.Services.Mpris
import Caelestia.Config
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
    readonly property real artSize: wide ? Math.round(cfg.width * 0.32 * s) : cfg.width * s
    readonly property real detailsWidth: wide && cfg.art !== "none" ? cfg.width * s - artSize - 14 * s : cfg.width * s
    property real position

    blank: !player && cfg.hideIdle
    implicitWidth: cfg.width * s
    implicitHeight: wide ? Math.max(cfg.art !== "none" ? artSize : 0, details.implicitHeight) : (cfg.art !== "none" ? artSize + 10 * s : 0) + details.implicitHeight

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

        visible: root.cfg.art !== "none"
        width: root.artSize
        height: root.artSize
        y: root.wide ? (root.height - height) / 2 : 0
        radius: root.cfg.art === "circle" ? width / 2 : root.cfg.art === "square" ? 0 : Math.max(8, root.cfg.radius - root.cfg.padding + 4) * root.s

        Rectangle {
            anchors.fill: parent
            color: Qt.alpha(root.accent, 0.16)

            MaterialIcon {
                anchors.centerIn: parent
                visible: picture.status !== Image.Ready
                text: "music_note"
                color: root.accent
                fontStyle: Tokens.font.icon.size(Math.max(1, art.width * 0.22)).build()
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

        x: root.wide && art.visible ? art.width + 14 * root.s : 0
        y: root.wide ? (root.height - implicitHeight) / 2 : art.visible ? art.height + 10 * root.s : 0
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
                y: 8 * root.s
                width: parent.width
                height: (seek.containsMouse ? 7 : 5) * root.s
                radius: height / 2
                color: Qt.alpha(root.ink, 0.18)

                Rectangle {
                    width: Math.max(parent.height, parent.width * bar.done)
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
                anchors.bottom: parent.bottom
                cfg: root.cfg
                size: 11 * root.s
                weight: 500
                opacity: 0.65
                text: root.time(root.position)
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

        MaterialIcon {
            anchors.centerIn: parent
            text: control.icon
            fill: 1
            fontStyle: Tokens.font.icon.size(Math.max(1, (control.main ? 17 : 14) * root.s)).build()
            color: control.main ? Colours.palette.m3surface : control.lit ? root.accent : root.ink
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
}
