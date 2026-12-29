#include "systemclock.hpp"

namespace qs::shim {

SystemClock::SystemClock(QObject* parent)
    : QObject(parent) {
    connect(&m_timer, &QTimer::timeout, this, &SystemClock::tick);
    restartTimer();
}

SystemClock::Precision SystemClock::precision() const {
    return m_precision;
}

void SystemClock::setPrecision(Precision precision) {
    if (m_precision == precision)
        return;
    m_precision = precision;
    emit precisionChanged();
    restartTimer();
}

bool SystemClock::enabled() const {
    return m_enabled;
}

void SystemClock::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    emit enabledChanged();
    restartTimer();
}

QDateTime SystemClock::date() const {
    return QDateTime::currentDateTime();
}

int SystemClock::hours() const {
    return QDateTime::currentDateTime().time().hour();
}

int SystemClock::minutes() const {
    return QDateTime::currentDateTime().time().minute();
}

int SystemClock::seconds() const {
    return QDateTime::currentDateTime().time().second();
}

void SystemClock::tick() {
    emit dateChanged();
}

void SystemClock::restartTimer() {
    if (!m_enabled) {
        m_timer.stop();
        return;
    }
    switch (m_precision) {
    case Seconds:
        m_timer.setInterval(1000);
        break;
    case Minutes:
        m_timer.setInterval(60000);
        break;
    case Hours:
        m_timer.setInterval(3600000);
        break;
    }
    m_timer.start();
}

} // namespace qs::shim
