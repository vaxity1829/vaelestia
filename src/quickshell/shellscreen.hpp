#pragma once

// Quickshell's ShellScreen: one object per display, wrapping its QScreen. A
// class of its own (not QScreen under another name) so that QML can use it as a
// parameter and property type.

#include <qpointer.h>
#include <qqmlintegration.h>
#include <qscreen.h>

namespace qs::shim {

class ShellScreen : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(ShellScreen)
    QML_UNCREATABLE("ShellScreen instances can only be retrieved from Quickshell.screens")

    Q_PROPERTY(QString name READ name CONSTANT)
    Q_PROPERTY(QString model READ model CONSTANT)
    Q_PROPERTY(QString serialNumber READ serialNumber CONSTANT)
    Q_PROPERTY(int x READ x NOTIFY geometryChanged)
    Q_PROPERTY(int y READ y NOTIFY geometryChanged)
    Q_PROPERTY(int width READ width NOTIFY geometryChanged)
    Q_PROPERTY(int height READ height NOTIFY geometryChanged)
    Q_PROPERTY(qreal devicePixelRatio READ devicePixelRatio NOTIFY geometryChanged)

public:
    // The same QScreen always yields the same object, so QML can compare them.
    // It is owned by the QScreen and goes away with it.
    static ShellScreen* wrap(QScreen* screen) {
        if (!screen)
            return nullptr;
        if (auto* existing = screen->findChild<ShellScreen*>(Qt::FindDirectChildrenOnly))
            return existing;
        return new ShellScreen(screen);
    }

    [[nodiscard]] QScreen* screen() const { return m_screen; }
    [[nodiscard]] QString name() const { return m_screen ? m_screen->name() : QString(); }
    [[nodiscard]] QString model() const { return m_screen ? m_screen->model() : QString(); }
    [[nodiscard]] QString serialNumber() const { return m_screen ? m_screen->serialNumber() : QString(); }
    [[nodiscard]] int x() const { return geometry().x(); }
    [[nodiscard]] int y() const { return geometry().y(); }
    [[nodiscard]] int width() const { return geometry().width(); }
    [[nodiscard]] int height() const { return geometry().height(); }
    [[nodiscard]] qreal devicePixelRatio() const { return m_screen ? m_screen->devicePixelRatio() : 1.0; }

signals:
    void geometryChanged();

private:
    explicit ShellScreen(QScreen* screen)
        : QObject(screen)
        , m_screen(screen) {
        connect(screen, &QScreen::geometryChanged, this, &ShellScreen::geometryChanged);
    }

    [[nodiscard]] QRect geometry() const { return m_screen ? m_screen->geometry() : QRect(); }

    QPointer<QScreen> m_screen;
};

} // namespace qs::shim
