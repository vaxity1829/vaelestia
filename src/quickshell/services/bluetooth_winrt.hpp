#pragma once

// The WinRT side of Quickshell.Bluetooth, kept free of Qt (whose keyword macros
// clash with the WinRT headers).

#include <functional>
#include <string>
#include <vector>

namespace btwin {

struct Device {
    std::wstring id;
    std::wstring name;
    std::wstring address;
    std::wstring category; // "Audio.Headphone", "Input.Mouse", ...
    bool connected = false;
};

struct Snapshot {
    bool present = false; // there is a Bluetooth radio
    bool on = false;
    std::vector<Device> devices; // paired ones
};

// Calls `changed` from a thread of its own, every few seconds and after each
// request. Only one may run.
void start(std::function<void(const Snapshot&)> changed);
void stop();

void setRadio(bool on);
void unpair(const std::wstring& id);
// Connecting and pairing have no public interface: Windows does them.
void openSettings();

} // namespace btwin
