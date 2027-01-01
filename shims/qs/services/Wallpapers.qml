// Windows copy of qml/services/Wallpapers.qml: with no folder chosen, both
// Pictures folders (plain and OneDrive's) are listed, and picking a wallpaper
// switches "Use the Windows wallpaper" off, so that it is seen. Windows' own can be
// changed along with it.
pragma Singleton

import QtQuick
import Quickshell
import Quickshell.Io
import Caelestia.Config
import Caelestia.Models
import Caelestia.Windows
import Vaelestia
import qs.services
import qs.utils

Searcher {
    id: root

    readonly property string currentNamePath: `${Paths.state}/wallpaper/path.txt`
    readonly property list<string> smartArg: GlobalConfig.services.smartScheme ? [] : ["--no-smart"]
    readonly property string fallback: Quickshell.shellPath("assets/wallpaper.webp")

    property bool showPreview: false
    readonly property string current: showPreview ? previewPath : actualCurrent
    property string previewPath
    property string actualCurrent
    property bool previewColourLock
    property bool pendingPreviewClear

    function getCategoryFor(w: FileSystemEntry): string {
        let category = w.parentDir.slice(Paths.wallsdir.length + 1);
        if (category.includes("/"))
            category = category.slice(0, category.indexOf("/"));
        return category;
    }

    function setRandom(): void {
        Quickshell.execDetached(["caelestia", "wallpaper", "-r", ...smartArg]);
    }

    function setWallpaper(path: string): void {
        actualCurrent = path;
        // "--own": the shell's wallpaper is what shows from now on (below), so
        // the colours are to be this picture's at once.
        Quickshell.execDetached(["caelestia", "wallpaper", "-f", path, ...smartArg, "--own"]);
        showChosen();
        sendToWindows(path);
    }

    // Only where Settings > Wallpaper & style asks for it.
    function sendToWindows(path: string): void {
        if (WinShell.options.wallpaperToWindows ?? false)
            Desktop.setWindowsWallpaper(path, `${Paths.state}/wallpaper/windows.png`);
    }

    // While Windows' own wallpaper is what shows, the shell's takes over.
    function showChosen(): void {
        if (GlobalConfig.background.wallpaperEnabled)
            return;
        GlobalConfig.background.wallpaperEnabled = true;
        schemeRefresh.restart();
    }

    function preview(path: string): void {
        previewPath = path;
        showPreview = true;

        if (Colours.scheme === "dynamic")
            getPreviewColoursProc.running = true;
    }

    function stopPreview(): void {
        showPreview = false;
        if (previewColourLock)
            pendingPreviewClear = true;
        else
            Colours.showPreview = false;
    }

    onPreviewColourLockChanged: {
        if (!previewColourLock && pendingPreviewClear)
            Colours.showPreview = false;
    }

    list: wallpapers.entries
    key: "relativePath"
    useFuzzy: GlobalConfig.launcher.useFuzzy.wallpapers
    extraOpts: useFuzzy ? ({}) : ({
            forward: false
        })

    IpcHandler {
        function get(): string {
            return root.actualCurrent;
        }

        function set(path: string): void {
            root.setWallpaper(path);
        }

        function list(): string {
            return root.list.map(w => w.path).join("\n");
        }

        target: "wallpaper"
    }

    FileView {
        path: root.currentNamePath
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: {
            let wall = text().trim();
            if (!wall) {
                wall = root.fallback;
                Quickshell.execDetached(["caelestia", "wallpaper", "-f", root.fallback, ...root.smartArg]);
            } else if (root.actualCurrent && wall !== root.actualCurrent && !wall.endsWith("/assets/wallpaper.webp")) {
                root.showChosen(); // chosen by something else: "Random", a command line
                root.sendToWindows(wall);
            }
            root.actualCurrent = wall;
            root.previewColourLock = false;
        }
        onLoadFailed: {
            root.actualCurrent = root.fallback;
            root.previewColourLock = false;
            Quickshell.execDetached(["caelestia", "wallpaper", "-f", root.fallback, ...root.smartArg]);
        }
    }

    FileSystemModel {
        id: wallpapers

        recursive: true
        path: Paths.wallsdir
        alsoIn: Desktop.alsoWallpapers(Paths.wallsdir)
        filter: FileSystemModel.Images | FileSystemModel.Videos
    }

    // Once the setting has been saved, "dynamic" colours follow the picture.
    Timer {
        id: schemeRefresh

        interval: 1500
        onTriggered: Quickshell.execDetached(["caelestia", "scheme", "refresh"])
    }

    Process {
        id: getPreviewColoursProc

        command: ["caelestia", "wallpaper", "-p", root.previewPath, ...root.smartArg]
        stdout: StdioCollector {
            onStreamFinished: {
                Colours.load(text, true);
                Colours.showPreview = true;
            }
        }
    }
}
