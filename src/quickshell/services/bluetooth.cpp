#include "bluetooth.hpp"

#include <qcoreapplication.h>
#include <qpointer.h>

namespace qs::services::shim {

using Qt::StringLiterals::operator""_s;

namespace {

// The names upstream's icon lookup understands.
QString iconFor(const QString& category) {
    if (category.startsWith(u"Audio"_s))
        return u"audio-headphones"_s;
    if (category.contains(u"Mouse"_s))
        return u"input-mouse"_s;
    if (category.contains(u"Keyboard"_s))
        return u"input-keyboard"_s;
    if (category.contains(u"Gaming"_s))
        return u"input-gaming"_s;
    if (category.contains(u"Phone"_s))
        return u"phone"_s;
    if (category.startsWith(u"Computer"_s))
        return u"computer"_s;
    return u"bluetooth"_s;
}

} // namespace

void BluetoothDevice::update(const btwin::Device& device) {
    const QString id = QString::fromStdWString(device.id);
    const QString name = QString::fromStdWString(device.name);
    const QString address = QString::fromStdWString(device.address).toUpper();
    const QString icon = iconFor(QString::fromStdWString(device.category));
    if (id == m_id && name == m_name && address == m_address && icon == m_icon && device.connected == m_connected)
        return;
    m_id = id;
    m_name = name;
    m_address = address;
    m_icon = icon;
    m_paired = true;
    m_connected = device.connected;
    m_state = device.connected ? BluetoothDeviceState::Connected : BluetoothDeviceState::Disconnected;
    emit changed();
}

Bluetooth::Bluetooth(QObject* parent)
    : QObject(parent)
    , m_adapters(new qs::shim::ObjectModel(this))
    , m_devices(new qs::shim::ObjectModel(this)) {
    const QPointer<Bluetooth> self(this);
    btwin::start([self](const btwin::Snapshot& snapshot) {
        QMetaObject::invokeMethod(
            qApp,
            [self, snapshot] {
                if (self)
                    self->apply(snapshot);
            },
            Qt::QueuedConnection);
    });
}

Bluetooth::~Bluetooth() {
    btwin::stop();
}

void Bluetooth::apply(const btwin::Snapshot& snapshot) {
    if (snapshot.present) {
        const bool added = !m_adapter;
        if (added)
            m_adapter = new BluetoothAdapter(this);
        m_adapter->update(snapshot.on);
        if (added) {
            m_adapters->setObjects({ m_adapter });
            emit defaultAdapterChanged();
        }
    } else if (m_adapter) {
        m_adapters->clear();
        m_adapter->deleteLater();
        m_adapter = nullptr;
        emit defaultAdapterChanged();
    }

    QHash<QString, BluetoothDevice*> found;
    QList<QObject*> list;
    for (const auto& device : snapshot.devices) {
        const QString id = QString::fromStdWString(device.id);
        BluetoothDevice* object = m_byId.take(id);
        if (!object)
            object = new BluetoothDevice(this);
        object->update(device);
        found.insert(id, object);
        list.append(object);
    }
    const auto gone = m_byId;
    m_byId = found;
    m_devices->setObjects(list);
    for (auto* device : gone)
        device->deleteLater();
}

} // namespace qs::services::shim
