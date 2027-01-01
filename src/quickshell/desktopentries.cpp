#include "desktopentries.hpp"

#include <qdir.h>
#include <qfileinfo.h>
#include <qloggingcategory.h>
#include <qset.h>

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <wrl/client.h>

#include <initguid.h> // the property keys below are defined in this file
#include <propkey.h>

#include "wm/handover.hpp"
#include "wm/open.hpp"

namespace qs::shim {

using Microsoft::WRL::ComPtr;
using Qt::StringLiterals::operator""_s;

namespace {

Q_LOGGING_CATEGORY(lcEntries, "caelestia.desktopentries", QtInfoMsg)

constexpr auto kIconScheme = "shellapp:";

QString displayName(IShellItem* item, SIGDN form) {
    PWSTR text = nullptr;
    if (FAILED(item->GetDisplayName(form, &text)))
        return {};
    const QString result = QString::fromWCharArray(text);
    CoTaskMemFree(text);
    return result;
}

QString stringProperty(IShellItem* item, const PROPERTYKEY& key) {
    ComPtr<IShellItem2> properties;
    PWSTR text = nullptr;
    if (FAILED(item->QueryInterface(IID_PPV_ARGS(&properties))) || FAILED(properties->GetString(key, &text)))
        return {};
    const QString result = QString::fromWCharArray(text);
    CoTaskMemFree(text);
    return result;
}

// The Start menu also lists uninstallers, manuals and web links.
bool isApplication(const QString& name, const QString& id, const QString& target) {
    if (name.contains(u"uninstall"_s, Qt::CaseInsensitive) || id.startsWith(u"http"_s, Qt::CaseInsensitive))
        return false;
    static const QStringList documents = { u".url"_s, u".chm"_s, u".txt"_s, u".htm"_s, u".html"_s, u".pdf"_s };
    for (const QString& suffix : documents) {
        if (target.endsWith(suffix, Qt::CaseInsensitive) || id.endsWith(suffix, Qt::CaseInsensitive))
            return false;
    }
    return true;
}

QString shellPathOf(const QString& appId) {
    return u"shell:AppsFolder\\"_s + appId;
}

} // namespace

QImage shellAppIcon(const QString& name, int size) {
    if (!name.startsWith(QLatin1String(kIconScheme)))
        return {};
    const auto encoded = name.mid(qstrlen(kIconScheme)).toLatin1();
    const QString id = QString::fromUtf8(QByteArray::fromBase64(encoded, QByteArray::Base64UrlEncoding));
    const std::wstring path = shellPathOf(id).toStdWString();

    ComPtr<IShellItemImageFactory> factory;
    HBITMAP bitmap = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&factory)))
        || FAILED(factory->GetImage({ size, size }, SIIGBF_ICONONLY | SIIGBF_BIGGERSIZEOK, &bitmap)))
        return {};

    BITMAP info{};
    GetObjectW(bitmap, sizeof(info), &info);
    // The shell hands out premultiplied 32-bit bitmaps; read them top-down.
    QImage image(info.bmWidth, info.bmHeight, QImage::Format_ARGB32_Premultiplied);
    BITMAPINFO header{};
    header.bmiHeader.biSize = sizeof(header.bmiHeader);
    header.bmiHeader.biWidth = info.bmWidth;
    header.bmiHeader.biHeight = -info.bmHeight;
    header.bmiHeader.biPlanes = 1;
    header.bmiHeader.biBitCount = 32;
    header.bmiHeader.biCompression = BI_RGB;
    HDC screen = GetDC(nullptr);
    const bool read = !image.isNull()
        && GetDIBits(screen, bitmap, 0, static_cast<UINT>(info.bmHeight), image.bits(), &header, DIB_RGB_COLORS) != 0;
    ReleaseDC(nullptr, screen);
    DeleteObject(bitmap);
    return read ? image : QImage();
}

DesktopEntry::DesktopEntry(const QString& id, const QString& name, const QString& target, QObject* parent)
    : QObject(parent)
    , m_id(id)
    , m_name(name)
    , m_icon(QLatin1String(kIconScheme)
          + QString::fromLatin1(id.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals))) {
    if (!target.isEmpty()) {
        const QFileInfo info(target);
        m_execString = QDir::toNativeSeparators(target);
        m_command = { m_execString };
        m_startupClass = info.completeBaseName();
        m_workingDirectory = QDir::toNativeSeparators(info.absolutePath());
    } else {
        // Store apps have no program file to run.
        m_execString = shellPathOf(id);
        m_command = { u"explorer.exe"_s, m_execString };
    }
}

void DesktopEntry::execute() const {
    wm::handover::launched();
    // Through the shell's own entry, so shortcut arguments and Store apps work.
    // File Explorer's entry only brings an open window forward, though: the
    // program itself opens another.
    const std::wstring path = m_id.compare(u"Microsoft.Windows.Explorer"_s, Qt::CaseInsensitive) == 0
        ? std::wstring(L"explorer.exe")
        : shellPathOf(m_id).toStdWString();
    wm::open(path);
}

bool DesktopEntry::matches(const QString& needle) const {
    return m_id.compare(needle, Qt::CaseInsensitive) == 0 || m_name.compare(needle, Qt::CaseInsensitive) == 0 ||
           (!m_startupClass.isEmpty() && m_startupClass.compare(needle, Qt::CaseInsensitive) == 0);
}

DesktopEntries::DesktopEntries(QObject* parent)
    : QObject(parent)
    , m_applications(new ObjectModel(this)) {
    scan();
}

ObjectModel* DesktopEntries::applications() const {
    return m_applications;
}

DesktopEntry* DesktopEntries::byId(const QString& id) const {
    for (auto* entry : m_entries) {
        if (entry->property("id").toString() == id)
            return entry;
    }
    return nullptr;
}

DesktopEntry* DesktopEntries::heuristicLookup(const QString& name) const {
    if (name.isEmpty())
        return nullptr;
    QString needle = name;
    if (needle.endsWith(u".exe"_s, Qt::CaseInsensitive))
        needle.chop(4);
    for (auto* entry : m_entries) {
        if (entry->matches(needle))
            return entry;
    }
    return nullptr;
}

void DesktopEntries::scan() {
    ComPtr<IShellItem> folder;
    ComPtr<IEnumShellItems> items;
    if (FAILED(SHGetKnownFolderItem(FOLDERID_AppsFolder, KF_FLAG_DEFAULT, nullptr, IID_PPV_ARGS(&folder)))
        || FAILED(folder->BindToHandler(nullptr, BHID_EnumItems, IID_PPV_ARGS(&items)))) {
        qCWarning(lcEntries) << "could not list installed applications";
        return;
    }

    QSet<QString> seen;
    QList<QObject*> objects;
    ComPtr<IShellItem> item;
    while (items->Next(1, item.ReleaseAndGetAddressOf(), nullptr) == S_OK) {
        const QString name = displayName(item.Get(), SIGDN_NORMALDISPLAY);
        const QString id = displayName(item.Get(), SIGDN_PARENTRELATIVEPARSING);
        const QString target = stringProperty(item.Get(), PKEY_Link_TargetParsingPath);
        if (name.isEmpty() || id.isEmpty() || seen.contains(name.toLower()) || !isApplication(name, id, target))
            continue;
        seen.insert(name.toLower());
        auto* entry = new DesktopEntry(id, name, QFileInfo(target).isAbsolute() ? target : QString(), this);
        m_entries.append(entry);
        objects.append(entry);
    }
    qCInfo(lcEntries) << objects.size() << "applications";
    m_applications->setObjects(objects);
}

} // namespace qs::shim
