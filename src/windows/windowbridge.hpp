#pragma once

#include <qobject.h>
#include <qqmlintegration.h>

namespace caelestia::win {

// Clean Phase-4 stub for OS window management. Per the Phase 4 architecture,
// workspace/active-window/tiling integration is deferred to the user's later
// windowing phase; this exposes explicit development state so the UI never
// masquerades it as real OS state.
class WindowBridge : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Explicitly false until the windowing phase implements a real bridge
    Q_PROPERTY(bool nativeWindowTrackingAvailable READ nativeWindowTrackingAvailable CONSTANT)
    Q_PROPERTY(int workspaceCount READ workspaceCount NOTIFY workspaceCountChanged)
    Q_PROPERTY(int activeWorkspaceIndex READ activeWorkspaceIndex WRITE setActiveWorkspaceIndex NOTIFY
            activeWorkspaceChanged)
    Q_PROPERTY(QString activeWindowTitle READ activeWindowTitle NOTIFY activeWindowChanged)

public:
    explicit WindowBridge(QObject* parent = nullptr);

    [[nodiscard]] bool nativeWindowTrackingAvailable() const;
    [[nodiscard]] int workspaceCount() const;
    [[nodiscard]] int activeWorkspaceIndex() const;
    void setActiveWorkspaceIndex(int index);
    [[nodiscard]] QString activeWindowTitle() const;

    Q_INVOKABLE void switchToWorkspace(int index);

signals:
    void workspaceCountChanged();
    void activeWorkspaceChanged();
    void activeWindowChanged();

private:
    int m_workspaceCount = 1;
    int m_activeWorkspaceIndex = 0;
};

} // namespace caelestia::win
