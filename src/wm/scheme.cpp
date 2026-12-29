#include "scheme.hpp"

#include <qdatetime.h>
#include <qfile.h>
#include <qfileinfo.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qstandardpaths.h>

namespace wm::scheme {

COLORREF colour(const char* name, COLORREF fallback) {
    using Qt::StringLiterals::operator""_s;
    static QJsonObject colours;
    static QDateTime read;
    const QString path
        = QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + u"/caelestia/scheme.json"_s;
    const QDateTime changed = QFileInfo(path).lastModified();
    if (changed != read) {
        read = changed;
        QFile file(path);
        if (file.open(QIODevice::ReadOnly))
            colours = QJsonDocument::fromJson(file.readAll()).object().value(u"colours"_s).toObject();
    }
    bool ok = false;
    const uint rgb = colours.value(QLatin1String(name)).toString().toUInt(&ok, 16);
    return ok ? RGB((rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff) : fallback;
}

} // namespace wm::scheme
