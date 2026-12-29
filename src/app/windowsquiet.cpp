// The Windows headers go first: Qt's keywords are macros.
#include <windows.h>
#include <objbase.h>

#include "windowsquiet.hpp"

#include <qcoreapplication.h>
#include <qdebug.h>
#include <qsettings.h>

namespace app {

namespace {

// Windows has no public API for this. The interface behind its own switch is
// used; where it is missing, only the shell's popups are silenced.
struct __declspec(uuid("6bff4732-81ec-4ffb-ae67-b6c1bc29631f")) IQuietHoursSettings : IUnknown {
    virtual HRESULT STDMETHODCALLTYPE get_UserSelectedProfile(PWSTR* value) = 0;
    virtual HRESULT STDMETHODCALLTYPE put_UserSelectedProfile(PCWSTR value) = 0;
};

constexpr wchar_t kQuiet[] = L"Microsoft.QuietHoursProfile.AlarmsOnly";
constexpr wchar_t kLoud[] = L"Microsoft.QuietHoursProfile.Unrestricted";

// Kept in the registry too, so that a run which was killed is made good.
constexpr auto kSilencedKey = "windowsBannersOff";

bool silencedByUs = false;
bool switchedOn = false; // the shell's own Do not disturb
bool standingIn = false; // for Explorer's desktop

void select(const wchar_t* profile) {
    CLSID id;
    IQuietHoursSettings* settings = nullptr;
    HRESULT result = CLSIDFromString(L"{f53321fa-34f8-4b7f-b9a3-361877cb94cf}", &id);
    if (SUCCEEDED(result))
        result = CoCreateInstance(id, nullptr, CLSCTX_LOCAL_SERVER, __uuidof(IQuietHoursSettings),
            reinterpret_cast<void**>(&settings));
    if (SUCCEEDED(result)) {
        result = settings->put_UserSelectedProfile(profile);
        settings->Release();
    }
    if (FAILED(result))
        qWarning() << "[Quiet] Windows' Do not disturb could not be set:" << Qt::hex << quint32(result);
}

// Only a change acts: a Do not disturb set in Windows itself is left alone
// while the shell has never wanted quiet.
void update() {
    // Without the shell there is nothing to turn it off again.
    static const bool connected = [] {
        QObject::connect(qApp, &QCoreApplication::aboutToQuit, qApp, [] {
            if (silencedByUs) {
                select(kLoud);
                QSettings().remove(QLatin1String(kSilencedKey));
            }
        });
        return true;
    }();
    Q_UNUSED(connected)

    const bool quiet = switchedOn || standingIn;
    if (quiet == silencedByUs)
        return;
    silencedByUs = quiet;
    select(quiet ? kQuiet : kLoud);
    if (quiet)
        QSettings().setValue(QLatin1String(kSilencedKey), true);
    else
        QSettings().remove(QLatin1String(kSilencedKey));
}

} // namespace

WindowsQuiet::WindowsQuiet(QQuickItem* parent)
    : QQuickItem(parent) {}

void WindowsQuiet::setQuiet(bool quiet) {
    if (m_quiet == quiet)
        return;
    m_quiet = quiet;
    switchedOn = quiet;
    update();
    emit quietChanged();
}

void silenceWindowsBanners(bool on) {
    // Left on by a run that was killed.
    if (!on && !silencedByUs && !switchedOn && QSettings().value(QLatin1String(kSilencedKey)).toBool()) {
        select(kLoud);
        QSettings().remove(QLatin1String(kSilencedKey));
    }
    standingIn = on;
    update();
}

} // namespace app
