#pragma once

// `QsWindow`: the common base of Quickshell's window types, and the
// `QsWindow.window` attached property. PanelWindow and FloatingWindow (in
// Quickshell.Wayland) derive from it.

#include <qpointer.h>
#include <qqmlintegration.h>
#include <qsize.h>

#include "shellscreen.hpp"

#include <QtQuick/private/qquickwindowmodule_p.h>

#include <qquickitem.h>

namespace qs::shim {

class QsWindowAttached : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(QObject* window READ window NOTIFY windowChanged)
    Q_PROPERTY(QQuickItem* contentItem READ contentItem NOTIFY windowChanged)

public:
    explicit QsWindowAttached(QObject* attachee);

    [[nodiscard]] QObject* window() const;
    [[nodiscard]] QQuickItem* contentItem() const;

signals:
    void windowChanged();

private:
    QPointer<QQuickItem> m_item;
    QPointer<QQuickWindow> m_window;
};

// Upstream windows expose `surfaceFormat.opaque`. Qt picks the surface format
// from the window colour, so the flag is only stored.
class SurfaceFormat : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(bool opaque MEMBER m_opaque NOTIFY opaqueChanged)

public:
    using QObject::QObject;

signals:
    void opaqueChanged();

private:
    bool m_opaque = true;
};

class QsWindow : public QQuickWindowQmlImpl {
    Q_OBJECT
    QML_NAMED_ELEMENT(QsWindow)
    QML_UNCREATABLE("QsWindow is the base type of PanelWindow and FloatingWindow")
    QML_ATTACHED(qs::shim::QsWindowAttached)

    // Replaces Window.screen (a QQuickScreenInfo) with the ShellScreen upstream
    // QML passes around.
    Q_PROPERTY(qs::shim::ShellScreen* screen READ shellScreen WRITE setShellScreen NOTIFY shellScreenChanged)
    Q_PROPERTY(int implicitWidth READ implicitWidth WRITE setImplicitWidth NOTIFY implicitWidthChanged)
    Q_PROPERTY(int implicitHeight READ implicitHeight WRITE setImplicitHeight NOTIFY implicitHeightChanged)
    Q_PROPERTY(qreal devicePixelRatio READ pixelRatio NOTIFY shellScreenChanged)
    Q_PROPERTY(qs::shim::SurfaceFormat* surfaceFormat READ shellSurfaceFormat CONSTANT)
    Q_PROPERTY(QSize minimumSize READ minimumSize WRITE setShellMinimumSize NOTIFY minimumSizeChanged)
    Q_PROPERTY(QSize maximumSize READ maximumSize WRITE setShellMaximumSize NOTIFY maximumSizeChanged)

public:
    explicit QsWindow(QWindow* parent = nullptr);

    static QsWindowAttached* qmlAttachedProperties(QObject* object);

    [[nodiscard]] ShellScreen* shellScreen() const;
    void setShellScreen(ShellScreen* screen);
    [[nodiscard]] int implicitWidth() const;
    void setImplicitWidth(int width);
    [[nodiscard]] int implicitHeight() const;
    void setImplicitHeight(int height);
    [[nodiscard]] qreal pixelRatio() const;
    [[nodiscard]] SurfaceFormat* shellSurfaceFormat() const;
    void setShellMinimumSize(const QSize& size);
    void setShellMaximumSize(const QSize& size);

signals:
    void shellScreenChanged();
    void implicitWidthChanged();
    void implicitHeightChanged();
    void minimumSizeChanged();
    void maximumSizeChanged();

protected:
    // Quickshell windows are visible unless a binding says otherwise.
    void classBegin() override;
    // Gives the window its implicit size on the axes nothing else controls.
    virtual void applyImplicitSize();

private:
    SurfaceFormat* const m_surfaceFormat;
    int m_implicitWidth = 0;
    int m_implicitHeight = 0;
};

} // namespace qs::shim
