#include "winshell.hpp"

#include <qqmlengine.h>

#include <utility>

namespace caelestia::win {

WinShell* WinShell::instance() {
    static WinShell shell;
    return &shell;
}

WinShell* WinShell::create(QQmlEngine*, QJSEngine*) {
    QQmlEngine::setObjectOwnership(instance(), QQmlEngine::CppOwnership);
    return instance();
}

void WinShell::setProvider(Reader read, Writer write, Reset reset) {
    instance()->m_read = std::move(read);
    instance()->m_write = std::move(write);
    instance()->m_reset = std::move(reset);
    instance()->refresh();
}

QVariantMap WinShell::options() const {
    return m_read ? m_read() : QVariantMap();
}

void WinShell::set(const QString& key, const QVariant& value) {
    if (m_write)
        m_write(key, value);
    refresh();
}

void WinShell::resetToDefaults(const QString& group) {
    if (m_reset)
        m_reset(group);
    refresh();
}

void WinShell::refresh() {
    emit optionsChanged();
}

} // namespace caelestia::win
