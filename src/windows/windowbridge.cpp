#include "windowbridge.hpp"

#include <qdebug.h>

namespace caelestia::win {

using Qt::StringLiterals::operator""_s;

WindowBridge::WindowBridge(QObject* parent)
    : QObject(parent) {
    qInfo() << "[WindowBridge] Development state: OS window tracking is deferred to the "
               "window-management phase; workspace UI shows explicit dev state.";
}

bool WindowBridge::nativeWindowTrackingAvailable() const {
    return false;
}

int WindowBridge::workspaceCount() const {
    return m_workspaceCount;
}

int WindowBridge::activeWorkspaceIndex() const {
    return m_activeWorkspaceIndex;
}

void WindowBridge::setActiveWorkspaceIndex(int index) {
    if (m_activeWorkspaceIndex == index || index < 0 || index >= m_workspaceCount)
        return;
    m_activeWorkspaceIndex = index;
    emit activeWorkspaceChanged();
}

QString WindowBridge::activeWindowTitle() const {
    return {};
}

void WindowBridge::switchToWorkspace(int index) {
    setActiveWorkspaceIndex(index);
}

} // namespace caelestia::win
