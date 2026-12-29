#include "globalshortcut.hpp"

#include <qdir.h>
#include <qfile.h>
#include <qfilesystemwatcher.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qloggingcategory.h>
#include <qstandardpaths.h>
#include <qtimer.h>

#include <windows.h>

Q_DECLARE_LOGGING_CATEGORY(lcHyprShim)
Q_LOGGING_CATEGORY(lcHyprShortcuts, "caelestia.hyprland.shortcuts")

namespace qs::hyprland::shim {

using Qt::StringLiterals::operator""_s;

namespace {


UINT modifierFor(const QString& token) {
    const QString lower = token.toLower();
    if (lower == u"ctrl"_s || lower == u"control"_s)
        return MOD_CONTROL;
    if (lower == u"alt"_s)
        return MOD_ALT;
    if (lower == u"shift"_s)
        return MOD_SHIFT;
    if (lower == u"win"_s || lower == u"meta"_s || lower == u"super"_s)
        return MOD_WIN;
    return 0;
}

UINT virtualKeyFor(const QString& token) {
    const QString lower = token.toLower();
    // Virtual key codes for letters and digits do not depend on the keyboard
    // layout; asking the current layout fails for e.g. Thai or Russian ones.
    if (lower.length() == 1) {
        const char16_t character = lower.at(0).toUpper().unicode();
        if ((character >= u'A' && character <= u'Z') || (character >= u'0' && character <= u'9'))
            return character;
    }
    static const QHash<QString, UINT> named = {
        { u"space"_s, VK_SPACE },     { u"tab"_s, VK_TAB },
        { u"enter"_s, VK_RETURN },    { u"return"_s, VK_RETURN },
        { u"esc"_s, VK_ESCAPE },      { u"escape"_s, VK_ESCAPE },
        { u"backspace"_s, VK_BACK },  { u"del"_s, VK_DELETE },
        { u"delete"_s, VK_DELETE },   { u"ins"_s, VK_INSERT },
        { u"insert"_s, VK_INSERT },   { u"home"_s, VK_HOME },
        { u"end"_s, VK_END },         { u"pgup"_s, VK_PRIOR },
        { u"pgdn"_s, VK_NEXT },       { u"left"_s, VK_LEFT },
        { u"right"_s, VK_RIGHT },     { u"up"_s, VK_UP },
        { u"down"_s, VK_DOWN },       { u"print"_s, VK_SNAPSHOT },
        { u"pause"_s, VK_PAUSE },     { u"menu"_s, VK_APPS },
        { u"capslock"_s, VK_CAPITAL },{ u"numlock"_s, VK_NUMLOCK },
        { u"scrolllock"_s, VK_SCROLL },{ u"scroll"_s, VK_SCROLL },
    };
    if (const auto it = named.constFind(lower); it != named.constEnd())
        return it.value();
    // F1..F24
    if (lower.at(0) == u'f' && lower.length() >= 2) {
        bool ok = false;
        const int number = lower.mid(1).toInt(&ok);
        if (ok && number >= 1 && number <= 24)
            return UINT(VK_F1 + number - 1);
    }
    return 0;
}

QString bindingsPath() {
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + u"/shortcuts.json"_s;
}

// Written on first run so the panels have keys at all. Upstream gets these from
// the Hyprland config; Win and Alt+Space belong to Windows and other launchers.
void writeDefaultBindings() {
    QFile file(bindingsPath());
    if (file.exists() || !file.open(QIODevice::WriteOnly))
        return;
    file.write("{\n"
               "    \"launcher\": \"Ctrl+Alt+A\",\n"
               "    \"dashboard\": \"Ctrl+Alt+D\",\n"
               "    \"sidebar\": \"Ctrl+Alt+N\",\n"
               "    \"utilities\": \"Ctrl+Alt+U\",\n"
               "    \"session\": \"Ctrl+Alt+X\",\n"
               "    \"nexus\": \"Ctrl+Alt+S\"\n"
               "}\n");
}
} // namespace

// ── ShortcutRegistry ─────────────────────────────────────────────────────────

ShortcutRegistry* ShortcutRegistry::instance() {
    static ShortcutRegistry registry;
    return &registry;
}

ShortcutRegistry::ShortcutRegistry(QObject* parent)
    : QObject(parent) {
    WNDCLASSW windowClass{};
    windowClass.lpfnWndProc = &ShortcutRegistry::wndProc;
    windowClass.hInstance = GetModuleHandleW(nullptr);
    windowClass.lpszClassName = L"caelestia-shortcut-registry";
    RegisterClassW(&windowClass);
    m_window = CreateWindowExW(0, windowClass.lpszClassName, L"", 0, 0, 0, 0, 0, nullptr, nullptr, windowClass.hInstance,
        this);
    if (!m_window)
        return;
    SetWindowLongPtrW(m_window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

    // Re-read the bindings file when it (or its directory) changes; the file
    // may not exist yet, so watch the directory for its creation too.
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(directory);
    writeDefaultBindings();
    auto* watcher = new QFileSystemWatcher(this);
    watcher->addPath(directory);
    connect(watcher, &QFileSystemWatcher::directoryChanged, this, &ShortcutRegistry::reloadBindings);
    reloadBindings();
}

ShortcutRegistry::~ShortcutRegistry() {
    releaseAll();
    if (m_window)
        DestroyWindow(m_window);
}

void ShortcutRegistry::reloadBindings() {
    QFile file(bindingsPath());
    if (!file.open(QIODevice::ReadOnly)) {
        if (!m_keyBindings.isEmpty()) {
            m_keyBindings.clear();
            applyBindings();
        }
        return;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    if (!document.isObject())
        return;
    QHash<QString, QString> bindings;
    const QJsonObject object = document.object();
    for (auto it = object.constBegin(); it != object.constEnd(); ++it)
        bindings.insert(it.key(), it.value().toString());
    if (bindings == m_keyBindings)
        return;
    m_keyBindings = bindings;
    applyBindings();
}

// Shortcuts are declared one after another; bind once they all are.
void ShortcutRegistry::scheduleApply() {
    if (m_applyPending)
        return;
    m_applyPending = true;
    QMetaObject::invokeMethod(
        this,
        [this] {
            m_applyPending = false;
            applyBindings();
        },
        Qt::QueuedConnection);
}

void ShortcutRegistry::applyBindings() {
    releaseAll();
    // Bindings may name shortcuts that have not been declared yet (or were
    // just declared); apply what matches now, the rest when they register.
    for (auto it = m_shortcuts.constBegin(); it != m_shortcuts.constEnd(); ++it) {
        const auto binding = m_keyBindings.constFind(it.key());
        if (binding == m_keyBindings.constEnd())
            continue;
        const QStringList parts = binding->split(u'+', Qt::SkipEmptyParts);
        UINT modifiers = 0;
        UINT virtualKey = 0;
        for (const QString& part : parts) {
            if (const UINT mod = modifierFor(part))
                modifiers |= mod;
            else if (const UINT key = virtualKeyFor(part))
                virtualKey = key;
        }
        if (!virtualKey) {
            qCWarning(lcHyprShortcuts) << "shortcut binding" << *binding << "has no usable key";
            continue;
        }
        const int id = m_nextId++;
        if (!RegisterHotKey(m_window, id, modifiers | MOD_NOREPEAT, virtualKey)) {
            qCWarning(lcHyprShortcuts) << "RegisterHotKey failed for" << it.key() << *binding << "error" << GetLastError();
            continue;
        }
        Binding entry;
        entry.modifiers = modifiers;
        entry.virtualKey = virtualKey;
        entry.shortcut = it.value();
        m_bindings.insert(id, entry);
        qCDebug(lcHyprShortcuts) << "bound shortcut" << it.key() << "to" << *binding;
    }
}

void ShortcutRegistry::releaseAll() {
    for (auto it = m_bindings.constBegin(); it != m_bindings.constEnd(); ++it)
        UnregisterHotKey(m_window, it.key());
    m_bindings.clear();
}

void ShortcutRegistry::registerShortcut(QObject* shortcut) {
    const QString name = shortcut->property("name").toString();
    if (name.isEmpty())
        return;
    m_shortcuts.insert(name, shortcut);
    scheduleApply();
}

void ShortcutRegistry::unregisterShortcut(QObject* shortcut) {
    const QString name = shortcut->property("name").toString();
    m_shortcuts.remove(name);
    // Its hotkey must not fire on an object that is being destroyed.
    releaseAll();
    scheduleApply();
}

LRESULT CALLBACK ShortcutRegistry::wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_HOTKEY) {
        auto* registry = reinterpret_cast<ShortcutRegistry*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
        if (registry && registry->m_bindings.contains(static_cast<int>(wparam))) {
            Binding& binding = registry->m_bindings[static_cast<int>(wparam)];
            QMetaObject::invokeMethod(binding.shortcut, "pressed");
            if (!binding.pressed) {
                binding.pressed = true;
                // RegisterHotKey reports presses only; poll the key state so
                // `released` fires like Hyprland's `bindl` bindings.
                const UINT key = binding.virtualKey;
                QPointer<QObject> shortcut{ binding.shortcut };
                auto* timer = new QTimer(registry);
                timer->setInterval(50);
                const int id = static_cast<int>(wparam);
                QObject::connect(timer, &QTimer::timeout, registry, [registry, id, shortcut, key, timer] {
                    if (shortcut && GetAsyncKeyState(static_cast<int>(key)) & 0x8000)
                        return;
                    // Ready for the next press before anyone reacts to this release.
                    if (auto found = registry->m_bindings.find(id); found != registry->m_bindings.end())
                        found->pressed = false;
                    if (shortcut)
                        QMetaObject::invokeMethod(shortcut, "released");
                    timer->stop();
                    timer->deleteLater();
                });
                timer->start();
            }
            return 0;
        }
    }
    return DefWindowProcW(hwnd, message, wparam, lparam);
}

// ── GlobalShortcut ───────────────────────────────────────────────────────────

GlobalShortcut::GlobalShortcut(QObject* parent)
    : QObject(parent) {}

GlobalShortcut::~GlobalShortcut() {
    ShortcutRegistry::instance()->unregisterShortcut(this);
}

QString GlobalShortcut::appid() const {
    return m_appid;
}

void GlobalShortcut::setAppid(const QString& appid) {
    if (m_appid == appid)
        return;
    m_appid = appid;
    emit appidChanged();
}

QString GlobalShortcut::name() const {
    return m_name;
}

void GlobalShortcut::setName(const QString& name) {
    if (m_name == name)
        return;
    m_name = name;
    emit nameChanged();
    updateRegistration();
}

QString GlobalShortcut::description() const {
    return m_description;
}

void GlobalShortcut::setDescription(const QString& description) {
    if (m_description == description)
        return;
    m_description = description;
    emit descriptionChanged();
}

void GlobalShortcut::updateRegistration() {
    if (m_name.isEmpty())
        return;
    ShortcutRegistry::instance()->registerShortcut(this);
}

} // namespace qs::hyprland::shim
