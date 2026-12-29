#include "hyprdevices.hpp"

#include "typinglayout.hpp"

#include <qlocale.h>
#include <qtimer.h>

#include <utility>

#include <windows.h>

namespace caelestia::shell::services::hypr {

using Qt::StringLiterals::operator""_s;

HyprKeyboard::HyprKeyboard(QObject* parent)
    : QObject(parent) {
    poll();
    // Hypr.qml looks the short name up in a list it reads after this first
    // answer, and only looks again when the keymap changes: change it, briefly.
    for (const int after : { 1000, 5000 }) {
        QTimer::singleShot(after, this, [this] {
            const QString keymap = std::exchange(m_activeKeymap, QString());
            emit changed();
            m_activeKeymap = keymap;
            emit changed();
        });
    }
}

QVariantHash HyprKeyboard::lastIpcObject() const {
    return {
        { u"layout"_s, m_layout },
        { u"active_keymap"_s, m_activeKeymap },
        { u"capsLock"_s, m_capsLock },
        { u"numLock"_s, m_numLock },
    };
}

QString HyprKeyboard::address() const {
    return u"win32"_s;
}

QString HyprKeyboard::name() const {
    return u"win32-keyboard"_s;
}

QString HyprKeyboard::layout() const {
    return m_layout;
}

QString HyprKeyboard::activeKeymap() const {
    return m_activeKeymap;
}

bool HyprKeyboard::capsLock() const {
    return m_capsLock;
}

bool HyprKeyboard::numLock() const {
    return m_numLock;
}

bool HyprKeyboard::main() const {
    return true;
}

void HyprKeyboard::poll() {
    // GetKeyState reads this thread's view of the toggle keys; querying
    // GetKeyState(0) first makes it resynchronise for a background window.
    GetKeyState(0);
    const bool caps = (GetKeyState(VK_CAPITAL) & 1) != 0;
    const bool num = (GetKeyState(VK_NUMLOCK) & 1) != 0;

    // The layout belongs to the window being typed into.
    HKL hkl = typingLayout();
    if (!hkl && m_layout.isEmpty())
        hkl = GetKeyboardLayout(0); // something to show from the start
    const auto language = static_cast<LANGID>(LOWORD(reinterpret_cast<quintptr>(hkl)));
    wchar_t localeName[LOCALE_NAME_MAX_LENGTH] = {};
    QString layout = m_layout;
    QString keymap = m_activeKeymap;
    if (hkl && LCIDToLocaleName(MAKELCID(language, SORT_DEFAULT), localeName, LOCALE_NAME_MAX_LENGTH, 0) > 0) {
        const QLocale locale(QString::fromWCharArray(localeName));
        layout = QString::fromWCharArray(localeName).section(u'-', 0, 0);
        keymap = QLocale::languageToString(locale.language());
    }

    if (caps == m_capsLock && num == m_numLock && layout == m_layout && keymap == m_activeKeymap)
        return;
    m_capsLock = caps;
    m_numLock = num;
    m_layout = layout;
    m_activeKeymap = keymap;
    emit changed();
}

HyprDevices::HyprDevices(QObject* parent)
    : QObject(parent) {
    m_keyboards.append(new HyprKeyboard(this));
    connect(&m_timer, &QTimer::timeout, this, &HyprDevices::refresh);
    m_timer.start(250);
}

QQmlListProperty<HyprKeyboard> HyprDevices::keyboards() {
    return { this, &m_keyboards };
}

void HyprDevices::refresh() {
    for (auto* keyboard : std::as_const(m_keyboards))
        keyboard->poll();
}

} // namespace caelestia::shell::services::hypr
