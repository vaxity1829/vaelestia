#pragma once

// Shared list-model helpers mirroring Quickshell's object-model surface:
// upstream QML accesses these as `<model>.values` (filter/map/find) and binds
// them as Repeater/ListView models.

#include <qabstractitemmodel.h>
#include <qqmlintegration.h>
#include <qvariant.h>
#include <qvariantlist.h>

namespace qs::shim {

// Finds the single splice that turns `before` into `after` (common prefix and
// suffix), so views can animate the rows that changed instead of resetting.
template <typename T>
void spliceOf(const QList<T>& before, const QList<T>& after, int& first, int& removed, int& inserted) {
    const qsizetype shared = qMin(before.size(), after.size());
    qsizetype prefix = 0;
    while (prefix < shared && before.at(prefix) == after.at(prefix))
        ++prefix;
    qsizetype suffix = 0;
    while (suffix < shared - prefix && before.at(before.size() - 1 - suffix) == after.at(after.size() - 1 - suffix))
        ++suffix;
    first = int(prefix);
    removed = int(before.size() - prefix - suffix);
    inserted = int(after.size() - prefix - suffix);
}

// List of QObject*s exposed both as a list model (rows = objects) and via a
// reactive `values` list. Used for Hyprland monitors/workspaces/toplevels.
class ObjectModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(ObjectModel)
    QML_UNCREATABLE("ObjectModel instances are provided by the shell")

    Q_PROPERTY(QVariantList values READ values NOTIFY valuesChanged)
    Q_PROPERTY(int count READ count NOTIFY valuesChanged)

public:
    explicit ObjectModel(QObject* parent = nullptr);

    [[nodiscard]] QVariantList values() const;
    [[nodiscard]] int count() const;

    void setObjects(const QList<QObject*>& objects);
    void clear();

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

signals:
    void valuesChanged();

private:
    QList<QObject*> m_objects;
};

// Quickshell's ScriptModel: a model built from a plain QVariantList of values
class ScriptModel : public QAbstractListModel {
    Q_OBJECT
    QML_NAMED_ELEMENT(ScriptModel)

    Q_PROPERTY(QVariantList values READ values WRITE setValues NOTIFY valuesChanged)
    Q_PROPERTY(int count READ count NOTIFY valuesChanged)

public:
    explicit ScriptModel(QObject* parent = nullptr);

    [[nodiscard]] QVariantList values() const;
    void setValues(const QVariantList& values);
    [[nodiscard]] int count() const;

    [[nodiscard]] int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    [[nodiscard]] QVariant data(const QModelIndex& index, int role) const override;
    [[nodiscard]] QHash<int, QByteArray> roleNames() const override;

signals:
    void valuesChanged();

private:
    QVariantList m_values;
};

} // namespace qs::shim
