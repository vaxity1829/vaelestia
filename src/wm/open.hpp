#pragma once

// Opening what the user clicked, as a double click would.

#include <string>
#include <thread>
#include <utility>

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>

namespace wm {

// Works on a thread of its own. Windows asks about a shortcut that leads nowhere
// (and the like) in a dialog that runs on the calling thread: on the shell's own
// it would run inside whatever was clicked, which closes meanwhile and takes the
// shell down with it.
inline void open(std::wstring file, std::wstring arguments = {}, std::wstring folder = {}) {
    std::thread([file = std::move(file), arguments = std::move(arguments), folder = std::move(folder)] {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
        SHELLEXECUTEINFOW info{};
        info.cbSize = sizeof(info);
        info.fMask = SEE_MASK_NOASYNC; // the thread ends once this returns
        info.lpFile = file.c_str();
        info.lpParameters = arguments.empty() ? nullptr : arguments.c_str();
        info.lpDirectory = folder.empty() ? nullptr : folder.c_str();
        info.nShow = SW_SHOWNORMAL;
        ShellExecuteExW(&info); // tells the user itself of what goes wrong
        if (com)
            CoUninitialize();
    }).detach();
}

} // namespace wm
