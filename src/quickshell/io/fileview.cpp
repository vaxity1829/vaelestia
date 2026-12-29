#include "fileview.hpp"

#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qloggingcategory.h>
#include <qsavefile.h>
#include <qsysinfo.h>
#include <qurl.h>

#include <optional>

#include <windows.h>

namespace qs::io {

using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcFileView, "caelestia.fileview")

QString registryString(const wchar_t* key, const wchar_t* value) {
    wchar_t buffer[256] = {};
    DWORD size = sizeof(buffer);
    if (RegGetValueW(HKEY_LOCAL_MACHINE, key, value, RRF_RT_REG_SZ, nullptr, buffer, &size) != ERROR_SUCCESS)
        return {};
    return QString::fromWCharArray(buffer).trimmed();
}

// Upstream reads a few Linux pseudo-files for system information. Answer those
// from Windows so the QML that parses them needs no changes.
std::optional<QString> virtualFile(const QString& path) {
    constexpr auto k_bios = L"HARDWARE\\DESCRIPTION\\System\\BIOS";
    constexpr auto k_version = L"SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion";

    if (path == u"/etc/os-release"_s) {
        QString product = registryString(k_version, L"ProductName");
        // The registry still says "Windows 10" on Windows 11.
        if (registryString(k_version, L"CurrentBuildNumber").toInt() >= 22000)
            product.replace(u"Windows 10"_s, u"Windows 11"_s);
        return u"NAME=\"Windows\"\nPRETTY_NAME=\"%1\"\nID=windows\n"_s.arg(product);
    }
    if (path == u"/proc/uptime"_s)
        return QString(QString::number(GetTickCount64() / 1000) + u" 0\n"_s);
    if (path == u"/proc/sys/kernel/hostname"_s)
        return QSysInfo::machineHostName();
    if (path == u"/proc/sys/kernel/osrelease"_s)
        return QSysInfo::kernelVersion();
    if (path == u"/sys/class/dmi/id/sys_vendor"_s)
        return registryString(k_bios, L"SystemManufacturer");
    if (path == u"/sys/class/dmi/id/product_name"_s)
        return registryString(k_bios, L"SystemProductName");
    if (path == u"/sys/class/dmi/id/bios_version"_s)
        return registryString(k_bios, L"BIOSVersion");
    return std::nullopt;
}

} // namespace

FileView::FileView(QObject* parent)
    : QObject(parent) {
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, [this] {
        watch(); // atomic writes replace the file and drop its watch
        emit fileChanged();
    });
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] {
        const QString local = localPath();
        if (QFile::exists(local) && !m_watcher.files().contains(local)) {
            watch();
            emit fileChanged();
        }
    });
}

void FileView::setPath(const QString& path) {
    if (m_path == path)
        return;
    m_path = path;
    m_text.clear();
    emit pathChanged();
    watch();
    scheduleLoad();
}

void FileView::setWatchChanges(bool enabled) {
    if (m_watchChanges == enabled)
        return;
    m_watchChanges = enabled;
    emit watchChangesChanged();
    watch();
}

void FileView::componentComplete() {
    m_complete = true;
    scheduleLoad();
}

QString FileView::localPath() const {
    if (m_path.startsWith(u"file:"_s))
        return QUrl(m_path).toLocalFile();
    if (m_path.startsWith(u"qrc:"_s))
        return QString(u':' + QUrl(m_path).path());
    return m_path;
}

// Loading is deferred so the loaded/loadFailed handlers run once the whole
// component exists, as with Quickshell's asynchronous reads.
void FileView::scheduleLoad() {
    if (!m_complete || m_loadPending || m_path.isEmpty())
        return;
    m_loadPending = true;
    QMetaObject::invokeMethod(
        this,
        [this] {
            if (m_loadPending)
                load();
        },
        Qt::QueuedConnection);
}

void FileView::load() {
    m_loadPending = false;
    const QString local = localPath();
    if (local.isEmpty())
        return;

    QString text;
    if (const auto synthetic = virtualFile(local)) {
        text = *synthetic;
    } else {
        QFile file(local);
        if (!file.open(QIODevice::ReadOnly)) {
            const bool missing = !QFileInfo::exists(local);
            if (m_printErrors && !missing)
                qCWarning(lcFileView) << "Cannot read" << local << file.errorString();
            emit loadFailed(missing ? FileViewError::FileNotFound : FileViewError::PermissionDenied);
            return;
        }
        text = QString::fromUtf8(file.readAll());
    }

    if (text != m_text) {
        m_text = text;
        emit textChanged();
    }
    emit loaded();
}

QString FileView::text() {
    if (m_loadPending)
        load();
    return m_text;
}

void FileView::reload() {
    load();
}

bool FileView::setText(const QString& text) {
    const QString local = localPath();
    if (local.isEmpty() || virtualFile(local))
        return false;

    QDir().mkpath(QFileInfo(local).absolutePath());
    QSaveFile file(local);
    const QByteArray data = text.toUtf8();
    if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size() || !file.commit()) {
        if (m_printErrors)
            qCWarning(lcFileView) << "Cannot write" << local << file.errorString();
        emit saveFailed(FileViewError::Unknown);
        return false;
    }

    m_loadPending = false;
    m_text = text;
    emit textChanged();
    emit saved();
    watch();
    return true;
}

void FileView::watch() {
    if (!m_watcher.files().isEmpty())
        m_watcher.removePaths(m_watcher.files());
    if (!m_watcher.directories().isEmpty())
        m_watcher.removePaths(m_watcher.directories());

    const QString local = localPath();
    if (!m_watchChanges || local.isEmpty() || virtualFile(local))
        return;
    if (QFile::exists(local))
        m_watcher.addPath(local);
    const QString dir = QFileInfo(local).absolutePath();
    if (QFileInfo(dir).isDir())
        m_watcher.addPath(dir);
}

} // namespace qs::io
