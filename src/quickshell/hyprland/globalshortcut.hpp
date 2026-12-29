#pragma once

// Quickshell.Hyprland's GlobalShortcut: QML declares a *named* shortcut and the
// compositor configuration binds keys to it. There is no compositor broker on
// Windows, so bindings are read from %LOCALAPPDATA%\caelestia\shortcuts.json
// ("name": "ctrl+alt+space") and registered through the real RegisterHotKey
// API — the same user-config model, a different config file.

#include <qhash.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qpointer.h>

#include <windows.h>

namespace qs::hyprland::shim {

// Owns the hidden message window and every hotkey registration. Emits on the
// shortcut objects as WM_HOTKEY arrives (press) and tracks key release with
// GetAsyncKeyState, since RegisterHotKey only reports presses.
class ShortcutRegistry : public QObject {
    Q_OBJECT

public:
    static ShortcutRegistry* instance();

    ~ShortcutRegistry() override;

    void registerShortcut(QObject* shortcut);
    void unregisterShortcut(QObject* shortcut);

private slots:
    void reloadBindings();

private:
    explicit ShortcutRegistry(QObject* parent = nullptr);
    void applyBindings();
    void scheduleApply();
    void releaseAll();

    static LRESULT CALLBACK wndProc(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam);

    struct Binding {
        UINT modifiers = 0;
        UINT virtualKey = 0;
        QObject* shortcut = nullptr;
        bool pressed = false;
    };

    HWND m_window = nullptr;
    QHash<int, Binding> m_bindings; // hotkey id -> binding
    QHash<QString, QObject*> m_shortcuts; // shortcut name -> object
    QHash<QString, QString> m_keyBindings; // name -> "ctrl+alt+x"
    int m_nextId = 1;
    bool m_applyPending = false;
};

class GlobalShortcut : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(GlobalShortcut)

    Q_PROPERTY(QString appid READ appid WRITE setAppid NOTIFY appidChanged)
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
    Q_PROPERTY(QString description READ description WRITE setDescription NOTIFY descriptionChanged)

public:
    explicit GlobalShortcut(QObject* parent = nullptr);
    ~GlobalShortcut() override;

    [[nodiscard]] QString appid() const;
    void setAppid(const QString& appid);
    [[nodiscard]] QString name() const;
    void setName(const QString& name);
    [[nodiscard]] QString description() const;
    void setDescription(const QString& description);

signals:
    void appidChanged();
    void nameChanged();
    void descriptionChanged();
    void pressed();
    void released();

private:
    void updateRegistration();

    QString m_appid;
    QString m_name;
    QString m_description;
};

} // namespace qs::hyprland::shim
