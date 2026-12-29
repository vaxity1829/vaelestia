#pragma once

// Quickshell.Services.Pipewire over Windows Core Audio. Every PwNode is a real
// audio object: endpoints (sinks/sources) from IMMDeviceEnumerator and
// per-application streams from the session enumerator, with working volume and
// mute through IAudioEndpointVolume / ISimpleAudioVolume.

#include <qhash.h>
#include <qobject.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>
#include <qtmetamacros.h>

#include "../objectmodel.hpp"

struct IMMDeviceEnumerator;
struct IAudioEndpointVolume;
struct IAudioSessionManager2;

namespace qs::services::shim {

class PwNodeAudio : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PwNodeAudio)
    QML_UNCREATABLE("PwNodeAudio belongs to a PwNode")

    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    Q_PROPERTY(float volume READ volume WRITE setVolume NOTIFY volumeChanged)

public:
    explicit PwNodeAudio(QObject* parent = nullptr);
    ~PwNodeAudio() override;

    void refresh(); // re-reads volume and mute from the OS

    [[nodiscard]] bool muted() const;
    void setMuted(bool muted);
    [[nodiscard]] float volume() const;
    void setVolume(float volume);

    // Backing controls (one of the two is set).
    void setEndpoint(IAudioEndpointVolume* endpoint);
    void setSessionVolume(void* simpleVolume); // ISimpleAudioVolume*

signals:
    void mutedChanged();
    void volumeChanged();

private:
    IAudioEndpointVolume* m_endpoint = nullptr;
    void* m_sessionVolume = nullptr;
    bool m_muted = false;
    float m_volume = 0.0f;
};

class PwNode : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PwNode)
    QML_UNCREATABLE("PwNode instances are provided by Pipewire")

    Q_PROPERTY(int id READ id CONSTANT)
    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString description READ description CONSTANT)
    Q_PROPERTY(QString nick READ nick CONSTANT)
    Q_PROPERTY(QVariantMap properties READ properties CONSTANT)
    Q_PROPERTY(bool isStream READ isStream CONSTANT)
    Q_PROPERTY(bool isSink READ isSink CONSTANT)
    Q_PROPERTY(bool isSource READ isSource CONSTANT)
    Q_PROPERTY(bool ready READ ready CONSTANT)
    Q_PROPERTY(PwNodeAudio* audio READ audio CONSTANT)

public:
    enum Kind : quint8 { Sink, Source, Stream };
    Q_ENUM(Kind)

    PwNode(Kind kind, QString id, QObject* parent = nullptr);
    ~PwNode() override;

    [[nodiscard]] int id() const { return m_serial; }
    [[nodiscard]] QString name() const;
    [[nodiscard]] QString description() const;
    [[nodiscard]] QString nick() const;
    [[nodiscard]] QVariantMap properties() const;
    [[nodiscard]] bool isStream() const;
    [[nodiscard]] bool isSink() const;
    [[nodiscard]] bool isSource() const;
    [[nodiscard]] bool ready() const;
    [[nodiscard]] PwNodeAudio* audio() const;

    void setEndpointDevice(IMMDeviceEnumerator* enumerator, const QString& deviceId);
    void setStreamSession(IAudioSessionManager2* manager, void* session); // IAudioSessionControl2*

    [[nodiscard]] QString nodeId() const;

signals:
    void readyChanged();

private:
    static inline int s_nextSerial = 1;

    const int m_serial = s_nextSerial++;
    Kind m_kind;
    QString m_id;
    QString m_name;
    QString m_description;
    QString m_deviceId;
    bool m_ready = false;
    PwNodeAudio* const m_audio;
};

class PwObjectTracker : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(PwObjectTracker)

    Q_PROPERTY(QVariantList objects READ objects WRITE setObjects NOTIFY objectsChanged)

public:
    explicit PwObjectTracker(QObject* parent = nullptr);

    [[nodiscard]] QVariantList objects() const;
    void setObjects(const QVariantList& objects);

signals:
    void objectsChanged();

private:
    QVariantList m_objects;
};

class Pipewire : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Pipewire)
    QML_SINGLETON

    Q_PROPERTY(qs::shim::ObjectModel* nodes READ nodes CONSTANT)
    Q_PROPERTY(PwNode* defaultAudioSink READ defaultAudioSink NOTIFY defaultAudioSinkChanged)
    Q_PROPERTY(PwNode* defaultAudioSource READ defaultAudioSource NOTIFY defaultAudioSourceChanged)
    Q_PROPERTY(PwNode* preferredDefaultAudioSink READ preferredDefaultAudioSink WRITE setPreferredDefaultAudioSink NOTIFY
            preferredDefaultAudioSinkChanged)
    Q_PROPERTY(PwNode* preferredDefaultAudioSource READ preferredDefaultAudioSource WRITE setPreferredDefaultAudioSource
            NOTIFY preferredDefaultAudioSourceChanged)

public:
    static Pipewire* create(QQmlEngine* engine, QJSEngine* jsEngine);

    explicit Pipewire(QObject* parent = nullptr);
    ~Pipewire() override;

    [[nodiscard]] qs::shim::ObjectModel* nodes() const;
    [[nodiscard]] PwNode* defaultAudioSink() const;
    [[nodiscard]] PwNode* defaultAudioSource() const;
    [[nodiscard]] PwNode* preferredDefaultAudioSink() const;
    void setPreferredDefaultAudioSink(PwNode* node);
    [[nodiscard]] PwNode* preferredDefaultAudioSource() const;
    void setPreferredDefaultAudioSource(PwNode* node);

signals:
    void defaultAudioSinkChanged();
    void defaultAudioSourceChanged();
    void preferredDefaultAudioSinkChanged();
    void preferredDefaultAudioSourceChanged();

private slots:
    void refresh();

private:
    qs::shim::ObjectModel* const m_nodes;
    IMMDeviceEnumerator* m_enumerator = nullptr;
    QHash<QString, PwNode*> m_nodeByEndpointId;
    PwNode* m_defaultSink = nullptr;
    PwNode* m_defaultSource = nullptr;
    PwNode* m_preferredSink = nullptr;
    PwNode* m_preferredSource = nullptr;
};

} // namespace qs::services::shim
