#pragma once

// Where uDWM.dll keeps its functions. It exports none of the ones wanted, so
// their places come from the symbol file Microsoft publishes for each build.

#include <windows.h>
#include <dbghelp.h>
#include <winhttp.h>

#include <string>
#include <vector>

namespace corners {

struct Image {
    GUID pdb{};
    DWORD age = 0;
    DWORD size = 0; // once loaded
};

// Reads the name of a file's symbols out of the file.
inline bool imageOf(const std::wstring& file, Image& image) {
    const HMODULE module
        = LoadLibraryExW(file.c_str(), nullptr, LOAD_LIBRARY_AS_IMAGE_RESOURCE | LOAD_LIBRARY_AS_DATAFILE);
    if (!module)
        return false;
    const auto* base = reinterpret_cast<const BYTE*>(reinterpret_cast<ULONG_PTR>(module) & ~ULONG_PTR{ 3 });
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* headers = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    image.size = headers->OptionalHeader.SizeOfImage;
    const IMAGE_DATA_DIRECTORY& directory = headers->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    const auto* entry = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY*>(base + directory.VirtualAddress);
    bool found = false;
    for (DWORD i = 0; i < directory.Size / sizeof(*entry) && !found; ++i, ++entry) {
        struct CodeView {
            DWORD signature;
            GUID guid;
            DWORD age;
        };
        if (entry->Type != IMAGE_DEBUG_TYPE_CODEVIEW || entry->SizeOfData < sizeof(CodeView))
            continue;
        const auto* record = reinterpret_cast<const CodeView*>(base + entry->AddressOfRawData);
        if (record->signature == 0x53445352 /* RSDS */) {
            image.pdb = record->guid;
            image.age = record->age;
            found = true;
        }
    }
    FreeLibrary(module);
    return found;
}

// The symbol server's name for that build of the symbols.
inline std::wstring symbolKey(const Image& image) {
    wchar_t key[48]{};
    const GUID& id = image.pdb;
    swprintf_s(key, L"%08lX%04hX%04hX%02X%02X%02X%02X%02X%02X%02X%02X%lX", id.Data1, id.Data2, id.Data3, id.Data4[0],
        id.Data4[1], id.Data4[2], id.Data4[3], id.Data4[4], id.Data4[5], id.Data4[6], id.Data4[7], image.age);
    return key;
}

// Downloads https://host/path to `file`, whole or not at all.
inline bool download(const std::wstring& host, const std::wstring& path, const std::wstring& file) {
    bool done = false;
    const HINTERNET session = WinHttpOpen(L"Vaelestia", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
    const HINTERNET connection
        = session ? WinHttpConnect(session, host.c_str(), INTERNET_DEFAULT_HTTPS_PORT, 0) : nullptr;
    const HINTERNET request = connection ? WinHttpOpenRequest(connection, L"GET", path.c_str(), nullptr,
                                             WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE)
                                         : nullptr;
    DWORD status = 0;
    DWORD size = sizeof(status);
    if (request && WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0)
        && WinHttpReceiveResponse(request, nullptr)
        && WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status,
            &size, nullptr)
        && status == 200) {
        const std::wstring partial = file + L".part";
        const HANDLE out = CreateFileW(partial.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
        if (out != INVALID_HANDLE_VALUE) {
            std::vector<char> buffer(1 << 16);
            DWORD read = 0;
            DWORD written = 0;
            unsigned long long total = 0;
            done = true;
            while (done) {
                if (!WinHttpReadData(request, buffer.data(), static_cast<DWORD>(buffer.size()), &read))
                    done = false;
                else if (read == 0)
                    break;
                else
                    done = (total += read) < (256ull << 20) && WriteFile(out, buffer.data(), read, &written, nullptr)
                        && written == read;
            }
            CloseHandle(out);
            done = done && total > 0 && MoveFileExW(partial.c_str(), file.c_str(), MOVEFILE_REPLACE_EXISTING);
            if (!done)
                DeleteFileW(partial.c_str());
        }
    }
    for (const HINTERNET handle : { request, connection, session }) {
        if (handle)
            WinHttpCloseHandle(handle);
    }
    return done;
}

struct Wanted {
    const wchar_t* declaration; // as "float CClass::function(void)"
    DWORD* offset;
};

// A declaration without the parts that differ between builds or only clutter.
inline std::wstring plain(std::wstring text) {
    for (const wchar_t* part : { L" __ptr64", L"__cdecl ", L"public: ", L"private: ", L"protected: ", L"virtual " }) {
        const size_t length = wcslen(part);
        for (size_t at = text.find(part); at != std::wstring::npos; at = text.find(part, at))
            text.erase(at, length);
    }
    return text;
}

// Fills in the offsets found in `symbols`, which must be `image`'s.
inline bool findSymbols(const std::wstring& symbols, const Image& image, const std::vector<Wanted>& wanted) {
    static int token = 0;
    const HANDLE process = &token; // any value not already in use
    SymSetOptions(SYMOPT_PUBLICS_ONLY | SYMOPT_EXACT_SYMBOLS | SYMOPT_FAIL_CRITICAL_ERRORS | SYMOPT_NO_PROMPTS);
    if (!SymInitializeW(process, nullptr, FALSE))
        return false;
    bool right = false;
    const DWORD64 base = 0x10000000;
    if (SymLoadModuleExW(process, nullptr, symbols.c_str(), nullptr, base, image.size, nullptr, 0)) {
        IMAGEHLP_MODULEW64 info{};
        info.SizeOfStruct = sizeof(info);
        right = SymGetModuleInfoW64(process, base, &info) && info.SymType == SymPdb
            && IsEqualGUID(info.PdbSig70, image.pdb);
    }
    struct Search {
        const std::vector<Wanted>& wanted;
        DWORD64 base;
    } search{ wanted, base };
    if (right) {
        SymEnumSymbolsW(
            process, base, L"*",
            [](PSYMBOL_INFOW symbol, ULONG, PVOID context) -> BOOL {
                const Search& search = *static_cast<const Search*>(context);
                if (symbol->Name[0] != L'?')
                    return TRUE;
                wchar_t readable[1024]{};
                if (!UnDecorateSymbolNameW(symbol->Name, readable, 1024, UNDNAME_COMPLETE))
                    return TRUE;
                const std::wstring declaration = plain(readable);
                for (const Wanted& each : search.wanted) {
                    if (declaration == each.declaration)
                        *each.offset = static_cast<DWORD>(symbol->Address - search.base);
                }
                return TRUE;
            },
            &search);
    }
    SymCleanup(process);
    return right;
}

} // namespace corners
