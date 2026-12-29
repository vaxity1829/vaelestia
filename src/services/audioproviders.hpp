#pragma once

// CavaProvider and BeatTracker with upstream's QML surface. Upstream feeds them
// from PipeWire through libcava and aubio; here the bars come from a WASAPI
// loopback of the default output. Tempo detection is not written, so the tempo
// stays at upstream's default rather than being faked.

#include <qqmlintegration.h>
#include <qvector.h>

#include <atomic>
#include <thread>

#include "service.hpp"

namespace caelestia::shell::services {

class CavaProvider : public Service {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int bars READ bars WRITE setBars NOTIFY barsChanged)
    Q_PROPERTY(QVector<double> values READ values NOTIFY valuesChanged)

public:
    explicit CavaProvider(QObject* parent = nullptr);
    ~CavaProvider() override;

    [[nodiscard]] int bars() const;
    void setBars(int bars);
    [[nodiscard]] QVector<double> values() const;

signals:
    void barsChanged();
    void valuesChanged();

private:
    void start() override;
    void stop() override;
    void capture();
    void receive(const QVector<double>& values);

    QVector<double> m_values;
    std::atomic<int> m_bars = 0;
    std::atomic<bool> m_stopping = false;
    std::thread m_thread;
};
class BeatTracker : public Service {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(float bpm READ bpm CONSTANT)

public:
    explicit BeatTracker(QObject* parent = nullptr)
        : Service(parent) {}

    // Upstream's default before the first detected beat.
    [[nodiscard]] float bpm() const { return 120.0f; }

signals:
    void beat(float bpm);

private:
    void start() override {}

    void stop() override {}
};

} // namespace caelestia::shell::services
