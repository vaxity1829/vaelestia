#pragma once

// Same QML surface as upstream Services/hyprextras.hpp. There is no Hyprland to
// talk to on Windows, so compositor options stay empty and messages are dropped.

#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariant.h>

#include "hyprdevices.hpp"

namespace caelestia::shell::services::hypr {

class HyprExtras : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariantHash options READ options NOTIFY optionsChanged)
    Q_PROPERTY(caelestia::shell::services::hypr::HyprDevices* devices READ devices CONSTANT)
    Q_PROPERTY(bool usingLua MEMBER m_usingLua NOTIFY usingLuaChanged)

public:
    explicit HyprExtras(QObject* parent = nullptr)
        : QObject(parent)
        , m_devices(new HyprDevices(this)) {}

    [[nodiscard]] QVariantHash options() const { return {}; }

    [[nodiscard]] HyprDevices* devices() const { return m_devices; }

    Q_INVOKABLE void message(const QString& message) { Q_UNUSED(message); }

    Q_INVOKABLE void batchMessage(const QStringList& messages) { Q_UNUSED(messages); }

    Q_INVOKABLE void applyOptions(const QVariantHash& options) { Q_UNUSED(options); }

    Q_INVOKABLE void refreshOptions() {}

    Q_INVOKABLE void refreshDevices() { m_devices->refresh(); }

signals:
    void optionsChanged();
    void usingLuaChanged();

private:
    bool m_usingLua = false;
    HyprDevices* const m_devices;
};

} // namespace caelestia::shell::services::hypr
