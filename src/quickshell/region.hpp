#pragma once

// Quickshell's `Region` / `Intersection` from the core `Quickshell`
// module. A Region is a non-visual Item whose geometry describes a hit area;
// child regions fold into it through `intersection`. Caelestia uses these trees
// as window masks, so the windows' click-through logic evaluates the same tree.

#include <QRectF>
#include <qqmlintegration.h>
#include <qqmllist.h>
#include <qquickitem.h>

namespace qs::shim {

class Intersection : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Intersection)

public:
    enum Enum : quint8 { Combine = 0, Subtract, Xor };
    Q_ENUM(Enum)
};

class Region : public QQuickItem {
    Q_OBJECT
    QML_NAMED_ELEMENT(Region)
    Q_CLASSINFO("DefaultProperty", "regions")

    Q_PROPERTY(QQmlListProperty<Region> regions READ regions NOTIFY regionsChanged)
    Q_PROPERTY(Intersection::Enum intersection READ intersection WRITE setIntersection NOTIFY intersectionChanged)
    // Not Quickshell's: more rectangles, in window coordinates, for a mask made
    // of a list (the desktop widgets).
    Q_PROPERTY(QList<QRectF> rects MEMBER m_rects NOTIFY changed)

public:
    explicit Region(QQuickItem* parent = nullptr);

    QQmlListProperty<Region> regions();
    [[nodiscard]] Intersection::Enum intersection() const;
    void setIntersection(Intersection::Enum intersection);

    // This region's own rectangle in window coordinates.
    [[nodiscard]] QRectF sceneRect() const;
    // Flattens this region and its children into window-space rectangles.
    void collect(QList<QRectF>& out) const;
    // Whether this mask, used on a window of that size, takes input at point.
    [[nodiscard]] bool accepts(const QSizeF& window, const QPointF& point) const;

    static void combine(QList<QRectF>& out, const QRectF& rect, Intersection::Enum mode);
    static void subtract(QList<QRectF>& out, const QRectF& rect);
    [[nodiscard]] static bool contains(const QList<QRectF>& rects, const QPointF& point);

signals:
    void intersectionChanged();
    void regionsChanged();
    // Own geometry or the subtree changed.
    void changed();

private:
    static void regionsAppend(QQmlListProperty<Region>* prop, Region* value);
    static qsizetype regionsCount(QQmlListProperty<Region>* prop);
    static Region* regionsAt(QQmlListProperty<Region>* prop, qsizetype index);
    static void regionsRemoveLast(QQmlListProperty<Region>* prop);
    static void regionsClear(QQmlListProperty<Region>* prop);
    void watch(Region* child);

    QList<Region*> m_regions;
    QList<QRectF> m_rects;
    Intersection::Enum m_intersection = Intersection::Combine;
};

} // namespace qs::shim
