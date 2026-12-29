#pragma once

// Quickshell's platform menu types. The only menus upstream shows come from the
// system tray, which Windows gives no access to, so nothing ever supplies a
// handle and an opener's child list stays empty.

#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>

#include "objectmodel.hpp"

namespace qs::shim {

class QsMenuHandle : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(QsMenuHandle)
    QML_UNCREATABLE("QsMenuHandle instances are provided by the platform")

public:
    using QObject::QObject;
};

class QsMenuEntry : public QsMenuHandle {
    Q_OBJECT
    QML_NAMED_ELEMENT(QsMenuEntry)
    QML_UNCREATABLE("QsMenuEntry instances are provided by the platform")

    Q_PROPERTY(QString text MEMBER m_text CONSTANT)
    Q_PROPERTY(QString icon MEMBER m_icon CONSTANT)
    Q_PROPERTY(bool enabled MEMBER m_enabled CONSTANT)
    Q_PROPERTY(bool isSeparator MEMBER m_separator CONSTANT)
    Q_PROPERTY(bool hasChildren MEMBER m_hasChildren CONSTANT)

public:
    using QsMenuHandle::QsMenuHandle;

signals:
    void triggered();

private:
    QString m_text;
    QString m_icon;
    bool m_enabled = true;
    bool m_separator = false;
    bool m_hasChildren = false;
};

class QsMenuOpener : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(QsMenuOpener)

    Q_PROPERTY(qs::shim::QsMenuHandle* menu READ menu WRITE setMenu NOTIFY menuChanged)
    Q_PROPERTY(qs::shim::ObjectModel* children READ children CONSTANT)

public:
    explicit QsMenuOpener(QObject* parent = nullptr)
        : QObject(parent)
        , m_children(new ObjectModel(this)) {}

    [[nodiscard]] QsMenuHandle* menu() const { return m_menu; }

    void setMenu(QsMenuHandle* menu) {
        if (m_menu == menu)
            return;
        m_menu = menu;
        emit menuChanged();
    }

    [[nodiscard]] ObjectModel* children() const { return m_children; }

signals:
    void menuChanged();

private:
    QPointer<QsMenuHandle> m_menu;
    ObjectModel* const m_children;
};

} // namespace qs::shim
