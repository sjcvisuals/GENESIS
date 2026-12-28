#pragma once

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace genesis {

// Optional search roots checked before cwd / executable directory.
// Used by RenderBridge extension and Genesis Player for module-relative assets.
void setAssetSearchRoots(std::span<const std::filesystem::path> roots);
void clearAssetSearchRoots();

// Resolves an asset path for manual launches (cwd may differ from repo root).
// Search order: absolute, configured roots, cwd-relative, executable-relative.
std::filesystem::path resolveAssetPath(const std::filesystem::path& path);

// UTF-8 <-> path. On Windows the std::string overloads use the ANSI code page and throw
// for characters outside it, so host-supplied paths must go through these.
std::filesystem::path pathFromUtf8(std::string_view text);
std::string pathToUtf8(const std::filesystem::path& path);

// SPIR-V shaders for renderer pipelines. Search order: compile-time path (if it
// exists), module/exe-relative shaders/spv, then configured asset search roots.
std::filesystem::path resolveShaderDirectory();

} // namespace genesis
