// The Windows headers go first: Qt's keywords are macros.
#include <windows.h>
#include <d2d1.h>
#include <dwmapi.h>

#include <DispatcherQueue.h>
#include <windows.graphics.interop.h>
#include <windows.ui.composition.interop.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Graphics.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.Composition.Desktop.h>
#include <winrt/Windows.UI.Composition.h>

#include "backdropblur.hpp"

#include <optional>
#include <vector>

namespace app {

namespace comp = winrt::Windows::UI::Composition;

namespace {

constexpr wchar_t kClass[] = L"VaelestiaBlur";

// Turning "Transparency effects" off in Windows asks for no blur, anywhere.
bool effectsAllowed() {
    DWORD value = 1;
    DWORD size = sizeof(value);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
        L"EnableTransparency", RRF_RT_REG_DWORD, nullptr, &value, &size);
    return value != 0;
}

// One for the program, never destroyed: unloading order at exit is not ours.
comp::Compositor& compositor() {
    static std::optional<comp::Compositor>* instance = [] {
        if (!winrt::Windows::System::DispatcherQueue::GetForCurrentThread()) {
            static ABI::Windows::System::IDispatcherQueueController* controller = nullptr;
            const DispatcherQueueOptions options{ sizeof(DispatcherQueueOptions), DQTYPE_THREAD_CURRENT, DQTAT_COM_NONE };
            winrt::check_hresult(CreateDispatcherQueueController(options, &controller));
        }
        return new std::optional<comp::Compositor>(std::in_place);
    }();
    return **instance;
}

// How a Direct2D shape is handed to the compositor.
struct PathSource : winrt::implements<PathSource, winrt::Windows::Graphics::IGeometrySource2D,
                        ABI::Windows::Graphics::IGeometrySource2DInterop> {
    explicit PathSource(winrt::com_ptr<ID2D1Geometry> geometry)
        : m_geometry(std::move(geometry)) {}

    IFACEMETHODIMP GetGeometry(ID2D1Geometry** value) noexcept override {
        m_geometry.copy_to(value);
        return S_OK;
    }

    IFACEMETHODIMP TryGetGeometryUsingFactory(ID2D1Factory*, ID2D1Geometry** value) noexcept override {
        *value = nullptr;
        return E_NOTIMPL;
    }

private:
    winrt::com_ptr<ID2D1Geometry> m_geometry;
};

comp::CompositionPath pathOf(const QList<QPolygonF>& loops, double scale) {
    static ID2D1Factory* factory = [] {
        ID2D1Factory* made = nullptr;
        winrt::check_hresult(D2D1CreateFactory(D2D1_FACTORY_TYPE_MULTI_THREADED, &made));
        return made;
    }();
    winrt::com_ptr<ID2D1PathGeometry> path;
    winrt::check_hresult(factory->CreatePathGeometry(path.put()));
    winrt::com_ptr<ID2D1GeometrySink> sink;
    winrt::check_hresult(path->Open(sink.put()));
    sink->SetFillMode(D2D1_FILL_MODE_ALTERNATE);
    const auto at = [scale](const QPointF& point) {
        return D2D1::Point2F(static_cast<float>(point.x() * scale), static_cast<float>(point.y() * scale));
    };
    std::vector<D2D1_POINT_2F> points;
    for (const QPolygonF& loop : loops) {
        points.clear();
        for (const QPointF& point : loop)
            points.push_back(at(point));
        sink->BeginFigure(points.front(), D2D1_FIGURE_BEGIN_FILLED);
        sink->AddLines(points.data() + 1, static_cast<UINT32>(points.size() - 1));
        sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    }
    winrt::check_hresult(sink->Close());
    return comp::CompositionPath(winrt::make<PathSource>(path.as<ID2D1Geometry>()));
}

} // namespace

struct BackdropBlur::Glass {
    struct Shape {
        comp::SpriteVisual visual{ nullptr };
        comp::CompositionRoundedRectangleGeometry outline{ nullptr };
    };

    HWND window = nullptr;
    comp::Desktop::DesktopWindowTarget target{ nullptr };
    comp::ContainerVisual root{ nullptr };
    comp::CompositionBrush brush{ nullptr };
    std::vector<Shape> shapes;
    comp::SpriteVisual whole{ nullptr }; // clipped to the blobs' outline
    comp::CompositionPathGeometry outline{ nullptr };

    Glass() {
        static const bool registered = [] {
            WNDCLASSW type{};
            type.lpfnWndProc = &DefWindowProcW;
            type.hInstance = GetModuleHandleW(nullptr);
            type.lpszClassName = kClass;
            return RegisterClassW(&type) != 0;
        }();
        window = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP | WS_EX_LAYERED
                | WS_EX_TRANSPARENT,
            kClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, GetModuleHandleW(nullptr), nullptr);
        SetLayeredWindowAttributes(window, 0, 255, LWA_ALPHA);
        const BOOL yes = TRUE;
        DwmSetWindowAttribute(window, 17 /* DWMWA_USE_HOSTBACKDROPBRUSH */, &yes, sizeof(yes));

        auto interop = compositor().as<ABI::Windows::UI::Composition::Desktop::ICompositorDesktopInterop>();
        winrt::check_hresult(interop->CreateDesktopWindowTarget(window, false,
            reinterpret_cast<ABI::Windows::UI::Composition::Desktop::IDesktopWindowTarget**>(winrt::put_abi(target))));
        root = compositor().CreateContainerVisual();
        root.RelativeSizeAdjustment({ 1.0f, 1.0f });
        target.Root(root);
        brush = compositor().CreateHostBackdropBrush();
    }

    ~Glass() {
        shapes.clear();
        whole = nullptr;
        target = nullptr;
        if (window)
            DestroyWindow(window);
    }

    void trace(const QList<QPolygonF>& loops, double scale) {
        if (!whole) {
            whole = compositor().CreateSpriteVisual();
            whole.RelativeSizeAdjustment({ 1.0f, 1.0f });
            whole.Brush(brush);
            outline = compositor().CreatePathGeometry();
            whole.Clip(compositor().CreateGeometricClip(outline));
            root.Children().InsertAtTop(whole);
        }
        whole.IsVisible(!loops.isEmpty());
        if (!loops.isEmpty())
            outline.Path(pathOf(loops, scale));
    }

    void draw(const QVariantList& wanted, double scale) {
        size_t used = 0;
        for (const auto& entry : wanted) {
            const QVariantList values = entry.toList();
            if (values.size() < 5)
                continue;
            const auto at = [&](int i) { return static_cast<float>(values.at(i).toDouble() * scale); };
            if (used == shapes.size()) {
                Shape shape;
                shape.visual = compositor().CreateSpriteVisual();
                shape.visual.Brush(brush);
                shape.outline = compositor().CreateRoundedRectangleGeometry();
                shape.visual.Clip(compositor().CreateGeometricClip(shape.outline));
                root.Children().InsertAtTop(shape.visual);
                shapes.push_back(shape);
            }
            const Shape& shape = shapes[used++];
            const float radius = qMin(at(4), qMin(at(2), at(3)) / 2.0f);
            shape.visual.Offset({ at(0), at(1), 0.0f });
            shape.visual.Size({ at(2), at(3) });
            shape.outline.Size({ at(2), at(3) });
            shape.outline.CornerRadius({ radius, radius });
            shape.visual.IsVisible(true);
        }
        for (; used < shapes.size(); ++used)
            shapes[used].visual.IsVisible(false);
    }
};

BackdropBlur::BackdropBlur(QQuickItem* parent)
    : QQuickItem(parent) {
    m_order.setInterval(250);
    connect(&m_order, &QTimer::timeout, this, [this] {
        if (!m_glass || !m_window)
            return;
        // Is the blur still the next visible window below?
        HWND below = reinterpret_cast<HWND>(m_window->winId());
        do {
            below = GetWindow(below, GW_HWNDNEXT);
        } while (below && !IsWindowVisible(below));
        if (below != m_glass->window)
            place();
    });
}

BackdropBlur::~BackdropBlur() = default;

void BackdropBlur::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    refresh();
}

void BackdropBlur::setShapes(const QVariantList& shapes) {
    if (m_shapes == shapes)
        return;
    m_shapes = shapes;
    emit shapesChanged();
    refresh();
}

void BackdropBlur::setBlobs(caelestia::shell::blobs::BlobGroup* blobs) {
    if (m_blobs == blobs)
        return;
    if (m_blobs)
        m_blobs->disconnect(this);
    m_blobs = blobs;
    if (blobs)
        connect(blobs, &caelestia::shell::blobs::BlobGroup::laidOut, this, [this] {
            if (m_active)
                refresh();
        });
    refresh();
}

void BackdropBlur::itemChange(ItemChange change, const ItemChangeData& data) {
    if (change == ItemSceneChange)
        follow(data.window);
    QQuickItem::itemChange(change, data);
}

void BackdropBlur::follow(QQuickWindow* window) {
    if (m_window)
        m_window->disconnect(this);
    m_window = window;
    if (window) {
        connect(window, &QWindow::xChanged, this, &BackdropBlur::place);
        connect(window, &QWindow::yChanged, this, &BackdropBlur::place);
        connect(window, &QWindow::widthChanged, this, &BackdropBlur::place);
        connect(window, &QWindow::heightChanged, this, &BackdropBlur::place);
        connect(window, &QWindow::visibleChanged, this, &BackdropBlur::refresh);
    }
    refresh();
}

void BackdropBlur::refresh() {
    const bool wanted = m_active && m_window && m_window->isVisible() && (m_blobs || !m_shapes.isEmpty())
        && (m_glass || effectsAllowed());
    try {
        if (!wanted) {
            m_order.stop();
            m_glass.reset();
            return;
        }
        const bool fresh = !m_glass;
        if (fresh)
            m_glass = std::make_unique<Glass>();
        if (m_blobs)
            m_glass->trace(m_blobs->outline(), m_window->devicePixelRatio());
        else
            m_glass->draw(m_shapes, m_window->devicePixelRatio());
        if (fresh) {
            place();
            ShowWindow(m_glass->window, SW_SHOWNOACTIVATE);
            place(); // showing puts it on top
            m_order.start();
        }
    } catch (const winrt::hresult_error& error) {
        qWarning() << "[Blur] not available:" << QString::fromWCharArray(error.message().c_str());
        m_order.stop();
        m_glass.reset();
        m_active = false;
    }
}

void BackdropBlur::place() {
    if (!m_glass || !m_window)
        return;
    const HWND above = reinterpret_cast<HWND>(m_window->winId());
    RECT area{};
    if (!GetWindowRect(above, &area))
        return;
    // Going just under a window on top of all others puts this one up there too.
    SetWindowPos(m_glass->window, above, area.left, area.top, area.right - area.left, area.bottom - area.top,
        SWP_NOACTIVATE);
}

} // namespace app
