pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Io
import Vaelestia
import qs.services
import qs.modules.guide
import qs.modules.nexus
import qs.modules.widgets

// Desktop widgets and the desktop's menu. Loaded beside the shell (main.cpp).
Scope {
    id: root

    Variants {
        model: Screens.screens

        Scope {
            id: each

            required property ShellScreen modelData

            WidgetLayer {
                screen: each.modelData
            }

            // The menu's window is made when it is wanted and thrown away a
            // moment after it has gone: kept, hidden, it holds some 60 MB of
            // picture memory, and as much of the graphics chip's.
            property bool menuKept

            Connections {
                function onMenuChanged(): void {
                    if (WidgetStore.menu !== null) {
                        unload.stop();
                        each.menuKept = true;
                    } else {
                        unload.restart();
                    }
                }

                target: WidgetStore
            }

            Timer {
                id: unload

                interval: 3000
                onTriggered: each.menuKept = false
            }

            LazyLoader {
                active: each.menuKept

                DesktopMenu {
                    screen: each.modelData
                }
            }
        }
    }

    // Editing the widgets, opening a panel, Settings or the guide: each fills up with
    // pictures and controls. A moment after the last of them has gone, and once
    // after starting, all of that is let go. Never while one is up, where
    // fetching it back would show.
    readonly property bool busy: WidgetStore.editing || WindowFactory.open > 0 || Guide.open || Screens.screens.some(screen => {
        const state = ShellState.forScreen(screen);
        return !!state && (state.launcher || state.dashboard || state.session || state.utilities || state.sidebar);
    })

    onBusyChanged: {
        if (busy)
            tidy.stop();
        else
            tidy.restart();
    }

    Timer {
        id: tidy

        interval: 4000
        onTriggered: {
            gc();
            Desktop.giveBackMemory();
        }
    }

    // Starting reads much of the program once and never again.
    Timer {
        running: true
        interval: 20000
        onTriggered: if (!root.busy)
            tidy.restart()
    }

    // A right click on the desktop, from the mouse hook.
    Connections {
        function onMenuRequested(x: real, y: real): void {
            const screen = Screens.screens.find(s => x >= s.x && x < s.x + s.width && y >= s.y && y < s.y + s.height);
            if (screen)
                WidgetStore.openMenu(screen.name, x - screen.x, y - screen.y, "");
        }

        target: Desktop
    }

    IpcHandler {
        function edit(): void {
            WidgetStore.edit("");
        }

        function done(): void {
            WidgetStore.done();
        }

        // A widget of that kind in the middle of the first screen.
        function add(type: string): void {
            const uid = WidgetStore.add(type, Screens.screens[0]?.name ?? "", 0.5, 0.5);
            if (uid)
                WidgetStore.edit(uid);
        }

        // The desktop's menu, for trying it: "x,y" on the first screen.
        function menu(at: string): void {
            const [x, y] = at.split(",").map(Number);
            WidgetStore.openMenu(Screens.screens[0]?.name ?? "", x || 200, y || 200, "");
        }

        target: "widgets"
    }
}
