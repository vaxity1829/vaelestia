#pragma once

// Quickshell.Services.Mpris on Windows: one player per application that
// publishes to Windows' media controls (see gsmtc.hpp).

#include <qelapsedtimer.h>
#include <qhash.h>
#include <qobject.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>

#include <memory>

#include "../objectmodel.hpp"
#include "gsmtc.hpp"

namespace qs::services::shim {

class MprisLoopState : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(MprisLoopState)
    QML_SINGLETON

public:
    enum Enum : quint8 { None = 0, Track = 1, Playlist = 2 };
    Q_ENUM(Enum)
};

class MprisPlayer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(MprisPlayer)
    QML_UNCREATABLE("MprisPlayer instances are provided by Mpris")

    Q_PROPERTY(QString identity READ identity NOTIFY identityChanged)
    Q_PROPERTY(QString desktopEntry READ desktopEntry NOTIFY identityChanged)
    Q_PROPERTY(QString uniqueId READ uniqueId CONSTANT)
    Q_PROPERTY(bool isPlaying READ isPlaying NOTIFY playbackStateChanged)
    Q_PROPERTY(QString playbackState READ playbackState NOTIFY playbackStateChanged)
    Q_PROPERTY(bool canPlay READ canPlay NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canPause READ canPause NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canTogglePlaying READ canTogglePlaying NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canGoNext READ canGoNext NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canGoPrevious READ canGoPrevious NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool canSeek READ canSeek NOTIFY capabilitiesChanged)
    Q_PROPERTY(QString trackTitle READ trackTitle NOTIFY trackMetadataChanged)
    Q_PROPERTY(QString trackArtist READ trackArtist NOTIFY trackMetadataChanged)
    Q_PROPERTY(QString trackAlbum READ trackAlbum NOTIFY trackMetadataChanged)
    Q_PROPERTY(QString trackArtUrl READ trackArtUrl NOTIFY trackMetadataChanged)
    // Seconds, as in Quickshell.
    Q_PROPERTY(double position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(double length READ length NOTIFY trackMetadataChanged)
    Q_PROPERTY(QVariantMap metadata READ metadata NOTIFY trackMetadataChanged)
    Q_PROPERTY(bool shuffle READ shuffle WRITE setShuffle NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool shuffleSupported READ shuffleSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(qs::services::shim::MprisLoopState::Enum loopState READ loopState WRITE setLoopState NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool loopSupported READ loopSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool positionSupported READ positionSupported NOTIFY capabilitiesChanged)

public:
    MprisPlayer(gsmtc::Watcher* watcher, const QString& uniqueId, QObject* parent = nullptr);

    void update(const gsmtc::Session& session);

    [[nodiscard]] QString identity() const;
    [[nodiscard]] QString desktopEntry() const;
    [[nodiscard]] QString uniqueId() const;
    [[nodiscard]] bool isPlaying() const;
    [[nodiscard]] QString playbackState() const;
    [[nodiscard]] bool canPlay() const;
    [[nodiscard]] bool canPause() const;
    [[nodiscard]] bool canTogglePlaying() const;
    [[nodiscard]] bool canGoNext() const;
    [[nodiscard]] bool canGoPrevious() const;
    [[nodiscard]] bool canSeek() const;
    [[nodiscard]] QString trackTitle() const;
    [[nodiscard]] QString trackArtist() const;
    [[nodiscard]] QString trackAlbum() const;
    [[nodiscard]] QString trackArtUrl() const;
    [[nodiscard]] double position() const;
    [[nodiscard]] double length() const;
    [[nodiscard]] QVariantMap metadata() const;
    [[nodiscard]] bool shuffle() const;
    [[nodiscard]] bool shuffleSupported() const;
    [[nodiscard]] MprisLoopState::Enum loopState() const;
    [[nodiscard]] bool loopSupported() const;
    [[nodiscard]] bool positionSupported() const;

    Q_INVOKABLE void play();
    Q_INVOKABLE void pause();
    Q_INVOKABLE void togglePlaying();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void next();
    Q_INVOKABLE void previous();
    void setPosition(double position);
    void setShuffle(bool shuffle);
    void setLoopState(MprisLoopState::Enum state);

signals:
    void identityChanged();
    void playbackStateChanged();
    void capabilitiesChanged();
    void trackMetadataChanged();
    void positionChanged();
    void postTrackChanged();

private:
    void send(gsmtc::Action action, double value = 0);

    gsmtc::Watcher* const m_watcher;
    const QString m_uniqueId;
    gsmtc::Session m_session;
    QString m_artUrl;
    QElapsedTimer m_since; // age of m_session.position
};

class Mpris : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mpris)
    QML_SINGLETON

    Q_PROPERTY(qs::shim::ObjectModel* players READ players CONSTANT)

public:
    static Mpris* create(QQmlEngine* engine, QJSEngine* jsEngine);

    explicit Mpris(QObject* parent = nullptr);
    ~Mpris() override;

    [[nodiscard]] qs::shim::ObjectModel* players() const;

private:
    void apply(const std::vector<gsmtc::Session>& sessions);

    qs::shim::ObjectModel* const m_players;
    QHash<QString, MprisPlayer*> m_byId;
    QList<QObject*> m_order;
    std::unique_ptr<gsmtc::Watcher> m_watcher;
};

} // namespace qs::services::shim
