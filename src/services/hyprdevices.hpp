#pragma once

// Same QML surface as upstream Services/hyprdevices.hpp. Windows presents one
// logical keyboard: lock-key state and the foreground window's input layout.

#include <qobject.h>
#include <qqmlintegration.h>
#include <qqmllist.h>
#include <qtimer.h>
#include <qvariant.h>

namespace caelestia::shell::services::hypr {

class HyprKeyboard : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("HyprKeyboard instances can only be retrieved from a HyprDevices")

    Q_PROPERTY(QVariantHash lastIpcObject READ lastIpcObject NOTIFY changed)
    Q_PROPERTY(QString address READ address CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString layout READ layout NOTIFY changed)
    Q_PROPERTY(QString activeKeymap READ activeKeymap NOTIFY changed)
    Q_PROPERTY(bool capsLock READ capsLock NOTIFY changed)
    Q_PROPERTY(bool numLock READ numLock NOTIFY changed)
    Q_PROPERTY(bool main READ main CONSTANT)

public:
    explicit HyprKeyboard(QObject* parent = nullptr);

    [[nodiscard]] QVariantHash lastIpcObject() const;
    [[nodiscard]] QString address() const;
    [[nodiscard]] QString name() const;
    [[nodiscard]] QString layout() const;
    [[nodiscard]] QString activeKeymap() const;
    [[nodiscard]] bool capsLock() const;
    [[nodiscard]] bool numLock() const;
    [[nodiscard]] bool main() const;

    void poll();

signals:
    void changed();

private:
    QString m_layout;
    QString m_activeKeymap;
    bool m_capsLock = false;
    bool m_numLock = false;
};

class HyprDevices : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("HyprDevices instances can only be retrieved from a HyprExtras")

    Q_PROPERTY(QQmlListProperty<caelestia::shell::services::hypr::HyprKeyboard> keyboards READ keyboards CONSTANT)

public:
    explicit HyprDevices(QObject* parent = nullptr);

    [[nodiscard]] QQmlListProperty<HyprKeyboard> keyboards();

    void refresh();

private:
    QList<HyprKeyboard*> m_keyboards;
    QTimer m_timer;
};

} // namespace caelestia::shell::services::hypr
