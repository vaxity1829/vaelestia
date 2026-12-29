#pragma once

// Same QML surface as upstream Services/storage.hpp. One entry per fixed or
// removable drive letter; the system drive is the primary disk.

#include <qpointer.h>
#include <qqmlintegration.h>
#include <qqmllist.h>

#include "diskinfo.hpp"
#include "tickingservice.hpp"

namespace caelestia::shell::services {

class Storage : public TickingService {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(qreal percentage READ percentage NOTIFY percentageChanged)
    Q_PROPERTY(QQmlListProperty<caelestia::shell::services::DiskInfo> disks READ disksProp NOTIFY disksChanged)
    Q_PROPERTY(caelestia::shell::services::DiskInfo* manualPrimaryDisk READ manualPrimaryDisk WRITE setManualPrimaryDisk
            NOTIFY manualPrimaryDiskChanged)
    Q_PROPERTY(caelestia::shell::services::DiskInfo* primaryDisk READ primaryDisk NOTIFY primaryDiskChanged)

public:
    explicit Storage(QObject* parent = nullptr);

    [[nodiscard]] qreal percentage() const;
    [[nodiscard]] QQmlListProperty<DiskInfo> disksProp();
    [[nodiscard]] DiskInfo* manualPrimaryDisk() const;
    void setManualPrimaryDisk(DiskInfo* disk);
    [[nodiscard]] DiskInfo* primaryDisk() const;

signals:
    void disksChanged();
    void percentageChanged();
    void manualPrimaryDiskChanged();
    void primaryDiskChanged();

protected:
    void tick() override;

private:
    static qsizetype disksCount(QQmlListProperty<DiskInfo>* prop);
    static DiskInfo* disksAt(QQmlListProperty<DiskInfo>* prop, qsizetype i);

    QList<DiskInfo*> m_disks;
    QPointer<DiskInfo> m_manualPrimaryDisk;
};

} // namespace caelestia::shell::services
