#pragma once

// Windows implementation of the Quickshell.Hyprland surface that Caelestia's
// QML consumes. There is no Hyprland on Windows, so the object graph is backed
// by REAL Windows data instead of imitated Hyprland state:
//   monitors   one per QScreen (name = the display's device name)
//   workspaces the shell's own, Hyprland-style (wm/wm.hpp)
//   toplevels  EnumWindows: visible unowned top-level windows
// Requests with no Windows equivalent are explicit, logged no-ops.

#include <qabstractitemmodel.h>
#include <qelapsedtimer.h>
#include <qobject.h>
#include <qpointer.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>
#include <qscreen.h>
#include <qtimer.h>
#include <qvariant.h>
#include <qvariantmap.h>

#include "../objectmodel.hpp"

namespace qs::hyprland::shim {

class HyprlandWorkspace;
class HyprlandMonitor;

class HyprlandToplevel : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HyprlandToplevel)
    QML_UNCREATABLE("HyprlandToplevel instances are provided by Hyprland")

    Q_PROPERTY(QString title READ title NOTIFY lastIpcObjectChanged)
    Q_PROPERTY(QObject* wayland READ wayland CONSTANT)

    Q_PROPERTY(HyprlandWorkspace* workspace READ workspace NOTIFY workspaceChanged)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY lastIpcObjectChanged)

public:
    explicit HyprlandToplevel(QObject* parent = nullptr);

    [[nodiscard]] HyprlandWorkspace* workspace() const;
    [[nodiscard]] QString title() const { return m_lastIpcObject.value(QStringLiteral("title")).toString(); }
    // No Wayland handle exists; ScreencopyView reads the window from this.
    [[nodiscard]] QObject* wayland() { return this; }
    [[nodiscard]] QVariantMap lastIpcObject() const;

    void update(HyprlandWorkspace* workspace, const QVariantMap& object);

signals:
    void workspaceChanged();
    void lastIpcObjectChanged();

private:
    HyprlandWorkspace* m_workspace = nullptr;
    QVariantMap m_lastIpcObject;
};

class HyprlandWorkspace : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HyprlandWorkspace)
    QML_UNCREATABLE("HyprlandWorkspace instances are provided by Hyprland")

    Q_PROPERTY(int id READ id NOTIFY idChanged)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(HyprlandMonitor* monitor READ monitor NOTIFY monitorChanged)
    Q_PROPERTY(qs::shim::ObjectModel* toplevels READ toplevels CONSTANT)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY lastIpcObjectChanged)

public:
    explicit HyprlandWorkspace(QObject* parent = nullptr);

    [[nodiscard]] int id() const;
    [[nodiscard]] QString name() const;
    [[nodiscard]] HyprlandMonitor* monitor() const;
    [[nodiscard]] qs::shim::ObjectModel* toplevels() const;
    [[nodiscard]] QVariantMap lastIpcObject() const;

    void setIdentity(int id, const QString& name);
    void setMonitor(HyprlandMonitor* monitor);
    void setLastIpcObject(const QVariantMap& object);

signals:
    void idChanged();
    void nameChanged();
    void monitorChanged();
    void lastIpcObjectChanged();

private:
    friend class Hyprland;
    qs::shim::ObjectModel* const m_toplevels;
    int m_id = 0;
    QString m_name;
    HyprlandMonitor* m_monitor = nullptr;
    QVariantMap m_lastIpcObject;
};

class HyprlandMonitor : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HyprlandMonitor)
    QML_UNCREATABLE("HyprlandMonitor instances are provided by Hyprland")

    Q_PROPERTY(int id READ id NOTIFY idChanged)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(QString description READ description NOTIFY descriptionChanged)
    Q_PROPERTY(HyprlandWorkspace* activeWorkspace READ activeWorkspace NOTIFY activeWorkspaceChanged)
    Q_PROPERTY(bool focused READ focused NOTIFY focusedChanged)
    Q_PROPERTY(QVariantMap lastIpcObject READ lastIpcObject NOTIFY lastIpcObjectChanged)

public:
    explicit HyprlandMonitor(QObject* parent = nullptr);

    [[nodiscard]] int id() const;
    [[nodiscard]] QString name() const;
    [[nodiscard]] QString description() const;
    [[nodiscard]] HyprlandWorkspace* activeWorkspace() const;
    [[nodiscard]] bool focused() const;
    [[nodiscard]] QVariantMap lastIpcObject() const;

    void update(int id, const QString& name, const QString& description, HyprlandWorkspace* activeWorkspace, bool focused,
        const QVariantMap& object);

signals:
    void idChanged();
    void nameChanged();
    void descriptionChanged();
    void activeWorkspaceChanged();
    void focusedChanged();
    void lastIpcObjectChanged();

private:
    int m_id = 0;
    QString m_name;
    QString m_description;
    HyprlandWorkspace* m_activeWorkspace = nullptr;
    bool m_focused = false;
    QVariantMap m_lastIpcObject;
};

class HyprlandEvent : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HyprlandEvent)
    QML_UNCREATABLE("HyprlandEvent instances are delivered with rawEvent")

    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QVariantMap data READ data CONSTANT)

public:
    explicit HyprlandEvent(const QString& name, const QVariantMap& data, QObject* parent = nullptr);

    [[nodiscard]] QString name() const;
    [[nodiscard]] QVariantMap data() const;

private:
    QString m_name;
    QVariantMap m_data;
};

class Hyprland : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Hyprland)
    QML_SINGLETON

    Q_PROPERTY(qs::shim::ObjectModel* toplevels READ toplevels CONSTANT)
    Q_PROPERTY(qs::shim::ObjectModel* workspaces READ workspaces CONSTANT)
    Q_PROPERTY(qs::shim::ObjectModel* monitors READ monitors CONSTANT)
    Q_PROPERTY(HyprlandToplevel* activeToplevel READ activeToplevel NOTIFY activeToplevelChanged)
    Q_PROPERTY(HyprlandWorkspace* focusedWorkspace READ focusedWorkspace NOTIFY focusedWorkspaceChanged)
    Q_PROPERTY(HyprlandMonitor* focusedMonitor READ focusedMonitor NOTIFY focusedMonitorChanged)
    Q_PROPERTY(bool usingLua READ usingLua CONSTANT)

public:
    static Hyprland* create(QQmlEngine* engine, QJSEngine* jsEngine);

    explicit Hyprland(QObject* parent = nullptr);
    ~Hyprland() override;

    [[nodiscard]] qs::shim::ObjectModel* toplevels() const;
    [[nodiscard]] qs::shim::ObjectModel* workspaces() const;
    [[nodiscard]] qs::shim::ObjectModel* monitors() const;
    [[nodiscard]] HyprlandToplevel* activeToplevel() const;
    [[nodiscard]] HyprlandWorkspace* focusedWorkspace() const;
    [[nodiscard]] HyprlandMonitor* focusedMonitor() const;
    [[nodiscard]] bool usingLua() const;

    // Runs a Hyprland dispatcher request: workspaces and windows.
    Q_INVOKABLE void dispatch(const QString& request);
    // For the mini taskbar's menu: what can be asked of a window, and the asking.
    Q_INVOKABLE [[nodiscard]] QVariantMap describeWindow(const QString& address) const;
    Q_INVOKABLE void windowAction(const QString& address, const QString& action, int argument = 0);
    // State is kept current by polling; these exist for upstream's event handler.
    Q_INVOKABLE void refreshToplevels();
    Q_INVOKABLE void refreshWorkspaces();
    Q_INVOKABLE void refreshMonitors();
    Q_INVOKABLE HyprlandMonitor* monitorFor(QObject* screen);

signals:
    // Same shape as upstream's `rawEvent(HyprlandEvent)`.
    void rawEvent(HyprlandEvent* event);
    void toplevelsChanged();
    void workspacesChanged();
    void monitorsChanged();
    void activeToplevelChanged();
    void focusedWorkspaceChanged();
    void focusedMonitorChanged();

public:
    // Rereads the windows in a moment, many calls making one reading.
    void pollSoon();
    [[nodiscard]] bool knows(quintptr window) const { return m_toplevelByWindow.contains(window); }

private slots:
    void poll();

private:
    void rebuild();

    qs::shim::ObjectModel* const m_toplevels;
    qs::shim::ObjectModel* const m_workspaces;
    qs::shim::ObjectModel* const m_monitors;

    QHash<quintptr, HyprlandToplevel*> m_toplevelByWindow;
    QHash<int, HyprlandWorkspace*> m_workspaceById;
    QHash<QString, HyprlandMonitor*> m_monitorByName;

    HyprlandToplevel* m_activeToplevel = nullptr;
    HyprlandWorkspace* m_focusedWorkspace = nullptr;
    HyprlandMonitor* m_focusedMonitor = nullptr;

    int m_currentWorkspace = 1;
    bool m_specialShown = false;
    quintptr m_lastForeground = 0;
    qsizetype m_lastToplevelCount = 0;
    bool m_warnedDispatch = false;
    bool m_rebuilding = false;
    QTimer m_pollTimer;
    QTimer m_soonTimer;
};

// Upstream HyprlandFocusGrab keeps the listed windows focused as a group and
// fires `cleared()` once focus leaves them. On Windows the windows are
// activated directly and the foreground window is watched.
class HyprlandFocusGrab : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(HyprlandFocusGrab)

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(QVariantList windows READ windows WRITE setWindows NOTIFY windowsChanged)

public:
    explicit HyprlandFocusGrab(QObject* parent = nullptr);
    ~HyprlandFocusGrab() override;
    Q_DISABLE_COPY_MOVE(HyprlandFocusGrab)

    // A mouse button went down on this window, somewhere on the desktop.
    void pressedOn(void* window);

    [[nodiscard]] bool active() const;
    void setActive(bool active);
    [[nodiscard]] QVariantList windows() const;
    void setWindows(const QVariantList& windows);

signals:
    void activeChanged();
    void windowsChanged();
    void cleared();

private slots:
    void checkForeground();

private:
    bool ownsForeground() const;

    bool m_active = false;
    void* m_fullscreen = nullptr; // the fullscreen window in use when grabbing
    QVariantList m_windows;
    QElapsedTimer m_activation; // grace period right after requesting focus
    QList<QPointer<QWindow>> m_borrowed; // may take focus only while grabbed
    QTimer m_watchTimer;
};

} // namespace qs::hyprland::shim
