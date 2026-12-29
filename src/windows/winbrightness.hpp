#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariantlist.h>

namespace caelestia::win {

// Dual-backend brightness: WMI ROOT\WMI (internal panels) + dxva2 DDC/CI
// (external monitors), per the Phase 3B findings.
class WinBrightness : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(QVariantList monitors READ monitors NOTIFY monitorsChanged)
    Q_PROPERTY(qreal brightness READ brightness WRITE setBrightness NOTIFY brightnessChanged)

public:
    explicit WinBrightness(QObject* parent = nullptr);

    [[nodiscard]] bool available() const;
    [[nodiscard]] QVariantList monitors() const;
    [[nodiscard]] qreal brightness() const;
    void setBrightness(qreal value);

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void setMonitorBrightness(const QString& id, qreal value);

signals:
    void availableChanged();
    void monitorsChanged();
    void brightnessChanged();

private:
    struct MonitorState {
        QString id;
        QString name;
        bool internalPanel = false;
        qreal current = -1;
    };

    [[nodiscard]] const MonitorState* findPrimary() const;

    QList<MonitorState> m_monitors;
    bool m_available = false;
};

} // namespace caelestia::win
