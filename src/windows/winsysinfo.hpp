#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariantlist.h>

#include <pdh.h>

namespace caelestia::win {

// Live system telemetry: CPU name + usage (PDH English counters), RAM
// (GlobalMemoryStatusEx), GPU name + usage (DXGI + PDH GPU Engine), disks
// (QStorageInfo), network throughput (GetIfTable2 deltas), uptime.
class WinSysInfo : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString cpuName READ cpuName NOTIFY cpuNameChanged)
    Q_PROPERTY(qreal cpuUsage READ cpuUsage NOTIFY telemetryChanged)
    Q_PROPERTY(qint64 memoryTotal READ memoryTotal NOTIFY telemetryChanged)
    Q_PROPERTY(qint64 memoryUsed READ memoryUsed NOTIFY telemetryChanged)
    Q_PROPERTY(QString gpuName READ gpuName NOTIFY gpuNameChanged)
    Q_PROPERTY(qreal gpuUsage READ gpuUsage NOTIFY telemetryChanged)
    Q_PROPERTY(QVariantList disks READ disks NOTIFY disksChanged)
    Q_PROPERTY(qint64 networkRxRate READ networkRxRate NOTIFY telemetryChanged)
    Q_PROPERTY(qint64 networkTxRate READ networkTxRate NOTIFY telemetryChanged)
    Q_PROPERTY(qint64 uptimeSeconds READ uptimeSeconds NOTIFY telemetryChanged)

public:
    explicit WinSysInfo(QObject* parent = nullptr);

    [[nodiscard]] QString cpuName() const;
    [[nodiscard]] qreal cpuUsage() const;
    [[nodiscard]] qint64 memoryTotal() const;
    [[nodiscard]] qint64 memoryUsed() const;
    [[nodiscard]] QString gpuName() const;
    [[nodiscard]] qreal gpuUsage() const;
    [[nodiscard]] QVariantList disks() const;
    [[nodiscard]] qint64 networkRxRate() const;
    [[nodiscard]] qint64 networkTxRate() const;
    [[nodiscard]] qint64 uptimeSeconds() const;

signals:
    void cpuNameChanged();
    void gpuNameChanged();
    void telemetryChanged();
    void disksChanged();

private:
    void poll();
    void pollNetwork();

    PDH_HQUERY m_query = nullptr;
    PDH_HCOUNTER m_cpuCounter = nullptr;
    PDH_HCOUNTER m_gpuCounter = nullptr;
    bool m_pdhReady = false;

    QString m_cpuName;
    QString m_gpuName;
    qreal m_cpuUsage = 0;
    qreal m_gpuUsage = 0;
    qint64 m_memoryTotal = 0;
    qint64 m_memoryUsed = 0;
    qint64 m_networkRxBytes = -1;
    qint64 m_networkTxBytes = -1;
    qint64 m_networkRxRate = 0;
    qint64 m_networkTxRate = 0;
    QVariantList m_disks;
    QTimer m_timer;
    QTimer m_netTimer;
    qint64 m_lastNetPollMs = 0;
};

} // namespace caelestia::win
