#include "media.hpp"

#include <qcoreapplication.h>

#include <algorithm>
#include <atomic>
#include <thread>

#include <windows.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <wbemidl.h>

namespace app {

namespace {

std::thread brightnessThread;
std::atomic<bool> stopping = false;

// The default output's volume control, or null. Release it after use.
IAudioEndpointVolume* outputVolume() {
    IMMDeviceEnumerator* devices = nullptr;
    if (FAILED(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
            reinterpret_cast<void**>(&devices))))
        return nullptr;
    IAudioEndpointVolume* volume = nullptr;
    IMMDevice* device = nullptr;
    if (SUCCEEDED(devices->GetDefaultAudioEndpoint(eRender, eConsole, &device))) {
        device->Activate(__uuidof(IAudioEndpointVolume), CLSCTX_ALL, nullptr, reinterpret_cast<void**>(&volume));
        device->Release();
    }
    devices->Release();
    return volume;
}

// Waits for WMI's brightness events; only laptop panels raise them.
void listen(const std::function<void(double)>& changed) {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED)))
        return;
    IWbemLocator* locator = nullptr;
    IWbemServices* services = nullptr;
    IEnumWbemClassObject* events = nullptr;
    BSTR space = SysAllocString(L"ROOT\\WMI");
    BSTR language = SysAllocString(L"WQL");
    BSTR query = SysAllocString(L"SELECT * FROM WmiMonitorBrightnessEvent");
    if (SUCCEEDED(CoCreateInstance(__uuidof(WbemLocator), nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWbemLocator),
            reinterpret_cast<void**>(&locator)))
        && SUCCEEDED(locator->ConnectServer(space, nullptr, nullptr, nullptr, 0, nullptr, nullptr, &services))
        && SUCCEEDED(CoSetProxyBlanket(services, RPC_C_AUTHN_WINNT, RPC_C_AUTHZ_NONE, nullptr, RPC_C_AUTHN_LEVEL_CALL,
            RPC_C_IMP_LEVEL_IMPERSONATE, nullptr, EOAC_NONE))
        && SUCCEEDED(services->ExecNotificationQuery(
            language, query, WBEM_FLAG_FORWARD_ONLY | WBEM_FLAG_RETURN_IMMEDIATELY, nullptr, &events))) {
        while (!stopping) {
            IWbemClassObject* event = nullptr;
            ULONG count = 0;
            const HRESULT result = events->Next(500, 1, &event, &count);
            if (FAILED(result))
                break;
            if (!count || !event)
                continue;
            VARIANT value;
            VariantInit(&value);
            if (SUCCEEDED(event->Get(L"Brightness", 0, &value, nullptr, nullptr))) {
                const double level = value.bVal / 100.0;
                QMetaObject::invokeMethod(qApp, [changed, level] { changed(level); }, Qt::QueuedConnection);
            }
            VariantClear(&value);
            event->Release();
        }
    }
    if (events)
        events->Release();
    if (services)
        services->Release();
    if (locator)
        locator->Release();
    SysFreeString(space);
    SysFreeString(language);
    SysFreeString(query);
    CoUninitialize();
}

} // namespace

void changeVolume(int direction) {
    IAudioEndpointVolume* volume = outputVolume();
    if (!volume)
        return;
    float level = 0;
    if (SUCCEEDED(volume->GetMasterVolumeLevelScalar(&level))) {
        // Windows' own step, on a whole per cent so repeats stay even.
        const float wanted = std::clamp((qRound(level * 100) + direction * 2) / 100.0f, 0.0f, 1.0f);
        volume->SetMute(FALSE, nullptr);
        volume->SetMasterVolumeLevelScalar(wanted, nullptr);
    }
    volume->Release();
}

void toggleMute() {
    IAudioEndpointVolume* volume = outputVolume();
    if (!volume)
        return;
    BOOL muted = FALSE;
    if (SUCCEEDED(volume->GetMute(&muted)))
        volume->SetMute(!muted, nullptr);
    volume->Release();
}

void watchBrightness(std::function<void(double)> changed) {
    if (brightnessThread.joinable())
        return;
    stopping = false;
    brightnessThread = std::thread([changed = std::move(changed)] { listen(changed); });
}

void stopWatchingBrightness() {
    stopping = true;
    if (brightnessThread.joinable())
        brightnessThread.join();
}

} // namespace app
