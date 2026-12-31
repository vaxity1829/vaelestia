pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import Caelestia.Services
import qs.components
import qs.services
import qs.modules.widgets

// The playing song's words, the current line bright and, with `sweep`, lighting
// up as it is sung.
WidgetBase {
    id: root

    property real position
    property bool arrived // the sheet has its first place: moves are animated
    property int built // lines made so far, for the sheet to find its place
    readonly property list<string> lines: Lyrics.lyrics
    readonly property bool present: Lyrics.hasLyrics && (Players.active !== null)
    readonly property int current: {
        lines; // again when the song changes
        return present ? Lyrics.indexForTime(position) : -1;
    }
    // Seconds a letter takes in this song, going by the time its lines have:
    // the middle one, so that a held note or a break does not set it.
    readonly property real pace: {
        const rates = [];
        for (let i = 0; i + 1 < lines.length; ++i) {
            const gap = Lyrics.timeForIndex(i + 1) - Lyrics.timeForIndex(i);
            if (lines[i].length > 4 && gap > 0 && gap < 15)
                rates.push(gap / lines[i].length);
        }
        rates.sort((a, b) => a - b);
        return rates.length ? rates[Math.floor(rates.length / 2)] : 0.085;
    }
    // How far through the current line, 0 to 1.
    readonly property real progress: {
        const i = current;
        if (i < 0)
            return 0;
        const from = Lyrics.timeForIndex(i);
        const next = Lyrics.timeForIndex(i + 1);
        // Over the whole of the line's time, so a slow line is not run through
        // early; but where a break follows, no more than half as long again as
        // the song's own pace would take.
        const sung = Math.max(1, (lines[i]?.length ?? 0) * pace);
        const span = next > from ? Math.min((next - from) * 0.95, sung * 1.5) : sung;
        return Math.max(0, Math.min(1, (position - from) / span));
    }

    readonly property string face: WidgetStyle.family(cfg.font, WidgetStyle.sans)
    readonly property color bright: WidgetStyle.colour(cfg.textColour)
    readonly property color other: WidgetStyle.colour(cfg.otherColour)
    readonly property int across: cfg.align === "right" ? Text.AlignRight : cfg.align === "center" ? Text.AlignHCenter : Text.AlignLeft
    readonly property real rowHeight: metrics.height + cfg.spacing * s

    blank: !present && cfg.hideEmpty
    leastW: 120 * s
    leastH: Math.ceil(metrics.height)
    implicitWidth: roomW > 0 ? Math.max(leastW, roomW) : cfg.width * s
    implicitHeight: roomH > 0 ? Math.max(leastH, roomH) : Math.ceil(rowHeight * cfg.lines)

    function track(): void {
        const p = Players.active;
        if (p)
            Lyrics.setTrack(p.trackArtist, p.trackTitle, p.trackAlbum, p.length);
        else
            Lyrics.clearTrack();
    }

    // The words this much later than the player's clock (Bluetooth sound
    // arrives late), or sooner.
    readonly property real delay: cfg.timing ?? 0

    function sync(): void {
        position = (Players.active?.position ?? 0) - delay;
    }

    onDelayChanged: sync()

    // As StyledText takes it.
    function markup(text: string): string {
        return text.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
    }

    // The line lit as far as it has been sung, each word brightening as the
    // singing passes through it rather than all at once.
    function swept(text: string): string {
        const reach = progress * text.length + 1;
        let at = 0;
        return text.split(" ").map(word => {
            const part = Math.max(0, Math.min(1, (reach - at) / Math.max(1, word.length)));
            at += word.length + 1;
            return `<font color="${Qt.alpha(bright, 0.4 + 0.6 * part)}">${markup(word)}</font>`;
        }).join(" ");
    }

    Component.onCompleted: {
        track();
        sync();
    }

    Connections {
        function onActiveChanged(): void {
            root.track();
            root.sync();
        }

        target: Players
    }

    Connections {
        function onTrackMetadataChanged(): void {
            root.track();
            root.sync();
        }

        function onPositionChanged(): void {
            root.sync();
        }

        function onPlaybackStateChanged(): void {
            root.sync();
        }

        target: Players.active
    }

    // On the widgets' beat: a timer of its own would double the redraws.
    readonly property bool following: live && present && (Players.active?.isPlaying ?? false)

    onFollowingChanged: sync()

    Connections {
        function onBeat(): void {
            root.sync();
        }

        target: WidgetStore
        enabled: root.following
    }

    Timer {
        running: true
        interval: 200
        onTriggered: root.arrived = true
    }

    FontMetrics {
        id: metrics

        font.family: root.face
        font.pixelSize: Math.round(root.cfg.fontSize * root.s)
        font.weight: root.cfg.weight
        font.italic: root.cfg.italic
    }

    Item {
        id: view

        anchors.fill: parent
        visible: root.present
        clip: true

        Column {
            id: sheet

            width: view.width
            spacing: root.cfg.spacing * root.s
            // The line being sung held in the middle; it springs to the next.
            y: {
                root.built;
                root.lines;
                const line = rows.itemAt(Math.max(0, root.current));
                return line ? Math.round((view.height - line.height) / 2 - line.y) : 0;
            }

            Behavior on y {
                enabled: root.arrived

                Anim {
                    type: Anim.DefaultSpatial
                }
            }

            Repeater {
                id: rows

                model: root.lines
                onItemAdded: root.built++

                delegate: WidgetText {
                    id: line

                    required property string modelData
                    required property int index
                    readonly property bool now: index === root.current
                    readonly property int away: Math.abs(index - Math.max(0, root.current))
                    // In a height of one's own, a line the edge would cut
                    // through is not drawn.
                    readonly property bool whole: root.roomH <= 0 || (y + sheet.y >= -2 && y + height + sheet.y <= view.height + 2)

                    width: sheet.width
                    cfg: root.cfg
                    face: root.face
                    size: root.cfg.fontSize * root.s
                    wrapMode: Text.Wrap
                    horizontalAlignment: root.across
                    textFormat: now && root.cfg.sweep ? Text.StyledText : Text.PlainText
                    text: now && root.cfg.sweep && modelData ? root.swept(modelData) : modelData || "♪"
                    color: now ? root.bright : root.other
                    // Fainter the further from the line being sung.
                    opacity: now ? 1 : whole ? Math.max(0.12, 1 - Math.max(0, away - 1) * 0.28) * root.cfg.otherOpacity : 0
                    // The one being sung stands out, with a bounce.
                    scale: now ? 1 : 0.9
                    transformOrigin: root.cfg.align === "right" ? Item.Right : root.cfg.align === "center" ? Item.Center : Item.Left

                    Behavior on scale {
                        Anim {
                            type: Anim.FastSpatial
                        }
                    }

                    Behavior on opacity {
                        Anim {
                            type: Anim.DefaultEffects
                        }
                    }

                    MouseArea {
                        anchors.fill: parent
                        enabled: !root.editing && (Players.active?.canSeek ?? false)
                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                        onClicked: {
                            const p = Players.active;
                            if (p) {
                                p.position = Lyrics.timeForIndex(line.index) + root.delay;
                                root.position = Lyrics.timeForIndex(line.index);
                            }
                        }
                    }
                }
            }
        }
    }

    WidgetText {
        anchors.fill: parent
        visible: !root.present
        cfg: root.cfg
        face: root.face
        size: root.cfg.fontSize * root.s
        wrapMode: Text.Wrap
        horizontalAlignment: root.across
        verticalAlignment: Text.AlignVCenter
        opacity: 0.5
        text: !Players.active ? "♪ Lyrics of what's playing show here" : Lyrics.loading ? "♪ Looking for lyrics…" : "♪ No lyrics for this one"
    }
}
