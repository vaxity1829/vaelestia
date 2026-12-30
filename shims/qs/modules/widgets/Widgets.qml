pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Io
import Vaelestia
import qs.services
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

            DesktopMenu {
                screen: each.modelData
            }
        }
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
