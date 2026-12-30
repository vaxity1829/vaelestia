#include "mpris.hpp"

#include <qcryptographichash.h>
#include <qdir.h>
#include <qfile.h>
#include <qqmlengine.h>
#include <qset.h>
#include <qurl.h>

namespace qs::services::shim {

using Qt::StringLiterals::operator""_s;

namespace {

// QML wants a URL; the picture is written once under a name made from its bytes.
QString artUrl(const std::string& bytes) {
    if (bytes.empty())
        return {};
    const QByteArray data = QByteArray::fromStdString(bytes);
    const QString directory = QDir::tempPath() + u"/caelestia-media"_s;
    const QString path = directory + u'/'
        + QString::fromLatin1(QCryptographicHash::hash(data, QCryptographicHash::Sha1).toHex());
    if (!QFile::exists(path)) {
        QDir().mkpath(directory);
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly) || file.write(data) != data.size())
            return {};
    }
    return QUrl::fromLocalFile(path).toString();
}

} // namespace

MprisPlayer::MprisPlayer(gsmtc::Watcher* watcher, const QString& uniqueId, QObject* parent)
    : QObject(parent)
    , m_watcher(watcher)
    , m_uniqueId(uniqueId) {
    m_since.start();
}

void MprisPlayer::update(const gsmtc::Session& session) {
    const gsmtc::Session old = m_session;
    const double shown = position();
    m_session = session;
    m_since.restart();

    const bool newTrack = old.title != session.title || old.artist != session.artist;
    // Apps report where they are unevenly, some only to the second. Followed
    // to the letter, lyrics and progress bars hurry and stall: the clock leans
    // towards each report instead, and jumps only for a seek.
    if (!newTrack && old.playing && session.playing && qAbs(session.position - shown) < 1.5)
        m_session.position = shown + (session.position - shown) * 0.25;
    const bool newArt = old.art != session.art;
    if (newArt)
        m_artUrl = artUrl(session.art);

    if (old.appName != session.appName)
        emit identityChanged();
    if (newTrack || newArt || old.album != session.album || old.length != session.length)
        emit trackMetadataChanged();
    if (old.playing != session.playing || old.paused != session.paused)
        emit playbackStateChanged();
    if (old.canPlay != session.canPlay || old.canPause != session.canPause || old.canToggle != session.canToggle
        || old.canNext != session.canNext || old.canPrevious != session.canPrevious || old.canSeek != session.canSeek
        || old.shuffle != session.shuffle || old.shuffleSupported != session.shuffleSupported
        || old.repeat != session.repeat || old.repeatSupported != session.repeatSupported)
        emit capabilitiesChanged();
    emit positionChanged();
    if (newTrack)
        emit postTrackChanged();
}

QString MprisPlayer::identity() const {
    return QString::fromStdWString(m_session.appName);
}

QString MprisPlayer::desktopEntry() const {
    return QString::fromStdWString(m_session.appId);
}

QString MprisPlayer::uniqueId() const {
    return m_uniqueId;
}

bool MprisPlayer::isPlaying() const {
    return m_session.playing;
}

QString MprisPlayer::playbackState() const {
    return m_session.playing ? u"playing"_s : m_session.paused ? u"paused"_s : u"stopped"_s;
}

bool MprisPlayer::canPlay() const {
    return m_session.canPlay;
}

bool MprisPlayer::canPause() const {
    return m_session.canPause;
}

bool MprisPlayer::canTogglePlaying() const {
    return m_session.canToggle || m_session.canPlay || m_session.canPause;
}

bool MprisPlayer::canGoNext() const {
    return m_session.canNext;
}

bool MprisPlayer::canGoPrevious() const {
    return m_session.canPrevious;
}

bool MprisPlayer::canSeek() const {
    return m_session.canSeek;
}

QString MprisPlayer::trackTitle() const {
    return QString::fromStdWString(m_session.title);
}

QString MprisPlayer::trackArtist() const {
    return QString::fromStdWString(m_session.artist);
}

QString MprisPlayer::trackAlbum() const {
    return QString::fromStdWString(m_session.album);
}

QString MprisPlayer::trackArtUrl() const {
    return m_artUrl;
}

double MprisPlayer::position() const {
    if (!m_session.playing || m_session.length <= 0)
        return m_session.position;
    return qMin(m_session.position + static_cast<double>(m_since.elapsed()) / 1000.0, m_session.length);
}

double MprisPlayer::length() const {
    return m_session.length;
}

QVariantMap MprisPlayer::metadata() const {
    return { { u"xesam:title"_s, trackTitle() }, { u"xesam:artist"_s, trackArtist() },
        { u"xesam:album"_s, trackAlbum() } };
}

bool MprisPlayer::shuffle() const {
    return m_session.shuffle;
}

bool MprisPlayer::shuffleSupported() const {
    return m_session.shuffleSupported;
}

MprisLoopState::Enum MprisPlayer::loopState() const {
    return static_cast<MprisLoopState::Enum>(m_session.repeat);
}

bool MprisPlayer::loopSupported() const {
    return m_session.repeatSupported;
}

bool MprisPlayer::positionSupported() const {
    return m_session.length > 0;
}

void MprisPlayer::send(gsmtc::Action action, double value) {
    m_watcher->send(m_session.appId, action, value);
}

void MprisPlayer::play() {
    send(gsmtc::Action::Play);
}

void MprisPlayer::pause() {
    send(gsmtc::Action::Pause);
}

void MprisPlayer::togglePlaying() {
    send(gsmtc::Action::Toggle);
}

void MprisPlayer::stop() {
    send(gsmtc::Action::Stop);
}

void MprisPlayer::next() {
    send(gsmtc::Action::Next);
}

void MprisPlayer::previous() {
    send(gsmtc::Action::Previous);
}

void MprisPlayer::setPosition(double position) {
    send(gsmtc::Action::Seek, position);
}

void MprisPlayer::setShuffle(bool shuffle) {
    send(gsmtc::Action::Shuffle, shuffle ? 1 : 0);
}

void MprisPlayer::setLoopState(MprisLoopState::Enum state) {
    send(gsmtc::Action::Repeat, state);
}

Mpris::Mpris(QObject* parent)
    : QObject(parent)
    , m_players(new qs::shim::ObjectModel(this)) {
    m_watcher = std::make_unique<gsmtc::Watcher>([this](std::vector<gsmtc::Session> sessions) {
        QMetaObject::invokeMethod(
            this, [this, sessions = std::move(sessions)] { apply(sessions); }, Qt::QueuedConnection);
    });
}

// Stops the worker before anything it reports to goes away.
Mpris::~Mpris() {
    m_watcher.reset();
}

Mpris* Mpris::create(QQmlEngine* engine, QJSEngine* jsEngine) {
    Q_UNUSED(jsEngine);
    auto* instance = new Mpris(engine);
    QQmlEngine::setObjectOwnership(instance, QQmlEngine::CppOwnership);
    return instance;
}

qs::shim::ObjectModel* Mpris::players() const {
    return m_players;
}

void Mpris::apply(const std::vector<gsmtc::Session>& sessions) {
    QList<QObject*> order;
    QSet<QString> seen;
    for (const auto& session : sessions) {
        QString id = QString::fromStdWString(session.appId);
        while (seen.contains(id))
            id += u'+';
        seen.insert(id);
        auto*& player = m_byId[id];
        if (!player)
            player = new MprisPlayer(m_watcher.get(), id, this);
        player->update(session);
        order << player;
    }
    for (auto it = m_byId.begin(); it != m_byId.end();) {
        if (seen.contains(it.key())) {
            ++it;
            continue;
        }
        it.value()->deleteLater();
        it = m_byId.erase(it);
    }
    if (order != m_order) {
        m_order = order;
        m_players->setObjects(order);
    }
}

} // namespace qs::services::shim
