pragma ComponentBehavior: Bound

import QtQuick
import Quickshell
import Quickshell.Io
import qs.modules.guide

// The guide's place beside the shell (main.cpp): its window is made when it is
// opened and thrown away when it is closed.
Scope {
    LazyLoader {
        active: Guide.open

        GuideWindow {
            screen: Guide.screen
        }
    }

    IpcHandler {
        function open(): void {
            Guide.show();
        }

        target: "guide"
    }
}
