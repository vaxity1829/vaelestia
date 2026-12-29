#pragma once

// Quickshell's `TransformWatcher`: `transform` changes whenever anything that
// affects the mapping between items `a` and `b` changes, so bindings using
// mapToItem() can depend on it.

#include <qlist.h>
#include <qobject.h>
#include <qpointer.h>
#include <qqmlintegration.h>
#include <qquickitem.h>

namespace qs::shim {

class TransformWatcher : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(TransformWatcher)

    Q_PROPERTY(QQuickItem* a READ a WRITE setA NOTIFY aChanged)
    Q_PROPERTY(QQuickItem* b READ b WRITE setB NOTIFY bChanged)
    Q_PROPERTY(QQuickItem* commonParent READ commonParent WRITE setCommonParent NOTIFY commonParentChanged)
    Q_PROPERTY(int transform READ transform NOTIFY transformChanged)

public:
    using QObject::QObject;

    [[nodiscard]] QQuickItem* a() const { return m_a; }

    void setA(QQuickItem* item) {
        if (m_a == item)
            return;
        m_a = item;
        emit aChanged();
        rewatch();
    }

    [[nodiscard]] QQuickItem* b() const { return m_b; }

    void setB(QQuickItem* item) {
        if (m_b == item)
            return;
        m_b = item;
        emit bChanged();
        rewatch();
    }

    [[nodiscard]] QQuickItem* commonParent() const { return m_commonParent; }

    void setCommonParent(QQuickItem* item) {
        if (m_commonParent == item)
            return;
        m_commonParent = item;
        emit commonParentChanged();
        rewatch();
    }

    [[nodiscard]] int transform() const { return m_transform; }

signals:
    void aChanged();
    void bChanged();
    void commonParentChanged();
    void transformChanged();

private slots:
    void bump() {
        ++m_transform;
        emit transformChanged();
    }

    void rewatch() {
        for (const auto& connection : std::as_const(m_connections))
            disconnect(connection);
        m_connections.clear();

        for (QQuickItem* start : { m_a.data(), m_b.data() }) {
            for (auto* item = start; item && item != m_commonParent; item = item->parentItem()) {
                for (auto signal : { &QQuickItem::xChanged, &QQuickItem::yChanged, &QQuickItem::widthChanged,
                         &QQuickItem::heightChanged, &QQuickItem::scaleChanged, &QQuickItem::rotationChanged })
                    m_connections << connect(item, signal, this, &TransformWatcher::bump);
                m_connections << connect(item, &QQuickItem::parentChanged, this, &TransformWatcher::rewatch);
            }
        }
        bump();
    }

private:
    QPointer<QQuickItem> m_a;
    QPointer<QQuickItem> m_b;
    QPointer<QQuickItem> m_commonParent;
    QList<QMetaObject::Connection> m_connections;
    int m_transform = 0;
};

} // namespace qs::shim
