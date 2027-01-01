#pragma once

// Where wallpapers are looked for while no folder has been chosen. Windows may
// have moved Pictures into OneDrive with a plain one left behind in the user's
// folder, and people use either, so all of them count. Shared by the shell and
// the `caelestia` tool.

#include <windows.h>
#include <shlobj.h>

#include <cwchar>
#include <filesystem>
#include <string>
#include <vector>

namespace wallpapers {

// The one Windows itself calls Pictures comes first: the shell's default.
inline std::vector<std::filesystem::path> defaultFolders() {
    std::vector<std::filesystem::path> folders;
    const auto add = [&folders](const std::filesystem::path& pictures) {
        auto folder = (pictures / L"Wallpapers").lexically_normal();
        for (const auto& other : folders) {
            if (_wcsicmp(other.c_str(), folder.c_str()) == 0)
                return;
        }
        folders.push_back(std::move(folder));
    };
    const auto variable = [](const wchar_t* name) {
        wchar_t value[32768]{};
        const DWORD length = GetEnvironmentVariableW(name, value, 32768);
        return std::wstring(value, length < 32768 ? length : 0);
    };

    PWSTR known = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_Pictures, 0, nullptr, &known)))
        add(known);
    CoTaskMemFree(known);
    for (const wchar_t* base : { L"USERPROFILE", L"OneDrive" }) {
        if (const auto folder = variable(base); !folder.empty())
            add(std::filesystem::path(folder) / L"Pictures");
    }
    return folders;
}

} // namespace wallpapers
