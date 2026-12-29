// Windows stand-in for upstream modules/lock. Locking hands over to the native
// Windows lock screen; the shell does not draw or authenticate its own.
import QtQuick
import Quickshell
import Quickshell.Io
import Caelestia.Services
import qs.components.misc

Scope {
    property alias lock: lock

    QtObject {
        id: lock

        property bool locked

        signal unlock

        onLockedChanged: {
            if (!locked)
                return;
            SessionManager.lockWorkstation();
            // Windows owns the lock screen from here, so nothing stays locked in the shell.
            Qt.callLater(() => lock.locked = false);
        }
    }

    CustomShortcut {
        name: "lock"
        description: "Lock the current session"
        onPressed: lock.locked = true
    }

    IpcHandler {
        function lock(): void {
            lock.locked = true;
        }

        function isLocked(): bool {
            return lock.locked;
        }

        target: "lock"
    }
}
