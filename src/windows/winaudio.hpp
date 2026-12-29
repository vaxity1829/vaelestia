#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>

struct IMMDeviceEnumerator;
struct IAudioEndpointVolume;

namespace caelestia::win {

// Core Audio default-endpoint volume/mute control.
// COM calls run on the Qt GUI thread (STA) — verified safe for
// IMMDeviceEnumerator/IAudioEndpointVolume in the Phase 3B probe.
class WinAudio : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool available READ available NOTIFY availableChanged)
    Q_PROPERTY(qreal outputVolume READ outputVolume WRITE setOutputVolume NOTIFY outputVolumeChanged)
    Q_PROPERTY(bool outputMuted READ outputMuted WRITE setOutputMuted NOTIFY outputMutedChanged)
    Q_PROPERTY(qreal inputVolume READ inputVolume WRITE setInputVolume NOTIFY inputVolumeChanged)
    Q_PROPERTY(bool inputMuted READ inputMuted WRITE setInputMuted NOTIFY inputMutedChanged)
    Q_PROPERTY(QString defaultOutputName READ defaultOutputName NOTIFY defaultOutputNameChanged)

public:
    explicit WinAudio(QObject* parent = nullptr);
    ~WinAudio() override;

    [[nodiscard]] bool available() const;
    [[nodiscard]] qreal outputVolume() const;
    void setOutputVolume(qreal volume);
    [[nodiscard]] bool outputMuted() const;
    void setOutputMuted(bool muted);
    [[nodiscard]] qreal inputVolume() const;
    void setInputVolume(qreal volume);
    [[nodiscard]] bool inputMuted() const;
    void setInputMuted(bool muted);
    [[nodiscard]] QString defaultOutputName() const;

    Q_INVOKABLE void refresh();

    struct Endpoint {
        IAudioEndpointVolume* volume = nullptr;
        qreal level = -1;
        bool muted = false;
    };

signals:
    void availableChanged();
    void outputVolumeChanged();
    void outputMutedChanged();
    void inputVolumeChanged();
    void inputMutedChanged();
    void defaultOutputNameChanged();

private:
    bool openEndpoint(bool render, Endpoint& endpoint, QString* name);
    void poll();

    IMMDeviceEnumerator* m_enumerator = nullptr;
    Endpoint m_output;
    Endpoint m_input;
    QString m_outputName;
    bool m_available = false;
    QTimer m_pollTimer;
};

} // namespace caelestia::win
