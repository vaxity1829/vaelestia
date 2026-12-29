#pragma once

#include <qquickimageprovider.h>
#include <qthreadpool.h>

namespace app {

// image://thumb/<percent-encoded path>: the picture Explorer shows for a file or
// folder (its thumbnail, or else its icon), fetched off the interface's thread
// and kept in Windows' own thumbnail cache.
class ThumbnailProvider : public QQuickAsyncImageProvider {
public:
    ThumbnailProvider();
    QQuickImageResponse* requestImageResponse(const QString& id, const QSize& requestedSize) override;

private:
    QThreadPool m_pool;
};

} // namespace app
