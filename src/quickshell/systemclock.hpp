#pragma once

// Quickshell's SystemClock: a ticking clock with selectable precision. Used by
// qs.services.Time for the bar clock.

#include <qdatetime.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>

namespace qs::shim {

class SystemClock : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(SystemClock)

    Q_PROPERTY(Precision precision READ precision WRITE setPrecision NOTIFY precisionChanged)
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QDateTime date READ date NOTIFY dateChanged)
    Q_PROPERTY(int hours READ hours NOTIFY dateChanged)
    Q_PROPERTY(int minutes READ minutes NOTIFY dateChanged)
    Q_PROPERTY(int seconds READ seconds NOTIFY dateChanged)

public:
    enum Precision : quint8 { Seconds = 0, Minutes, Hours };
    Q_ENUM(Precision)

    explicit SystemClock(QObject* parent = nullptr);

    [[nodiscard]] Precision precision() const;
    void setPrecision(Precision precision);
    [[nodiscard]] bool enabled() const;
    void setEnabled(bool enabled);
    [[nodiscard]] QDateTime date() const;
    [[nodiscard]] int hours() const;
    [[nodiscard]] int minutes() const;
    [[nodiscard]] int seconds() const;

signals:
    void precisionChanged();
    void enabledChanged();
    void dateChanged();

private slots:
    void tick();

private:
    void restartTimer();

    Precision m_precision = Seconds;
    bool m_enabled = true;
    QTimer m_timer;
};

} // namespace qs::shim
