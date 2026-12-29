#include "ipchandler.hpp"

namespace qs::io {

namespace {

QList<IpcHandler*>& handlers() {
    static QList<IpcHandler*> list;
    return list;
}

} // namespace

IpcHandler::IpcHandler(QObject* parent)
    : QObject(parent) {
    handlers().append(this);
}

IpcHandler::~IpcHandler() {
    handlers().removeOne(this);
}

bool IpcHandler::call(const QString& target, const QString& function, const QStringList& args) {
    const QByteArray name = function.toUtf8();
    for (auto* handler : std::as_const(handlers())) {
        if (handler->target() != target)
            continue;
        if (args.isEmpty())
            return QMetaObject::invokeMethod(handler, name.constData());
        if (args.size() == 1)
            return QMetaObject::invokeMethod(handler, name.constData(), args.at(0));
    }
    return false;
}

QString IpcHandler::target() const {
    return m_target;
}

void IpcHandler::setTarget(const QString& target) {
    if (m_target == target)
        return;
    m_target = target;
    emit targetChanged();
}

QQmlListProperty<QObject> IpcHandler::children() {
    return { this, nullptr,
        [](QQmlListProperty<QObject>* prop, QObject* value) {
            if (value)
                value->setParent(prop->object);
        },
        nullptr, nullptr, nullptr };
}

} // namespace qs::io
