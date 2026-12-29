#include "bluetooth_winrt.hpp"

#include <windows.h>
#include <shellapi.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Devices.Bluetooth.h>
#include <winrt/Windows.Devices.Enumeration.h>
#include <winrt/Windows.Devices.Radios.h>

#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <set>
#include <thread>

namespace btwin {

namespace {

namespace bt = winrt::Windows::Devices::Bluetooth;
namespace devices = winrt::Windows::Devices::Enumeration;
namespace radios = winrt::Windows::Devices::Radios;
using winrt::Windows::Foundation::IReferenceArray;

std::thread worker;
std::mutex mutex;
std::condition_variable wake;
std::deque<std::function<void()>> requests;
bool stopping = false;

std::wstring text(const winrt::hstring& value) {
    return std::wstring(value.c_str(), value.size());
}

radios::Radio bluetoothRadio() {
    for (const auto& radio : radios::Radio::GetRadiosAsync().get()) {
        if (radio.Kind() == radios::RadioKind::Bluetooth)
            return radio;
    }
    return nullptr;
}

void addPaired(const winrt::hstring& selector, Snapshot& snapshot, std::set<std::wstring>& seen) {
    // A phone or headset that speaks both kinds of Bluetooth is listed by both,
    // possibly under two addresses: the second kind only adds new names.
    std::set<std::wstring> names;
    for (const auto& device : snapshot.devices)
        names.insert(device.name);
    const auto properties = winrt::single_threaded_vector<winrt::hstring>(
        { L"System.Devices.Aep.IsConnected", L"System.Devices.Aep.DeviceAddress", L"System.Devices.Aep.Category" });
    for (const auto& info : devices::DeviceInformation::FindAllAsync(
             selector, properties, devices::DeviceInformationKind::AssociationEndpoint)
             .get()) {
        Device device;
        device.id = text(info.Id());
        device.name = text(info.Name());
        const auto values = info.Properties();
        device.connected = winrt::unbox_value_or<bool>(values.TryLookup(L"System.Devices.Aep.IsConnected"), false);
        device.address
            = text(winrt::unbox_value_or<winrt::hstring>(values.TryLookup(L"System.Devices.Aep.DeviceAddress"), L""));
        if (const auto value = values.TryLookup(L"System.Devices.Aep.Category")) {
            if (const auto list = value.try_as<IReferenceArray<winrt::hstring>>()) {
                const auto categories = list.Value();
                if (categories.size())
                    device.category = text(categories[0]);
            }
        }
        if (!device.name.empty() && !names.count(device.name)
            && seen.insert(device.address.empty() ? device.id : device.address).second)
            snapshot.devices.push_back(std::move(device));
    }
}

Snapshot read() {
    Snapshot snapshot;
    const radios::Radio radio = bluetoothRadio();
    if (!radio)
        return snapshot;
    snapshot.present = true;
    snapshot.on = radio.State() == radios::RadioState::On;
    std::set<std::wstring> seen;
    addPaired(bt::BluetoothDevice::GetDeviceSelectorFromPairingState(true), snapshot, seen);
    addPaired(bt::BluetoothLEDevice::GetDeviceSelectorFromPairingState(true), snapshot, seen);
    return snapshot;
}

void post(std::function<void()> request) {
    {
        const std::lock_guard lock(mutex);
        requests.push_back(std::move(request));
    }
    wake.notify_one();
}

} // namespace

void start(std::function<void(const Snapshot&)> changed) {
    if (worker.joinable())
        return;
    stopping = false;
    worker = std::thread([changed = std::move(changed)] {
        winrt::init_apartment(winrt::apartment_type::multi_threaded);
        std::unique_lock lock(mutex);
        while (!stopping) {
            while (!requests.empty()) {
                const auto request = std::move(requests.front());
                requests.pop_front();
                lock.unlock();
                try {
                    request();
                } catch (const winrt::hresult_error&) {
                    // Windows refused; the next reading shows the truth.
                }
                lock.lock();
            }
            lock.unlock();
            try {
                changed(read());
            } catch (const winrt::hresult_error&) {
                changed({});
            }
            lock.lock();
            wake.wait_for(lock, std::chrono::seconds(4), [] { return stopping || !requests.empty(); });
        }
        lock.unlock();
        winrt::uninit_apartment();
    });
}

void stop() {
    if (!worker.joinable())
        return;
    {
        const std::lock_guard lock(mutex);
        stopping = true;
    }
    wake.notify_one();
    worker.join();
}

void setRadio(bool on) {
    post([on] {
        radios::Radio::RequestAccessAsync().get();
        if (const radios::Radio radio = bluetoothRadio())
            radio.SetStateAsync(on ? radios::RadioState::On : radios::RadioState::Off).get();
    });
}

void unpair(const std::wstring& id) {
    post([id] {
        const auto info = devices::DeviceInformation::CreateFromIdAsync(
            id, {}, devices::DeviceInformationKind::AssociationEndpoint)
                              .get();
        info.Pairing().UnpairAsync().get();
    });
}

void openSettings() {
    ShellExecuteW(nullptr, L"open", L"ms-settings:bluetooth", nullptr, nullptr, SW_SHOWNORMAL);
}

} // namespace btwin
