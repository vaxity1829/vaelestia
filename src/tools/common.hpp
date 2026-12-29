#pragma once

// Shared by the small stand-in programs the shell runs in place of Linux
// command line tools. They are GUI-subsystem programs so that running one never
// flashes a console; output goes to whatever handles the caller provided.

#include <windows.h>

#include <string>
#include <vector>

namespace tool {

inline std::string utf8(const std::wstring& text) {
    if (text.empty())
        return {};
    const int length = WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
    std::string result(length, '\0');
    WideCharToMultiByte(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length, nullptr, nullptr);
    return result;
}

inline std::wstring wide(const std::string& text) {
    if (text.empty())
        return {};
    const int length = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    std::wstring result(length, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), result.data(), length);
    return result;
}

inline bool write(DWORD stream, const std::string& text) {
    DWORD written = 0;
    return WriteFile(GetStdHandle(stream), text.data(), static_cast<DWORD>(text.size()), &written, nullptr) != FALSE;
}

inline bool print(const std::string& line) {
    return write(STD_OUTPUT_HANDLE, line + "\n");
}

inline int fail(const std::string& message, int code = 1) {
    write(STD_ERROR_HANDLE, "Error: " + message + "\n");
    return code;
}

} // namespace tool
