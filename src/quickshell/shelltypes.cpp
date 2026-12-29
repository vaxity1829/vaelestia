#include "shelltypes.hpp"

#include <qcoreapplication.h>
#include <qdir.h>
#include <qfile.h>
#include <qguiapplication.h>
#include <qjsondocument.h>
#include <qjsonobject.h>
#include <qqmlcomponent.h>
#include <qqmlcontext.h>
#include <qqmlengine.h>
#include <qstandardpaths.h>

namespace qs::shim {

using Qt::StringLiterals::operator""_s;

// ── ObjectContainer (Singleton / ShellRoot / Scope) ──────────────────────────

QQmlListProperty<QObject> ObjectContainer::children() {
    return { this, this, &ObjectContainer::dataAppend, &ObjectContainer::dataCount, &ObjectContainer::dataAt,
        &ObjectContainer::dataClear };
}

void ObjectContainer::dataAppend(QQmlListProperty<QObject>* prop, QObject* value) {
    auto* self = static_cast<ObjectContainer*>(prop->object);
    if (!value)
        return;
    self->m_data.append(value);
    value->setParent(self);
}

qsizetype ObjectContainer::dataCount(QQmlListProperty<QObject>* prop) {
    return static_cast<ObjectContainer*>(prop->object)->m_data.size();
}

QObject* ObjectContainer::dataAt(QQmlListProperty<QObject>* prop, qsizetype index) {
    return static_cast<ObjectContainer*>(prop->object)->m_data.at(index);
}

void ObjectContainer::dataClear(QQmlListProperty<QObject>* prop) {
    static_cast<ObjectContainer*>(prop->object)->m_data.clear();
}

// ── ShellRoot ────────────────────────────────────────────────────────────────

ShellRoot::ShellRoot(QObject* parent)
    : ObjectContainer(parent)
    , m_settings(new ShellSettings(this)) {}

ShellSettings* ShellRoot::settings() const {
    return m_settings;
}

// ── Variants ─────────────────────────────────────────────────────────────────

Variants::Variants(QObject* parent)
    : QObject(parent) {}

Variants::~Variants() {
    teardown();
}

const QVariant& Variants::model() const {
    return m_model;
}

namespace {

QVariantList entriesOf(const QVariant& model) {
    if (!model.isValid() || model.isNull())
        return {};
    // A `list<T>` property arrives as a live reference, which QVariant cannot
    // convert to a list itself.
    if (model.metaType() == QMetaType::fromType<QQmlListReference>()) {
        const auto reference = model.value<QQmlListReference>();
        QVariantList entries;
        for (qsizetype i = 0; i < reference.count(); ++i)
            entries.append(QVariant::fromValue(reference.at(i)));
        return entries;
    }
    return model.canConvert<QVariantList>() ? model.toList() : QVariantList{ model };
}

} // namespace

void Variants::setModel(const QVariant& model) {
    QVariant m = model;
    if (m.typeId() == qMetaTypeId<QJSValue>())
        m = m.value<QJSValue>().toVariant();

    // Compare contents: a list reference stays equal to itself while the list
    // behind it changes.
    const QVariantList entries = entriesOf(m);
    m_model = m;
    if (entries == m_entries)
        return;
    m_entries = entries;
    emit modelChanged();
    rebuild();
}

QQmlComponent* Variants::delegate() const {
    return m_delegate;
}

void Variants::setDelegate(QQmlComponent* delegate) {
    if (m_delegate == delegate)
        return;
    teardown();
    m_delegate = delegate;
    emit delegateChanged();
    rebuild();
}

const QVariantList& Variants::instances() const {
    return m_instances;
}

QObject* Variants::at(qsizetype index) const {
    if (index < 0 || index >= m_created.size())
        return nullptr;
    return m_created.at(index);
}

// As upstream does, instances whose model value is still present survive a model
// change, so windows are not recreated when an unrelated screen or entry moves.
void Variants::rebuild() {
    if (!m_delegate || !qmlEngine(this)) {
        teardown();
        return;
    }

    QList<QObject*> previous = m_created;
    QVariantList previousValues = m_values;
    m_created.clear();
    m_instances.clear();
    m_values.clear();

    for (const auto& entry : std::as_const(m_entries)) {
        QObject* obj = nullptr;
        const qsizetype kept = previousValues.indexOf(entry);
        if (kept >= 0) {
            obj = previous.takeAt(kept);
            previousValues.removeAt(kept);
        } else {
            // `pragma ComponentBehavior: Bound` delegates must be created in the
            // context that declared them.
            auto* context = m_delegate->creationContext();
            obj = m_delegate->createWithInitialProperties({ { u"modelData"_s, entry } }, context ? context : qmlContext(this));
            if (!obj) {
                qWarning() << "[Variants] Could not create delegate:" << m_delegate->errorString();
                continue;
            }
            QQmlEngine::setObjectOwnership(obj, QQmlEngine::CppOwnership);
            obj->setParent(this);
            // Whoever is handed an instance may take it over and delete it (a
            // Shape does that with its ShapePaths).
            connect(obj, &QObject::destroyed, this, &Variants::forget);
        }

        m_created.append(obj);
        m_instances.append(QVariant::fromValue(obj));
        m_values.append(entry);
    }

    for (auto* obj : std::as_const(previous))
        obj->deleteLater();

    emit instancesChanged();
}

// No instancesChanged here: this runs while the new owner is being destroyed.
void Variants::forget(QObject* instance) {
    const qsizetype index = m_created.indexOf(instance);
    if (index < 0)
        return;
    m_created.removeAt(index);
    m_instances.removeAt(index);
    m_values.removeAt(index);
}

void Variants::teardown() {
    for (auto* obj : std::as_const(m_created))
        obj->deleteLater();
    m_created.clear();
    m_instances.clear();
    m_values.clear();
    emit instancesChanged();
}

// ── LazyLoader ───────────────────────────────────────────────────────────────

LazyLoader::LazyLoader(QObject* parent)
    : QObject(parent) {}

LazyLoader::~LazyLoader() {
    delete m_item;
}

bool LazyLoader::active() const {
    return m_active;
}

void LazyLoader::setActive(bool active) {
    if (m_active == active)
        return;
    m_active = active;
    emit activeChanged();
    emit activeAsyncChanged();
    updateItem();
}

// Upstream's `activeAsync` is `active` with incubation spread over frames; here
// the item is simply created at once.
bool LazyLoader::activeAsync() const {
    return m_active;
}

void LazyLoader::setActiveAsync(bool async) {
    setActive(async);
}

QObject* LazyLoader::item() const {
    return m_item;
}

QQmlComponent* LazyLoader::sourceComp() const {
    return m_sourceComp;
}

void LazyLoader::setSourceComp(QQmlComponent* comp) {
    if (m_sourceComp == comp)
        return;
    m_sourceComp = comp;
    emit sourceCompChanged();
    updateItem();
}

void LazyLoader::updateItem() {
    if (m_item && !m_active) {
        m_item->deleteLater();
        m_item = nullptr;
        emit itemChanged();
        return;
    }
    if (!m_item && m_active && m_sourceComp)
        loadItem();
}

void LazyLoader::loadItem() {
    auto* engine = qmlEngine(this);
    if (!engine)
        return;

    auto* context = m_sourceComp->creationContext();
    auto* obj = m_sourceComp->create(context ? context : qmlContext(this));
    if (!obj) {
        qWarning() << "[LazyLoader] Could not create item:" << m_sourceComp->errorString();
        return;
    }

    m_item = obj;
    m_item->setParent(this);
    emit itemChanged();
    emit loaded();
}

} // namespace qs::shim
