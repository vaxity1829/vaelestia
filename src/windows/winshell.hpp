#pragma once

// The switches that make this a Windows shell, for the Settings app, and the
// mini taskbar's own settings. The tray menu has the switches too; the program
// says what they all are and carries them out.

#include <qobject.h>
#include <qqmlintegration.h>
#include <qvariant.h>

#include <functional>

class QJSEngine;
class QQmlEngine;

namespace caelestia::win {

class WinShell : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QVariantMap options READ options NOTIFY optionsChanged)

public:
    using Reader = std::function<QVariantMap()>;
    using Writer = std::function<void(const QString&, const QVariant&)>;
    using Reset = std::function<void(const QString&)>;

    static WinShell* instance();
    static WinShell* create(QQmlEngine*, QJSEngine*);
    // Without one (a test run) there is nothing to switch.
    static void setProvider(Reader read, Writer write, Reset reset);

    [[nodiscard]] QVariantMap options() const;
    // On or off, or a number.
    Q_INVOKABLE void set(const QString& key, const QVariant& value);
    // One Settings page's settings back to how they came; with no group,
    // everything but the Windows page's switches.
    Q_INVOKABLE void resetToDefaults(const QString& group = {});
    // Something changed them from outside this object.
    void refresh();

signals:
    void optionsChanged();

private:
    WinShell() = default;

    Reader m_read;
    Writer m_write;
    Reset m_reset;
};

} // namespace caelestia::win
