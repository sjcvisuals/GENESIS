# PIXERA clean-machine verification checklist

Run on a Windows machine **without** Visual Studio, Vulkan SDK, or the GENESIS source tree.

## Package under test

**Option A — installer (recommended)**

Run `build\package\GenesisSetup-*.exe` (or download it from [GitHub Releases](https://github.com/sjcvisuals/GENESIS/releases)), leave **Full installation** selected unless you need less, and complete the wizard. See [install-windows.md](install-windows.md).

**Option B — manual copy**

Copy `out\ExtGenesis\` (from `BUILD-AND-RUN.bat`) to:

```
C:\Program Files\AV Stumpfl\Pixera\build_<version>\data\rxExt\ExtGenesis\
```

Or browse to that folder via PIXERA's generic RenderBridge extension picker.

WIP builds are Debug. Shipping installer builds are separate (`scripts\package-installer.ps1`).

## Prerequisites (playback machine)

| Requirement | How to verify |
|-------------|---------------|
| Windows 10/11 x64 | `winver` |
| GPU driver with Vulkan 1.1+ | Device Manager → Display adapter; vendor driver installed |
| PIXERA with RenderBridge API 1.2 | Extension loads without API version mismatch |
| [VC++ 2015–2022 Redistributable (x64)](https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist) | Install if DLL fails to load with missing `VCRUNTIME140.dll` / `MSVCP140.dll` |

**Not required:** Genesis Editor, CMake, Vulkan SDK, MSVC build tools.

## Folder layout

```
ExtGenesis/
  ExtGenesis.dll
  Genesis.manifest.json
  Scenes/
    default.gns
    default.scene.json
  Assets/
    test/          (bundled glTF meshes)
```

## Functional checks

- [ ] PIXERA loads `ExtGenesis.dll` without API version error
- [ ] Layer shows **Main** stream at expected resolution
- [ ] **Scene** dropdown lists each packaged scene once, including **pixera_visibility_test**
- [ ] Setup's Ready page lists `...\Pixera\build_<version>\data\rxExt\ExtGenesis` for each installed PIXERA version
- [ ] **Use Scene Camera** is off for a new clip; moving the PIXERA camera changes the perspective, right way up
- [ ] Turning **Use Scene Camera** on switches to the camera saved in the scene
- [ ] **medusa** shows two rings of bubbles, also while the timeline is stopped
- [ ] **Scene Path** set to a full path outside the DLL folder overrides the dropdown; clearing it returns to the dropdown
- [ ] Selecting **pixera_visibility_test** renders a bright yellow cube, green sphere, and blue stage
- [ ] Selecting bundled `default` stays empty (no auto cube)
- [ ] Empty / transparent background composites over clips (no solid black clear)
- [ ] **Position** / per-actor parameters move meshes in preview and output
- [ ] **Reload Scene** picks up editor-saved changes without restarting PIXERA
- [ ] Adapter LUID set correctly — output is not black
- [ ] Adding a new `.genesis` / `.gns` under `scenes/` appears in **Scene** within a second (may require stream restart for new actor parameters)

## Local RX.exe smoke test (optional)

On a dev machine with the RenderBridge SDK:

```powershell
third_party\render-bridge-sdk\RenderBridge\RX\RX.exe -script=extensions\ExtGenesis\run.lua
```

Confirm log lines: `GENESIS loaded show`, `GENESIS target_node`, no load errors.

## Failure triage

| Symptom | Likely cause |
|---------|----------------|
| DLL won't load | Missing VC++ redistributable or wrong architecture (need x64) |
| API version mismatch | Rebuild ExtGenesis from repo's vendored RenderBridge SDK 1.2 |
| Black output | Wrong adapter LUID |
| Scene not in dropdown | Compare the logged `v… from <folder>` with the DLL you installed; re-import if PIXERA uses another copy |
| Scene not found | Ensure `scenes/` (and/or `assets/scenes/`) exists next to the DLL |
| Parameters stale after new scene file | Restart stream — RenderBridge registers parameters at stream creation; new actors are added incrementally when possible |

---

*Update this checklist when deployment layout or parameter schema changes.*
