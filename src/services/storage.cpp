#include "storage.hpp"

#include <qdir.h>
#include <qstorageinfo.h>

#include <algorithm>
#include <cmath>

namespace caelestia::shell::services {

Storage::Storage(QObject* parent)
    : TickingService(parent) {}

qreal Storage::percentage() const {
    qreal used = 0.0;
    qreal total = 0.0;
    for (const DiskInfo* disk : m_disks) {
        used += disk->used();
        total += disk->total();
    }
    return total > 0.0 ? used / total : 0.0;
}

QQmlListProperty<DiskInfo> Storage::disksProp() {
    return { this, nullptr, &Storage::disksCount, &Storage::disksAt };
}

qsizetype Storage::disksCount(QQmlListProperty<DiskInfo>* prop) {
    return static_cast<Storage*>(prop->object)->m_disks.size();
}

DiskInfo* Storage::disksAt(QQmlListProperty<DiskInfo>* prop, qsizetype i) {
    return static_cast<Storage*>(prop->object)->m_disks.at(i);
}

DiskInfo* Storage::manualPrimaryDisk() const {
    return m_manualPrimaryDisk.data();
}

void Storage::setManualPrimaryDisk(DiskInfo* disk) {
    if (m_manualPrimaryDisk.data() == disk) {
        return;
    }
    m_manualPrimaryDisk = disk;
    emit manualPrimaryDiskChanged();
    emit primaryDiskChanged();
}

DiskInfo* Storage::primaryDisk() const {
    if (auto* manual = m_manualPrimaryDisk.data()) {
        return manual;
    }
    return m_disks.isEmpty() ? nullptr : m_disks.first();
}

void Storage::tick() {
    const qreal previousPercentage = percentage();
    const auto* previousPrimary = primaryDisk();
    const QString systemDrive = QDir::fromNativeSeparators(qEnvironmentVariable("SystemDrive", "C:"));

    QList<DiskInfo*> next;
    const auto volumes = QStorageInfo::mountedVolumes();
    for (const QStorageInfo& volume : volumes) {
        if (!volume.isValid() || !volume.isReady() || volume.bytesTotal() <= 0) {
            continue;
        }
        const QString mount = volume.rootPath().left(2);
        const auto total = static_cast<quint64>(volume.bytesTotal());
        const auto free = static_cast<quint64>(volume.bytesAvailable());
        const quint64 used = total > free ? total - free : 0;
        const bool root = mount.compare(systemDrive, Qt::CaseInsensitive) == 0;

        const auto it = std::ranges::find_if(m_disks, [&mount](const DiskInfo* d) {
            return d->mount() == mount;
        });
        if (it != m_disks.end()) {
            (*it)->update(used, total, root);
            next.append(*it);
        } else {
            next.append(new DiskInfo(mount, used, total, root, this));
        }
    }

    std::ranges::sort(next, [](const DiskInfo* a, const DiskInfo* b) {
        if (a->hasRoot() != b->hasRoot()) {
            return a->hasRoot();
        }
        return a->mount() < b->mount();
    });

    const bool listChanged = next != m_disks;
    for (auto* disk : std::as_const(m_disks)) {
        if (!next.contains(disk)) {
            disk->deleteLater();
        }
    }
    m_disks = next;

    if (listChanged) {
        emit disksChanged();
    }
    if (std::abs(percentage() - previousPercentage) > 0.0001) {
        emit percentageChanged();
    }
    if (primaryDisk() != previousPrimary) {
        emit primaryDiskChanged();
    }
}

} // namespace caelestia::shell::services
