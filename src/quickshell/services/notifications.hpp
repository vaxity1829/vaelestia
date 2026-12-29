#pragma once

// Quickshell.Services.Notifications on Windows. On Linux the shell is the
// notification daemon; here it reads what Windows' notification centre holds
// (UserNotificationListener) and shows each new one. Dismissing one in the
// shell removes it from Windows too.
// NotificationUrgency/Notification keep the exact upstream API surface.
#include <qdatetime.h>
#include <qhash.h>
#include <qmutex.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariant.h>
#include <qvariantmap.h>

#include <atomic>
#include <thread>

namespace qs::services::shim {

class NotificationUrgency : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(NotificationUrgency)

public:
    enum Enum : quint8 { Low = 0, Normal = 1, Critical = 2 };
    Q_ENUM(Enum)
};

class NotificationAction : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(NotificationAction)
    QML_UNCREATABLE("NotificationAction instances belong to a Notification")

    Q_PROPERTY(QString identifier READ identifier CONSTANT)
    Q_PROPERTY(QString text READ text CONSTANT)

public:
    NotificationAction(const QString& identifier, const QString& text, const QDateTime& when, QObject* parent = nullptr);

    [[nodiscard]] QString identifier() const;
    [[nodiscard]] QString text() const;

    Q_INVOKABLE void invoke();

private:
    QString m_identifier;
    QString m_text;
    QDateTime m_when; // the notification's
};

// One entry of the Windows notification centre.
struct WindowsNotification {
    quint32 id = 0;
    QString app;
    QString appUserModelId;
    QString icon; // file holding the app's logo
    QString summary;
    QString body;
    QDateTime when;
};

class Notification : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Notification)
    QML_UNCREATABLE("Notification instances are delivered by NotificationServer")

    Q_PROPERTY(QString id READ id NOTIFY idChanged)
    Q_PROPERTY(QString summary READ summary NOTIFY summaryChanged)
    Q_PROPERTY(QString body READ body NOTIFY bodyChanged)
    Q_PROPERTY(QString appIcon READ appIcon NOTIFY appIconChanged)
    Q_PROPERTY(QString appName READ appName NOTIFY appNameChanged)
    Q_PROPERTY(QString image READ image NOTIFY imageChanged)
    Q_PROPERTY(int expireTimeout READ expireTimeout NOTIFY expireTimeoutChanged)
    Q_PROPERTY(NotificationUrgency::Enum urgency READ urgency NOTIFY urgencyChanged)
    Q_PROPERTY(bool resident READ resident NOTIFY residentChanged)
    Q_PROPERTY(bool hasActionIcons READ hasActionIcons NOTIFY hasActionIconsChanged)
    Q_PROPERTY(QVariantList actions READ actions NOTIFY actionsChanged)
    Q_PROPERTY(QVariantMap hints READ hints NOTIFY hintsChanged)
    Q_PROPERTY(bool tracked READ tracked WRITE setTracked NOTIFY trackedChanged)

public:
    explicit Notification(const WindowsNotification& data, QObject* parent = nullptr);

    [[nodiscard]] QString id() const;
    [[nodiscard]] QString summary() const;
    [[nodiscard]] QString body() const;
    [[nodiscard]] QString appIcon() const;
    [[nodiscard]] QString appName() const;
    [[nodiscard]] QString image() const;
    [[nodiscard]] int expireTimeout() const;
    [[nodiscard]] NotificationUrgency::Enum urgency() const;
    [[nodiscard]] bool resident() const;
    [[nodiscard]] bool hasActionIcons() const;
    [[nodiscard]] QVariantList actions() const;
    [[nodiscard]] QVariantMap hints() const;
    [[nodiscard]] bool tracked() const;
    void setTracked(bool tracked);

    Q_INVOKABLE void dismiss();

signals:
    void idChanged();
    void summaryChanged();
    void bodyChanged();
    void appIconChanged();
    void appNameChanged();
    void imageChanged();
    void expireTimeoutChanged();
    void urgencyChanged();
    void residentChanged();
    void hasActionIconsChanged();
    void actionsChanged();
    void hintsChanged();
    void trackedChanged();
    void closed();
    // The user dismissed it in the shell.
    void dismissed(quint32 id);

private:
    WindowsNotification m_data;
    QVariantList m_actions;
    bool m_tracked = false;
};

class NotificationServer : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(NotificationServer)

    Q_PROPERTY(bool keepOnReload READ keepOnReload WRITE setKeepOnReload NOTIFY keepOnReloadChanged)
    Q_PROPERTY(bool actionsSupported READ actionsSupported WRITE setActionsSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool bodyHyperlinksSupported READ bodyHyperlinksSupported WRITE setBodyHyperlinksSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool bodyImagesSupported READ bodyImagesSupported WRITE setBodyImagesSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool bodyMarkupSupported READ bodyMarkupSupported WRITE setBodyMarkupSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool imageSupported READ imageSupported WRITE setImageSupported NOTIFY capabilitiesChanged)
    Q_PROPERTY(bool persistenceSupported READ persistenceSupported WRITE setPersistenceSupported NOTIFY capabilitiesChanged)

public:
    explicit NotificationServer(QObject* parent = nullptr);
    ~NotificationServer() override;

    [[nodiscard]] bool keepOnReload() const;
    void setKeepOnReload(bool keepOnReload);
    [[nodiscard]] bool actionsSupported() const;
    void setActionsSupported(bool supported);
    [[nodiscard]] bool bodyHyperlinksSupported() const;
    void setBodyHyperlinksSupported(bool supported);
    [[nodiscard]] bool bodyImagesSupported() const;
    void setBodyImagesSupported(bool supported);
    [[nodiscard]] bool bodyMarkupSupported() const;
    void setBodyMarkupSupported(bool supported);
    [[nodiscard]] bool imageSupported() const;
    void setImageSupported(bool supported);
    [[nodiscard]] bool persistenceSupported() const;
    void setPersistenceSupported(bool supported);

signals:
    void keepOnReloadChanged();
    void capabilitiesChanged();
    void notification(qs::services::shim::Notification* notification);

private:
    void listen(); // runs on m_thread
    void deliver(const WindowsNotification& data);
    void withdraw(quint32 id);

    QHash<quint32, Notification*> m_shown;
    QMutex m_mutex;
    QList<quint32> m_toRemove; // guarded by m_mutex
    std::atomic<bool> m_stopping = false;
    std::thread m_thread;
    bool m_keepOnReload = false;
    bool m_actionsSupported = false;
    bool m_bodyHyperlinksSupported = false;
    bool m_bodyImagesSupported = false;
    bool m_bodyMarkupSupported = false;
    bool m_imageSupported = false;
    bool m_persistenceSupported = false;
};

} // namespace qs::services::shim
