#include "qswindow.hpp"

namespace qs::shim {

QsWindowAttached::QsWindowAttached(QObject* attachee)
    : QObject(attachee) {
    // The attachee may be a plain QObject; use the closest visual ancestor.
    for (QObject* object = attachee; object; object = object->parent()) {
        if (auto* item = qobject_cast<QQuickItem*>(object)) {
            m_item = item;
            connect(item, &QQuickItem::windowChanged, this, &QsWindowAttached::windowChanged);
            return;
        }
        if (auto* window = qobject_cast<QQuickWindow*>(object)) {
            m_window = window;
            return;
        }
    }
}

QObject* QsWindowAttached::window() const {
    if (m_item)
        return m_item->window();
    return m_window;
}

QQuickItem* QsWindowAttached::contentItem() const {
    auto* target = qobject_cast<QQuickWindow*>(window());
    return target ? target->contentItem() : nullptr;
}

QsWindow::QsWindow(QWindow* parent)
    : QQuickWindowQmlImpl(parent)
    , m_surfaceFormat(new SurfaceFormat(this)) {
    connect(this, &QWindow::screenChanged, this, [this] { emit shellScreenChanged(); });
}

QsWindowAttached* QsWindow::qmlAttachedProperties(QObject* object) {
    return new QsWindowAttached(object);
}

void QsWindow::classBegin() {
    QQuickWindowQmlImpl::classBegin();
    QQuickWindowQmlImpl::setVisible(true);
}

ShellScreen* QsWindow::shellScreen() const {
    return ShellScreen::wrap(QWindow::screen());
}

void QsWindow::setShellScreen(ShellScreen* screen) {
    if (screen && screen->screen() && screen->screen() != QWindow::screen())
        QWindow::setScreen(screen->screen());
}

int QsWindow::implicitWidth() const {
    return m_implicitWidth;
}

void QsWindow::setImplicitWidth(int width) {
    if (m_implicitWidth == width)
        return;
    m_implicitWidth = width;
    emit implicitWidthChanged();
    applyImplicitSize();
}

int QsWindow::implicitHeight() const {
    return m_implicitHeight;
}

void QsWindow::setImplicitHeight(int height) {
    if (m_implicitHeight == height)
        return;
    m_implicitHeight = height;
    emit implicitHeightChanged();
    applyImplicitSize();
}

qreal QsWindow::pixelRatio() const {
    return QWindow::devicePixelRatio();
}

SurfaceFormat* QsWindow::shellSurfaceFormat() const {
    return m_surfaceFormat;
}

void QsWindow::setShellMinimumSize(const QSize& size) {
    if (size == QWindow::minimumSize())
        return;
    QWindow::setMinimumSize(size);
    emit minimumSizeChanged();
}

void QsWindow::setShellMaximumSize(const QSize& size) {
    if (size == QWindow::maximumSize())
        return;
    QWindow::setMaximumSize(size);
    emit maximumSizeChanged();
}

void QsWindow::applyImplicitSize() {
    if (m_implicitWidth > 0)
        setWidth(m_implicitWidth);
    if (m_implicitHeight > 0)
        setHeight(m_implicitHeight);
}

} // namespace qs::shim
