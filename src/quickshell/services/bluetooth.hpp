#pragma once

// Quickshell.Bluetooth on Windows, over WinRT (bluetooth_winrt.cpp): the radio
// can be switched and paired devices are listed and forgotten. Windows offers no
// way to connect or pair from another program, so those open its own settings.

#include <qhash.h>
#include <qobject.h>
#include <qqmlintegration.h>

#include "../objectmodel.hpp"
#include "bluetooth_winrt.hpp"

namespace qs::services::shim {

class BluetoothDeviceState : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(BluetoothDeviceState)
    QML_SINGLETON

public:
    enum Enum : quint8 { Disconnected = 0, Connected = 1, Disconnecting = 2, Connecting = 3 };
    Q_ENUM(Enum)
};

class BluetoothDevice : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(BluetoothDevice)
    QML_UNCREATABLE("BluetoothDevice instances are provided by Bluetooth")

    Q_PROPERTY(QString name MEMBER m_name NOTIFY changed)
    Q_PROPERTY(QString deviceName MEMBER m_name NOTIFY changed)
    Q_PROPERTY(QString address MEMBER m_address NOTIFY changed)
    Q_PROPERTY(QString icon MEMBER m_icon NOTIFY changed)
    Q_PROPERTY(bool paired MEMBER m_paired NOTIFY changed)
    Q_PROPERTY(bool bonded MEMBER m_paired NOTIFY changed)
    Q_PROPERTY(bool pairing MEMBER m_pairing NOTIFY changed)
    Q_PROPERTY(bool trusted MEMBER m_trusted NOTIFY changed)
    Q_PROPERTY(bool blocked MEMBER m_blocked NOTIFY changed)
    Q_PROPERTY(bool wakeAllowed MEMBER m_wakeAllowed NOTIFY changed)
    Q_PROPERTY(bool connected READ connected WRITE setConnected NOTIFY changed)
    Q_PROPERTY(bool batteryAvailable MEMBER m_batteryAvailable NOTIFY changed)
    Q_PROPERTY(double battery MEMBER m_battery NOTIFY changed)
    Q_PROPERTY(qs::services::shim::BluetoothDeviceState::Enum state MEMBER m_state NOTIFY changed)

public:
    using QObject::QObject;

    [[nodiscard]] bool connected() const { return m_connected; }

    void setConnected(bool connected) {
        if (connected != m_connected)
            btwin::openSettings();
    }

    Q_INVOKABLE void pair() { btwin::openSettings(); }

    Q_INVOKABLE void cancelPair() {}

    Q_INVOKABLE void forget() { btwin::unpair(m_id.toStdWString()); }

    Q_INVOKABLE void connect() { setConnected(true); }

    Q_INVOKABLE void disconnect() { setConnected(false); }

    void update(const btwin::Device& device);

signals:
    void changed();

private:
    QString m_id;
    QString m_name;
    QString m_address;
    QString m_icon;
    bool m_paired = false;
    bool m_pairing = false;
    bool m_trusted = false;
    bool m_blocked = false;
    bool m_wakeAllowed = false;
    bool m_connected = false;
    bool m_batteryAvailable = false;
    double m_battery = 0.0;
    BluetoothDeviceState::Enum m_state = BluetoothDeviceState::Disconnected;
};

class BluetoothAdapter : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(BluetoothAdapter)
    QML_UNCREATABLE("BluetoothAdapter instances are provided by Bluetooth")

    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY changed)
    Q_PROPERTY(bool discovering READ discovering WRITE setDiscovering NOTIFY changed)
    Q_PROPERTY(bool discoverable MEMBER m_discoverable NOTIFY changed)
    Q_PROPERTY(bool pairable MEMBER m_pairable NOTIFY changed)
    Q_PROPERTY(QString name MEMBER m_name NOTIFY changed)

public:
    using QObject::QObject;

    [[nodiscard]] bool enabled() const { return m_enabled; }

    void setEnabled(bool enabled) {
        if (enabled == m_enabled)
            return;
        m_enabled = enabled; // the switch must not bounce back meanwhile
        btwin::setRadio(enabled);
        emit changed();
    }

    [[nodiscard]] bool discovering() const { return false; }

    void setDiscovering(bool discovering) {
        if (discovering)
            btwin::openSettings();
        emit changed();
    }

    void update(bool enabled) {
        if (enabled == m_enabled)
            return;
        m_enabled = enabled;
        emit changed();
    }

signals:
    void changed();

private:
    bool m_enabled = false;
    bool m_discoverable = false;
    bool m_pairable = false;
    QString m_name;
};

class Bluetooth : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Bluetooth)
    QML_SINGLETON

    Q_PROPERTY(qs::services::shim::BluetoothAdapter* defaultAdapter READ defaultAdapter NOTIFY defaultAdapterChanged)
    Q_PROPERTY(qs::shim::ObjectModel* adapters READ adapters CONSTANT)
    Q_PROPERTY(qs::shim::ObjectModel* devices READ devices CONSTANT)

public:
    explicit Bluetooth(QObject* parent = nullptr);

    ~Bluetooth() override;
    Q_DISABLE_COPY_MOVE(Bluetooth)

    [[nodiscard]] BluetoothAdapter* defaultAdapter() const { return m_adapter; }

    [[nodiscard]] qs::shim::ObjectModel* adapters() const { return m_adapters; }

    [[nodiscard]] qs::shim::ObjectModel* devices() const { return m_devices; }

signals:
    void defaultAdapterChanged();

private:
    void apply(const btwin::Snapshot& snapshot);

    qs::shim::ObjectModel* const m_adapters;
    qs::shim::ObjectModel* const m_devices;
    BluetoothAdapter* m_adapter = nullptr;
    QHash<QString, BluetoothDevice*> m_byId;
};

} // namespace qs::services::shim
