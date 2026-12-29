#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qqmllist.h>

namespace qs::io {

// Named-pipe IPC handler shim. Stage A accepts the QML declarations (functions
// + target string) without running a pipe server; the caelestia CLI counterpart
// arrives with the packaging milestone.
class IpcHandler : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(IpcHandler)
    Q_CLASSINFO("DefaultProperty", "children")

    Q_PROPERTY(QString target READ target WRITE setTarget NOTIFY targetChanged)
    Q_PROPERTY(QQmlListProperty<QObject> children READ children)

public:
    explicit IpcHandler(QObject* parent = nullptr);
    ~IpcHandler() override;

    // Calls a function declared on the handler for `target`, passing `args` as
    // strings. False if there is no such handler or function.
    static bool call(const QString& target, const QString& function, const QStringList& args);

    [[nodiscard]] QString target() const;
    void setTarget(const QString& target);

    [[nodiscard]] QQmlListProperty<QObject> children();

signals:
    void targetChanged();

private:
    QString m_target;
};

} // namespace qs::io
