#pragma once

// Quickshell's FontLoader: loads a font file into the application font
// database. Used by shell.qml for the bundled variable fonts.

#include <qobject.h>
#include <qqmlintegration.h>
#include <qurl.h>

namespace qs::shim {

class FontLoader : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(FontLoader)

    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool loaded READ loaded NOTIFY loadedChanged)
    Q_PROPERTY(QString name READ name NOTIFY loadedChanged)

public:
    explicit FontLoader(QObject* parent = nullptr);

    [[nodiscard]] QUrl source() const;
    void setSource(const QUrl& source);
    [[nodiscard]] bool loaded() const;
    [[nodiscard]] QString name() const;

signals:
    void sourceChanged();
    void loadedChanged();

private:
    void load();

    QUrl m_source;
    bool m_loaded = false;
    QString m_name;
};

} // namespace qs::shim
