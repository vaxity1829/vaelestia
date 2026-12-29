#include "fontloader.hpp"

#include <qfile.h>
#include <qfontdatabase.h>
#include <qurl.h>

namespace qs::shim {

using Qt::StringLiterals::operator""_s;

FontLoader::FontLoader(QObject* parent)
    : QObject(parent) {}

QUrl FontLoader::source() const {
    return m_source;
}

void FontLoader::setSource(const QUrl& source) {
    if (m_source == source)
        return;
    m_source = source;
    emit sourceChanged();
    load();
}

bool FontLoader::loaded() const {
    return m_loaded;
}

QString FontLoader::name() const {
    return m_name;
}

void FontLoader::load() {
    m_loaded = false;
    m_name.clear();

    QString path = m_source.toString();
    if (m_source.scheme() == u"qrc"_s || m_source.scheme() == u"root"_s)
        path = u":"_s + m_source.path();
    else if (m_source.isLocalFile())
        path = m_source.toLocalFile();

    const int id = QFontDatabase::addApplicationFont(path);
    if (id >= 0) {
        const QStringList families = QFontDatabase::applicationFontFamilies(id);
        if (!families.isEmpty())
            m_name = families.first();
        m_loaded = true;
    }
    emit loadedChanged();
}

} // namespace qs::shim
