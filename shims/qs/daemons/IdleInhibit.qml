// Windows copy of qml/daemons/IdleInhibit.qml: while Windows is set never to
// sleep, "Keep awake" shows as on to match.
import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Caelestia.State
import Vaelestia

Scope {
    id: root

    property bool following

    // Only a change in Windows' setting moves the switch, so the user's own
    // choice stands until then.
    function follow(): void {
        following = true;
        if (sleep.never && !RuntimeState.inhibitIdle) {
            sleep.mirrored = true;
            RuntimeState.inhibitIdle = true;
        } else if (!sleep.never && sleep.mirrored) {
            sleep.mirrored = false;
            RuntimeState.inhibitIdle = false;
        }
        following = false;
    }

    Component.onCompleted: follow()

    SleepSetting {
        id: sleep

        onNeverChanged: root.follow()
    }

    Connections {
        function onInhibitIdleChanged(): void {
            if (RuntimeState.inhibitIdle)
                RuntimeState.inhibitingIdleSince = new Date().getTime();
            if (!root.following)
                sleep.mirrored = false;
        }

        target: RuntimeState
    }

    IdleInhibitor {
        // Following Windows there is no sleep to hold off, and the screen may
        // still turn off as Windows has it.
        enabled: RuntimeState.inhibitIdle && !sleep.mirrored
        window: PanelWindow {
            implicitWidth: 0
            implicitHeight: 0
            color: "transparent"
            mask: Region {}
        }
    }

    IpcHandler {
        function isEnabled(): bool {
            return RuntimeState.inhibitIdle;
        }

        function toggle(): void {
            RuntimeState.inhibitIdle = !RuntimeState.inhibitIdle;
        }

        function enable(): void {
            RuntimeState.inhibitIdle = true;
        }

        function disable(): void {
            RuntimeState.inhibitIdle = false;
        }

        target: "idleInhibitor"
    }
}
