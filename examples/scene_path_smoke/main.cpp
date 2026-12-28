// Smoke for the ExtGenesis Scene dropdown scan and manual Scene Path (no Vulkan).
#include "platform/Paths.hpp"
#include "runtime/RuntimePaths.hpp"
#include "scene/GnsPackage.hpp"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

namespace {

int g_failures = 0;

void expect(bool cond, const char* msg) {
    if (!cond) {
        std::fprintf(stderr, "scene_path_smoke: FAIL %s\n", msg);
        ++g_failures;
    }
}

void writeShow(const fs::path& path) {
    fs::create_directories(path.parent_path());
    std::ofstream(path) << R"({"format":"gns","version":1,"scene_ref":"show.scene.json"})";
}

bool resolvesTo(const fs::path& module_dir, const std::string& text, const fs::path& expected) {
    const auto resolved = genesis::resolveRuntimeSceneResource(module_dir, text);
    std::error_code ec;
    return resolved && fs::equivalent(resolved->path, expected, ec);
}

} // namespace

int main() {
    using Strings = std::vector<std::string>;

    const fs::path root = fs::temp_directory_path() / "genesis_scene_path_smoke";
    fs::remove_all(root);
    const fs::path module_dir = root / "ExtGenesis";
    const fs::path installed = root / "GENESIS" / "Editor" / "assets" / "scenes";
    // Not representable in the default Western code page, so ANSI conversions would throw.
    const fs::path elsewhere = root / genesis::pathFromUtf8("Predstavenie \xC4\x8D\xC5\x88 \xE6\x98\xA0");

    // Setup ships the same packages in both Scenes/ and assets/scenes/.
    for (const char* folder : {"scenes", "assets/scenes"}) {
        writeShow(module_dir / folder / "default.gns");
        writeShow(module_dir / folder / "pixera_visibility_test.gns");
    }
    writeShow(installed / "pixera_visibility_test.gns");
    writeShow(installed / "Installed Only.genesis");

    Strings shows = genesis::scanRuntimeShowResources(module_dir, {installed, root / "missing"});
    expect(genesis::runtimeShowLabels(shows) ==
               Strings{"default", "pixera_visibility_test", "Installed Only"},
           "packaged and installed shows listed once each");
    for (const std::string& show : shows) {
        expect(genesis::resolveRuntimeSceneResource(module_dir, show).has_value(),
               "every listed show resolves");
    }

    shows = genesis::scanRuntimeShowResources(root / "LoneDll", {installed});
    expect(genesis::runtimeShowLabels(shows) == Strings{"Installed Only", "pixera_visibility_test"},
           "DLL without folders falls back to installed shows");
    expect(genesis::scanRuntimeShowResources(root / "LoneDll") == Strings{"default"},
           "nothing found keeps the built-in entry");

    writeShow(module_dir / "scenes" / "a" / "Show.gns");
    writeShow(module_dir / "scenes" / "b" / "Show.gns");
    const Strings labels = genesis::runtimeShowLabels(genesis::scanRuntimeShowResources(module_dir));
    expect(std::count(labels.begin(), labels.end(), "Show.gns (a)") == 1 &&
               std::count(labels.begin(), labels.end(), "Show.gns (b)") == 1,
           "same-named shows get distinct labels");

    expect(genesis::normalizeScenePath("  \"D:\\Shows\\My Show.genesis\"\r\n") ==
               "D:\\Shows\\My Show.genesis",
           "Copy-as-path quotes and whitespace stripped");
    expect(genesis::normalizeScenePath(" \"\" ").empty(), "empty quotes mean unset");
    expect(genesis::normalizeScenePath(std::string_view("a.gns\0", 6)) == "a.gns",
           "terminator stripped");

    const fs::path manual = elsewhere / "Show.genesis";
    writeShow(manual);
    std::string full_path = genesis::pathToUtf8(manual);
    expect(resolvesTo(module_dir, full_path, manual), "full UTF-8 path resolves");
#if defined(_WIN32)
    std::replace(full_path.begin(), full_path.end(), '/', '\\');
    expect(resolvesTo(module_dir, full_path, manual), "backslash path resolves");
#endif
    try {
        genesis::GnsPackage::load(manual);
    } catch (const std::exception& ex) {
        std::fprintf(stderr, "  %s\n", ex.what());
        expect(false, "package at non-ANSI path loads");
    }
    expect(resolvesTo(module_dir, "a/Show.gns", module_dir / "scenes" / "a" / "Show.gns"),
           "relative path resolves beside the DLL");
    expect(!genesis::resolveRuntimeSceneResource(module_dir, genesis::pathToUtf8(elsewhere)),
           "folder is not a scene");
    expect(!genesis::resolveRuntimeSceneResource(
               module_dir, genesis::pathToUtf8(elsewhere / "Missing.genesis")),
           "missing file is not a scene");

    fs::remove_all(root);
    if (g_failures == 0) {
        std::puts("scene_path_smoke: OK");
    }
    return g_failures == 0 ? 0 : 1;
}
