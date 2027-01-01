pragma Singleton

// Rust Edition (Settings > Experiments): the moving parts of some widgets are
// drawn by a program of their own, written in Rust (rust/), so the shell's
// widget window stays still while they move. Each widget says here what goes
// where; the rest of it, and every click, stays with Qt.
import Quickshell
import Quickshell.Io
import QtQuick
import Caelestia.Windows
import Vaelestia

Singleton {
    id: root

    // Switched on in Settings.
    readonly property bool enabled: WinShell.options.rustEdition ?? false
    // Times the program stopped by itself; after three it is left alone.
    property int failures
    readonly property bool wanted: enabled && failures < 3
    // What it draws is on screen. Where it did not start, Qt draws it all.
    readonly property bool drawing: wanted && program.running

    // The parts, each with a switch of its own.
    readonly property bool visualiser: drawing && (WinShell.options.rustVisualiser ?? true)
    readonly property bool lyrics: drawing && (WinShell.options.rustLyrics ?? true)
    readonly property bool system: drawing && (WinShell.options.rustSystem ?? true)
    readonly property bool media: drawing && (WinShell.options.rustMedia ?? true)

    // What was last said of each widget, and the names of the pictures it has
    // there, by its id. The pictures themselves are not kept here.
    property var said: ({})
    property var held: ({})

    function tell(line: string): void {
        if (program.running)
            program.write(line);
    }

    function put(uid: string, kind: string, rest: string): void {
        const line = `${kind} ${uid} ${rest}\n`;
        if (said[uid] === line)
            return;
        said[uid] = line;
        tell(line);
    }

    // A picture, before the first scene that shows it; `data` as textRows
    // gives. Its name must be a new one whenever what it shows is.
    function holds(uid: string, name: string): bool {
        return held[uid]?.[name] ?? false;
    }

    function hold(uid: string, name: string, data: string): void {
        const own = held[uid] ?? (held[uid] = {});
        own[name] = true;
        tell(`p ${uid} ${name} ${data}\n`);
    }

    // Of its pictures, only these are still wanted.
    function keep(uid: string, names: var): void {
        const own = held[uid] ?? {};
        for (const name in own) {
            if (!names.includes(name)) {
                delete own[name];
                tell(`f ${uid} ${name}\n`);
            }
        }
    }

    function forget(uid: string): void {
        keep(uid, []);
    }

    function remove(uid: string): void {
        if (!(uid in said) && !(uid in held))
            return;
        delete said[uid];
        delete held[uid];
        tell(`x ${uid}\n`);
    }

    // Where `item` is on the screen, and how fine its pictures need to be: null
    // while it is not shown.
    function place(item: Item): var {
        const at = Desktop.onScreen(item);
        const width = item.width, height = item.height;
        if (!at.length || width <= 0 || height <= 0)
            return null;
        const c = at.slice(2);
        const edge = (a, b, flat) => Math.hypot(c[2 * a] - c[2 * b], c[2 * a + 1] - c[2 * b + 1]) / flat;
        const finest = Math.max(edge(1, 0, width), edge(2, 3, width), edge(3, 0, height), edge(2, 1, height));
        return {
            head: `${at[0]} ${c.map(v => v.toFixed(1)).join(" ")} ${width} ${height}`,
            opacity: at[1].toFixed(3),
            // Twice as fine as the screen, and in steps, so that pictures are
            // not made again for every hair.
            scale: Math.max(0.25, Math.ceil(finest * 4 - 0.05) / 4) * 2
        };
    }

    // What `place` found, filled with shapes (the functions below).
    function scene(uid: string, at: var, shadow: bool, live: bool, shapes: var): void {
        put(uid, "s", `${at.head} ${at.opacity} ${+shadow} ${+live}|${shapes.join("|")}`);
    }

    function clip(x: real, y: real, width: real, height: real): string {
        return `c ${x.toFixed(2)} ${y.toFixed(2)} ${width.toFixed(2)} ${height.toFixed(2)}`;
    }

    function box(x: real, y: real, width: real, height: real, radius: real, colour: color): string {
        return `b ${x.toFixed(2)} ${y.toFixed(2)} ${width.toFixed(2)} ${height.toFixed(2)} ${radius.toFixed(2)} ${colour}`;
    }

    // Degrees clockwise from three o'clock, its ends round.
    function arc(x: real, y: real, radius: real, thick: real, from: real, sweep: real, colour: color): string {
        return `a ${x.toFixed(2)} ${y.toFixed(2)} ${radius.toFixed(2)} ${thick.toFixed(2)} ${from.toFixed(2)} ${sweep.toFixed(2)} ${colour}`;
    }

    // `spans`: [left, right, opacity] from the picture's left, for parts fainter
    // than the rest.
    function picture(name: string, x: real, y: real, width: real, height: real, colour: color, spans: var): string {
        const dim = (spans ?? []).map(s => ` ${s[0].toFixed(2)} ${s[1].toFixed(2)} ${s[2].toFixed(3)}`).join("");
        return `i ${name} ${x.toFixed(2)} ${y.toFixed(2)} ${width.toFixed(2)} ${height.toFixed(2)} ${colour}${dim}`;
    }

    onEnabledChanged: failures = 0
    onWantedChanged: program.running = wanted
    Component.onCompleted: program.running = wanted

    Process {
        id: program

        // Beside the shell's own program.
        command: ["vaelestia-visualiser"]
        stdinEnabled: true

        // A new program knows nothing: each widget says it all again on the
        // next beat.
        onStarted: {
            root.held = {};
            root.said = {};
        }
        onExited: {
            if (!root.wanted)
                return;
            root.failures++;
            again.start();
        }
    }

    Timer {
        id: again

        interval: 1000
        onTriggered: program.running = root.wanted
    }
}
