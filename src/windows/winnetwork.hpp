#pragma once

#include <qobject.h>
#include <qqmlintegration.h>
#include <qtimer.h>
#include <qvariantlist.h>

namespace caelestia::win {

// Wi-Fi + adapter connectivity via wlanapi.dll / GetAdaptersAddresses.
// Note (Win11 24H2+): WlanGetAvailableNetworkList returns ACCESS_DENIED when OS
// Location Services are off; availability degrades gracefully.
class WinNetwork : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool wifiAvailable READ wifiAvailable NOTIFY connectivityChanged)
    Q_PROPERTY(bool wifiConnected READ wifiConnected NOTIFY connectivityChanged)
    Q_PROPERTY(QString wifiSsid READ wifiSsid NOTIFY connectivityChanged)
    Q_PROPERTY(int wifiSignal READ wifiSignal NOTIFY connectivityChanged)
    Q_PROPERTY(bool ethernetConnected READ ethernetConnected NOTIFY connectivityChanged)
    Q_PROPERTY(QVariantList networks READ networks NOTIFY networksChanged)

public:
    explicit WinNetwork(QObject* parent = nullptr);

    [[nodiscard]] bool wifiAvailable() const;
    [[nodiscard]] bool wifiConnected() const;
    [[nodiscard]] QString wifiSsid() const;
    [[nodiscard]] int wifiSignal() const;
    [[nodiscard]] bool ethernetConnected() const;
    [[nodiscard]] QVariantList networks() const;

    Q_INVOKABLE void refresh();
    Q_INVOKABLE void scanNetworks();

signals:
    void connectivityChanged();
    void networksChanged();

private:
    QTimer m_timer;
    bool m_wifiConnected = false;
    QString m_wifiSsid;
    int m_wifiSignal = 0;
    bool m_ethernetConnected = false;
    bool m_wifiApiOpened = false;
    QVariantList m_networks;
    void* m_wlanHandle = nullptr;
};

} // namespace caelestia::win
