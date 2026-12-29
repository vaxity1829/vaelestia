#pragma once

// Same QML surface as upstream Services/sessionmanager.hpp, over Win32 instead
// of logind. Actions that end or suspend the session stay disabled unless the
// environment variable CAELESTIA_ALLOW_SESSION_ACTIONS=1 is set, so that a
// development build can never log off or power down the machine by accident.

#include <qabstractnativeeventfilter.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qstringlist.h>

namespace caelestia::shell::services {

class SessionManager : public QObject, public QAbstractNativeEventFilter {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    explicit SessionManager(QObject* parent = nullptr);
    ~SessionManager() override;

    Q_INVOKABLE void logout();
    Q_INVOKABLE void suspend();
    Q_INVOKABLE void suspendThenHibernate();
    Q_INVOKABLE void hibernate();
    Q_INVOKABLE void poweroff();
    Q_INVOKABLE void reboot();
    Q_INVOKABLE void lockWorkstation();

    Q_INVOKABLE bool exec(const QStringList& command);

    bool nativeEventFilter(const QByteArray& eventType, void* message, qintptr* result) override;

signals:
    void aboutToSleep();
    void resumed();
    void lockRequested();
    void unlockRequested();

private:
    [[nodiscard]] bool allowed(const QString& action) const;
};

} // namespace caelestia::shell::services
