#include "waylandstubs.hpp"

#include <qcoreapplication.h>
#include <qpainter.h>
#include <qpointer.h>
#include <qthreadpool.h>

#include <windows.h>
#include <dwmapi.h>

namespace qs::shim {

namespace {

// Previews are small; anything larger is wasted work on every repaint.
constexpr int kLargestCapture = 1024;

// Runs off the GUI thread: PrintWindow waits for the other program to draw.
QImage captureWindow(HWND window, QSize* sourceSize) {
    if (!IsWindow(window) || IsIconic(window) || IsHungAppWindow(window))
        return {};
    RECT bounds{};
    if (!GetWindowRect(window, &bounds))
        return {};
    const int width = bounds.right - bounds.left;
    const int height = bounds.bottom - bounds.top;
    if (width <= 0 || height <= 0)
        return {};

    BITMAPINFO info{};
    info.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height; // top down
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    QImage result;
    void* bits = nullptr;
    const HDC screen = GetDC(nullptr);
    const HDC memory = CreateCompatibleDC(screen);
    if (const HBITMAP bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, &bits, nullptr, 0)) {
        const HGDIOBJ previous = SelectObject(memory, bitmap);
        // 2 is PW_RENDERFULLCONTENT, without which GPU-drawn windows are blank.
        if (PrintWindow(window, memory, 2)) {
            GdiFlush();
            result = QImage(static_cast<const uchar*>(bits), width, height, width * 4, QImage::Format_RGB32).copy();
        }
        SelectObject(memory, previous);
        DeleteObject(bitmap);
    }
    DeleteDC(memory);
    ReleaseDC(nullptr, screen);
    if (result.isNull())
        return {};

    // The window rectangle includes the invisible resize borders.
    RECT frame{};
    if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))))
        result = result.copy(
            QRect(frame.left - bounds.left, frame.top - bounds.top, frame.right - frame.left, frame.bottom - frame.top));
    *sourceSize = result.size();
    if (result.width() > kLargestCapture || result.height() > kLargestCapture)
        result = result.scaled(kLargestCapture, kLargestCapture, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return result;
}

} // namespace

ScreencopyView::ScreencopyView(QQuickItem* parent)
    : QQuickPaintedItem(parent) {
    m_timer.setInterval(250);
    connect(&m_timer, &QTimer::timeout, this, &ScreencopyView::capture);
    connect(this, &ScreencopyView::changed, this, [this] {
        if (m_live)
            m_timer.start();
        else
            m_timer.stop();
        fit();
        capture();
    });
}

void ScreencopyView::capture() {
    const auto* source = m_captureSource.value<QObject*>();
    const QString address = source
        ? source->property("lastIpcObject").toMap().value(QStringLiteral("address")).toString()
        : QString();
    const auto window = static_cast<quintptr>(address.toULongLong(nullptr, 16));
    if (!window) {
        m_shown = 0;
        show({}, {});
        return;
    }
    // A picture of the previous window must not stand in for this one.
    if (window != m_shown)
        show({}, {});
    if (m_busy || (m_shown == window && !isVisible()))
        return;

    m_busy = true;
    const QPointer<ScreencopyView> self(this);
    QThreadPool::globalInstance()->start([self, window] {
        QSize size;
        const QImage image = captureWindow(reinterpret_cast<HWND>(window), &size);
        QMetaObject::invokeMethod(
            qApp,
            [self, window, image, size] {
                if (!self)
                    return;
                self->m_busy = false;
                self->m_shown = window;
                // A failed refresh keeps the last good picture.
                if (!image.isNull())
                    self->show(image, size);
            },
            Qt::QueuedConnection);
    });
}

void ScreencopyView::show(const QImage& image, const QSize& sourceSize) {
    if (image.isNull() && m_image.isNull())
        return;
    m_image = image;
    m_sourceSize = sourceSize;
    fit();
    update();
    emit contentChanged();
}

// The item takes the source's shape, as large as the constraint allows.
void ScreencopyView::fit() {
    if (m_image.isNull() || m_constraintSize.isEmpty()) {
        setImplicitSize(0, 0);
        return;
    }
    const QSizeF size = QSizeF(m_sourceSize).scaled(m_constraintSize, Qt::KeepAspectRatio);
    setImplicitSize(size.width(), size.height());
}

void ScreencopyView::paint(QPainter* painter) {
    if (m_image.isNull())
        return;
    painter->setRenderHint(QPainter::SmoothPixmapTransform);
    painter->drawImage(boundingRect(), m_image);
}

IdleMonitor::IdleMonitor(QObject* parent)
    : QObject(parent) {
    if (qEnvironmentVariableIntValue("CAELESTIA_ALLOW_SESSION_ACTIONS") != 1)
        return;
    connect(&m_timer, &QTimer::timeout, this, &IdleMonitor::poll);
    m_timer.start(1000);
}

void IdleMonitor::poll() {
    LASTINPUTINFO info{ sizeof(LASTINPUTINFO), 0 };
    bool idle = false;
    // Windows already dims and sleeps on its own schedule; the shell's idle
    // actions on top of that can be switched off (tray menu).
    if (m_enabled && m_timeout > 0 && qEnvironmentVariableIntValue("CAELESTIA_IDLE_ACTIONS") == 1 && GetLastInputInfo(&info))
        idle = (GetTickCount() - info.dwTime) >= static_cast<DWORD>(m_timeout * 1000.0);
    if (idle != m_isIdle) {
        m_isIdle = idle;
        emit isIdleChanged();
    }
}

IdleInhibitor::~IdleInhibitor() {
    setEnabled(false);
}

void IdleInhibitor::setEnabled(bool enabled) {
    if (m_enabled == enabled)
        return;
    const EXECUTION_STATE state = ES_CONTINUOUS | (enabled ? ES_DISPLAY_REQUIRED | ES_SYSTEM_REQUIRED : 0);
    if (!SetThreadExecutionState(state))
        return;
    m_enabled = enabled;
    emit enabledChanged();
}

} // namespace qs::shim
