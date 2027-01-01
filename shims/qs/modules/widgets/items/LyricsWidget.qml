pragma ComponentBehavior: Bound

import QtQuick
import Caelestia.Config
import Caelestia.Services
import Vaelestia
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
            if (root.following)
                root.sync();
            if (root.rust)
                root.tell();
        }

        target: WidgetStore
        enabled: root.following || root.rust
    }

    // ── Rust Edition (Settings > Experiments) ────────────────────────────────
    // The words are drawn by the other program: here they are only laid out and
    // moved, in properties that show nothing, so Qt's window is left alone.
    // Except while editing, and before there are words.
    readonly property bool rust: RustEdition.lyrics && !editing && present

    // Each line's height and how far down the sheet it starts, and where its
    // rows are once it has been near enough to be seen.
    property var laid: null
    property var madeFor: ""
    property int generation // of the laying out: pictures are named by it
    readonly property real goal: {
        const line = laid?.[Math.max(0, current)];
        return line ? Math.round((height - line.height) / 2 - line.top) : 0;
    }
    property real scroll: goal

    Behavior on scroll {
        enabled: root.arrived

        Anim {
            type: Anim.DefaultSpatial
        }
    }

    onScrollChanged: {
        if (rust)
            tell();
    }
    onRustChanged: rust ? tell() : drop()
    onLinesChanged: laid = null
    Component.onDestruction: RustEdition.remove(uid)

    function drop(): void {
        laid = null;
        madeFor = "";
        RustEdition.remove(uid);
    }

    function tell(): void {
        const at = RustEdition.place(root);
        if (!at) {
            RustEdition.remove(uid);
            return;
        }
        // Laid out again when anything it goes by changes.
        const font = pen.font;
        const stamp = [width, font.family, font.pixelSize, font.weight, font.italic, cfg.spacing * s, across, at.scale].join("/");
        if (!laid || stamp !== madeFor) {
            RustEdition.forget(uid);
            madeFor = stamp;
            ++generation;
            let top = 0;
            laid = lines.map(text => {
                const height = Desktop.textRows(text || "♪", font, width, across, at.scale, false).height;
                const line = {
                    text: text || "♪",
                    top,
                    height: Math.ceil(height),
                    rows: null
                };
                top += line.height + cfg.spacing * s;
                return line;
            });
        }
        const shapes = [RustEdition.clip(0, 0, width, height)];
        const seen = [];
        for (let i = 0; i < laid.length; ++i) {
            const line = laid[i];
            const top = line.top + scroll;
            if (top + line.height < -line.height || top > height + line.height)
                continue;
            const state = moving.objectAt(i);
            if (!state)
                continue;
            const now = i === current;
            // In a height of one's own, a line the edge would cut through is
            // not drawn.
            const whole = roomH <= 0 || (top >= -2 && top + line.height <= height + 2);
            const fade = now ? 1 : whole ? state.fade : 0;
            if (fade <= 0.005)
                continue;
            if (!line.rows || line.rows.some(row => !RustEdition.holds(uid, row.name))) {
                line.rows = Desktop.textRows(line.text, font, width, across, at.scale, true).rows.map((row, r) => {
                    const name = `${generation}.${i}.${r}`;
                    RustEdition.hold(uid, name, row.data);
                    return {
                        name,
                        x: row.x,
                        y: row.y,
                        w: row.w,
                        h: row.h,
                        words: row.words
                    };
                });
            }
            // Smaller about the side it is set against.
            const k = state.size;
            const ox = cfg.align === "right" ? width : cfg.align === "center" ? width / 2 : 0;
            const oy = top + line.height / 2;
            const tint = now ? bright : other;
            const colour = Qt.alpha(tint, tint.a * fade);
            line.rows.forEach(row => {
                seen.push(row.name);
                const spans = now && cfg.sweep && line.text !== "♪" ? row.words.map(word => {
                    const reach = progress * line.text.length + 1;
                    const part = Math.max(0, Math.min(1, (reach - word[2]) / Math.max(1, word[3] - word[2])));
                    return [(word[0] - row.x - 2) * k, (word[1] - row.x + 2) * k, 0.4 + 0.6 * part];
                }) : [];
                shapes.push(RustEdition.picture(row.name, ox + (row.x - ox) * k, oy + (top + row.y - oy) * k, row.w * k, row.h * k, colour, spans));
            });
        }
        RustEdition.scene(uid, at, cfg.shadow && cfg.background !== "card", live, shapes);
        // The pictures of lines gone from view are let go.
        RustEdition.keep(uid, seen);
    }

    // The font the words have, for the other program's pictures of them.
    WidgetText {
        id: pen

        visible: false
        cfg: root.cfg
        face: root.face
        size: root.cfg.fontSize * root.s
    }

    // How big and how faint each line is, moving as Qt's lines do.
    Instantiator {
        id: moving

        model: root.rust ? root.lines.length : 0

        delegate: QtObject {
            id: state

            required property int index
            readonly property bool now: index === root.current
            readonly property int away: Math.abs(index - Math.max(0, root.current))
            property real size: now ? 1 : 0.9
            property real fade: now ? 1 : Math.max(0.12, 1 - Math.max(0, away - 1) * 0.28) * root.cfg.otherOpacity

            Behavior on size {
                Anim {
                    type: Anim.FastSpatial
                }
            }

            Behavior on fade {
                Anim {
                    type: Anim.DefaultEffects
                }
            }
        }
    }

    // A line is clicked to play from it, where Qt has no line of its own there.
    MouseArea {
        anchors.fill: parent
        visible: root.rust
        enabled: !root.editing && (Players.active?.canSeek ?? false)
        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: event => {
            const p = Players.active;
            const i = root.laid?.findIndex(line => event.y >= line.top + root.scroll && event.y < line.top + root.scroll + line.height) ?? -1;
            if (p && i >= 0) {
                p.position = Lyrics.timeForIndex(i) + root.delay;
                root.position = Lyrics.timeForIndex(i);
            }
        }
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
        visible: root.present && !root.rust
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

                model: root.rust ? [] : root.lines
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
