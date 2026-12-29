#pragma once

#include <qpointer.h>
#include <qquickitem.h>
#include <qquickwindow.h>
#include <qtimer.h>
#include <qvariant.h>

#include <memory>

#include "blobs/blobgroup.hpp"

namespace app {

// Blurs what is behind a see-through window wherever the shell has drawn, as the
// layer rules Caelestia gives Hyprland do (blur, with ignore_alpha just under the
// surfaces' own). Windows can only blur a whole window's rectangle that way, so a
// second window lies just under this one and draws the blur in exactly the shapes
// asked for. It lets the pointer through.
class BackdropBlur : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    // The bar, border and panels as one outline, however they are melting together.
    Q_PROPERTY(caelestia::shell::blobs::BlobGroup* blobs MEMBER m_blobs WRITE setBlobs)
    // Or, without those, each [x, y, width, height, corner radius], in the window's coordinates.
    Q_PROPERTY(QVariantList shapes READ shapes WRITE setShapes NOTIFY shapesChanged)

public:
    explicit BackdropBlur(QQuickItem* parent = nullptr);
    ~BackdropBlur() override;

    [[nodiscard]] bool active() const { return m_active; }
    void setActive(bool active);
    [[nodiscard]] QVariantList shapes() const { return m_shapes; }
    void setShapes(const QVariantList& shapes);
    void setBlobs(caelestia::shell::blobs::BlobGroup* blobs);

signals:
    void activeChanged();
    void shapesChanged();

protected:
    void itemChange(ItemChange change, const ItemChangeData& data) override;

private:
    struct Glass;

    void follow(QQuickWindow* window);
    void refresh(); // makes, moves, shapes or removes the blur
    void place();   // over the window's rectangle, just under it

    std::unique_ptr<Glass> m_glass;
    QPointer<QQuickWindow> m_window;
    QTimer m_order; // the windows' stacking can change without telling
    QVariantList m_shapes;
    QPointer<caelestia::shell::blobs::BlobGroup> m_blobs;
    bool m_active = false;
};

} // namespace app
