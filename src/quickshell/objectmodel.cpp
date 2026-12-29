#include "objectmodel.hpp"

namespace qs::shim {

namespace {

QHash<int, QByteArray> modelRoles() {
    return { { Qt::UserRole, "modelData" }, { Qt::UserRole + 1, "index" } };
}

} // namespace

// ── ObjectModel ──────────────────────────────────────────────────────────────

ObjectModel::ObjectModel(QObject* parent)
    : QAbstractListModel(parent) {}

QVariantList ObjectModel::values() const {
    QVariantList result;
    result.reserve(m_objects.size());
    for (auto* object : m_objects)
        result.append(QVariant::fromValue(object));
    return result;
}

int ObjectModel::count() const {
    return static_cast<int>(m_objects.size());
}

void ObjectModel::setObjects(const QList<QObject*>& objects) {
    if (m_objects == objects)
        return;

    int first = 0;
    int removed = 0;
    int inserted = 0;
    spliceOf(m_objects, objects, first, removed, inserted);

    if (removed > 0) {
        beginRemoveRows(QModelIndex(), first, first + removed - 1);
        m_objects.erase(m_objects.begin() + first, m_objects.begin() + first + removed);
        endRemoveRows();
    }
    if (inserted > 0) {
        beginInsertRows(QModelIndex(), first, first + inserted - 1);
        for (int i = 0; i < inserted; ++i)
            m_objects.insert(first + i, objects.at(first + i));
        endInsertRows();
    }
    emit valuesChanged();
}

void ObjectModel::clear() {
    setObjects({});
}

int ObjectModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_objects.size());
}

QVariant ObjectModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_objects.size())
        return {};
    switch (role) {
    case Qt::UserRole: // modelData
        return QVariant::fromValue(m_objects.at(index.row()));
    case Qt::UserRole + 1: // index
        return index.row();
    default:
        return {};
    }
}

QHash<int, QByteArray> ObjectModel::roleNames() const {
    return modelRoles();
}

// ── ScriptModel ──────────────────────────────────────────────────────────────

ScriptModel::ScriptModel(QObject* parent)
    : QAbstractListModel(parent) {}

QVariantList ScriptModel::values() const {
    return m_values;
}

void ScriptModel::setValues(const QVariantList& values) {
    if (m_values == values)
        return;

    int first = 0;
    int removed = 0;
    int inserted = 0;
    spliceOf(m_values, values, first, removed, inserted);

    if (removed > 0) {
        beginRemoveRows(QModelIndex(), first, first + removed - 1);
        m_values.erase(m_values.begin() + first, m_values.begin() + first + removed);
        endRemoveRows();
    }
    if (inserted > 0) {
        beginInsertRows(QModelIndex(), first, first + inserted - 1);
        for (int i = 0; i < inserted; ++i)
            m_values.insert(first + i, values.at(first + i));
        endInsertRows();
    }
    emit valuesChanged();
}

int ScriptModel::count() const {
    return static_cast<int>(m_values.size());
}

int ScriptModel::rowCount(const QModelIndex& parent) const {
    return parent.isValid() ? 0 : static_cast<int>(m_values.size());
}

QVariant ScriptModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_values.size())
        return {};
    switch (role) {
    case Qt::UserRole: // modelData
        return m_values.at(index.row());
    case Qt::UserRole + 1: // index
        return index.row();
    default:
        return {};
    }
}

QHash<int, QByteArray> ScriptModel::roleNames() const {
    return modelRoles();
}

} // namespace qs::shim
