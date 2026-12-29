// Windows stand-in for upstream modules/areapicker: the screenshot shortcuts
// open the built-in Snipping Tool overlay.
import QtQuick
import Quickshell
import qs.components.misc

Scope {
    id: root

    function open(): void {
        Quickshell.execDetached(["explorer.exe", "ms-screenclip:"]);
    }

    CustomShortcut {
        name: "screenshot"
        description: "Open screenshot tool"
        onPressed: root.open()
    }

    CustomShortcut {
        name: "screenshotFreeze"
        description: "Open screenshot tool (freeze mode)"
        onPressed: root.open()
    }

    CustomShortcut {
        name: "screenshotClip"
        description: "Open screenshot tool (clipboard)"
        onPressed: root.open()
    }

    CustomShortcut {
        name: "screenshotFreezeClip"
        description: "Open screenshot tool (freeze mode, clipboard)"
        onPressed: root.open()
    }
}
