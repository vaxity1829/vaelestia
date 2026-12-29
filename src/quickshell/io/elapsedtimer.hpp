#pragma once

// Quickshell.Io ElapsedTimer: runs from creation and reports seconds.

#include <qelapsedtimer.h>
#include <qobject.h>
#include <qqmlintegration.h>

namespace qs::io {

class ElapsedTimer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ElapsedTimer)

public:
    explicit ElapsedTimer(QObject* parent = nullptr)
        : QObject(parent) {
        m_timer.start();
    }

    Q_INVOKABLE double elapsed() const { return static_cast<double>(m_timer.nsecsElapsed()) / 1e9; }

    Q_INVOKABLE qint64 elapsedMs() const { return m_timer.elapsed(); }

    Q_INVOKABLE double restart() {
        const double seconds = elapsed();
        m_timer.restart();
        return seconds;
    }

private:
    QElapsedTimer m_timer;
};

} // namespace qs::io
