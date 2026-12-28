#include "runtime/RuntimePaths.hpp"

#include "platform/Paths.hpp"
#include "platform/Version.hpp"

#include <algorithm>
#include <cctype>
#include <system_error>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace genesis {

namespace {

std::string trim(std::string_view text) {
    std::string out(text);
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.front()))) {
        out.erase(out.begin());
    }
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) {
        out.pop_back();
    }
    return out;
}

bool equalsIgnoreCase(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) {
        return false;
    }
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

std::string toLower(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

// Non-throwing: half-typed paths and unreachable shares must not fail the stream.
bool isFile(const std::filesystem::path& path) {
    std::error_code ec;
    return !path.empty() && std::filesystem::is_regular_file(path, ec);
}

bool isDocumentPath(const std::filesystem::path& path) {
    const std::string ext = toLower(pathToUtf8(path.extension()));
    return ext == ".json" || ext == ".scene";
}

bool isGnsPath(const std::filesystem::path& path) {
    const std::string ext = toLower(pathToUtf8(path.extension()));
    return ext == ".gns" || ext == ".genesis";
}

// Pixera clip dropdown: packaged shows only (.gns / .genesis), like Notch .dfx.
// Authoring .scene.json / glTF stay loadable by explicit resource string, but are
// not listed until expose-from-Genesis lands.
bool isPackagedShowFile(const std::filesystem::path& path) {
    return isGnsPath(path);
}

std::optional<std::filesystem::path> tryResolvePath(const std::filesystem::path& candidate) {
    if (isFile(candidate)) {
        return std::filesystem::absolute(candidate);
    }
    return std::nullopt;
}

RuntimeSceneResource classifyPath(const std::filesystem::path& path) {
    if (isGnsPath(path)) {
        return {RuntimeSceneKind::Gns, path};
    }
    if (isDocumentPath(path)) {
        return {RuntimeSceneKind::Document, path};
    }
    return {RuntimeSceneKind::Gltf, path};
}

// Appends packaged shows below directory. relative_root empty means absolute entries.
void scanShowDirectory(const std::filesystem::path& directory,
                       const std::filesystem::path& relative_root,
                       std::unordered_set<std::string>& seen, std::vector<std::string>& shows) {
    std::error_code ec;
    std::vector<std::filesystem::path> files;
    std::filesystem::recursive_directory_iterator it(
        directory, std::filesystem::directory_options::skip_permission_denied, ec);
    for (const std::filesystem::recursive_directory_iterator end; !ec && it != end;
         it.increment(ec)) {
        if (isPackagedShowFile(it->path()) && isFile(it->path())) {
            files.push_back(it->path());
        }
    }
    std::sort(files.begin(), files.end());
    for (const std::filesystem::path& file : files) {
        // The key is relative to the scanned folder, so the copies Setup places in both
        // Scenes/ and assets/scenes/ (and Windows' case-insensitive aliases) collapse.
        if (!seen.insert(toLower(pathToUtf8(file.lexically_relative(directory)))).second) {
            continue;
        }
        shows.push_back(
            pathToUtf8(relative_root.empty() ? file : file.lexically_relative(relative_root)));
    }
}

} // namespace

void setRuntimeAssetRoots(const std::filesystem::path& module_dir,
                          const std::vector<std::filesystem::path>& extra_roots) {
    if (module_dir.empty()) {
        clearRuntimeAssetRoots();
        return;
    }

    std::vector<std::filesystem::path> roots = {
        module_dir,
        module_dir / "Assets",
        module_dir / "assets",
        module_dir / "Scenes",
        module_dir / "scenes",
        module_dir / "Assets" / "scenes",
        module_dir / "assets" / "scenes",
    };
    roots.insert(roots.end(), extra_roots.begin(), extra_roots.end());
    setAssetSearchRoots(roots);
}

void clearRuntimeAssetRoots() {
    clearAssetSearchRoots();
}

std::optional<RuntimeSceneResource> resolveRuntimeSceneResource(
    const std::filesystem::path& module_dir, std::string_view resource,
    const std::function<std::string(std::string_view)>& resolve_storage) {
    const std::string trimmed = trim(resource);
    if (trimmed.empty() || equalsIgnoreCase(trimmed, "demo") || equalsIgnoreCase(trimmed, "default") ||
        equalsIgnoreCase(trimmed, "builtin")) {
        return RuntimeSceneResource{RuntimeSceneKind::Demo, {}};
    }

    const std::filesystem::path requested = pathFromUtf8(trimmed);
    if (requested.is_absolute()) {
        if (auto resolved = tryResolvePath(requested)) {
            return classifyPath(*resolved);
        }
    }

    if (resolve_storage) {
        const std::string storage_path = resolve_storage(trimmed);
        if (!storage_path.empty()) {
            if (auto resolved = tryResolvePath(pathFromUtf8(storage_path))) {
                return classifyPath(*resolved);
            }
        }
    }

    if (!module_dir.empty()) {
        const std::filesystem::path candidates[] = {
            module_dir / "Scenes" / requested,
            module_dir / "scenes" / requested,
            module_dir / "assets" / "scenes" / requested,
            module_dir / "Assets" / "Scenes" / requested,
            module_dir / "Assets" / "scenes" / requested,
            module_dir / "assets" / requested,
            module_dir / "Assets" / requested,
            module_dir / requested,
        };
        for (const std::filesystem::path& candidate : candidates) {
            if (auto resolved = tryResolvePath(candidate)) {
                return classifyPath(*resolved);
            }
        }
    }

    try {
        if (auto resolved = tryResolvePath(resolveAssetPath(requested))) {
            return classifyPath(*resolved);
        }
    } catch (const std::exception&) {
    }
    return std::nullopt;
}

std::string normalizeScenePath(std::string_view text) {
    // Hosts may count the terminator in the string size.
    std::string out = trim(text.substr(0, text.find('\0')));
    if (out.size() >= 2 && (out.front() == '"' || out.front() == '\'') && out.back() == out.front()) {
        out = trim(std::string_view(out).substr(1, out.size() - 2));
    }
    return out;
}

std::vector<std::string> scanRuntimeShowResources(
    const std::filesystem::path& module_dir,
    const std::vector<std::filesystem::path>& extra_directories) {
    std::vector<std::string> shows;
    std::unordered_set<std::string> seen;

    // Order matters: hosts store the dropdown index, so project shows beside the DLL come
    // first and shows found elsewhere are appended.
    if (!module_dir.empty()) {
        for (const char* folder :
             {"scenes", "Scenes", "assets/scenes", "Assets/Scenes", "Assets/scenes"}) {
            scanShowDirectory(module_dir / folder, module_dir, seen, shows);
        }
    }
    for (const std::filesystem::path& directory : extra_directories) {
        scanShowDirectory(directory, {}, seen, shows);
    }

    if (shows.empty()) {
        shows.push_back("default");
    }
    return shows;
}

std::vector<std::string> runtimeShowLabels(const std::vector<std::string>& shows) {
    std::vector<std::string> labels;
    std::unordered_map<std::string, int> uses;
    for (const std::string& show : shows) {
        labels.push_back(show == "default" || show == "demo" || show == "builtin"
                             ? std::string("Built-in Demo")
                             : pathToUtf8(pathFromUtf8(show).stem()));
        ++uses[toLower(labels.back())];
    }
    for (std::size_t i = 0; i < shows.size(); ++i) {
        if (uses[toLower(labels[i])] > 1) {
            const std::filesystem::path path = pathFromUtf8(shows[i]);
            labels[i] = pathToUtf8(path.filename()) + " (" +
                        pathToUtf8(path.parent_path().filename()) + ")";
        }
    }
    return labels;
}

InstalledGenesis findInstalledGenesis() {
    InstalledGenesis installed;
#if defined(_WIN32)
    // Inno Setup uninstall entry; the id is AppId in installer/Genesis.iss.
    constexpr const wchar_t* kUninstallKey =
        L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\"
        L"{A7B3C4D5-E6F7-4890-ABCD-EF1234567890}_is1";
    const auto read = [&](const wchar_t* value) -> std::wstring {
        wchar_t buffer[1024]{};
        DWORD bytes = sizeof(buffer);
        if (RegGetValueW(HKEY_LOCAL_MACHINE, kUninstallKey, value,
                         RRF_RT_REG_SZ | RRF_SUBKEY_WOW6464KEY, nullptr, buffer,
                         &bytes) != ERROR_SUCCESS) {
            return {};
        }
        return buffer;
    };

    const std::wstring location = read(L"InstallLocation");
    if (location.empty()) {
        return installed;
    }
    const std::filesystem::path root(location);
    installed.scene_directories = {
        root / "PixeraExtension" / "Scenes",
        root / "Editor" / "assets" / "scenes",
        root / "Player" / "assets" / "scenes",
    };
    if (read(L"DisplayVersion") == GENESIS_VERSION_WSTRING) {
        installed.asset_roots = {root / "PixeraExtension", root / "Editor", root / "Player"};
    }
#endif
    return installed;
}

} // namespace genesis
