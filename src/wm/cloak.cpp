#include "cloak.hpp"

#include <objbase.h>
#include <inspectable.h>
#include <servprov.h>

namespace wm {

namespace {

// Explorer's own interfaces, which the Windows SDK does not describe: the order
// of their methods as in github.com/Ciantic/AltTabAccessor and
// github.com/MScholtes/VirtualDesktop (both MIT). Only what is used is named.
struct IApplicationView : IInspectable {
    virtual HRESULT STDMETHODCALLTYPE SetFocus() = 0;
    virtual HRESULT STDMETHODCALLTYPE SwitchTo() = 0;
    virtual HRESULT STDMETHODCALLTYPE TryInvokeBack(void* callback) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetThumbnailWindow(HWND* window) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetMonitor(void** monitor) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetVisibility(int* visibility) = 0;
    virtual HRESULT STDMETHODCALLTYPE SetCloak(UINT type, int flags) = 0;
};

struct IApplicationViewCollection : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE GetViews(void** views) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByZOrder(void** views) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewsByAppUserModelId(PCWSTR id, void** views) = 0;
    virtual HRESULT STDMETHODCALLTYPE GetViewForHwnd(HWND window, IApplicationView** view) = 0;
};

constexpr GUID kImmersiveShell{ 0xC2F03A33, 0x21F5, 0x47FA, { 0xB4, 0xBB, 0x15, 0x63, 0x62, 0xA2, 0xF2, 0x39 } };
constexpr GUID kViewCollection{ 0x1841C6D7, 0x4F9D, 0x42C0, { 0xAF, 0x41, 0x87, 0x47, 0x53, 0x8F, 0x10, 0xE5 } };

// The values Windows uses for virtual desktops.
constexpr UINT kCloakType = 1;
constexpr int kCloak = 2;
constexpr int kUncloak = 0;

// Belongs to the thread that asked for it: every caller is on the same one.
IApplicationViewCollection* views = nullptr;

bool connect() {
    // Already done for the shell's interface thread; the guard has not.
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    IServiceProvider* provider = nullptr;
    if (FAILED(CoCreateInstance(kImmersiveShell, nullptr, CLSCTX_LOCAL_SERVER, __uuidof(IServiceProvider),
            reinterpret_cast<void**>(&provider))))
        return false;
    const HRESULT result = provider->QueryService(kViewCollection, kViewCollection, reinterpret_cast<void**>(&views));
    provider->Release();
    return SUCCEEDED(result) && views;
}

} // namespace

bool setCloaked(HWND window, bool cloaked) {
    // A second go, as the connection is lost when Explorer restarts.
    for (int attempt = 0; attempt < 2; ++attempt) {
        if (!views && !connect())
            return false;
        IApplicationView* view = nullptr;
        HRESULT result = views->GetViewForHwnd(window, &view);
        if (SUCCEEDED(result) && view) {
            result = view->SetCloak(kCloakType, cloaked ? kCloak : kUncloak);
            view->Release();
        }
        if (SUCCEEDED(result))
            return true;
        if (HRESULT_FACILITY(result) != FACILITY_RPC && HRESULT_FACILITY(result) != FACILITY_WIN32)
            return false; // no view for it: not a window Explorer looks after
        views->Release();
        views = nullptr;
    }
    return false;
}

} // namespace wm
