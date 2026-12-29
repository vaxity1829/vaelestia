#pragma once

// Quickshell.Services.SystemTray on Windows. Apps hand their notification-area
// icons to whichever window has the taskbar's class name, so the shell puts one
// of its own in front of Explorer's, keeps a copy of every icon and passes the
// messages on. Without CAELESTIA_TRAY_HOST=1 the list stays empty.
//
// Windows icons have no menu the shell can draw: the app shows its own when it
// is told about a right click, so `menu` is always null.

#include <qimage.h>
#include <qobject.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>

#include "../objectmodel.hpp"
#include "../qsmenu.hpp"

namespace qs::services::shim {

// ── SystemTray ───────────────────────────────────────────────────────────────

class Status : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Status)
    QML_SINGLETON

public:
    enum Enum : quint8 { Passive = 0, Active, NeedsAttention };
    Q_ENUM(Enum)
};

// What an app has said about one icon.
struct TrayIconState {
    quintptr window = 0;
    quint32 id = 0;
    QString guid;
    quint32 callback = 0;
    quint32 version = 0;
    QString tooltip;
    QImage image;
    bool hidden = false;
};

class SystemTrayItem : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SystemTrayItem)
    QML_UNCREATABLE("SystemTrayItem instances are provided by SystemTray")

    Q_PROPERTY(QString id MEMBER m_id CONSTANT)
    Q_PROPERTY(QString title MEMBER m_title NOTIFY changed)
    Q_PROPERTY(QString icon MEMBER m_icon NOTIFY changed)
    Q_PROPERTY(qs::services::shim::Status::Enum status MEMBER m_status NOTIFY changed)
    Q_PROPERTY(QString tooltipTitle MEMBER m_title NOTIFY changed)
    Q_PROPERTY(QString tooltipDescription MEMBER m_tooltipDescription NOTIFY changed)
    Q_PROPERTY(bool onlyMenu MEMBER m_onlyMenu NOTIFY changed)
    Q_PROPERTY(bool hasMenu READ hasMenu NOTIFY changed)
    Q_PROPERTY(qs::shim::QsMenuHandle* menu READ menu NOTIFY changed)

public:
    using QObject::QObject;

    [[nodiscard]] qs::shim::QsMenuHandle* menu() const { return nullptr; }
    [[nodiscard]] bool hasMenu() const { return false; }

    // A left click, a right click and the wheel, as the app expects them.
    Q_INVOKABLE void activate();
    Q_INVOKABLE void secondaryActivate();
    Q_INVOKABLE void scroll(int, bool) {}

    TrayIconState state;
    QString m_id;
    QString m_title;
    QString m_icon;
    Status::Enum m_status = Status::Active;

signals:
    void changed();

private:
    void post(quint32 message);

    QString m_tooltipDescription;
    bool m_onlyMenu = false;
    qint64 m_lastClick = 0;
};

class SystemTray : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SystemTray)
    QML_SINGLETON

    Q_PROPERTY(qs::shim::ObjectModel* items READ items CONSTANT)

public:
    static SystemTray* create(QQmlEngine* engine, QJSEngine* jsEngine);

    // No default argument: QML would construct it directly and skip create().
    explicit SystemTray(QObject* parent);
    ~SystemTray() override;

    [[nodiscard]] qs::shim::ObjectModel* items() const;

    // Called by the host window for every icon an app adds, changes or removes.
    void apply(quint32 message, quint32 fields, const TrayIconState& state);

private:
    void startHost();
    void publish();
    void dropDeadIcons();
    // In front of Explorer's taskbar again, if it has got past us.
    void keepFirst();
    // Asks every app to add its icons again.
    void announce();

    qs::shim::ObjectModel* const m_items;
    QList<SystemTrayItem*> m_list;
    class TrayImages* m_images = nullptr; // owned by the engine
    quintptr m_host = 0;
    int m_serial = 0;
    qint64 m_announced = 0; // when apps were last asked to add their icons
};

} // namespace qs::services::shim
