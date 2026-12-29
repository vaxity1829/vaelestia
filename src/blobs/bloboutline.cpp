// Windows port. Where the shapes of a group end, for the blur behind them:
// Hyprland blurs wherever the shell drew something, pixel by pixel, and Windows
// has to be told the shape. This is blob.frag's distance field worked out here,
// with its zero line traced (marching squares, on cells found by quartering).

#include "blobgroup.hpp"

#include <qhash.h>
#include <qset.h>

#include <algorithm>
#include <cmath>

#include "blobinvertedrect.hpp"
#include "blobshape.hpp"

namespace caelestia::shell::blobs {

namespace {

constexpr float kCell = 4;
constexpr int kLargest = 16; // cells along the side of the first squares
// How much faster than the distance itself the field may change: it is stretched
// up to four times next to the border.
constexpr float kSteepest = 4.2f;

float smoothstep(float from, float to, float x) {
    const float t = std::clamp((x - from) / (to - from), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float mix(float a, float b, float t) {
    return a + (b - a) * t;
}

float positive(float x) {
    return std::max(x, 0.0f);
}

float box(float x, float y, float halfW, float halfH) {
    const float dx = std::abs(x) - halfW;
    const float dy = std::abs(y) - halfH;
    return std::hypot(positive(dx), positive(dy)) + std::min(std::max(dx, dy), 0.0f);
}

float roundedBox(float x, float y, float halfW, float halfH, float radius) {
    return box(x, y, halfW - radius, halfH - radius) - radius;
}

float smin(float a, float b, float k) {
    return std::max(k, std::min(a, b)) - std::hypot(positive(k - a), positive(k - b));
}

struct Field {
    struct Sink {
        float x, y, halfW, halfH; // the rect
        float top, bottom, left, right; // how far each border gives way to it
    };

    QVector<BlobRectData> rects;
    QVector<Sink> sinks;
    float smooth = 0;
    float radius = 0;
    float outer[4]{};
    float inner[4]{};
    float innerTop = 0, innerBottom = 0, innerLeft = 0, innerRight = 0;
    float frameBlend = 0;

    void prepare() {
        innerTop = inner[1] - inner[3];
        innerBottom = inner[1] + inner[3];
        innerLeft = inner[0] - inner[2];
        innerRight = inner[0] + inner[2];
        const float top = innerTop - (outer[1] - outer[3]);
        const float bottom = outer[1] + outer[3] - innerBottom;
        const float left = innerLeft - (outer[0] - outer[2]);
        const float right = outer[0] + outer[2] - innerRight;
        const float thinnest = std::min({ top, bottom, left, right });
        frameBlend = std::max(1.0f, std::min(smooth, thinnest - 1.0f));

        const float onset = smooth * (2.0f - std::sqrt(2.0f)) * 0.5f;
        const auto within = [](float value, float most) { return std::max(0.0f, std::min(value, most)); };
        for (const BlobRectData& rect : std::as_const(rects)) {
            const float x = rect.cx + rect.offsetX;
            const float y = rect.cy + rect.offsetY;
            const Sink sink{ x, y, rect.screenHalfX, rect.screenHalfY,
                within(innerTop - (y + rect.screenHalfY) - onset, top),
                within(y - rect.screenHalfY - innerBottom - onset, bottom),
                within(innerLeft - (x + rect.screenHalfX) - onset, left),
                within(x - rect.screenHalfX - innerRight - onset, right) };
            if (sink.top > 0 || sink.bottom > 0 || sink.left > 0 || sink.right > 0)
                sinks.append(sink);
        }
    }

    [[nodiscard]] float toRect(const BlobRectData& rect, float px, float py) const {
        const float cx = rect.cx + rect.offsetX;
        const float cy = rect.cy + rect.offsetY;
        const float dx = px - cx;
        const float dy = py - cy;
        const float x = rect.invDeform[0] * dx + rect.invDeform[2] * dy;
        const float y = rect.invDeform[1] * dx + rect.invDeform[3] * dy;
        const float corner = x > 0 ? (y > 0 ? rect.radius[1] : rect.radius[0]) : (y > 0 ? rect.radius[2] : rect.radius[3]);
        float d = roundedBox(x, y, rect.hw, rect.hh, corner) * std::max(rect.minEig, 0.01f);

        const float halfX = rect.screenHalfX;
        const float halfY = rect.screenHalfY;
        const float nearY = 1.0f - std::min(smoothstep(0, smooth, cy + halfY - innerTop),
                                       smoothstep(0, smooth, innerBottom - (cy - halfY)));
        const float nearX = 1.0f - std::min(smoothstep(0, smooth, cx + halfX - innerLeft),
                                       smoothstep(0, smooth, innerRight - (cx - halfX)));
        if (nearX > 0 || nearY > 0) {
            const float qx = std::abs(dx) - halfX;
            const float qy = std::abs(dy) - halfY;
            const float length = std::hypot(positive(qx), positive(qy));
            const float faceY = smoothstep(-4, 4, qy - qx);
            const float t = smoothstep(0, 2, length);
            const float weightX = mix(1.0f - faceY, positive(qx) / std::max(length, 0.001f), t);
            const float weightY = mix(faceY, positive(qy) / std::max(length, 0.001f), t);
            d *= 1.0f + (nearX * weightX + nearY * weightY) * 3.0f;
        }
        return d;
    }

    [[nodiscard]] float at(float x, float y) const {
        float each[k_maxRects];
        const int count = static_cast<int>(rects.size());
        float merged = 1e10f;
        for (int i = 0; i < count; ++i) {
            each[i] = toRect(rects[i], x, y);
            merged = std::min(merged, each[i]);
        }
        for (int i = 0; i < count; ++i) {
            if (each[i] >= smooth)
                continue;
            for (int j = i + 1; j < count; ++j) {
                if (each[j] < smooth && !(rects[i].excludeMask & (1u << j)))
                    merged = std::min(merged, smin(each[i], each[j], smooth));
            }
        }

        const float toOuter = box(x - outer[0], y - outer[1], outer[2], outer[3]) - 1.0f;
        float toInner = roundedBox(x - inner[0], y - inner[1], inner[2], inner[3], radius);
        float sunk = 0;
        for (const Sink& sink : sinks) {
            const float across = smoothstep(smooth * 2, 0, positive(std::abs(x - sink.x) - sink.halfW));
            const float along = smoothstep(smooth * 2, 0, positive(std::abs(y - sink.y) - sink.halfH));
            sunk = std::max({ sunk, sink.top * across * (1.0f - smoothstep(innerTop, innerTop + smooth, y)),
                sink.bottom * across * smoothstep(innerBottom - smooth, innerBottom, y),
                sink.left * along * (1.0f - smoothstep(innerLeft, innerLeft + smooth, x)),
                sink.right * along * smoothstep(innerRight - smooth, innerRight, x) });
        }
        toInner -= sunk;
        const float a = toOuter;
        const float b = -toInner;
        const float hard = std::max(a, b);
        const float soft = std::min(-frameBlend, hard) + std::hypot(positive(a + frameBlend), positive(b + frameBlend));
        const float frame = hard + (soft - hard) * smoothstep(0, frameBlend * 0.5f, -a);
        return smin(merged, frame, smooth);
    }
};

class Tracer {
public:
    explicit Tracer(const Field& field)
        : m_field(field) {
        m_left = field.outer[0] - field.outer[2] - 2 * kCell;
        m_top = field.outer[1] - field.outer[3] - 2 * kCell;
        m_columns = static_cast<int>(std::ceil((field.outer[2] * 2 + 4 * kCell) / kCell / kLargest)) * kLargest;
        m_rows = static_cast<int>(std::ceil((field.outer[3] * 2 + 4 * kCell) / kCell / kLargest)) * kLargest;
    }

    QList<QPolygonF> run() {
        for (int row = 0; row < m_rows; row += kLargest) {
            for (int column = 0; column < m_columns; column += kLargest)
                look(column, row, kLargest);
        }
        // The search for the outline may pass a cell of it by, where the field is
        // steeper than allowed for. From those it found, follow it round.
        while (!m_wanted.isEmpty()) {
            const QPoint cell = m_wanted.takeLast();
            trace(cell.x(), cell.y());
        }
        QList<QPolygonF> loops;
        while (!m_next.isEmpty()) {
            QPolygonF loop;
            for (auto step = m_next.begin(); step != m_next.end();) {
                const int edge = step.value();
                m_next.erase(step);
                add(loop, m_points.value(edge));
                step = m_next.find(edge);
            }
            if (loop.size() > 2)
                loops.append(loop);
        }
        return loops;
    }

private:
    // Leaves out points on a straight line between their neighbours.
    static void add(QPolygonF& loop, QPointF point) {
        if (loop.size() >= 2) {
            const QPointF a = loop.at(loop.size() - 2);
            const QPointF b = loop.constLast();
            const QPointF along = point - a;
            const QPointF aside = b - a;
            const double length = std::hypot(along.x(), along.y());
            if (length > 0 && std::abs(along.x() * aside.y() - along.y() * aside.x()) / length < 0.02) {
                loop.last() = point;
                return;
            }
        }
        loop.append(point);
    }

    [[nodiscard]] float value(int column, int row) {
        const int key = row * (m_columns + 1) + column;
        const auto known = m_values.constFind(key);
        if (known != m_values.constEnd())
            return *known;
        // Nothing past the grid: a panel put away off the screen reaches beyond
        // it, and its outline could not close.
        const bool edge = column <= 0 || row <= 0 || column >= m_columns || row >= m_rows;
        const float value = edge ? 1.0f : m_field.at(m_left + column * kCell, m_top + row * kCell);
        m_values.insert(key, value);
        return value;
    }

    void look(int column, int row, int size) {
        if (size == 1) {
            trace(column, row);
            return;
        }
        const float half = size * kCell / 2;
        const float middle = value(column + size / 2, row + size / 2);
        if (std::abs(middle) > half * 1.4143f * kSteepest)
            return;
        const int next = size / 2;
        look(column, row, next);
        look(column + next, row, next);
        look(column, row + next, next);
        look(column + next, row + next, next);
    }

    // Clockwise around the cell, each way out of the shape is joined to the
    // next way back in; the neighbour sees that one as its way out.
    void trace(int column, int row) {
        if (column < 0 || row < 0 || column >= m_columns || row >= m_rows)
            return;
        const int cell = row * m_columns + column;
        if (m_traced.contains(cell))
            return;
        m_traced.insert(cell);
        const int x[4] = { column, column + 1, column + 1, column };
        const int y[4] = { row, row, row + 1, row + 1 };
        float d[4];
        int filled = 0;
        for (int i = 0; i < 4; ++i) {
            d[i] = value(x[i], y[i]);
            filled += d[i] < 0;
        }
        if (filled == 0 || filled == 4)
            return;
        const int stride = m_columns + 1;
        const int edges[4] = { (row * stride + column) * 2, (row * stride + column + 1) * 2 + 1,
            ((row + 1) * stride + column) * 2, (row * stride + column) * 2 + 1 };
        for (int i = 0; i < 4; ++i) {
            const int j = (i + 1) % 4;
            if ((d[i] < 0) == (d[j] < 0))
                continue;
            constexpr QPoint kBeyond[4] = { { 0, -1 }, { 1, 0 }, { 0, 1 }, { -1, 0 } };
            m_wanted.append(QPoint(column, row) + kBeyond[i]);
            const float t = d[i] / (d[i] - d[j]);
            m_points.insert(edges[i],
                { m_left + (x[i] + (x[j] - x[i]) * t) * kCell, m_top + (y[i] + (y[j] - y[i]) * t) * kCell });
            if (d[i] >= 0)
                continue;
            for (int k = 1; k < 4; ++k) {
                const int from = (i + k) % 4;
                if (d[from] >= 0 && d[(from + 1) % 4] < 0) {
                    m_next.insert(edges[i], edges[from]);
                    break;
                }
            }
        }
    }

    const Field& m_field;
    float m_left = 0;
    float m_top = 0;
    int m_columns = 0;
    int m_rows = 0;
    QHash<int, float> m_values;
    QHash<int, QPointF> m_points;
    QHash<int, int> m_next;
    QSet<int> m_traced;
    QList<QPoint> m_wanted; // the neighbours the outline runs on into
};

} // namespace

QList<QPolygonF> BlobGroup::outline() const {
    const auto* border = static_cast<const BlobShape*>(m_invertedRect);
    if (!border || !border->m_cachedHasInverted)
        return {};
    Field field;
    field.rects = border->m_cachedRects;
    field.smooth = std::max(static_cast<float>(m_smoothing), 0.01f);
    field.radius = border->m_cachedInvertedRadius;
    std::copy_n(border->m_cachedInvertedOuter, 4, field.outer);
    std::copy_n(border->m_cachedInvertedInner, 4, field.inner);
    field.prepare();
    return Tracer(field).run();
}

} // namespace caelestia::shell::blobs