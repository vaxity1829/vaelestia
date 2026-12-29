#pragma once

// The remaining Quickshell.Wayland types the upstream QML uses: idle detection,
// idle inhibition and screen capture.

#include <qimage.h>
#include <qobject.h>
#include <qqmlintegration.h>
#include <qquickpainteditem.h>
#include <qsize.h>
#include <qtimer.h>
#include <qvariant.h>

namespace qs::shim {

// Reports user inactivity from GetLastInputInfo. Upstream reacts to it by
// locking, blanking and suspending; Windows already does that from its own power
// settings, so monitors stay silent unless CAELESTIA_ALLOW_SESSION_ACTIONS=1.
class IdleMonitor : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool enabled MEMBER m_enabled NOTIFY enabledChanged)
    Q_PROPERTY(double timeout MEMBER m_timeout NOTIFY timeoutChanged)
    Q_PROPERTY(bool respectInhibitors MEMBER m_respectInhibitors NOTIFY respectInhibitorsChanged)
    Q_PROPERTY(bool isIdle READ isIdle NOTIFY isIdleChanged)

public:
    explicit IdleMonitor(QObject* parent = nullptr);

    [[nodiscard]] bool isIdle() const { return m_isIdle; }

signals:
    void enabledChanged();
    void timeoutChanged();
    void respectInhibitorsChanged();
    void isIdleChanged();

private:
    void poll();

    bool m_enabled = true;
    bool m_respectInhibitors = true;
    bool m_isIdle = false;
    double m_timeout = 0.0; // seconds
    QTimer m_timer;
};

// Keeps the display and system awake while enabled.
class IdleInhibitor : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QObject* window MEMBER m_window NOTIFY windowChanged)

public:
    using QObject::QObject;
    ~IdleInhibitor() override;

    [[nodiscard]] bool enabled() const { return m_enabled; }

    void setEnabled(bool enabled);

signals:
    void enabledChanged();
    void windowChanged();

private:
    bool m_enabled = false;
    QObject* m_window = nullptr;
};

// A picture of another window, refreshed while `live`. The capture source is a
// HyprlandToplevel; whole-screen capture is not bridged.
class ScreencopyView : public QQuickPaintedItem {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QVariant captureSource MEMBER m_captureSource NOTIFY changed)
    Q_PROPERTY(bool live MEMBER m_live NOTIFY changed)
    Q_PROPERTY(bool paintCursor MEMBER m_paintCursor NOTIFY changed)
    Q_PROPERTY(QSize constraintSize MEMBER m_constraintSize NOTIFY changed)
    Q_PROPERTY(QSize sourceSize READ sourceSize NOTIFY contentChanged)
    Q_PROPERTY(bool hasContent READ hasContent NOTIFY contentChanged)

public:
    explicit ScreencopyView(QQuickItem* parent = nullptr);

    [[nodiscard]] QSize sourceSize() const { return m_sourceSize; }

    [[nodiscard]] bool hasContent() const { return !m_image.isNull(); }

    void paint(QPainter* painter) override;

signals:
    void changed();
    void contentChanged();

private:
    void capture();
    void show(const QImage& image, const QSize& sourceSize);
    void fit();

    QVariant m_captureSource;
    bool m_live = false;
    bool m_paintCursor = false;
    bool m_busy = false;
    QSize m_constraintSize;
    QSize m_sourceSize;
    QImage m_image;
    quintptr m_shown = 0; // the window m_image shows
    QTimer m_timer;
};
} // namespace qs::shim
