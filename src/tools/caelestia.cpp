// The parts of the `caelestia` command line tool the shell needs on Windows:
// colour schemes and remembering the chosen wallpaper. Recording is not ported.

#include "common.hpp"
#include "palette.hpp"
#include "../wm/wallpaperfolders.hpp"

#include <wincodec.h>

#include <algorithm>
#include <cctype>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <random>
#include <sstream>

namespace fs = std::filesystem;
using tool::fail;
using tool::utf8;
using tool::wide;

namespace {

// ── Places, the same ones the shell uses ────────────────────────────────────

std::wstring environment(const wchar_t* name) {
    wchar_t buffer[32768]{};
    const DWORD length = GetEnvironmentVariableW(name, buffer, 32768);
    return std::wstring(buffer, length < 32768 ? length : 0);
}

fs::path home() {
    const std::wstring unixHome = environment(L"HOME");
    return unixHome.empty() ? environment(L"USERPROFILE") : unixHome;
}

fs::path stateDirectory() {
    const std::wstring state = environment(L"XDG_STATE_HOME");
    return (state.empty() ? fs::path(environment(L"LOCALAPPDATA")) / L"State" : fs::path(state)) / L"caelestia";
}

fs::path configFile() {
    const std::wstring config = environment(L"XDG_CONFIG_HOME");
    return fs::path(config.empty() ? environment(L"LOCALAPPDATA") : config) / L"caelestia" / L"shell.json";
}

fs::path wallpaperFile() {
    return stateDirectory() / L"wallpaper" / L"path.txt";
}

fs::path schemeFile() {
    return stateDirectory() / L"scheme.json";
}

std::string read(const fs::path& path) {
    std::ifstream file(path, std::ios::binary);
    std::ostringstream text;
    text << file.rdbuf();
    return text.str();
}

// Replaced in one step: the shell is watching and must never see half a file.
bool write(const fs::path& path, const std::string& text) {
    std::error_code error;
    fs::create_directories(path.parent_path(), error);
    const fs::path partial = path.wstring() + L".new";
    {
        std::ofstream file(partial, std::ios::binary | std::ios::trunc);
        file << text;
        if (!file)
            return false;
    }
    return MoveFileExW(partial.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != FALSE;
}

// ── Schemes ─────────────────────────────────────────────────────────────────

struct Named {
    const char* name;
    const char* flavour;
    bool light; // the mode it was designed for
    unsigned surface, primary, secondary, tertiary;
};

// The base and accent colours of each theme's published palette.
constexpr Named kSchemes[] = {
    { "caelestia", "default", false, 0x191114, 0xffb0ca, 0xe2bdc7, 0xf0bc95 },
    { "catppuccin", "frappe", false, 0x303446, 0xca9ee6, 0x8caaee, 0xef9f76 },
    { "catppuccin", "latte", true, 0xeff1f5, 0x8839ef, 0x1e66f5, 0xfe640b },
    { "catppuccin", "macchiato", false, 0x24273a, 0xc6a0f6, 0x8aadf4, 0xf5a97f },
    { "catppuccin", "mocha", false, 0x1e1e2e, 0xcba6f7, 0x89b4fa, 0xfab387 },
    { "dracula", "default", false, 0x282a36, 0xbd93f9, 0x8be9fd, 0xff79c6 },
    { "everforest", "medium", false, 0x2d353b, 0xa7c080, 0x7fbbb3, 0xe69875 },
    { "gruvbox", "light", true, 0xfbf1c7, 0x9d0006, 0x427b58, 0xaf3a03 },
    { "gruvbox", "medium", false, 0x282828, 0xfabd2f, 0x8ec07c, 0xfe8019 },
    { "nord", "default", false, 0x2e3440, 0x88c0d0, 0x81a1c1, 0xb48ead },
    { "oled", "default", false, 0x000000, 0xa8c7fa, 0xc2c7d0, 0xd7bde4 },
    { "onedark", "default", false, 0x282c34, 0x61afef, 0xc678dd, 0xe5c07b },
    { "rosepine", "dawn", true, 0xfaf4ed, 0x907aa9, 0x56949f, 0xd7827e },
    { "rosepine", "main", false, 0x191724, 0xc4a7e7, 0x9ccfd8, 0xebbcba },
    { "rosepine", "moon", false, 0x232136, 0xc4a7e7, 0x9ccfd8, 0xea9a97 },
    { "solarized", "dark", false, 0x002b36, 0x268bd2, 0x2aa198, 0xcb4b16 },
    { "tokyonight", "night", false, 0x1a1b26, 0x7aa2f7, 0xbb9af7, 0xff9e64 },
};

struct Choice {
    std::string name = "dynamic"; // colours from the wallpaper
    std::string flavour = "default";
    std::string mode = "dark";
    std::string variant = "tonalspot";
};

// Reads back the fields of the file written below.
std::string field(const std::string& json, const std::string& key) {
    const std::string marker = "\"" + key + "\":\"";
    const size_t start = json.find(marker);
    if (start == std::string::npos)
        return {};
    const size_t from = start + marker.size();
    const size_t end = json.find('"', from);
    return end == std::string::npos ? std::string() : json.substr(from, end - from);
}

Choice current() {
    Choice choice;
    const std::string json = read(schemeFile());
    if (const std::string value = field(json, "name"); !value.empty())
        choice.name = value;
    if (const std::string value = field(json, "flavour"); !value.empty())
        choice.flavour = value;
    if (const std::string value = field(json, "mode"); !value.empty())
        choice.mode = value;
    if (const std::string value = field(json, "variant"); !value.empty())
        choice.variant = value;
    return choice;
}

const Named* find(const std::string& name, const std::string& flavour) {
    for (const Named& scheme : kSchemes) {
        if (name == scheme.name && (flavour.empty() || flavour == scheme.flavour))
            return &scheme;
    }
    return nullptr;
}

palette::Seeds seedsOf(const Named& scheme) {
    palette::Seeds seeds;
    seeds.primary = palette::tintOf(scheme.primary);
    seeds.secondary = palette::tintOf(scheme.secondary);
    seeds.tertiary = palette::tintOf(scheme.tertiary);
    seeds.neutral = palette::tintOf(scheme.surface);
    // A strongly coloured base would tint every surface heavily.
    seeds.neutral.chroma = std::min(seeds.neutral.chroma, 0.05);
    const double tone = palette::toneOf(scheme.surface);
    (scheme.light ? seeds.lightSurface : seeds.darkSurface) = tone;
    return seeds;
}

// ── The wallpaper's colours ─────────────────────────────────────────────────

// "Display wallpaper" off, as it is unless turned on, means the Windows
// wallpaper is what shows. Only what differs from the default is saved.
bool showsWindowsWallpaper() {
    std::string config = read(configFile());
    config.erase(std::remove_if(config.begin(), config.end(), [](unsigned char c) { return std::isspace(c); }),
        config.end());
    return config.find("\"wallpaperEnabled\":true") == std::string::npos;
}

fs::path visibleWallpaper() {
    if (showsWindowsWallpaper()) {
        // Windows' own copy of what is on screen; the original may be long gone.
        const fs::path shown
            = fs::path(environment(L"APPDATA")) / L"Microsoft" / L"Windows" / L"Themes" / L"TranscodedWallpaper";
        std::error_code error;
        if (fs::is_regular_file(shown, error))
            return shown;
        wchar_t path[MAX_PATH]{};
        if (SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) && path[0])
            return path;
    }
    return wide(read(wallpaperFile()));
}

struct Picture {
    bool ok = false;
    palette::Tint main, second;
    double tone = 50; // average brightness
};

Picture analyse(const fs::path& path) {
    Picture picture;
    constexpr UINT kSide = 64;
    std::vector<unsigned char> pixels(kSide * kSide * 4);
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
        return picture;
    IWICImagingFactory* factory = nullptr;
    IWICBitmapDecoder* decoder = nullptr;
    IWICBitmapFrameDecode* frame = nullptr;
    IWICBitmapScaler* scaler = nullptr;
    IWICFormatConverter* converter = nullptr;
    const bool loaded = SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                            IID_PPV_ARGS(&factory)))
        && SUCCEEDED(factory->CreateDecoderFromFilename(
            path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder))
        && SUCCEEDED(decoder->GetFrame(0, &frame)) && SUCCEEDED(factory->CreateBitmapScaler(&scaler))
        && SUCCEEDED(scaler->Initialize(frame, kSide, kSide, WICBitmapInterpolationModeFant))
        && SUCCEEDED(factory->CreateFormatConverter(&converter))
        && SUCCEEDED(converter->Initialize(scaler, GUID_WICPixelFormat32bppBGRA, WICBitmapDitherTypeNone, nullptr,
            0, WICBitmapPaletteTypeCustom))
        && SUCCEEDED(converter->CopyPixels(nullptr, kSide * 4, static_cast<UINT>(pixels.size()), pixels.data()));
    for (IUnknown* object : { static_cast<IUnknown*>(converter), static_cast<IUnknown*>(scaler),
             static_cast<IUnknown*>(frame), static_cast<IUnknown*>(decoder), static_cast<IUnknown*>(factory) }) {
        if (object)
            object->Release();
    }
    CoUninitialize();
    if (!loaded)
        return picture;

    // Hues in 10 degree bins, counted by how colourful each pixel is.
    double weight[36]{}, hue[36]{}, chroma[36]{}, tone = 0;
    for (size_t i = 0; i < pixels.size(); i += 4) {
        const unsigned rgb = pixels[i + 2] << 16 | pixels[i + 1] << 8 | pixels[i];
        const palette::Tint tint = palette::tintOf(rgb);
        const double light = palette::toneOf(rgb);
        tone += light;
        if (tint.chroma < 0.03 || light < 12 || light > 96)
            continue;
        const int bin = static_cast<int>(tint.hue / 10) % 36;
        weight[bin] += tint.chroma;
        hue[bin] += tint.hue * tint.chroma;
        chroma[bin] += tint.chroma * tint.chroma;
    }
    picture.ok = true;
    picture.tone = tone / (kSide * kSide);

    const int best = static_cast<int>(std::max_element(weight, weight + 36) - weight);
    if (weight[best] <= 0)
        return picture; // greyscale
    picture.main = { hue[best] / weight[best], chroma[best] / weight[best] };
    picture.second = { std::fmod(picture.main.hue + 60, 360), picture.main.chroma };
    double found = weight[best] * 0.15;
    for (int bin = 0; bin < 36; ++bin) {
        const int apart = std::min(std::abs(bin - best), 36 - std::abs(bin - best));
        if (apart >= 5 && weight[bin] > found) {
            found = weight[bin];
            picture.second = { hue[bin] / weight[bin], chroma[bin] / weight[bin] };
        }
    }
    return picture;
}

palette::Seeds seedsOf(const Picture& picture) {
    if (!picture.ok)
        return seedsOf(kSchemes[0]);
    const bool grey = picture.main.chroma == 0;
    palette::Seeds seeds;
    seeds.primary = { picture.main.hue, grey ? 0.0 : std::clamp(picture.main.chroma, 0.07, 0.13) };
    seeds.secondary = { picture.main.hue, grey ? 0.0 : 0.04 };
    seeds.tertiary = { picture.second.hue, grey ? 0.0 : 0.07 };
    seeds.neutral = { picture.main.hue, grey ? 0.0 : 0.012 };
    return seeds;
}

// ── Output ──────────────────────────────────────────────────────────────────

std::string object(const palette::Colours& colours) {
    std::string json = "{";
    for (const auto& [name, colour] : colours)
        json += (json.size() > 1 ? "," : "") + ("\"" + name + "\":\"" + colour + "\"");
    return json + "}";
}

palette::Colours colours(const Choice& choice, const Picture* picture) {
    const bool light = choice.mode == "light";
    if (choice.name == "dynamic")
        return palette::build(palette::withVariant(seedsOf(picture ? *picture : analyse(visibleWallpaper())), choice.variant),
            light);

    const Named* scheme = find(choice.name, choice.flavour);
    if (!scheme)
        scheme = &kSchemes[0];
    palette::Colours result = palette::build(palette::withVariant(seedsOf(*scheme), choice.variant), light);
    // As designed: the theme's own colours, not the nearest generated tone.
    if (choice.variant == "tonalspot" && light == scheme->light) {
        for (const char* name : { "primary", "surfaceTint" })
            palette::set(result, name, palette::hex(scheme->primary));
        palette::set(result, "secondary", palette::hex(scheme->secondary));
        palette::set(result, "tertiary", palette::hex(scheme->tertiary));
        for (const char* name : { "surface", "background" })
            palette::set(result, name, palette::hex(scheme->surface));
    }
    return result;
}

std::string document(const Choice& choice, const Picture* picture = nullptr) {
    return "{\"name\":\"" + choice.name + "\",\"flavour\":\"" + choice.flavour + "\",\"mode\":\"" + choice.mode
        + "\",\"variant\":\"" + choice.variant + "\",\"colours\":" + object(colours(choice, picture)) + "}";
}

int save(const Choice& choice, const Picture* picture = nullptr) {
    return write(schemeFile(), document(choice, picture)) ? 0 : fail("could not save the colour scheme");
}

int listSchemes() {
    // Grouped by name, as the launcher reads it.
    std::string json = "{";
    std::string open;
    for (const Named& scheme : kSchemes) {
        if (open != scheme.name) {
            if (!open.empty())
                json += "},";
            json += "\"" + std::string(scheme.name) + "\":{";
            open = scheme.name;
        } else {
            json += ",";
        }
        const Choice choice{ scheme.name, scheme.flavour, scheme.light ? "light" : "dark", "tonalspot" };
        json += "\"" + choice.flavour + "\":" + object(colours(choice, nullptr));
    }
    const Choice dynamic{ "dynamic", "default", current().mode, "tonalspot" };
    json += "},\"dynamic\":{\"default\":" + object(colours(dynamic, nullptr)) + "}}";
    tool::print(json);
    return 0;
}

int getScheme(const std::vector<std::wstring>& arguments) {
    const Choice choice = current();
    // "-nfv": one line each, in the order asked.
    for (const auto& argument : arguments) {
        if (argument.size() < 2 || argument[0] != L'-')
            continue;
        for (const wchar_t letter : argument.substr(1)) {
            if (letter == L'n')
                tool::print(choice.name);
            else if (letter == L'f')
                tool::print(choice.flavour);
            else if (letter == L'm')
                tool::print(choice.mode);
            else if (letter == L'v')
                tool::print(choice.variant);
        }
    }
    return 0;
}

int setScheme(const std::vector<std::wstring>& arguments) {
    Choice choice = current();
    std::string name, flavour, mode;
    for (size_t i = 0; i + 1 < arguments.size(); ++i) {
        const std::wstring& option = arguments[i];
        if (option == L"-n")
            name = utf8(arguments[++i]);
        else if (option == L"-f")
            flavour = utf8(arguments[++i]);
        else if (option == L"-m")
            mode = utf8(arguments[++i]);
        else if (option == L"-v")
            choice.variant = utf8(arguments[++i]);
    }
    if (!name.empty() || !flavour.empty()) {
        if (!name.empty())
            choice.name = name;
        if (choice.name == "dynamic") {
            choice.flavour = "default";
        } else {
            const Named* scheme = find(choice.name, flavour);
            if (!scheme)
                return fail("no such scheme: " + choice.name + " " + flavour);
            choice.flavour = scheme->flavour;
            choice.mode = scheme->light ? "light" : "dark";
        }
    }
    if (mode == "light" || mode == "dark")
        choice.mode = mode;
    return save(choice);
}

// The colours are saved before the path: the shell shows its preview colours
// until it sees the new path, so the other way round the old ones flash up.
// `takingOver`: the shell is about to show this picture in place of Windows'.
int setWallpaper(const fs::path& picture, bool smart, bool takingOver = false) {
    std::error_code error;
    if (!fs::is_regular_file(picture, error))
        return fail("no such file: " + utf8(picture.wstring()));
    int status = 0;
    Choice choice = current();
    if (choice.name == "dynamic" && (takingOver || !showsWindowsWallpaper())) {
        const Picture seen = analyse(picture);
        if (smart && seen.ok)
            choice.mode = seen.tone > 70 ? "light" : "dark";
        status = save(choice, &seen);
        // Time for the shell to hear of the colours before the path changes.
        Sleep(50);
    }
    if (!write(wallpaperFile(), utf8(picture.generic_wstring())))
        return fail("could not save the wallpaper choice");
    return status;
}

// The folder chosen in shell.json (paths.wallpaperDir), or nothing.
std::wstring chosenFolder() {
    const std::string config = read(configFile());
    size_t at = config.find("\"wallpaperDir\"");
    if (at == std::string::npos)
        return {};
    at = config.find('"', config.find(':', at));
    if (at == std::string::npos)
        return {};
    std::string value;
    for (++at; at < config.size() && config[at] != '"'; ++at) {
        if (config[at] == '\\' && at + 1 < config.size())
            ++at; // \\ and \/ : all that a Windows path is written with
        value += config[at];
    }
    std::wstring folder = wide(value);
    if (folder.starts_with(L"~"))
        folder.replace(0, 1, home().wstring());
    return folder;
}

// Where to pick from: the folders the shell lists.
std::vector<fs::path> wallpaperFolders() {
    const std::wstring forced = environment(L"CAELESTIA_WALLPAPERS_DIR");
    if (!forced.empty())
        return { forced };
    std::vector<fs::path> folders = wallpapers::defaultFolders();
    const std::wstring chosen = chosenFolder();
    if (!chosen.empty()
        && (folders.empty()
            || _wcsicmp(fs::path(chosen).lexically_normal().c_str(), folders.front().c_str()) != 0))
        return { chosen };
    return folders;
}

int randomWallpaper(bool smart) {
    const std::vector<fs::path> folders = wallpaperFolders();

    std::vector<fs::path> pictures;
    for (const fs::path& directory : folders) {
        std::error_code error;
        for (fs::recursive_directory_iterator it(directory, fs::directory_options::skip_permission_denied, error), end;
             !error && it != end; it.increment(error)) {
            std::wstring suffix = it->path().extension().wstring();
            std::transform(suffix.begin(), suffix.end(), suffix.begin(), [](wchar_t c) { return std::towlower(c); });
            if (suffix == L".jpg" || suffix == L".jpeg" || suffix == L".png" || suffix == L".webp" || suffix == L".gif"
                || suffix == L".bmp" || suffix == L".mp4" || suffix == L".webm")
                pictures.push_back(it->path());
        }
    }
    if (pictures.empty())
        return fail("no pictures in " + utf8(folders.empty() ? std::wstring() : folders.front().wstring()));
    // Not the one chosen already, where there is another: "random" is to change it.
    const std::wstring chosen = wide(read(wallpaperFile()));
    if (pictures.size() > 1) {
        std::erase_if(pictures, [&chosen](const fs::path& picture) {
            return _wcsicmp(picture.generic_wstring().c_str(), chosen.c_str()) == 0;
        });
    }
    std::mt19937 random(std::random_device{}());
    return setWallpaper(pictures[std::uniform_int_distribution<size_t>(0, pictures.size() - 1)(random)], smart);
}

// `caelestia shell <target> <function> [argument]`: the shell beside this program
// passes the call on to the copy that is running.
int callShell(const std::vector<std::wstring>& call) {
    wchar_t self[MAX_PATH]{};
    GetModuleFileNameW(nullptr, self, MAX_PATH);
    const fs::path shell = fs::path(self).parent_path() / L"vaelestia-shell.exe";
    std::wstring request = call[0] + L"." + call[1];
    if (call.size() > 2)
        request += L":" + call[2];
    for (size_t quote = request.find(L'"'); quote != std::wstring::npos; quote = request.find(L'"', quote + 2))
        request.insert(quote, 1, L'\\');
    std::wstring command = L"\"" + shell.wstring() + L"\" --call \"" + request + L"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(nullptr, command.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process))
        return fail("could not start the shell");
    // It may hand the focus on to the window the call opens.
    AllowSetForegroundWindow(process.dwProcessId);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return 0;
}

} // namespace

int wmain(int argc, wchar_t** argv) {
    const std::vector<std::wstring> arguments(argv + std::min(argc, 3), argv + argc);
    const std::wstring command = argc > 1 ? argv[1] : L"";
    const std::wstring option = argc > 2 ? argv[2] : L"";
    const bool smart = std::find(arguments.begin(), arguments.end(), L"--no-smart") == arguments.end();

    if (command == L"scheme") {
        if (option == L"list")
            return listSchemes();
        if (option == L"get")
            return getScheme(arguments);
        if (option == L"set")
            return setScheme(arguments);
        // The wallpaper on screen changed.
        if (option == L"refresh")
            return current().name == "dynamic" ? save(current()) : 0;
    }
    if (command == L"wallpaper") {
        if (option == L"-f" && !arguments.empty())
            return setWallpaper(
                arguments[0], smart, std::find(arguments.begin(), arguments.end(), L"--own") != arguments.end());
        if (option == L"-r")
            return randomWallpaper(smart);
        if (option == L"-p" && !arguments.empty()) {
            // The colours choosing this wallpaper would give.
            const Picture seen = analyse(arguments[0]);
            Choice choice = current();
            if (smart && seen.ok)
                choice.mode = seen.tone > 70 ? "light" : "dark";
            tool::print(document(choice, &seen));
            return 0;
        }
    }
    if (command == L"shell" && argc > 3)
        return callShell({ argv + 2, argv + argc });
    return fail("not supported on Windows", 2);
}
