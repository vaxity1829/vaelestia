#include "updates.hpp"

#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QProcess>
#include <QSaveFile>
#include <QTimer>
#include <QVersionNumber>

#include <windows.h>

using Qt::StringLiterals::operator""_s;

namespace app {
namespace {

QNetworkRequest request(const QUrl& url, const QString& version) {
    QNetworkRequest wanted(url);
    wanted.setHeader(QNetworkRequest::UserAgentHeader, u"Vaelestia/"_s + version);
    wanted.setTransferTimeout(30000);
    return wanted;
}

bool startProgram(const QString& program) {
    qint64 id = 0;
    if (!QProcess::startDetached(program, {}, QFileInfo(program).path(), &id))
        return false;
    AllowSetForegroundWindow(static_cast<DWORD>(id)); // in front of Settings
    return true;
}

} // namespace

Updates::Updates(QString repository, QString current, QString folder, QString api, QString downloads, QObject* parent)
    : QObject(parent)
    , m_repository(std::move(repository))
    , m_current(std::move(current))
    , m_folder(std::move(folder))
    , m_api(std::move(api))
    , m_downloads(std::move(downloads))
    , m_state(m_repository.isEmpty() ? u"unset"_s : u"idle"_s)
    , m_network(new QNetworkAccessManager(this))
    , m_open(&startProgram) {}

Updates::~Updates() = default;

void Updates::set(const QString& state, const QString& error) {
    m_state = state;
    m_error = error;
    emit changed();
}

void Updates::check() {
    if (m_repository.isEmpty() || m_state == u"checking"_s || m_state == u"downloading"_s)
        return;
    set(u"checking"_s);
    QNetworkRequest wanted = request(QUrl(m_api + u"/repos/"_s + m_repository + u"/releases/latest"_s), m_current);
    wanted.setRawHeader("Accept", "application/vnd.github+json");
    QNetworkReply* reply = m_network->get(wanted);
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        reply->deleteLater();
        const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        if (status == 404)
            set(u"failed"_s, u"There are no releases to update from yet."_s);
        else if (reply->error() != QNetworkReply::NoError)
            set(u"failed"_s, u"Could not reach GitHub. Check the connection and try again."_s);
        else
            readRelease(reply->readAll());
    });
}

void Updates::watch() {
    if (m_repository.isEmpty())
        return;
    auto* hourly = new QTimer(this);
    connect(hourly, &QTimer::timeout, this, &Updates::check);
    hourly->start(std::chrono::hours(1));
    // Not at once: at sign-in the network is often not up yet.
    QTimer::singleShot(std::chrono::minutes(1), this, &Updates::check);
}

void Updates::readRelease(const QByteArray& json) {
    const QJsonObject release = QJsonDocument::fromJson(json).object();
    QString tag = release.value(u"tag_name"_s).toString();
    if (tag.startsWith(u'v', Qt::CaseInsensitive))
        tag.remove(0, 1);
    const QVersionNumber latest = QVersionNumber::fromString(tag);
    if (latest.isNull()) {
        set(u"failed"_s, u"The newest release has no version number."_s);
        return;
    }
    m_latest = latest.toString(); // digits and dots only, safe in a file name
    if (latest.normalized() <= QVersionNumber::fromString(m_current).normalized()) {
        set(u"current"_s);
        return;
    }
    const QString expected = m_downloads + u'/' + m_repository + u"/releases/download/"_s;
    for (const auto& value : release.value(u"assets"_s).toArray()) {
        const QJsonObject asset = value.toObject();
        if (asset.value(u"name"_s).toString() != QStringView(kUpdateAsset))
            continue;
        const QString url = asset.value(u"browser_download_url"_s).toString();
        m_size = asset.value(u"size"_s).toInteger();
        // Only from the repository's own releases.
        if (!url.startsWith(expected, Qt::CaseInsensitive) || m_size <= 0 || m_size > (qint64(1) << 30))
            break;
        m_url = QUrl(url);
        const QString digest = asset.value(u"digest"_s).toString();
        m_digest = digest.startsWith(u"sha256:"_s) ? QByteArray::fromHex(digest.mid(7).toLatin1()) : QByteArray();
        set(u"available"_s);
        if (m_announced != m_latest) {
            m_announced = m_latest;
            emit found(m_latest);
        }
        return;
    }
    set(u"failed"_s, u"Version %1 has no installer attached."_s.arg(m_latest));
}

void Updates::install() {
    if (m_state != u"available"_s)
        return;
    const QString path = QDir(m_folder).filePath(u"Vaelestia-Setup-%1.exe"_s.arg(m_latest));
    QDir().mkpath(m_folder);
    m_file = std::make_unique<QSaveFile>(path);
    if (!m_file->open(QIODevice::WriteOnly)) {
        m_file.reset();
        set(u"failed"_s, u"Could not write to the Downloads folder."_s);
        return;
    }
    m_hash.reset();
    m_progress = 0;
    set(u"downloading"_s);

    QNetworkReply* reply = m_network->get(request(m_url, m_current));
    const auto take = [this, reply] {
        const QByteArray bytes = reply->readAll();
        m_hash.addData(bytes);
        m_file->write(bytes);
        const qint64 got = m_file->pos();
        m_progress = double(got) / double(m_size);
        emit changed();
        if (got > m_size)
            reply->abort();
    };
    connect(reply, &QNetworkReply::readyRead, this, take);
    connect(reply, &QNetworkReply::finished, this, [this, reply, take, path] {
        reply->deleteLater();
        if (reply->error() == QNetworkReply::NoError && reply->bytesAvailable() > 0)
            take();
        const bool whole = reply->error() == QNetworkReply::NoError && m_file->pos() == m_size
            && (m_digest.isEmpty() || m_hash.result() == m_digest);
        if (!whole)
            m_file->cancelWriting();
        const bool saved = whole && m_file->commit();
        m_file.reset();
        if (!saved)
            set(u"failed"_s, u"The download did not arrive whole. Try again."_s);
        else if (!m_open(path))
            set(u"failed"_s, u"Saved to %1, but Windows would not start it."_s.arg(QDir::toNativeSeparators(path)));
        else
            set(u"started"_s);
    });
}

} // namespace app
