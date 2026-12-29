#include "notifications.hpp"

#include <qcoreapplication.h>
#include <qcryptographichash.h>
#include <qdir.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qloggingcategory.h>
#include <qqmlengine.h>
#include <qstandardpaths.h>
#include <qthread.h>

#include <array>
#include <chrono>
#include <map>
#include <set>

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <winrt/Windows.ApplicationModel.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Storage.Streams.h>
#include <winrt/Windows.UI.Notifications.Management.h>
#include <winrt/Windows.UI.Notifications.h>

Q_LOGGING_CATEGORY(lcNotifShim, "caelestia.notifications.shim")

namespace qs::services::shim {

using Qt::StringLiterals::operator""_s;
using namespace std::chrono_literals;

namespace {

namespace notifications = winrt::Windows::UI::Notifications;
using notifications::Management::UserNotificationListener;
using notifications::Management::UserNotificationListenerAccessStatus;

// Size and time of the database Windows keeps notifications in, which change
// when one arrives or goes.
struct Stamp {
    std::array<quint64, 4> values{};
    bool found = false;
    bool operator==(const Stamp&) const = default;
};

Stamp databaseStamp() {
    static const std::wstring database = [] {
        PWSTR folder = nullptr;
        std::wstring path;
        if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &folder)))
            path = std::wstring(folder) + L"\\Microsoft\\Windows\\Notifications\\wpndatabase.db";
        CoTaskMemFree(folder);
        return path;
    }();
    Stamp stamp;
    size_t at = 0;
    for (const std::wstring& file : { database, database + L"-wal" }) {
        WIN32_FILE_ATTRIBUTE_DATA data{};
        if (GetFileAttributesExW(file.c_str(), GetFileExInfoStandard, &data)) {
            stamp.values[at] = (quint64(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
            stamp.values[at + 1]
                = (quint64(data.ftLastWriteTime.dwHighDateTime) << 32) | data.ftLastWriteTime.dwLowDateTime;
            stamp.found = true;
        }
        at += 2;
    }
    return stamp;
}

QString text(const winrt::hstring& value) {
    return QString::fromWCharArray(value.c_str(), static_cast<qsizetype>(value.size()));
}

// The app's logo as a file the icon provider can load.
QString logoFile(const winrt::Windows::ApplicationModel::AppInfo& app, const QString& key) {
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + u"/notification-icons"_s;
    const QString path = directory + u'/'
        + QString::fromLatin1(QCryptographicHash::hash(key.toUtf8(), QCryptographicHash::Sha1).toHex()) + u".png"_s;
    if (QFile::exists(path))
        return path;
    const auto reference = app.DisplayInfo().GetLogo({ 64, 64 });
    if (!reference)
        return {};
    const auto stream = reference.OpenReadAsync().get();
    const auto size = static_cast<uint32_t>(stream.Size());
    winrt::Windows::Storage::Streams::DataReader reader(stream);
    reader.LoadAsync(size).get();
    QByteArray bytes(static_cast<qsizetype>(size), '\0');
    reader.ReadBytes(winrt::array_view<uint8_t>(reinterpret_cast<uint8_t*>(bytes.data()), size));
    QDir().mkpath(directory);
    QFile file(path);
    if (bytes.isEmpty() || !file.open(QIODevice::WriteOnly))
        return {};
    file.write(bytes);
    return path;
}

WindowsNotification describe(const notifications::UserNotification& source) {
    WindowsNotification data;
    data.id = source.Id();
    data.when = QDateTime::fromSecsSinceEpoch(winrt::clock::to_time_t(source.CreationTime()));
    // Programs without a Windows app identity have no name or logo to give.
    try {
        const auto app = source.AppInfo();
        data.app = text(app.DisplayInfo().DisplayName());
        data.appUserModelId = text(app.AppUserModelId());
        data.icon = logoFile(app, data.appUserModelId);
    } catch (const winrt::hresult_error&) {
    }
    try {
        const auto binding = source.Notification().Visual().GetBinding(
            notifications::KnownNotificationBindings::ToastGeneric());
        if (binding) {
            QStringList lines;
            for (const auto& element : binding.GetTextElements())
                lines << text(element.Text());
            data.summary = lines.value(0);
            data.body = lines.mid(1).join(u'\n');
        }
    } catch (const winrt::hresult_error&) {
    }
    if (data.summary.isEmpty())
        data.summary = data.app;
    return data;
}

QString knownFolder(REFKNOWNFOLDERID id) {
    PWSTR path = nullptr;
    QString result;
    if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)))
        result = QDir::fromNativeSeparators(QString::fromWCharArray(path));
    CoTaskMemFree(path);
    return result;
}

// The screenshot or recording a Snipping Tool notification is about. Windows
// tells other programs only who sent it, so it is found by its time: the file
// saved in the moments before.
QString captureBehind(const QDateTime& when) {
    const QString videos = knownFolder(FOLDERID_Videos);
    QString found;
    QDateTime newest;
    for (const QString& folder : { knownFolder(FOLDERID_Screenshots),
             videos.isEmpty() ? QString() : videos + u"/Screen Recordings"_s }) {
        if (folder.isEmpty())
            continue;
        const auto files = QDir(folder).entryInfoList(
            { u"*.png"_s, u"*.jpg"_s, u"*.jpeg"_s, u"*.gif"_s, u"*.mp4"_s }, QDir::Files);
        for (const QFileInfo& file : files) {
            const QDateTime made = file.birthTime();
            if (made < when.addSecs(-30) || made > when.addSecs(10) || (newest.isValid() && made <= newest))
                continue;
            newest = made;
            found = file.absoluteFilePath();
        }
    }
    return found;
}

// Opens the file in that app, as Windows does for its own notification.
bool openIn(const QString& appUserModelId, const std::wstring& file) {
    winrt::com_ptr<IShellItem> item;
    winrt::com_ptr<IShellItemArray> items;
    winrt::com_ptr<IApplicationActivationManager> apps;
    if (FAILED(SHCreateItemFromParsingName(file.c_str(), nullptr, IID_PPV_ARGS(item.put())))
        || FAILED(SHCreateShellItemArrayFromShellItem(item.get(), IID_PPV_ARGS(items.put())))
        || FAILED(CoCreateInstance(CLSID_ApplicationActivationManager, nullptr, CLSCTX_LOCAL_SERVER,
            IID_PPV_ARGS(apps.put()))))
        return false;
    CoAllowSetForegroundWindow(apps.get(), nullptr);
    DWORD process = 0;
    return SUCCEEDED(apps->ActivateForFile(
        reinterpret_cast<LPCWSTR>(appUserModelId.utf16()), items.get(), L"open", &process));
}

} // namespace

// ── NotificationAction ───────────────────────────────────────────────────────

NotificationAction::NotificationAction(
    const QString& identifier, const QString& text, const QDateTime& when, QObject* parent)
    : QObject(parent)
    , m_identifier(identifier)
    , m_text(text)
    , m_when(when) {}

QString NotificationAction::identifier() const {
    return m_identifier;
}

QString NotificationAction::text() const {
    return m_text;
}

// The only action Windows lets another program offer: open the sender. The
// identifier is its app id. A screenshot's opens the screenshot.
void NotificationAction::invoke() {
    if (m_identifier.startsWith(u"Microsoft.ScreenSketch_"_s)) {
        const QString capture = captureBehind(m_when);
        if (!capture.isEmpty()) {
            const std::wstring file = QDir::toNativeSeparators(capture).toStdWString();
            if (!openIn(m_identifier, file)) // a recording: in the player
                ShellExecuteW(nullptr, nullptr, file.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
            return;
        }
    }
    const std::wstring target = (u"shell:AppsFolder\\"_s + m_identifier).toStdWString();
    ShellExecuteW(nullptr, nullptr, target.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

// ── Notification ─────────────────────────────────────────────────────────────

Notification::Notification(const WindowsNotification& data, QObject* parent)
    : QObject(parent)
    , m_data(data) {
    if (!m_data.appUserModelId.isEmpty())
        m_actions << QVariant::fromValue(new NotificationAction(m_data.appUserModelId, u"Open"_s, m_data.when, this));
}

QString Notification::id() const {
    return QString::number(m_data.id);
}

QString Notification::summary() const {
    return m_data.summary;
}

QString Notification::body() const {
    return m_data.body;
}

QString Notification::appIcon() const {
    return m_data.icon;
}

QString Notification::appName() const {
    return m_data.app;
}

QString Notification::image() const {
    return {};
}

int Notification::expireTimeout() const {
    return -1;
}

NotificationUrgency::Enum Notification::urgency() const {
    return NotificationUrgency::Normal;
}

bool Notification::resident() const {
    return false;
}

bool Notification::hasActionIcons() const {
    return false;
}

QVariantList Notification::actions() const {
    return m_actions;
}

QVariantMap Notification::hints() const {
    return {};
}

bool Notification::tracked() const {
    return m_tracked;
}

void Notification::setTracked(bool tracked) {
    if (m_tracked == tracked)
        return;
    m_tracked = tracked;
    emit trackedChanged();
}

void Notification::dismiss() {
    emit dismissed(m_data.id);
}

// ── NotificationServer ───────────────────────────────────────────────────────

NotificationServer::NotificationServer(QObject* parent)
    : QObject(parent) {
    m_thread = std::thread([this] { listen(); });
}

NotificationServer::~NotificationServer() {
    m_stopping = true;
    if (m_thread.joinable())
        m_thread.join();
}

// Windows raises its change event only for packaged apps. Asking for the list
// is costly for the Windows notification service (most of a second of processor
// time with a full notification centre), so the shell asks only when the
// database they are kept in has changed, which costs next to nothing to see.
void NotificationServer::listen() {
    using Clock = std::chrono::steady_clock;
    Stamp read; // the database as the last look left it
    Clock::time_point last{};
    bool news = false; // the last look found something: there may be more
    try {
        winrt::init_apartment();
        const auto listener = UserNotificationListener::Current();
        std::set<quint32> seen;
        bool first = true;
        bool warned = false;
        while (!m_stopping) {
            QList<quint32> remove;
            {
                const QMutexLocker lock(&m_mutex);
                remove.swap(m_toRemove);
            }
            const Stamp now = databaseStamp();
            const auto since = Clock::now() - last;
            // Without the database to watch, every few seconds; with it, when it
            // changes, and once a minute in case a change was missed.
            const bool due = first || !remove.isEmpty() || (since >= 2s && (now != read || news))
                || since >= (now.found ? 60s : 5s);
            if (due) try {
                if (listener.GetAccessStatus() == UserNotificationListenerAccessStatus::Allowed) {
                    for (const quint32 id : std::as_const(remove))
                        listener.RemoveNotification(id);

                    const auto list = listener.GetNotificationsAsync(notifications::NotificationKinds::Toast).get();
                    std::set<quint32> present;
                    std::map<quint32, notifications::UserNotification> added;
                    for (const auto& entry : list) {
                        present.insert(entry.Id());
                        // What was there when the shell started is not news.
                        if (!first && !seen.contains(entry.Id()))
                            added.emplace(entry.Id(), entry);
                    }
                    for (const auto& [id, entry] : added) {
                        const WindowsNotification data = describe(entry);
                        QMetaObject::invokeMethod(this, [this, data] { deliver(data); }, Qt::QueuedConnection);
                    }
                    for (const quint32 id : seen) {
                        if (!present.contains(id))
                            QMetaObject::invokeMethod(this, [this, id] { withdraw(id); }, Qt::QueuedConnection);
                    }
                    seen = std::move(present);
                    news = !first && !added.empty();
                    first = false;
                } else if (!warned) {
                    warned = true;
                    qCWarning(lcNotifShim) << "Windows does not let the shell read notifications; allow it under "
                                              "Settings > Privacy & security > Notifications";
                }
            } catch (const winrt::hresult_error& error) {
                qCDebug(lcNotifShim) << "reading notifications failed:" << text(error.message());
            }
            if (due) {
                // Reading writes to the database too, before it returns.
                read = databaseStamp();
                last = Clock::now();
            }
            for (int i = 0; i < 2 && !m_stopping; ++i)
                QThread::msleep(100);
        }
    } catch (const winrt::hresult_error& error) {
        qCWarning(lcNotifShim) << "notifications are unavailable:" << text(error.message());
    }
}

void NotificationServer::deliver(const WindowsNotification& data) {
    auto* item = new Notification(data, this);
    QQmlEngine::setObjectOwnership(item, QQmlEngine::CppOwnership);
    connect(item, &Notification::dismissed, this, [this](quint32 id) {
        const QMutexLocker lock(&m_mutex);
        m_toRemove.append(id);
    });
    m_shown.insert(data.id, item);
    emit notification(item);
}

// Gone from Windows' notification centre: take it out of the shell too.
void NotificationServer::withdraw(quint32 id) {
    if (Notification* item = m_shown.take(id)) {
        emit item->closed();
        // The shell's copy lets go of it on closed().
        item->deleteLater();
    }
}

bool NotificationServer::keepOnReload() const {
    return m_keepOnReload;
}

void NotificationServer::setKeepOnReload(bool keepOnReload) {
    if (m_keepOnReload == keepOnReload)
        return;
    m_keepOnReload = keepOnReload;
    emit keepOnReloadChanged();
}

bool NotificationServer::actionsSupported() const {
    return m_actionsSupported;
}

void NotificationServer::setActionsSupported(bool supported) {
    if (m_actionsSupported == supported)
        return;
    m_actionsSupported = supported;
    emit capabilitiesChanged();
}

bool NotificationServer::bodyHyperlinksSupported() const {
    return m_bodyHyperlinksSupported;
}

void NotificationServer::setBodyHyperlinksSupported(bool supported) {
    if (m_bodyHyperlinksSupported == supported)
        return;
    m_bodyHyperlinksSupported = supported;
    emit capabilitiesChanged();
}

bool NotificationServer::bodyImagesSupported() const {
    return m_bodyImagesSupported;
}

void NotificationServer::setBodyImagesSupported(bool supported) {
    if (m_bodyImagesSupported == supported)
        return;
    m_bodyImagesSupported = supported;
    emit capabilitiesChanged();
}

bool NotificationServer::bodyMarkupSupported() const {
    return m_bodyMarkupSupported;
}

void NotificationServer::setBodyMarkupSupported(bool supported) {
    if (m_bodyMarkupSupported == supported)
        return;
    m_bodyMarkupSupported = supported;
    emit capabilitiesChanged();
}

bool NotificationServer::imageSupported() const {
    return m_imageSupported;
}

void NotificationServer::setImageSupported(bool supported) {
    if (m_imageSupported == supported)
        return;
    m_imageSupported = supported;
    emit capabilitiesChanged();
}

bool NotificationServer::persistenceSupported() const {
    return m_persistenceSupported;
}

void NotificationServer::setPersistenceSupported(bool supported) {
    if (m_persistenceSupported == supported)
        return;
    m_persistenceSupported = supported;
    emit capabilitiesChanged();
}

} // namespace qs::services::shim
