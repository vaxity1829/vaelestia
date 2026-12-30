#include "region.hpp"

namespace qs::shim {

namespace {

// Appends the pieces of `source` that lie outside `hole`.
void carve(const QRectF& source, const QRectF& hole, QList<QRectF>& out) {
    const QRectF overlap = source & hole;
    if (overlap.isEmpty()) {
        out.append(source);
        return;
    }
    if (overlap.top() > source.top())
        out.append(QRectF(source.left(), source.top(), source.width(), overlap.top() - source.top()));
    if (overlap.bottom() < source.bottom())
        out.append(QRectF(source.left(), overlap.bottom(), source.width(), source.bottom() - overlap.bottom()));
    if (overlap.left() > source.left())
        out.append(QRectF(source.left(), overlap.top(), overlap.left() - source.left(), overlap.height()));
    if (overlap.right() < source.right())
        out.append(QRectF(overlap.right(), overlap.top(), source.right() - overlap.right(), overlap.height()));
}

} // namespace

Region::Region(QQuickItem* parent)
    : QQuickItem(parent) {
    connect(this, &QQuickItem::xChanged, this, &Region::changed);
    connect(this, &QQuickItem::yChanged, this, &Region::changed);
    connect(this, &QQuickItem::widthChanged, this, &Region::changed);
    connect(this, &QQuickItem::heightChanged, this, &Region::changed);
}

QQmlListProperty<Region> Region::regions() {
    // Qt 6.9's compact form: (object, data, append, count, at, remove).
    return { this, this, &Region::regionsAppend, &Region::regionsCount, &Region::regionsAt, &Region::regionsRemoveLast };
}

Intersection::Enum Region::intersection() const {
    return m_intersection;
}

void Region::setIntersection(Intersection::Enum intersection) {
    if (m_intersection == intersection)
        return;
    m_intersection = intersection;
    emit intersectionChanged();
    emit changed();
}

QRectF Region::sceneRect() const {
    return mapRectToScene(QRectF(0, 0, width(), height()));
}

// As in Quickshell, a top-level mask marked Xor or Subtract describes a hole:
// the input area is the window without it.
bool Region::accepts(const QSizeF& window, const QPointF& point) const {
    const bool hole = m_intersection == Intersection::Xor || m_intersection == Intersection::Subtract;
    QList<QRectF> rects;
    combine(rects, sceneRect(), hole ? Intersection::Combine : m_intersection);
    rects += m_rects;
    for (auto* region : std::as_const(m_regions))
        region->collect(rects);
    if (hole)
        return QRectF({}, window).contains(point) && !contains(rects, point);
    return contains(rects, point);
}

void Region::collect(QList<QRectF>& out) const {
    combine(out, sceneRect(), m_intersection);
    out += m_rects;
    for (auto* region : std::as_const(m_regions))
        region->collect(out);
}

void Region::combine(QList<QRectF>& out, const QRectF& rect, Intersection::Enum mode) {
    switch (mode) {
    case Intersection::Combine:
        if (!rect.isEmpty())
            out.append(rect);
        return;
    case Intersection::Subtract:
        subtract(out, rect);
        return;
    case Intersection::Xor: {
        // Whatever part of `rect` is not already covered joins the result.
        QList<QRectF> uncovered{ rect };
        for (const auto& existing : std::as_const(out)) {
            QList<QRectF> next;
            for (const auto& piece : std::as_const(uncovered))
                carve(piece, existing, next);
            uncovered = next;
        }
        subtract(out, rect);
        out += uncovered;
        return;
    }
    }
}

void Region::subtract(QList<QRectF>& out, const QRectF& rect) {
    if (rect.isEmpty())
        return;
    QList<QRectF> result;
    result.reserve(out.size());
    for (const auto& existing : std::as_const(out))
        carve(existing, rect, result);
    out = result;
}

bool Region::contains(const QList<QRectF>& rects, const QPointF& point) {
    for (const auto& rect : rects) {
        if (rect.contains(point))
            return true;
    }
    return false;
}

void Region::regionsAppend(QQmlListProperty<Region>* prop, Region* value) {
    auto* self = static_cast<Region*>(prop->object);
    if (!value)
        return;
    self->m_regions.append(value);
    self->watch(value);
    value->setParent(self);
    emit self->regionsChanged();
    emit self->changed();
}

qsizetype Region::regionsCount(QQmlListProperty<Region>* prop) {
    return static_cast<Region*>(prop->object)->m_regions.size();
}

Region* Region::regionsAt(QQmlListProperty<Region>* prop, qsizetype index) {
    return static_cast<Region*>(prop->object)->m_regions.at(index);
}

void Region::regionsRemoveLast(QQmlListProperty<Region>* prop) {
    auto* self = static_cast<Region*>(prop->object);
    if (self->m_regions.isEmpty())
        return;
    if (auto* last = self->m_regions.takeLast()) {
        last->setParent(nullptr);
        disconnect(last, &Region::changed, self, &Region::changed);
    }
    emit self->regionsChanged();
    emit self->changed();
}

void Region::regionsClear(QQmlListProperty<Region>* prop) {
    auto* self = static_cast<Region*>(prop->object);
    for (auto* region : std::as_const(self->m_regions)) {
        region->setParent(nullptr);
        disconnect(region, &Region::changed, self, &Region::changed);
    }
    self->m_regions.clear();
    emit self->regionsChanged();
    emit self->changed();
}

void Region::watch(Region* child) {
    connect(child, &Region::changed, this, &Region::changed);
}

} // namespace qs::shim
