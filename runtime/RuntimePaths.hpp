#pragma once

#include "runtime/RuntimeScene.hpp"

#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace genesis {

// Configure module-relative asset search roots (extension / player module directory).
// extra_roots are searched last, after everything beside the module.
void setRuntimeAssetRoots(const std::filesystem::path& module_dir,
                          const std::vector<std::filesystem::path>& extra_roots = {});

void clearRuntimeAssetRoots();

// Resolve a show/scene resource string relative to module_dir and optional host storage.
std::optional<RuntimeSceneResource> resolveRuntimeSceneResource(
    const std::filesystem::path& module_dir, std::string_view resource,
    const std::function<std::string(std::string_view)>& resolve_storage = {});

// Clean up a hand-typed scene path: whitespace and the quotes added by Explorer's
// "Copy as path". Returns an empty string when nothing usable is left.
std::string normalizeScenePath(std::string_view text);

// Packaged shows for the clip dropdown. Shows beside the module are returned relative to
// module_dir; shows from extra_directories are appended as absolute paths. A show with the
// same location inside its folder is listed once, first folder wins.
std::vector<std::string> scanRuntimeShowResources(
    const std::filesystem::path& module_dir,
    const std::vector<std::filesystem::path>& extra_directories = {});

// Dropdown labels, index-matched to shows. File stems, qualified where stems collide.
std::vector<std::string> runtimeShowLabels(const std::vector<std::string>& shows);

// GENESIS as installed by Setup on this machine (Windows only).
struct InstalledGenesis {
    std::vector<std::filesystem::path> scene_directories;
    // Only filled when the installed version matches this build: these hold shaders.
    std::vector<std::filesystem::path> asset_roots;
};
InstalledGenesis findInstalledGenesis();

} // namespace genesis
