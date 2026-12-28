// Headless regression smoke for Help → Check for Updates… against the real WinSparkle DLL.
// The in-app "Checking…" panel must close by itself once the check ends.
//
// Usage: genesis_update_check_smoke <appcast-url> [--dismiss]
//   --dismiss  close WinSparkle's own dialog mid-check (point the URL at a feed that hangs)

#include "platform/AutoUpdate.hpp"

#include <imgui.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>

namespace {

BOOL CALLBACK findDialog(HWND hwnd, LPARAM out) {
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    char title[128] = {};
    GetWindowTextA(hwnd, title, sizeof(title));
    if (pid == GetCurrentProcessId() && IsWindowVisible(hwnd) && std::strcmp(title, "Software Update") == 0) {
        *reinterpret_cast<HWND*>(out) = hwnd;
        return FALSE;
    }
    return TRUE;
}

HWND winSparkleDialog() {
    HWND hwnd = nullptr;
    EnumWindows(findDialog, reinterpret_cast<LPARAM>(&hwnd));
    return hwnd;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::fprintf(stderr, "usage: %s <appcast-url> [--dismiss]\n", argv[0]);
        return 2;
    }
    const bool dismiss = argc > 2 && std::strcmp(argv[2], "--dismiss") == 0;

    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = ImVec2(1280.0f, 720.0f);
    io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;

    auto& updater = genesis::AutoUpdate::instance();
    genesis::AutoUpdateConfig config{};
    config.appcast_url = argv[1];
    config.check_on_startup = false;
    updater.configure(config);
    updater.init();

    bool open = true;
    updater.checkWithUi();

    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    const auto elapsed = [&] { return std::chrono::duration<double>(Clock::now() - start).count(); };
    constexpr double kTimeoutSeconds = 20.0;
    double dismissed_at = -1.0;
    bool ended_before_dismiss = false;

    while (open && elapsed() < kTimeoutSeconds) {
        io.DeltaTime = 1.0f / 60.0f;
        ImGui::NewFrame();
        updater.drawUi(&open);
        ImGui::Render();

        if (dismiss && dismissed_at < 0.0) {
            if (!open) {
                ended_before_dismiss = true;
            } else if (elapsed() > 2.0) {
                if (HWND dialog = winSparkleDialog()) {
                    PostMessageA(dialog, WM_CLOSE, 0, 0);
                    dismissed_at = elapsed();
                }
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }

    const double ended_at = elapsed();
    updater.shutdown();
    ImGui::DestroyContext();

    if (open) {
        std::fprintf(stderr, "FAIL: panel still checking after %.0fs%s\n", kTimeoutSeconds,
                     dismiss && dismissed_at < 0.0 ? " (WinSparkle dialog never appeared)" : "");
        return 1;
    }
    if (ended_before_dismiss) {
        std::fprintf(stderr, "FAIL: check ended before the dialog was dismissed\n");
        return 1;
    }
    std::printf("PASS: panel closed after %.2fs\n", ended_at);
    return 0;
}
