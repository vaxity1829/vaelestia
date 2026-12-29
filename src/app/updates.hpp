#pragma once

// Settings > Updates: asks the project's GitHub releases for a newer version,
// and fetches and starts its installer. The installer asks before it changes
// anything. It also looks by itself, every hour.

#include <QCryptographicHash>
#include <QObject>
#include <QString>
#include <QUrl>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;
class QSaveFile;

namespace app {

// Where the releases are, as "owner/name". While empty, the page says that
// updates are not set up.
inline constexpr char16_t kUpdateRepository[] = u"vaxity1829/vaelestia";
// The file a release must carry.
inline constexpr char16_t kUpdateAsset[] = u"Vaelestia-Setup.exe";

class Updates : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString current READ current CONSTANT)
    // "unset", "idle", "checking", "current", "available", "downloading",
    // "started" (the installer is open) or "failed".
    Q_PROPERTY(QString state READ state NOTIFY changed)
    Q_PROPERTY(QString latest READ latest NOTIFY changed)
    Q_PROPERTY(double progress READ progress NOTIFY changed)
    Q_PROPERTY(QString error READ error NOTIFY changed)

public:
    // The addresses can be others', for a test against a server of its own.
    Updates(QString repository, QString current, QString folder, QString api = QStringLiteral("https://api.github.com"),
        QString downloads = QStringLiteral("https://github.com"), QObject* parent = nullptr);
    ~Updates() override;

    [[nodiscard]] QString current() const { return m_current; }
    [[nodiscard]] QString state() const { return m_state; }
    [[nodiscard]] QString latest() const { return m_latest; }
    [[nodiscard]] double progress() const { return m_progress; }
    [[nodiscard]] QString error() const { return m_error; }

    Q_INVOKABLE void check();
    // Checks a minute from now, and then every hour.
    void watch();
    // Downloads the newer installer and starts it.
    Q_INVOKABLE void install();
    // How the downloaded installer is started; a test puts its own here.
    void setOpener(std::function<bool(const QString&)> open) { m_open = std::move(open); }

signals:
    void changed();
    // A newer version turned up; once for each.
    void found(const QString& version);

private:
    void set(const QString& state, const QString& error = {});
    void readRelease(const QByteArray& json);

    QString m_repository;
    QString m_current;
    QString m_folder; // where the installer is saved
    QString m_api;
    QString m_downloads;
    QString m_state;
    QString m_latest;
    QString m_announced; // the version last told of
    QString m_error;
    double m_progress = 0;

    QUrl m_url; // of the newer installer
    qint64 m_size = 0;
    QByteArray m_digest; // SHA-256, when GitHub gives one
    QNetworkAccessManager* m_network;
    std::unique_ptr<QSaveFile> m_file;
    QCryptographicHash m_hash{ QCryptographicHash::Sha256 };
    std::function<bool(const QString&)> m_open;
};

} // namespace app
