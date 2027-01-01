pragma Singleton
pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Io
import Caelestia.Config
import Caelestia.Windows
import Vaelestia
import qs.services
import qs.utils
import qs.modules.nexus
import qs.modules.widgets

// The guide: what its steps say, and what it watches for so that a step knows it
// has been tried. Its window is GuideWindow.qml.
//
// A step's `fold` is what opening sends the guide out of the way, and its `done`
// is what counts as having tried it.
Singleton {
    id: root

    property bool open
    property bool closing
    property ShellScreen screen
    property int index
    // Out of the way, as a small card, while a step is being tried.
    property bool folded
    property var tried: ({})

    readonly property var options: WinShell.options
    readonly property bool winKey: options.windowsKeyOpensLauncher ?? true
    readonly property string prefix: GlobalConfig.launcher.actionPrefix
    // The keys that open the launcher.
    readonly property var launcherCaps: winKey ? ["Win"] : ["Ctrl", "Alt", "A"]
    // Whether pushing to the bottom edge of an empty workspace opens the
    // launcher: it is the mini taskbar that does that.
    readonly property bool edgeLaunches: options.dockEnabled ?? true
    // Each step has both ways: what the mouse does is `mouse`, what the keys do
    // is `keys`, and its picture shows the one and then the other.
    readonly property var steps: [
        {
            id: "welcome",
            icon: "waving_hand",
            label: "Welcome",
            title: "Welcome to Vaelestia",
            body: "The Caelestia shell, made for Windows. Each picture shows how to do a thing with the mouse and then with the keys, and you can try either as you go. It takes a couple of minutes, and you can skip it whenever you like.",
            keys: []
        },
        {
            id: "launcher",
            icon: "apps",
            label: "Launcher",
            title: "Open anything",
            body: `Click the logo at the top of the bar, then click an app or just start typing. Type ${prefix} for actions such as colours, wallpapers and sleep.${edgeLaunches ? " On an empty workspace, pushing the pointer to the bottom edge opens it too." : ""}`,
            mouse: [{
                    icon: "left_click",
                    text: "Click the logo on the bar"
                }],
            keys: [{
                    caps: launcherCaps,
                    text: "Launcher"
                }],
            fold: ["launcher"],
            done: ["launcher"],
            coach: "Click the logo at the top of the bar.",
            show: [{
                    what: "launcher",
                    icon: "apps",
                    text: "Show me"
                }]
        },
        {
            id: "dashboard",
            icon: "dashboard",
            label: "Dashboard",
            title: "Your day at a glance",
            body: "Weather, calendar, what is playing and how busy the PC is. Push the pointer to the middle of the top edge and it drops down; move away and it goes.",
            mouse: [{
                    icon: "vertical_align_top",
                    text: "Push to the top edge"
                }],
            keys: [{
                    caps: ["Ctrl", "Alt", "D"],
                    text: "Dashboard"
                }],
            fold: ["dashboard"],
            done: ["dashboard"],
            coach: "Push the pointer to the middle of the top edge.",
            low: true,
            show: [{
                    what: "dashboard",
                    icon: "dashboard",
                    text: "Show me"
                }]
        },
        {
            id: "sidebar",
            icon: "notifications",
            label: "Notifications",
            title: "Notifications and quick switches",
            body: "Press on the right edge of the screen, near the top, and drag left: Windows notifications slide in with the quick switches under them. For the switches alone, push the pointer into the bottom right corner.",
            mouse: [{
                    icon: "swipe_left",
                    text: "Drag in from the right edge"
                }, {
                    icon: "south_east",
                    text: "Push into the bottom right corner"
                }],
            keys: [{
                    caps: ["Ctrl", "Alt", "N"],
                    text: "Sidebar"
                }, {
                    caps: ["Ctrl", "Alt", "U"],
                    text: "Quick switches"
                }],
            fold: ["sidebar", "utilities"],
            done: ["sidebar", "utilities"],
            coach: "Press on the right edge near the top and drag left, or push into the bottom right corner.",
            show: [{
                    what: "sidebar",
                    icon: "notifications",
                    text: "Notifications"
                }, {
                    what: "utilities",
                    icon: "toggle_on",
                    text: "Switches"
                }]
        },
        {
            id: "sound",
            icon: "volume_up",
            label: "Sound and light",
            title: "Volume and brightness",
            body: "Rest the pointer on the middle of the right edge and drag the sliders that come out. Scrolling on the bar works too: its top half changes the volume, its bottom half the brightness. Your keyboard's volume keys show the sliders as well.",
            mouse: [{
                    icon: "east",
                    text: "Rest on the right edge"
                }, {
                    icon: "mouse",
                    text: "Scroll on the bar"
                }],
            keys: [{
                    caps: ["Vol +"],
                    text: "Louder"
                }, {
                    caps: ["Vol \u2212"],
                    text: "Quieter"
                }, {
                    caps: ["Mute"],
                    text: ""
                }],
            fold: ["osd"],
            done: ["osd"],
            coach: "Rest the pointer on the middle of the right edge.",
            show: [{
                    what: "osd",
                    icon: "volume_up",
                    text: "Show me"
                }]
        },
        {
            id: "dock",
            icon: "dock_to_bottom",
            label: "Mini taskbar",
            title: "Your open windows",
            body: "Push the pointer to the middle of the bottom edge. Click an icon to switch to its window or minimise it, and right-click for more. With no windows open, the same edge opens the launcher.",
            mouse: [{
                    icon: "vertical_align_bottom",
                    text: "Push to the bottom edge"
                }, {
                    icon: "left_click",
                    text: "Click to minimise or bring back"
                }, {
                    icon: "right_click",
                    text: "Right-click for more"
                }],
            keys: [{
                    caps: ["Alt", "Tab"],
                    text: "Switch windows"
                }, {
                    caps: ["Win", "Q"],
                    text: "Close one"
                }],
            fold: ["dock", "launcher"],
            done: ["dock"],
            coach: "Push the pointer to the middle of the bottom edge.",
            option: {
                key: "dockEnabled",
                fallback: true,
                text: "Mini taskbar"
            },
            show: [{
                    what: "dock",
                    icon: "dock_to_bottom",
                    text: "Show me"
                }]
        },
        {
            id: "workspaces",
            icon: "space_dashboard",
            label: "Workspaces",
            title: "Room to spread out",
            body: "Windows live on numbered workspaces, shown on the bar. Click one to go there, or scroll the wheel over them. To send a window along, right-click its icon on the mini taskbar and use Move to.",
            mouse: [{
                    icon: "left_click",
                    text: "Click one on the bar"
                }, {
                    icon: "mouse",
                    text: "Or scroll over them"
                }, {
                    icon: "right_click",
                    text: "Move a window from its icon"
                }],
            keys: [{
                    caps: ["Win", "1 – 0"],
                    text: "Go there"
                }, {
                    caps: ["Win", "Shift", "1 – 0"],
                    text: "Take the window"
                }, {
                    caps: ["Win", "S"],
                    text: "Special one"
                }],
            done: ["workspace"],
            coach: "Click the second workspace on the bar, then the first to come back.",
            option: {
                key: "windowShortcuts",
                fallback: true,
                text: "Window shortcuts"
            },
            show: [{
                    what: "workspace",
                    icon: "swap_horiz",
                    text: "Show me"
                }]
        },
        {
            id: "tiling",
            icon: "grid_view",
            label: "Tiling",
            title: "Windows that make room",
            body: "A new window shares the screen with the others. Drag one by its title bar to put it elsewhere, or drag the edge between two to resize both. To float one, right-click its icon on the mini taskbar.",
            mouse: [{
                    icon: "drag_pan",
                    text: "Drag a title bar to move"
                }, {
                    icon: "arrows_outward",
                    text: "Drag an edge to resize"
                }, {
                    icon: "right_click",
                    text: "Float from its icon"
                }],
            keys: [{
                    caps: ["Win", "Arrows"],
                    text: "Focus"
                }, {
                    caps: ["Win", "Shift", "Arrows"],
                    text: "Swap"
                }, {
                    caps: ["Win", "Alt", "Space"],
                    text: "Float"
                }, {
                    caps: ["Win", "Q"],
                    text: "Close"
                }],
            done: ["window"],
            fold: ["window"],
            coach: "Open a window or two, then drag one by its title bar.",
            option: {
                key: "hyprlandTiling",
                fallback: true,
                text: "Tile windows like Hyprland"
            },
            show: [{
                    what: "window",
                    icon: "open_in_new",
                    text: "Open a window"
                }]
        },
        {
            id: "widgets",
            icon: "widgets",
            label: "Widgets",
            title: "Make the desktop yours",
            body: `Right-click the desktop, or type ${prefix}widgets in the launcher, to add a clock, lyrics, weather and more. Drag them about, pull their sides, turn the wheel over one to size it, or lay them flat on a perspective grid.`,
            mouse: [{
                    icon: "right_click",
                    text: "Right-click the desktop"
                }, {
                    icon: "drag_pan",
                    text: "Drag a widget to move it"
                }],
            keys: [{
                    caps: launcherCaps,
                    text: `then ${prefix}widgets`
                }, {
                    caps: ["Ctrl", "Z"],
                    text: "Undo while editing"
                }],
            fold: ["widgets"],
            done: ["widgets"],
            coach: "Right-click an empty part of the desktop.",
            low: true,
            option: {
                key: "desktopMenu",
                fallback: true,
                text: "Shell menu on right-click"
            },
            show: [{
                    what: "widgets",
                    icon: "edit",
                    text: "Edit widgets"
                }]
        },
        {
            id: "colours",
            icon: "palette",
            label: "Colours",
            title: "Wallpaper and colours",
            body: "Right-click the desktop, choose Wallpaper & style, then Wallpapers or Colours. Clicking the workspace you are on, on the bar, lists the same things. With dynamic colours the whole shell takes its colours from the wallpaper.",
            mouse: [{
                    icon: "right_click",
                    text: "Right-click, then Wallpaper & style"
                }],
            keys: [{
                    caps: launcherCaps,
                    text: `then ${prefix}wallpaper or ${prefix}scheme`
                }],
            fold: ["launcher", "colours"],
            done: ["colours"],
            coach: "Pick a scheme or a wallpaper.",
            show: [{
                    what: "schemes",
                    icon: "palette",
                    text: "Schemes"
                }, {
                    what: "wallpapers",
                    icon: "wallpaper",
                    text: "Wallpapers"
                }]
        },
        {
            id: "settings",
            icon: "settings",
            label: "Settings",
            title: "Change anything",
            body: "The bar, the panels, the mini taskbar, tiling and more, all in one window. Push into the bottom right corner and click the gear. Each page has its own Reset to default, and Updates looks for newer versions.",
            mouse: [{
                    icon: "south_east",
                    text: "Push into the bottom right corner"
                }, {
                    icon: "left_click",
                    text: "Click the gear"
                }],
            keys: [{
                    caps: ["Ctrl", "Alt", "S"],
                    text: "Settings"
                }],
            fold: ["settings"],
            done: ["settings"],
            coach: "Push into the bottom right corner and click the gear.",
            low: true,
            show: [{
                    what: "settings",
                    icon: "settings",
                    text: "Open Settings"
                }]
        },
        {
            id: "power",
            icon: "power_settings_new",
            label: "Power",
            title: "Power menu",
            body: "Click the power button at the bottom of the bar, or drag left from the middle of the right edge. These happen as soon as you click them, so click away if you are only looking.",
            mouse: [{
                    icon: "left_click",
                    text: "Click the power button"
                }, {
                    icon: "swipe_left",
                    text: "Drag in from the right edge"
                }],
            keys: [{
                    caps: ["Ctrl", "Alt", "X"],
                    text: "Power menu"
                }],
            fold: ["session"],
            done: ["session"],
            coach: "Click the power button at the bottom of the bar, then click away to close it."
        },
        {
            id: "done",
            icon: "check_circle",
            label: "All set",
            title: "That is the tour",
            body: `Open this guide again from the desktop's right-click menu, the tray icon, Settings > About, or by typing ${prefix}guide in the launcher.`,
            mouse: [{
                    icon: "left_click",
                    text: "Logo: launcher"
                }, {
                    icon: "vertical_align_top",
                    text: "Top edge: dashboard"
                }, {
                    icon: "swipe_left",
                    text: "Drag from the right: notifications"
                }, {
                    icon: "south_east",
                    text: "Bottom right corner: switches"
                }, {
                    icon: "right_click",
                    text: "Desktop: widgets"
                }],
            keys: [{
                    caps: launcherCaps,
                    text: "Launcher"
                }, {
                    caps: ["Ctrl", "Alt", "D"],
                    text: "Dashboard"
                }, {
                    caps: ["Ctrl", "Alt", "N"],
                    text: "Notifications"
                }, {
                    caps: ["Ctrl", "Alt", "U"],
                    text: "Switches"
                }, {
                    caps: ["Ctrl", "Alt", "S"],
                    text: "Settings"
                }, {
                    caps: ["Ctrl", "Alt", "X"],
                    text: "Power"
                }]
        }
    ]
    readonly property var step: steps[index]
    readonly property bool last: index === steps.length - 1

    // ── What is up right now ────────────────────────────────────────────────

    readonly property bool launcherUp: panelUp("launcher")
    readonly property bool dashboardUp: panelUp("dashboard")
    readonly property bool sidebarUp: panelUp("sidebar")
    readonly property bool utilitiesUp: panelUp("utilities")
    readonly property bool osdUp: panelUp("osd")
    readonly property bool sessionUp: panelUp("session")
    readonly property bool widgetsUp: WidgetStore.editing || WidgetStore.menu !== null
    readonly property int dockShows: Screens.screens.reduce((n, s) => n + (ShellState.forScreen(s)?.dockShows ?? 0), 0)
    readonly property int workspace: Hypr.activeWsId
    readonly property int windows: Hypr.toplevels.values.length
    readonly property int settingsWindows: WindowFactory.open
    readonly property string colours: `${Colours.scheme}|${Colours.flavour}|${Colours.currentLight}|${Wallpapers.actualCurrent}`

    // As they were when the step was come to.
    property int startDock
    property int startWorkspace
    property int startWindows
    property int startSettings
    property string startColours

    onLauncherUpChanged: if (launcherUp)
        saw("launcher")
    onDashboardUpChanged: if (dashboardUp)
        saw("dashboard")
    onSidebarUpChanged: if (sidebarUp)
        saw("sidebar")
    onUtilitiesUpChanged: if (utilitiesUp)
        saw("utilities")
    onOsdUpChanged: if (osdUp)
        saw("osd")
    onSessionUpChanged: if (sessionUp)
        saw("session")
    onWidgetsUpChanged: if (widgetsUp)
        saw("widgets")
    onDockShowsChanged: if (dockShows > startDock)
        saw("dock")
    onWorkspaceChanged: if (workspace !== startWorkspace)
        saw("workspace")
    onWindowsChanged: if (windows > startWindows)
        saw("window")
    onSettingsWindowsChanged: if (settingsWindows > startSettings)
        saw("settings")
    onColoursChanged: if (colours !== startColours)
        saw("colours")

    function panelUp(name: string): bool {
        return Screens.screens.some(s => ShellState.forScreen(s)?.[name] ?? false);
    }

    function saw(what: string): void {
        if (!open || closing)
            return;
        const at = step;
        if (at.fold?.includes(what))
            folded = true;
        if (at.done?.includes(what) && !tried[at.id]) {
            const now = Object.assign({}, tried);
            now[at.id] = true;
            tried = now;
        }
    }

    // ── Moving about ────────────────────────────────────────────────────────

    function show(): void {
        closed.stop();
        closing = false;
        if (open) {
            folded = false;
            return;
        }
        const monitor = Hypr.focusedMonitor;
        screen = Screens.screens.find(s => Hypr.monitorFor(s) === monitor) ?? Screens.screens[0];
        tried = ({});
        index = 0;
        folded = false;
        baseline();
        open = true;
    }

    // Skipped, closed or finished: it has been seen, and does not come up by
    // itself again.
    function close(): void {
        if (!open || closing)
            return;
        later.stop();
        tidy();
        closing = true;
        closed.restart();
        seen.setText("{ \"seen\": true }\n");
    }

    function go(to: int): void {
        const next = Math.max(0, Math.min(steps.length - 1, to));
        if (next === index) {
            folded = false;
            return;
        }
        later.stop();
        tidy();
        index = next;
        folded = false;
        baseline();
    }

    function forward(): void {
        if (last)
            close();
        else
            go(index + 1);
    }

    function baseline(): void {
        startDock = dockShows;
        startWorkspace = workspace;
        startWindows = windows;
        startSettings = settingsWindows;
        startColours = colours;
    }

    // Puts away what this step may have opened. Settings stays: they may be in
    // the middle of something there.
    function tidy(): void {
        const fold = step.fold ?? [];
        for (const s of Screens.screens) {
            const state = ShellState.forScreen(s);
            if (!state)
                continue;
            for (const name of ["launcher", "dashboard", "sidebar", "utilities", "osd", "session"])
                if (fold.includes(name) && state[name])
                    state[name] = false;
        }
        if (fold.includes("widgets")) {
            WidgetStore.menu = null;
            if (WidgetStore.editing)
                WidgetStore.done();
        }
    }

    // Does the step's thing for them, from out of the way first.
    function demonstrate(what: string): void {
        later.what = what;
        folded = true;
        later.restart();
    }

    function perform(what: string): void {
        const state = ShellState.forScreen(screen);
        if (!state)
            return;
        switch (what) {
        case "schemes":
        case "wallpapers":
            state.launcherQuery = `${prefix}${what === "schemes" ? "scheme" : "wallpaper"} `;
            state.launcher = true;
            break;
        case "dock":
            // With no window to list there is no taskbar to show.
            if ((Hypr.focusedWorkspace?.toplevels.values.length ?? 0) > 0) {
                state.dockAsk++;
            } else {
                Desktop.open("explorer.exe");
                dockLater.restart();
            }
            break;
        case "workspace":
            back.to = Hypr.activeWsId;
            Hypr.dispatch(`workspace ${back.to >= 10 ? 1 : back.to + 1}`);
            back.restart();
            break;
        case "window":
            Desktop.open("explorer.exe");
            break;
        case "widgets":
            WidgetStore.edit("");
            break;
        case "settings":
            WindowFactory.create();
            break;
        default:
            state[what] = true;
        }
    }

    Timer {
        id: later

        property string what

        interval: 250
        onTriggered: root.perform(what)
    }

    // Long enough for the window just opened to be listed.
    Timer {
        id: dockLater

        interval: 1500
        onTriggered: {
            const state = ShellState.forScreen(root.screen);
            if (state && root.step.id === "dock")
                state.dockAsk++;
        }
    }

    Timer {
        id: back

        property int to

        interval: 1600
        onTriggered: Hypr.dispatch(`workspace ${to}`)
    }

    // The window fades before it goes.
    Timer {
        id: closed

        interval: 220
        onTriggered: {
            root.open = false;
            root.closing = false;
        }
    }

    // No guide.json: this person has not had the guide. The program says when a
    // start is a real one and not a test of it (main.cpp).
    FileView {
        id: seen

        path: `${Paths.state}/guide.json`
        printErrors: false
        onLoadFailed: error => {
            if (error === FileViewError.FileNotFound && Quickshell.env("VAELESTIA_OFFER_GUIDE") === "1")
                first.start();
        }
    }

    // Once the shell is up.
    Timer {
        id: first

        interval: 2500
        onTriggered: root.show()
    }
}
