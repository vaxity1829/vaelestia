// The Windows headers go first: Qt's keywords are macros.
#include <windows.h>
#include <powrprof.h>

#include "windowsstate.hpp"

#include "services/typinglayout.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qlocale.h>
#include <qsettings.h>
#include <qstandardpaths.h>

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

constexpr auto kMirrorKey = u"keepAwakeFromWindows";
constexpr auto kLayoutKeys
    = u"HKEY_LOCAL_MACHINE\\SYSTEM\\CurrentControlSet\\Control\\Keyboard Layouts";

QList<HKL> installed() {
    QList<HKL> layouts(GetKeyboardLayoutList(0, nullptr));
    layouts.resize(GetKeyboardLayoutList(static_cast<int>(layouts.size()), layouts.data()));
    return layouts;
}

QLocale localeOf(HKL layout) {
    const auto language = static_cast<LANGID>(LOWORD(reinterpret_cast<quintptr>(layout)));
    wchar_t name[LOCALE_NAME_MAX_LENGTH]{};
    LCIDToLocaleName(MAKELCID(language, SORT_DEFAULT), name, LOCALE_NAME_MAX_LENGTH, 0);
    return QLocale(QString::fromWCharArray(name));
}

// "US", "Thai Kedmanee": what Windows calls the layout itself.
QString layoutName(HKL layout) {
    const auto device = static_cast<quint16>(HIWORD(reinterpret_cast<quintptr>(layout)));
    QSettings keys(QString::fromUtf16(kLayoutKeys), QSettings::NativeFormat);
    QString key = u"%1"_s.arg(device, 8, 16, u'0');
    // A variant of a language (US International, say) is known by a number of
    // its own instead.
    if ((device & 0xF000) == 0xF000) {
        const QString id = u"%1"_s.arg(device & 0x0FFF, 4, 16, u'0');
        for (const QString& entry : keys.childGroups()) {
            if (keys.value(entry + u"/Layout Id"_s).toString().compare(id, Qt::CaseInsensitive) == 0) {
                key = entry;
                break;
            }
        }
    }
    return keys.value(key + u"/Layout Text"_s).toString();
}

// The window the keys are going to, which is where the layout lives.
HWND typingInto() {
    const HWND front = GetForegroundWindow();
    if (!front)
        return nullptr;
    GUITHREADINFO info{};
    info.cbSize = sizeof(info);
    if (GetGUIThreadInfo(GetWindowThreadProcessId(front, nullptr), &info) && info.hwndFocus)
        return info.hwndFocus;
    return front;
}

bool neverSleeps() {
    constexpr GUID sleepGroup{ 0x238C9FA8, 0x0AAD, 0x41ED, { 0x83, 0xF4, 0x97, 0xBE, 0x24, 0x2C, 0x8F, 0x20 } };
    constexpr GUID standbyAfter{ 0x29F6C1DB, 0x86DA, 0x48C5, { 0x9F, 0xDB, 0xF2, 0xB6, 0x7B, 0x1F, 0x44, 0xDA } };
    SYSTEM_POWER_STATUS power{};
    const bool mains = !GetSystemPowerStatus(&power) || power.ACLineStatus != 0;
    GUID* scheme = nullptr;
    if (PowerGetActiveScheme(nullptr, &scheme) != ERROR_SUCCESS)
        return false;
    DWORD seconds = 0;
    const auto read = mains ? &PowerReadACValueIndex : &PowerReadDCValueIndex;
    const bool known = read(nullptr, scheme, &sleepGroup, &standbyAfter, &seconds) == ERROR_SUCCESS;
    LocalFree(scheme);
    return known && seconds == 0;
}

} // namespace

KeyboardLayouts::KeyboardLayouts(QObject* parent)
    : QObject(parent) {
    connect(&m_timer, &QTimer::timeout, this, &KeyboardLayouts::refresh);
    m_timer.start(300);
    refresh();
}

void KeyboardLayouts::refresh() {
    const QList<HKL> layouts = installed();
    QList<quintptr> handles;
    for (const HKL layout : layouts)
        handles.append(reinterpret_cast<quintptr>(layout));

    int active = m_active;
    if (const auto current = reinterpret_cast<quintptr>(caelestia::shell::services::typingLayout()))
        active = static_cast<int>(handles.indexOf(current));
    if (handles == m_handles && active == m_active)
        return;

    if (handles != m_handles) {
        m_handles = handles;
        m_layouts.clear();
        for (const HKL layout : layouts) {
            const QLocale locale = localeOf(layout);
            const QString code = locale.name().section(u'_', 0, 0).toUpper();
            const QString language = QLocale::languageToString(locale.language());
            const QString name = layoutName(layout);
            m_layouts.append(QVariantMap{ { u"code"_s, code },
                { u"label"_s, u"%1 - %2 (%3)"_s.arg(code, language, name.isEmpty() ? code : name) } });
        }
    }
    m_active = active;
    emit changed();
}

void KeyboardLayouts::switchTo(int index) {
    const HWND window = typingInto();
    if (!window || index < 0 || index >= m_handles.size())
        return;
    PostMessageW(window, WM_INPUTLANGCHANGEREQUEST, 0, static_cast<LPARAM>(m_handles.at(index)));
    QTimer::singleShot(100, this, &KeyboardLayouts::refresh);
}

SleepSetting::SleepSetting(QObject* parent)
    : QObject(parent)
    , m_never(neverSleeps())
    , m_mirrored(QSettings().value(QString::fromUtf16(kMirrorKey), false).toBool()) {
    connect(&m_timer, &QTimer::timeout, this, &SleepSetting::poll);
    m_timer.start(2000);
}

void SleepSetting::setMirrored(bool mirrored) {
    if (m_mirrored == mirrored)
        return;
    m_mirrored = mirrored;
    QSettings().setValue(QString::fromUtf16(kMirrorKey), mirrored);
    emit mirroredChanged();
}

void SleepSetting::poll() {
    const bool never = neverSleeps();
    if (m_never == never)
        return;
    m_never = never;
    emit neverChanged();
}

void writeKeyboardNames() {
    QByteArray list = "! layout\n";
    const auto add = [&list](const QLocale& locale) {
        list += "  " + locale.name().section(u'_', 0, 0).toLatin1().leftJustified(16) + ' '
            + QLocale::languageToString(locale.language()).toLatin1() + '\n';
    };
    // The list is read once, so it has every language there is, for one added
    // while the shell runs; the installed ones come last and so decide.
    for (int language = QLocale::C + 1; language <= QLocale::LastLanguage; ++language) {
        const QLocale locale{ static_cast<QLocale::Language>(language) };
        if (locale.language() == language)
            add(locale);
    }
    for (const HKL layout : installed())
        add(localeOf(layout));
    list += '\n';

    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(folder);
    const QString path = folder + u"/keyboard-layouts.lst"_s;
    QFile file(path);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate) && file.write(list) == list.size())
        qputenv("CAELESTIA_XKB_RULES_PATH", QDir::toNativeSeparators(path).toLocal8Bit());
}

} // namespace app
