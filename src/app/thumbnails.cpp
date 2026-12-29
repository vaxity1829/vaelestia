#include "thumbnails.hpp"

#include <qdir.h>
#include <qfileinfo.h>
#include <qimage.h>
#include <qimagereader.h>
#include <qrunnable.h>
#include <qurl.h>

#include <algorithm>
#include <atomic>
#include <utility>

#include <windows.h>
#include <shobjidl_core.h>

namespace app {

using Qt::StringLiterals::operator""_s;

namespace {

// The shell's thumbnail makers are COM objects: each worker thread joins once.
void joinCom() {
    struct Joined {
        const HRESULT result = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        ~Joined() {
            if (SUCCEEDED(result))
                CoUninitialize();
        }
    };
    static thread_local const Joined joined;
}

QImage imageFrom(HBITMAP bitmap) {
    BITMAP info{};
    if (!GetObjectW(bitmap, sizeof(info), &info) || info.bmWidth <= 0 || info.bmHeight == 0)
        return {};
    QImage image(info.bmWidth, qAbs(info.bmHeight), QImage::Format_ARGB32_Premultiplied);
    BITMAPINFO format{};
    format.bmiHeader.biSize = sizeof(format.bmiHeader);
    format.bmiHeader.biWidth = image.width();
    format.bmiHeader.biHeight = -image.height(); // top row first
    format.bmiHeader.biPlanes = 1;
    format.bmiHeader.biBitCount = 32;
    format.bmiHeader.biCompression = BI_RGB;
    const HDC screen = GetDC(nullptr);
    const int rows = GetDIBits(screen, bitmap, 0, static_cast<UINT>(image.height()), image.bits(), &format, DIB_RGB_COLORS);
    ReleaseDC(nullptr, screen);
    if (rows != image.height())
        return {};

    // A picture with no alpha at all would otherwise be invisible.
    for (int y = 0; y < image.height(); ++y) {
        const auto* line = reinterpret_cast<const QRgb*>(image.constScanLine(y));
        if (std::any_of(line, line + image.width(), [](QRgb pixel) { return qAlpha(pixel) != 0; }))
            return image;
    }
    image.reinterpretAsFormat(QImage::Format_RGB32);
    return image;
}

QImage explorerPicture(const QString& path, int side) {
    const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
    IShellItemImageFactory* factory = nullptr;
    if (FAILED(SHCreateItemFromParsingName(native.c_str(), nullptr, IID_PPV_ARGS(&factory))))
        return {};
    QImage image;
    HBITMAP bitmap = nullptr;
    if (SUCCEEDED(factory->GetImage({ side, side }, SIIGBF_RESIZETOFIT, &bitmap))) {
        image = imageFrom(bitmap);
        DeleteObject(bitmap);
    }
    factory->Release();
    return image;
}

// Windows' thumbnail of a see-through picture can come with a black background,
// so those kinds are drawn from the file itself.
QImage seeThroughPicture(const QString& path, int side) {
    static const QStringList k_endings{ u"png"_s, u"webp"_s, u"gif"_s, u"svg"_s, u"svgz"_s };
    if (!k_endings.contains(QFileInfo(path).suffix().toLower()))
        return {};
    QImageReader reader(path);
    reader.setAutoTransform(true);
    const QSize size = reader.size();
    if (size.width() > side || size.height() > side)
        reader.setScaledSize(size.scaled(side, side, Qt::KeepAspectRatio));
    return reader.read();
}

class Response : public QQuickImageResponse, public QRunnable {
public:
    Response(QString path, int side)
        : m_path(std::move(path))
        , m_side(side) {
        setAutoDelete(false); // the engine deletes it, after finished()
    }

    void run() override {
        // Scrolled past already: do not bother.
        if (!m_cancelled) {
            m_image = seeThroughPicture(m_path, m_side);
            if (m_image.isNull()) {
                joinCom();
                m_image = explorerPicture(m_path, m_side);
            }
        }
        emit finished();
    }

    void cancel() override { m_cancelled = true; }

    QQuickTextureFactory* textureFactory() const override {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

private:
    const QString m_path;
    const int m_side;
    QImage m_image;
    std::atomic_bool m_cancelled = false;
};

} // namespace

ThumbnailProvider::ThumbnailProvider() {
    m_pool.setMaxThreadCount(3);
}

QQuickImageResponse* ThumbnailProvider::requestImageResponse(const QString& id, const QSize& requestedSize) {
    const int side = std::max(requestedSize.width(), requestedSize.height());
    auto* response = new Response(QUrl::fromPercentEncoding(id.toUtf8()), side > 0 ? side : 128);
    m_pool.start(response);
    return response;
}

} // namespace app
