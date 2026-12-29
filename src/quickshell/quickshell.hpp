#pragma once

#include <qobject.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>
#include <qscreen.h>
#include <qurl.h>
#include <qvariant.h>

#include "shellscreen.hpp"

namespace qs::shim {

// The `Quickshell` QML singleton
class Quickshell : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Quickshell)
    QML_SINGLETON

    Q_PROPERTY(QVariantList screens READ screens NOTIFY screensChanged)
    Q_PROPERTY(qint64 processId READ processId CONSTANT)
    Q_PROPERTY(QString shellDir READ shellDir CONSTANT)
    Q_PROPERTY(QString clipboardText READ clipboardText WRITE setClipboardText NOTIFY clipboardTextChanged)

public:
    explicit Quickshell(QObject* parent = nullptr);
    static Quickshell* create(QQmlEngine* engine, QJSEngine* jsEngine);

    [[nodiscard]] QVariantList screens() const;
    [[nodiscard]] qint64 processId() const;
    [[nodiscard]] QString shellDir() const;
    [[nodiscard]] QString clipboardText() const;
    void setClipboardText(const QString& text);

    Q_INVOKABLE static QString env(const QString& name);
    Q_INVOKABLE static QString shellPath(const QString& path);
    Q_INVOKABLE static bool execDetached(const QVariant& command);
    // iconPath(name), iconPath(name, "fallback") or iconPath(name, true), the
    // last returning an empty string when the icon does not exist.
    Q_INVOKABLE static QString iconPath(const QString& name, const QVariant& fallback = {});

private slots:
    void refreshScreens();

signals:
    void screensChanged();
    void clipboardTextChanged();

private:
    QVariantList m_screens;
};

} // namespace qs::shim
