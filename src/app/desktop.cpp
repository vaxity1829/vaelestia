// The right click on the desktop.
//
// The mouse hook holds back a right click that lands on the desktop and, where
// there are icons, asks Windows' accessibility interface what is under the
// pointer (nothing is read from or written into Explorer's memory). An icon gets
// its click after all, played again; anything else opens the shell's menu. The
// question goes to a thread of its own: Windows drops a hook that is slow.
#include "desktop.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfileinfo.h>
#include <qglyphrun.h>
#include <qguiapplication.h>
#include <qimage.h>
#include <qimagereader.h>
#include <qpainter.h>
#include <qpainterpath.h>
#include <qpixmapcache.h>
#include <qquickwindow.h>
#include <qrawfont.h>
#include <qscreen.h>
#include <qtextlayout.h>
#include <qthreadpool.h>
#include <qtimer.h>

#include <dwmapi.h>
#include <objbase.h>
#include <shellapi.h>
#include <uiautomation.h>

#include <atomic>
#include <condition_variable>
#include <cstdlib>
#include <mutex>
#include <thread>

#include "wm/open.hpp"
#include "wm/wallpaperfolders.hpp"
#include "wm/wm.hpp"

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

enum class State {
    Idle,
    Asking,    // held back, waiting to hear what is under the pointer
    Ours,      // nothing there: the menu opens on release
    Replaying, // an icon: its click is being played again
};

std::atomic<bool> enabled = true;

std::mutex mutex;
std::condition_variable wake;
std::thread asker;
bool stopping = false;
State state = State::Idle;
POINT pressed{};
DWORD pressedAt = 0;
bool released = false; // the button came up while still asking or replaying
unsigned question = 0; // which press is being asked about
unsigned answered = 0;

bool secondarySwapped() {
    return GetSystemMetrics(SM_SWAPBUTTON) != 0;
}

// The hook and SendInput both deal in physical buttons.
void sendSecondary(bool down, bool up) {
    const DWORD press = secondarySwapped() ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_RIGHTDOWN;
    const DWORD release = secondarySwapped() ? MOUSEEVENTF_LEFTUP : MOUSEEVENTF_RIGHTUP;
    INPUT inputs[2]{};
    UINT count = 0;
    for (const DWORD flags : { down ? press : 0u, up ? release : 0u }) {
        if (!flags)
            continue;
        inputs[count].type = INPUT_MOUSE;
        inputs[count].mi.dwFlags = flags;
        inputs[count].mi.dwExtraInfo = wm::kOwnInput;
        ++count;
    }
    SendInput(count, inputs, sizeof(INPUT));
}

void click(POINT at, bool down, bool up) {
    POINT now{};
    GetCursorPos(&now);
    const bool moved = now.x != at.x || now.y != at.y;
    if (moved)
        SetCursorPos(at.x, at.y);
    sendSecondary(down, up);
    // A press still held goes on from where the pointer had got to.
    if (moved && !up)
        SetCursorPos(now.x, now.y);
}

bool isClass(HWND window, const wchar_t* name) {
    wchar_t found[64]{};
    return window && GetClassNameW(window, found, 63) && wcscmp(found, name) == 0;
}

enum class Surface {
    NotDesktop,
    Bare,  // desktop with no icons to ask about
    Icons, // over the desktop's icon view
};

Surface surfaceAt(POINT point) {
    const HWND under = WindowFromPoint(point);
    if (!under || under == GetDesktopWindow())
        return Surface::Bare;
    const HWND root = GetAncestor(under, GA_ROOT);
    DWORD process = 0;
    GetWindowThreadProcessId(root, &process);
    // With no Windows desktop to lie in, the shell's wallpaper is a window of
    // its own, and a click on it is a click on the desktop.
    if (process == GetCurrentProcessId()) {
        wchar_t title[32]{};
        InternalGetWindowText(root, title, 31);
        return wcscmp(title, L"caelestia-background") == 0 ? Surface::Bare : Surface::NotDesktop;
    }
    if (!isClass(root, L"Progman") && !isClass(root, L"WorkerW"))
        return Surface::NotDesktop;
    if (isClass(under, L"SysListView32") && isClass(GetParent(under), L"SHELLDLL_DefView"))
        return Surface::Icons;
    return Surface::Bare;
}

// Whether there is an icon (or its name) at the point. In doubt, yes: the click
// then goes to Windows as it always did.
bool iconAt(IUIAutomation* automation, POINT point) {
    if (!automation)
        return true;
    IUIAutomationElement* element = nullptr;
    if (FAILED(automation->ElementFromPoint(point, &element)) || !element)
        return true;
    CONTROLTYPEID type = 0;
    element->get_CurrentControlType(&type);
    element->Release();
    return type != UIA_ListControlTypeId && type != UIA_PaneControlTypeId && type != UIA_WindowControlTypeId;
}

void showMenu(POINT point) {
    QMetaObject::invokeMethod(
        qApp, [point] { Desktop::instance()->request(point); }, Qt::QueuedConnection);
}

// The thread that asks, and plays clicks on icons again.
void ask() {
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
    IUIAutomation* automation = nullptr;
    if (com)
        CoCreateInstance(__uuidof(CUIAutomation), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IUIAutomation),
            reinterpret_cast<void**>(&automation));

    std::unique_lock lock(mutex);
    for (;;) {
        wake.wait(lock, [] { return stopping || (state == State::Asking && answered != question); });
        if (stopping)
            break;
        const unsigned asked = question;
        const POINT point = pressed;
        answered = asked;
        lock.unlock();
        const bool icon = iconAt(automation, point);
        lock.lock();
        if (state != State::Asking || question != asked)
            continue; // given up on
        if (!icon) {
            if (released) {
                state = State::Idle;
                showMenu(point);
            } else {
                state = State::Ours;
            }
            continue;
        }
        const bool whole = released;
        released = false;
        state = State::Replaying;
        lock.unlock();
        click(point, true, whole);
        lock.lock();
        const bool finish = !whole && released; // let go while it was being played
        state = State::Idle;
        lock.unlock();
        if (finish)
            sendSecondary(false, true);
        lock.lock();
    }
    lock.unlock();

    if (automation)
        automation->Release();
    if (com)
        CoUninitialize();
}

} // namespace

bool desktopMouse(WPARAM message, const MSLLHOOKSTRUCT& event) {
    if (event.dwExtraInfo == wm::kOwnInput)
        return false;
    const bool swapped = secondarySwapped();
    const WPARAM down = swapped ? WM_LBUTTONDOWN : WM_RBUTTONDOWN;
    const WPARAM up = swapped ? WM_LBUTTONUP : WM_RBUTTONUP;

    if (message == down) {
        if (!enabled || GetAsyncKeyState(VK_SHIFT) < 0)
            return false;
        const Surface surface = surfaceAt(event.pt);
        std::scoped_lock lock(mutex);
        // No answer for this long, and Explorer is hanging: stop waiting. A new
        // press while one is held also means its release went astray (an
        // administrator's window or a secure prompt took it).
        if (state == State::Ours || (state == State::Asking && GetTickCount() - pressedAt > 1500))
            state = State::Idle;
        if (state != State::Idle || surface == Surface::NotDesktop)
            return false;
        pressed = event.pt;
        pressedAt = GetTickCount();
        released = false;
        if (surface == Surface::Bare) {
            state = State::Ours;
            return true;
        }
        state = State::Asking;
        ++question;
        if (!asker.joinable()) {
            stopping = false;
            asker = std::thread(&ask);
        }
        wake.notify_one();
        return true;
    }

    if (message == up) {
        std::scoped_lock lock(mutex);
        switch (state) {
        case State::Ours:
            state = State::Idle;
            showMenu(pressed);
            return true;
        case State::Asking:
        case State::Replaying:
            released = true;
            return true;
        case State::Idle:
            return false;
        }
    }
    return false;
}

void setDesktopMenu(bool on) {
    enabled = on;
}

void stopDesktopMenu() {
    {
        std::scoped_lock lock(mutex);
        stopping = true;
        state = State::Idle;
    }
    wake.notify_one();
    if (asker.joinable())
        asker.join();
}

// ── For QML ──────────────────────────────────────────────────────────────────

Desktop* Desktop::instance() {
    static Desktop desktop;
    return &desktop;
}

void Desktop::request(POINT point) {
    m_point = point;
    // A screen's corner is the same in both coordinates; its size is not.
    for (const QScreen* screen : QGuiApplication::screens()) {
        const QRect area = screen->geometry();
        const qreal ratio = screen->devicePixelRatio();
        const QRect physical(area.topLeft(), area.size() * ratio);
        if (!physical.contains(point.x, point.y))
            continue;
        emit menuRequested(area.x() + (point.x - area.x()) / ratio, area.y() + (point.y - area.y()) / ratio);
        return;
    }
}

void Desktop::showWindowsMenu() {
    const POINT point = m_point;
    // Once the shell's menu has gone from under the pointer.
    QTimer::singleShot(120, this, [point] {
        SetCursorPos(point.x, point.y);
        sendSecondary(true, true);
    });
}

void Desktop::open(const QString& target, const QString& arguments) {
    wm::open(target.toStdWString(), arguments.toStdWString(), qEnvironmentVariable("USERPROFILE").toStdWString());
}

QStringList Desktop::alsoWallpapers(const QString& main) const {
    const std::vector<std::filesystem::path> folders = wallpapers::defaultFolders();
    QStringList also;
    for (const auto& folder : folders)
        also << QDir::fromNativeSeparators(QString::fromStdWString(folder.wstring()));
    if (also.isEmpty() || QDir::cleanPath(QDir::fromNativeSeparators(main)).compare(also.first(), Qt::CaseInsensitive) != 0)
        return {};
    also.removeFirst();
    return also;
}

void Desktop::setWindowsWallpaper(const QString& picture, const QString& copy) {
    const QString kind = QFileInfo(picture).suffix().toLower();
    if (picture.isEmpty() || kind == u"mp4" || kind == u"webm")
        return;
    // One after another, so that the last one picked is the one that stays, and
    // off this thread: reading a large picture takes a while, and so can telling
    // every window that the wallpaper changed.
    static QThreadPool* const queue = [] {
        auto* pool = new QThreadPool(qApp);
        pool->setMaxThreadCount(1);
        return pool;
    }();
    queue->start([picture, copy, kind] {
        QString file = picture;
        if (kind != u"jpg" && kind != u"jpeg" && kind != u"png" && kind != u"bmp") {
            QImageReader reader(picture);
            reader.setAutoTransform(true);
            QDir().mkpath(QFileInfo(copy).absolutePath());
            if (!reader.read().save(copy, "PNG"))
                return;
            file = copy;
        }
        std::wstring path = QDir::toNativeSeparators(QFileInfo(file).absoluteFilePath()).toStdWString();
        SystemParametersInfoW(SPI_SETDESKWALLPAPER, 0, path.data(), SPIF_UPDATEINIFILE | SPIF_SENDCHANGE);
    });
}

void Desktop::giveBackMemory() {
    QPixmapCache::clear();
    for (QWindow* window : QGuiApplication::allWindows()) {
        auto* quick = qobject_cast<QQuickWindow*>(window);
        if (quick && quick->title().startsWith(QLatin1String("caelestia-widgets")))
            quick->releaseResources();
    }
    SetProcessWorkingSetSize(GetCurrentProcess(), static_cast<SIZE_T>(-1), static_cast<SIZE_T>(-1));
}

bool Desktop::covered(int x, int y) const {
    struct Look {
        HMONITOR monitor;
        bool covered = false;
    } look{ MonitorFromPoint({ x + 1, y + 1 }, MONITOR_DEFAULTTONEAREST) };

    EnumWindows(
        [](HWND window, LPARAM parameter) -> BOOL {
            auto& found = *reinterpret_cast<Look*>(parameter);
            if (!IsWindowVisible(window) || IsIconic(window)
                || MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != found.monitor
                || (GetWindowLongPtrW(window, GWL_EXSTYLE) & (WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE)))
                return TRUE;
            if (isClass(window, L"Progman") || isClass(window, L"WorkerW"))
                return TRUE;
            // Hidden on another workspace, or a suspended app's.
            BOOL cloaked = FALSE;
            if (SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked)
                return TRUE;
            bool covers = IsZoomed(window);
            if (!covers) {
                RECT rect{};
                MONITORINFO info{};
                info.cbSize = sizeof(info);
                covers = GetWindowRect(window, &rect) && GetMonitorInfoW(found.monitor, &info)
                    && rect.left <= info.rcMonitor.left && rect.top <= info.rcMonitor.top
                    && rect.right >= info.rcMonitor.right && rect.bottom >= info.rcMonitor.bottom;
            }
            found.covered = covers;
            return covers ? FALSE : TRUE;
        },
        reinterpret_cast<LPARAM>(&look));
    return look.covered;
}

bool Desktop::hasWindowsDesktop() const {
    return FindWindowW(L"Progman", nullptr) != nullptr;
}

QList<double> Desktop::onScreen(QQuickItem* item) const {
    if (!item || !item->window() || !item->isVisible())
        return {};
    const QQuickWindow* window = item->window();
    const HWND handle = reinterpret_cast<HWND>(window->winId());
    POINT origin{};
    if (!ClientToScreen(handle, &origin))
        return {};
    double opacity = 1;
    for (const QQuickItem* at = item; at; at = at->parentItem())
        opacity *= at->opacity();
    const double ratio = window->effectiveDevicePixelRatio();
    QList<double> found{ static_cast<double>(reinterpret_cast<quintptr>(handle)), opacity };
    for (const QPointF& corner : { QPointF(0, 0), QPointF(item->width(), 0), QPointF(item->width(), item->height()),
             QPointF(0, item->height()) }) {
        const QPointF at = item->mapToScene(corner); // perspective and all
        found << origin.x + at.x() * ratio << origin.y + at.y() * ratio;
    }
    return found;
}

QVariantMap Desktop::textRows(
    const QString& text, const QFont& font, qreal width, int align, qreal scale, bool pictures) const {
    scale = std::clamp(scale, 0.25, 6.0);
    QFont face = font;
    face.setHintingPreference(QFont::PreferNoHinting);
    QTextLayout layout(text, face);
    QTextOption option;
    option.setWrapMode(width > 0 ? QTextOption::WrapAtWordBoundaryOrAnywhere : QTextOption::NoWrap);
    layout.setTextOption(option);
    layout.beginLayout();
    qreal tall = 0;
    for (;;) {
        QTextLine line = layout.createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(width > 0 ? width : 100000);
        line.setPosition(QPointF(0, tall));
        tall += line.height();
    }
    layout.endLayout();

    QVariantList rows;
    qreal wide = 0;
    for (int i = 0; i < layout.lineCount(); ++i) {
        const QTextLine line = layout.lineAt(i);
        const qreal used = line.naturalTextWidth();
        wide = std::max(wide, used);
        if (!pictures)
            continue;
        const qreal x = width <= 0                ? 0
                        : (align & Qt::AlignRight) ? width - used
                        : (align & Qt::AlignHCenter) ? (width - used) / 2
                                                     : 0;
        // Room round it for what reaches out: slanted letters, accents.
        const qreal pad = std::ceil(line.height() * 0.2);
        const int w = std::clamp(static_cast<int>(std::ceil((used + 2 * pad) * scale)), 1, 4096);
        const int h = std::clamp(static_cast<int>(std::ceil((line.height() + 2 * pad) * scale)), 1, 4096);
        QImage image(w, h, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::transparent);
        {
            QPainter painter(&image);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.scale(scale, scale);
            painter.translate(pad, pad - line.y());
            const QList<QGlyphRun> runs = line.glyphRuns();
            for (const QGlyphRun& run : runs) {
                const QRawFont raw = run.rawFont();
                const QList<quint32> glyphs = run.glyphIndexes();
                const QList<QPointF> places = run.positions();
                for (qsizetype g = 0; g < glyphs.size() && g < places.size(); ++g) {
                    // Outlines that overlap must not cut holes in each other.
                    QPainterPath path = raw.pathForGlyph(glyphs.at(g));
                    path.setFillRule(Qt::WindingFill);
                    painter.fillPath(path.translated(places.at(g)), Qt::white);
                }
            }
        }
        QByteArray cover(static_cast<qsizetype>(w) * h, Qt::Uninitialized);
        for (int y = 0; y < h; ++y) {
            const QRgb* from = reinterpret_cast<const QRgb*>(image.constScanLine(y));
            char* to = cover.data() + static_cast<qsizetype>(y) * w;
            for (int at = 0; at < w; ++at)
                to[at] = static_cast<char>(qAlpha(from[at]));
        }

        // Where each word starts and ends, for words lit as they are sung.
        QVariantList words;
        const int end = line.textStart() + line.textLength();
        for (int from = line.textStart(); from < end;) {
            while (from < end && text.at(from).isSpace())
                ++from;
            int to = from;
            while (to < end && !text.at(to).isSpace())
                ++to;
            if (to > from) {
                const qreal a = line.cursorToX(from);
                const qreal b = line.cursorToX(to);
                words << QVariant(QVariantList{ x + std::min(a, b), x + std::max(a, b), from, to });
            }
            from = to;
        }
        rows << QVariantMap{
            { QStringLiteral("x"), x - pad },
            { QStringLiteral("y"), line.y() - pad },
            { QStringLiteral("w"), w / scale },
            { QStringLiteral("h"), h / scale },
            { QStringLiteral("data"),
                QStringLiteral("%1 %2 %3").arg(w).arg(h).arg(QString::fromLatin1(cover.toBase64())) },
            { QStringLiteral("words"), words },
        };
    }
    return { { QStringLiteral("width"), wide }, { QStringLiteral("height"), tall }, { QStringLiteral("rows"), rows } };
}

} // namespace app
