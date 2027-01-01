#include "quickshell.hpp"

#include <qcoreapplication.h>
#include <qclipboard.h>
#include <qdir.h>
#include <qdiriterator.h>
#include <qfileinfo.h>
#include <qguiapplication.h>
#include <qicon.h>
#include <qprocess.h>
#include <qstandardpaths.h>

#include "wm/handover.hpp"

namespace qs::shim {

using Qt::StringLiterals::operator""_s;

Quickshell::Quickshell(QObject* parent)
    : QObject(parent) {
    refreshScreens();
    if (auto* app = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        connect(app, &QGuiApplication::screenAdded, this, &Quickshell::refreshScreens);
        connect(app, &QGuiApplication::screenRemoved, this, &Quickshell::refreshScreens);
    }
}

Quickshell* Quickshell::create(QQmlEngine* engine, QJSEngine* jsEngine) {
    Q_UNUSED(jsEngine);
    auto* instance = new Quickshell(engine);
    QQmlEngine::setObjectOwnership(instance, QQmlEngine::CppOwnership);
    return instance;
}

void Quickshell::refreshScreens() {
    m_screens.clear();
    for (auto* screen : QGuiApplication::screens())
        m_screens.append(QVariant::fromValue(ShellScreen::wrap(screen)));
    emit screensChanged();
}

QVariantList Quickshell::screens() const {
    return m_screens;
}

qint64 Quickshell::processId() const {
    return QCoreApplication::applicationPid();
}

// As upstream, a plain directory path: assets/ is copied next to the program, so
// QML, image decoders and file readers can all open what is in it.
QString Quickshell::shellDir() const {
    return QCoreApplication::applicationDirPath();
}

QString Quickshell::clipboardText() const {
    return QGuiApplication::clipboard()->text();
}

void Quickshell::setClipboardText(const QString& text) {
    QGuiApplication::clipboard()->setText(text);
    emit clipboardTextChanged();
}

QString Quickshell::env(const QString& name) {
    const QString value = qEnvironmentVariable(name.toUtf8().constData());
    if (!value.isEmpty())
        return value;

    // Variables upstream relies on that Windows does not set. Answered here, not
    // exported, so programs launched from the shell do not inherit them.
    using Paths = QStandardPaths;
    if (name == u"HOME"_s)
        return QDir::homePath();
    if (name == u"USER"_s)
        return qEnvironmentVariable("USERNAME");
    if (name == u"XDG_CONFIG_HOME"_s)
        return Paths::writableLocation(Paths::GenericConfigLocation); // where the C++ config lives
    if (name == u"XDG_STATE_HOME"_s)
        return Paths::writableLocation(Paths::GenericStateLocation);
    if (name == u"XDG_CACHE_HOME"_s)
        return Paths::writableLocation(Paths::GenericCacheLocation);
    if (name == u"XDG_DATA_HOME"_s)
        return Paths::writableLocation(Paths::GenericDataLocation);
    if (name == u"XDG_PICTURES_DIR"_s)
        return Paths::writableLocation(Paths::PicturesLocation);
    if (name == u"XDG_VIDEOS_DIR"_s)
        return Paths::writableLocation(Paths::MoviesLocation);
    return {};
}

QString Quickshell::shellPath(const QString& path) {
    // Upstream's shell.qml loads the text font from this file. main() has loaded
    // it already, and a second copy of it takes some 70 MB.
    if (path.startsWith(u"assets/google-sans-flex/"_s))
        return {};
    return QCoreApplication::applicationDirPath() + u'/' + path;
}

bool Quickshell::execDetached(const QVariant& command) {
    QVariant list = command;
    QString workingDirectory;
    if (command.typeId() == QMetaType::QVariantMap) {
        const auto map = command.toMap();
        list = map.value(u"command"_s);
        workingDirectory = map.value(u"workingDirectory"_s).toString();
    }

    QStringList args;
    if (list.canConvert<QVariantList>()) {
        for (const auto& arg : list.toList())
            args.append(arg.toString());
    } else {
        args.append(list.toString());
    }
    if (args.isEmpty() || args.first().isEmpty())
        return false;
    // Upstream copies with Wayland's wl-copy.
    if (args.first() == u"wl-copy"_s && args.size() > 1) {
        QGuiApplication::clipboard()->setText(args.at(1));
        return true;
    }
    // Explorer takes backslashed paths only.
    if (args.first() == u"explorer.exe"_s) {
        for (qsizetype i = 1; i < args.size(); ++i) {
            if (QFileInfo::exists(args.at(i)))
                args[i] = QDir::toNativeSeparators(args.at(i));
        }
    }
    wm::handover::launched();
    return QProcess::startDetached(args.first(), args.mid(1), workingDirectory);
}

QString Quickshell::iconPath(const QString& name, const QVariant& fallback) {
    // image://icon/ provider registered in main.cpp
    const bool check = fallback.typeId() == QMetaType::Bool;
    const QString other = check ? QString() : fallback.toString();
    if (name.isEmpty())
        return other.isEmpty() ? QString() : QString(u"image://icon/"_s + other);
    if (check && fallback.toBool() && !QFileInfo(name).isAbsolute() && !QIcon::hasThemeIcon(name))
        return {};

    QString path = u"image://icon/"_s + name;
    if (!other.isEmpty())
        path += u"?fallback="_s + other;
    return path;
}
} // namespace qs::shim
