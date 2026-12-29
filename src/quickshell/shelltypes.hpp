#pragma once

// Quickshell compatibility shims for the Windows port.
// These provide the subset of the Quickshell API that Caelestia's QML uses.

#include <qobject.h>
#include <qpointer.h>
#include <qqmlcomponent.h>
#include <qqmlengine.h>
#include <qqmlintegration.h>
#include <qqmllist.h>
#include <qqmlparserstatus.h>
#include <qurl.h>
#include <qvariant.h>

namespace qs::shim {

// `Singleton` (root of pragma-Singleton QML files), `ShellRoot` (root of
// shell.qml) and `Scope` all behave the same: an invisible object that owns
// whatever is declared inside it.
class ObjectContainer : public QObject {
    Q_OBJECT
    Q_PROPERTY(QQmlListProperty<QObject> children READ children)
    Q_CLASSINFO("DefaultProperty", "children")

public:
    using QObject::QObject;

    QQmlListProperty<QObject> children();

private:
    static void dataAppend(QQmlListProperty<QObject>* prop, QObject* value);
    static qsizetype dataCount(QQmlListProperty<QObject>* prop);
    static QObject* dataAt(QQmlListProperty<QObject>* prop, qsizetype index);
    static void dataClear(QQmlListProperty<QObject>* prop);
    QList<QObject*> m_data;
};

class Singleton : public ObjectContainer {
    Q_OBJECT
    QML_NAMED_ELEMENT(Singleton)
};

// There is no config reload on Windows; `watchFiles` is accepted and unused.
class ShellSettings : public QObject {
    Q_OBJECT
    QML_ANONYMOUS

    Q_PROPERTY(bool watchFiles MEMBER m_watchFiles NOTIFY watchFilesChanged)

public:
    using QObject::QObject;

signals:
    void watchFilesChanged();

private:
    bool m_watchFiles = false;
};

class ShellRoot : public ObjectContainer {
    Q_OBJECT
    QML_NAMED_ELEMENT(ShellRoot)
    // Upstream: `settings.watchFiles: true` (quickshell reload behaviour).
    Q_PROPERTY(qs::shim::ShellSettings* settings READ settings CONSTANT)

public:
    explicit ShellRoot(QObject* parent = nullptr);

    [[nodiscard]] ShellSettings* settings() const;

private:
    ShellSettings* const m_settings;
};

class Scope : public ObjectContainer {
    Q_OBJECT
    QML_NAMED_ELEMENT(Scope)
};

// Instantiates its delegate per model entry, exposing `instances` and `modelData`
class Variants : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Variants)
    Q_CLASSINFO("DefaultProperty", "delegate")

    Q_PROPERTY(QVariant model READ model WRITE setModel NOTIFY modelChanged)
    Q_PROPERTY(QQmlComponent* delegate READ delegate WRITE setDelegate NOTIFY delegateChanged)
    Q_PROPERTY(QVariantList instances READ instances NOTIFY instancesChanged)

public:
    explicit Variants(QObject* parent = nullptr);
    ~Variants() override;

    [[nodiscard]] const QVariant& model() const;
    void setModel(const QVariant& model);

    [[nodiscard]] QQmlComponent* delegate() const;
    void setDelegate(QQmlComponent* delegate);

    [[nodiscard]] const QVariantList& instances() const;

    Q_INVOKABLE QObject* at(qsizetype index) const;

signals:
    void modelChanged();
    void delegateChanged();
    void instancesChanged();

private:
    void rebuild();
    void teardown();
    void forget(QObject* instance);

    QVariant m_model;
    QVariantList m_entries;
    QQmlComponent* m_delegate = nullptr;
    QVariantList m_instances;
    QList<QObject*> m_created;
    QVariantList m_values; // model value of each created instance
};

// Lazily creates its single delegate object
class LazyLoader : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(LazyLoader)
    Q_CLASSINFO("DefaultProperty", "sourceComp")

    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(bool activeAsync READ activeAsync WRITE setActiveAsync NOTIFY activeAsyncChanged)
    Q_PROPERTY(QObject* item READ item NOTIFY itemChanged)
    Q_PROPERTY(QQmlComponent* sourceComp READ sourceComp WRITE setSourceComp NOTIFY sourceCompChanged)

public:
    explicit LazyLoader(QObject* parent = nullptr);
    ~LazyLoader() override;

    [[nodiscard]] bool active() const;
    void setActive(bool active);

    [[nodiscard]] bool activeAsync() const;
    void setActiveAsync(bool async);

    [[nodiscard]] QObject* item() const;

    [[nodiscard]] QQmlComponent* sourceComp() const;
    void setSourceComp(QQmlComponent* comp);

signals:
    void activeChanged();
    void activeAsyncChanged();
    void itemChanged();
    void sourceCompChanged();
    void loaded();

private:
    void updateItem();
    void loadItem();

    // Nothing is created until something asks for it.
    bool m_active = false;
    QQmlComponent* m_sourceComp = nullptr;
    QPointer<QObject> m_item; // the item may destroy itself
};

// Upstream keeps these values across Quickshell's hot reload, keyed by
// reloadableId. The compiled shell never reloads, so they are ordinary QML
// properties that start at their declared defaults.
class PersistentProperties : public QObject, public QQmlParserStatus {
    Q_OBJECT
    Q_INTERFACES(QQmlParserStatus)
    QML_NAMED_ELEMENT(PersistentProperties)

    Q_PROPERTY(QString reloadableId MEMBER m_reloadableId NOTIFY reloadableIdChanged)

public:
    using QObject::QObject;

    void classBegin() override {}

    void componentComplete() override { emit loaded(); }

signals:
    void reloadableIdChanged();
    void loaded();
    void reloaded();

private:
    QString m_reloadableId;
};
} // namespace qs::shim
