// Caelestia Windows shell host.
// - Per-Monitor V2 DPI awareness before QGuiApplication
// - root:/ URL interceptor (upstream's shell directory) -> the program's folder
// - image://icon/ provider backed by the Windows icon theme store
// - a log file, one running copy and the tray icon (app/tray.hpp)
#include <qcoreapplication.h>
#include <qdatetime.h>
#include <qdir.h>
#include <qendian.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qfontdatabase.h>
#include <qimage.h>
#include <qguiapplication.h>
#include <qloggingcategory.h>
#include <qmimedatabase.h>
#include <qmutex.h>
#include <qnetworkinformation.h>
#include <qquickimageprovider.h>
#include <qquickstyle.h>
#include <qquickwindow.h>
#include <qqmlabstracturlinterceptor.h>
#include <qqmlapplicationengine.h>
#include <qqmlcontext.h>
#include <qscreen.h>
#include <qsgrendererinterface.h>
#include <qstandardpaths.h>
#include <qtimer.h>

#include "app/backdropblur.hpp"
#include "app/desktop.hpp"
#include "app/setup.hpp"
#include "app/thumbnails.hpp"
#include "app/tray.hpp"
#include "app/updates.hpp"
#include "core/toaster.hpp"
#include "app/windowsquiet.hpp"
#include "app/windowsstate.hpp"
#include "quickshell/desktopentries.hpp"

#include <windows.h>
#include <dxgi.h>
#include <shellapi.h>
#include <shellscalingapi.h>

#include <cstring>
#include <memory>
#include <vector>

using Qt::StringLiterals::operator""_s;

namespace {

// Maps root:/... URLs (the config's default pictures and GIFs) to the files next
// to the program. They must be real files: C++ loaders open them too.
class RootUrlInterceptor : public QQmlAbstractUrlInterceptor {
public:
    QUrl intercept(const QUrl& url, QQmlAbstractUrlInterceptor::DataType type) override {
        Q_UNUSED(type);
        if (url.scheme() == u"root")
            return QUrl::fromLocalFile(QCoreApplication::applicationDirPath() + url.path());
        // A Windows path used as a url ("C:/...") parses as scheme "c".
        if (url.scheme().size() == 1)
            return QUrl::fromLocalFile(url.toString(QUrl::PreferLocalFile));
        return url;
    }
};

// Icon of a program or shortcut as Explorer shows it; image files load directly.
QPixmap fileIcon(const QString& path, const QSize& requestedSize) {
    QImage image(path);
    if (image.isNull()) {
        SHFILEINFOW info{};
        const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
        if (SHGetFileInfoW(native.c_str(), 0, &info, sizeof(info), SHGFI_ICON | SHGFI_LARGEICON) && info.hIcon) {
            image = QImage::fromHICON(info.hIcon);
            DestroyIcon(info.hIcon);
        }
    }
    if (!image.isNull() && !requestedSize.isEmpty())
        image = image.scaled(requestedSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    return QPixmap::fromImage(image);
}

class IconImageProvider : public QQuickImageProvider {
public:
    IconImageProvider()
        : QQuickImageProvider(QQuickImageProvider::Pixmap) {}

    QPixmap requestPixmap(const QString& id, QSize* size, const QSize& requestedSize) override {
        QString name = id;
        QString fallback;
        const int query = name.indexOf(u'?');
        if (query >= 0) {
            const QString params = name.mid(query + 1);
            name = name.left(query);
            if (params.startsWith(u"fallback="_s))
                fallback = params.mid(9);
        }

        const QSize wanted = requestedSize.isEmpty() ? QSize(32, 32) : requestedSize;
        const QImage app = qs::shim::shellAppIcon(name, qMax(wanted.width(), wanted.height()));
        QPixmap pixmap = !app.isNull() ? QPixmap::fromImage(app.scaled(wanted, Qt::KeepAspectRatio, Qt::SmoothTransformation))
            : QFileInfo(name).isAbsolute() ? fileIcon(name, requestedSize)
                                           : QIcon::fromTheme(name).pixmap(wanted);
        if (pixmap.isNull() && !fallback.isEmpty())
            pixmap = QIcon::fromTheme(fallback).pixmap(requestedSize.isEmpty() ? QSize(32, 32) : requestedSize);

        if (pixmap.isNull()) {
            pixmap = QPixmap(requestedSize.isEmpty() ? QSize(32, 32) : requestedSize);
            pixmap.fill(Qt::transparent);
        }

        if (size)
            *size = pixmap.size();
        return pixmap;
    }
};

// A windowed program has nowhere to print to; keep the last run's messages in
// shell.log next to the hotkeys file.
void logToFile() {
    if (qEnvironmentVariableIsSet("QT_FORCE_STDERR_LOGGING"))
        return; // a developer is reading the messages (tools\run.ps1)
    const QString directory = QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation);
    QDir().mkpath(directory);
    static QFile file(directory + u"/shell.log"_s);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    qInstallMessageHandler([](QtMsgType type, const QMessageLogContext& context, const QString& message) {
        const QString line = QDateTime::currentDateTime().toString(Qt::ISODate) + u' '
            + qFormatLogMessage(type, context, message) + u'\n';
        static QMutex mutex;
        const QMutexLocker lock(&mutex);
        file.write(line.toUtf8());
        file.flush();
    });
}

// The graphics chip the primary screen is plugged into. DXGI is no use for this:
// on a laptop with two it lists the screen under the chip it prefers.
bool displayAdapter(LUID& adapter) {
    UINT32 pathCount = 0;
    UINT32 modeCount = 0;
    if (GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &pathCount, &modeCount) != ERROR_SUCCESS)
        return false;
    std::vector<DISPLAYCONFIG_PATH_INFO> paths(pathCount);
    std::vector<DISPLAYCONFIG_MODE_INFO> modes(modeCount);
    if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &pathCount, paths.data(), &modeCount, modes.data(), nullptr)
        != ERROR_SUCCESS)
        return false;
    for (UINT32 i = 0; i < pathCount; ++i) {
        const UINT32 mode = paths[i].sourceInfo.modeInfoIdx;
        // The primary screen is the one with the desktop's origin.
        if (mode < modeCount && modes[mode].sourceMode.position.x == 0 && modes[mode].sourceMode.position.y == 0) {
            adapter = paths[i].sourceInfo.adapterId;
            return true;
        }
    }
    return false;
}

// Renders on that chip. Left to itself Qt takes the first one listed, which on a
// laptop can be the powerful one: every frame is then copied across to the other
// to be shown, and each of the shell's windows costs hundreds of megabytes and
// dozens of threads more. Setting QT_D3D_ADAPTER_INDEX overrides this.
void preferDisplayAdapter() {
    LUID wanted{};
    IDXGIFactory1* factory = nullptr;
    if (qEnvironmentVariableIsSet("QT_D3D_ADAPTER_INDEX") || !displayAdapter(wanted)
        || FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))))
        return;
    IDXGIAdapter1* adapter = nullptr;
    for (UINT i = 0; factory->EnumAdapters1(i, &adapter) == S_OK; ++i) {
        DXGI_ADAPTER_DESC1 description{};
        const bool match = SUCCEEDED(adapter->GetDesc1(&description))
            && description.AdapterLuid.LowPart == wanted.LowPart && description.AdapterLuid.HighPart == wanted.HighPart;
        adapter->Release();
        if (match) {
            qputenv("QT_D3D_ADAPTER_INDEX", QByteArray::number(i));
            break;
        }
    }
    factory->Release();
}

// Cuts a variable font's list of named styles ("Thin", "Bold Italic", ...) down
// to those with `value` on the axis `tag`. Nothing else of the font changes.
void keepStyles(uchar* font, qint64 size, const char* tag, int value) {
    const auto two = [font](qint64 at) { return qFromBigEndian<quint16>(font + at); };
    const auto four = [font](qint64 at) { return qFromBigEndian<quint32>(font + at); };
    if (size < 12)
        return;
    qint64 table = 0; // 'fvar', where the axes and named styles are
    for (int i = 0; i < two(4) && 28 + 16 * i <= size; ++i) {
        if (std::memcmp(font + 12 + 16 * i, "fvar", 4) == 0)
            table = four(20 + 16 * i);
    }
    if (!table || table + 16 > size)
        return;
    const qint64 axes = table + two(table + 4);
    const int axisCount = two(table + 8), axisSize = two(table + 10);
    const int count = two(table + 12), each = two(table + 14);
    const qint64 styles = axes + qint64(axisCount) * axisSize;
    if (styles + qint64(count) * each > size || each < 4 + 4 * axisCount)
        return;
    int axis = -1;
    for (int i = 0; i < axisCount; ++i) {
        if (std::memcmp(font + axes + qint64(i) * axisSize, tag, 4) == 0)
            axis = i;
    }
    if (axis < 0)
        return;
    int kept = 0;
    for (int i = 0; i < count; ++i) {
        const qint64 style = styles + qint64(i) * each;
        if (static_cast<qint32>(four(style + 4 + 4 * axis)) != value * 65536)
            continue;
        if (kept != i)
            std::memcpy(font + styles + qint64(kept) * each, font + style, each);
        ++kept;
    }
    if (kept)
        qToBigEndian<quint16>(static_cast<quint16>(kept), font + table + 12);
}

// Loads a font of assets/. Qt holds a whole copy of a variable font for each
// named style in it, some 200 MB for the two big ones here, so `keepStyles` can
// cut their lists down. The file is read where it lies (changed pages only are
// copied), or from inside the program if it is not there.
void addFont(const QString& name, const char* tag = nullptr, int value = 0) {
    static std::vector<std::unique_ptr<QFile>> mapped; // read for as long as the program runs
    auto file = std::make_unique<QFile>(QCoreApplication::applicationDirPath() + u"/assets/"_s + name);
    uchar* bytes = file->open(QIODevice::ReadOnly) ? file->map(0, file->size(), QFileDevice::MapPrivateOption) : nullptr;
    QByteArray data;
    if (bytes) {
        if (tag)
            keepStyles(bytes, file->size(), tag, value);
        data = QByteArray::fromRawData(reinterpret_cast<const char*>(bytes), file->size());
        mapped.push_back(std::move(file));
    } else {
        QFile inside(u":/assets/"_s + name);
        if (inside.open(QIODevice::ReadOnly))
            data = inside.readAll();
        if (tag)
            keepStyles(reinterpret_cast<uchar*>(data.data()), data.size(), tag, value);
    }
    if (data.isEmpty() || QFontDatabase::addApplicationFontFromData(data) < 0)
        qWarning() << "[Shell] Could not load font" << name;
}

// Fonts, for the shell and its installer alike.
void setUpText() {
    // For text without a font of the theme's (src/config/font.cpp has those).
    QFont base = QGuiApplication::font();
    base.setHintingPreference(QFont::PreferNoHinting);
    QGuiApplication::setFont(base);
    // Upstream names fonts the way fontconfig matches them; Windows wants the
    // exact family name, and has no Nerd Font of its own.
    QFont::insertSubstitution(u"GoogleSansFlex"_s, u"Google Sans Flex"_s);
    QFont::insertSubstitutions(u"CaskaydiaCove NF"_s, { u"Cascadia Code NF"_s, u"Cascadia Mono"_s, u"Consolas"_s });

    // Upstream expects these as installed system fonts. Weights are set on the
    // fonts' own weight axis, so few named styles are needed: Bold for the icons
    // (Qt would fake it otherwise), and the upright ones for the text (italic
    // comes out the same without its own).
    addFont(u"fonts/MaterialSymbolsRounded-FILL,GRAD,opsz,wght.ttf"_s, "wght", 700);
    addFont(u"fonts/Rubik-VariableFont_wght.ttf"_s);
    addFont(u"google-sans-flex/GoogleSansFlex-VariableFont_GRAD,ROND,opsz,slnt,wdth,wght.ttf"_s, "slnt", 0);
}
} // namespace

int main(int argc, char* argv[]) {
    qputenv("QT_QUICK_FLICKABLE_WHEEL_DECELERATION", "10000");
    // The shell's windows are see-through: colour fringes on large text, which
    // Qt would draw for an opaque one, look like a poor picture there.
    qputenv("QSG_DISTANCEFIELD_ANTIALIASING", "gray");
    preferDisplayAdapter();

    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QGuiApplication app(argc, argv);
    app.setOrganizationName(u"Caelestia"_s);
    app.setOrganizationDomain(u"caelestia.dev"_s);
    app.setApplicationName(u"Caelestia Shell (Windows)"_s);
    app.setApplicationVersion(QStringLiteral(CAELESTIA_VERSION));

    // The installer and uninstaller are this program too (src/app/setup.cpp).
    const bool uninstalling = app.arguments().contains(u"--uninstall"_s);
    if (uninstalling || app.arguments().contains(u"--setup"_s)) {
        setUpText();
        return app::runSetup(app, uninstalling);
    }

    // Test runs close themselves and may run beside the real shell.
    const bool testRun = app.arguments().contains(u"--auto-close"_s);
    const qsizetype call = app.arguments().indexOf(u"--call"_s);
    const QString command = call >= 0 && call + 1 < app.arguments().size() ? app.arguments().at(call + 1) : QString();
    if (!testRun && !app::claimSingleInstance(command, app.arguments().contains(u"--restart"_s)))
        return 0;
    logToFile();
    qInfo() << "[Shell] graphics adapter" << qEnvironmentVariable("QT_D3D_ADAPTER_INDEX", u"(default)"_s);
    app::applySettings();
    // Test runs leave the desktop as they found it.
    if (!testRun) {
        qputenv("CAELESTIA_TRAY_HOST", "1");
        // The guide comes up by itself for someone who has not had it.
        qputenv("VAELESTIA_OFFER_GUIDE", "1");
    }

    QQuickStyle::setStyle(u"Basic"_s);
    setUpText();

    // The shell only sees a file appear (the colour scheme, say) in a folder
    // that exists when it starts.
    QDir().mkpath(QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/caelestia/wallpaper"_s);

    RootUrlInterceptor interceptor;
    QQmlApplicationEngine engine;
    engine.addUrlInterceptor(&interceptor);
    engine.addImageProvider(u"icon"_s, new IconImageProvider);
    engine.addImageProvider(u"thumb"_s, new app::ThumbnailProvider);

    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed, &app,
        []() {
            qCritical() << "[Shell] QML object creation failed";
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection);

    qmlRegisterType<app::BackdropBlur>("Vaelestia", 1, 0, "BackdropBlur");
    qmlRegisterType<app::WindowsQuiet>("Vaelestia", 1, 0, "WindowsQuiet");
    qmlRegisterType<app::KeyboardLayouts>("Vaelestia", 1, 0, "KeyboardLayouts");
    qmlRegisterType<app::SleepSetting>("Vaelestia", 1, 0, "SleepSetting");
    // One for the whole program: a download goes on when its page is closed.
    auto* updates = new app::Updates(QString::fromUtf16(app::kUpdateRepository), app.applicationVersion(),
        QStandardPaths::writableLocation(QStandardPaths::DownloadLocation), u"https://api.github.com"_s,
        u"https://github.com"_s, &app);
    qmlRegisterSingletonInstance("Vaelestia", 1, 0, "Updates", updates);
    qmlRegisterSingletonInstance("Vaelestia", 1, 0, "Desktop", app::Desktop::instance());
    QObject::connect(updates, &app::Updates::found, &app, [](const QString& version) {
        namespace shell = caelestia::shell;
        shell::Toaster::instance()->toast(u"Update available"_s, u"Version %1 is in Settings > Updates"_s.arg(version),
            u"system_update"_s, shell::Toast::Type::Info, 15000);
    });
    if (!testRun)
        updates->watch();
    app::writeKeyboardNames();
    engine.load(QUrl(u"qrc:/qt/qml/qs/shell.qml"_s));
    if (engine.rootObjects().isEmpty())
        return -1;
    // The desktop's widgets and menu, which upstream has no place for.
    engine.load(QUrl(u"qrc:/qt/qml/qs/modules/widgets/Widgets.qml"_s));
    engine.load(QUrl(u"qrc:/qt/qml/qs/modules/guide/GuideHost.qml"_s));

    qInfo() << "[Shell] Caelestia Windows shell started (Qt" << QT_VERSION_STR << ")";

    // Development aid: `--grab <dir>` saves what each shell window renders.
    const qsizetype grab = app.arguments().indexOf(u"--grab"_s);
    if (grab >= 0 && grab + 1 < app.arguments().size()) {
        const QString dir = app.arguments().at(grab + 1);
        QTimer::singleShot(4000, &app, [dir] {
            QDir().mkpath(dir);
            int index = 0;
            for (auto* window : QGuiApplication::allWindows()) {
                auto* quick = qobject_cast<QQuickWindow*>(window);
                if (!quick || !quick->isVisible())
                    continue;
                const QRect area = quick->geometry();
                const QString file = u"%1/%2-%3.png"_s.arg(dir).arg(index++).arg(quick->title());
                const bool saved = quick->grabWindow().save(file);
                qInfo() << "[Shell] grab" << file << area << (saved ? "saved" : "FAILED");
            }
        });
    }

    if (!testRun) {
        app::installTray();
        app::applyDesktopSettings();
    }

    // `--call target.function[:argument]` invokes an IpcHandler function, here
    // or (above) in the copy that is already running.
    if (!command.isEmpty())
        QTimer::singleShot(1500, &app, [command] { app::invoke(command); });

    if (testRun) {
        QTimer::singleShot(grab >= 0 ? 6000 : 3000, &app, [&app] { app.quit(); });
    }

    return app.exec();
}
