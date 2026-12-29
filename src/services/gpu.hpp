#pragma once

// Same QML surface as upstream Services/gpu.hpp. The adapter name comes from
// DXGI and usage from the PDH "GPU Engine" counters, which cover every vendor.

#include <qqmlintegration.h>

#include <pdh.h>

#include "config/enums.hpp"
#include "tickingservice.hpp"

namespace caelestia::shell::services {

using GpuType = config::GpuType::Enum;

class Gpu : public TickingService {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(caelestia::shell::config::GpuType::Enum type READ type NOTIFY typeChanged)
    Q_PROPERTY(QString name READ name NOTIFY nameChanged)
    Q_PROPERTY(bool detecting READ detecting NOTIFY detectingChanged)
    Q_PROPERTY(qreal percentage READ percentage NOTIFY percentageChanged)
    Q_PROPERTY(qreal temperature READ temperature NOTIFY temperatureChanged)

public:
    explicit Gpu(QObject* parent = nullptr);
    ~Gpu() override;

    [[nodiscard]] GpuType type() const;
    [[nodiscard]] QString name() const;
    [[nodiscard]] bool detecting() const;
    [[nodiscard]] qreal percentage() const;
    [[nodiscard]] qreal temperature() const;

signals:
    void typeChanged();
    void nameChanged();
    void detectingChanged();
    void percentageChanged();
    void temperatureChanged();

protected:
    void tick() override;

private:
    void detectAdapter();
    void refreshTemperature();

    GpuType m_type = GpuType::None;
    QString m_name;
    qreal m_percentage = 0.0;

    PDH_HQUERY m_query = nullptr;
    PDH_HCOUNTER m_counter = nullptr;

    // NVIDIA's management library, loaded when a temperature is first wanted.
    int (*m_readTemperature)(void*, int, unsigned int*) = nullptr;
    void* m_nvidiaDevice = nullptr;
    bool m_nvmlTried = false;
    qreal m_temperature = 0.0;
};

} // namespace caelestia::shell::services
