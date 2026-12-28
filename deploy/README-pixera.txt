Genesis PIXERA RenderBridge Extension
=====================================

Local WIP testing
-----------------
After double-clicking BUILD-AND-RUN.bat, use:

  <repo>\out\ExtGenesis\ExtGenesis.dll

Point PIXERA at that DLL. Keep the sibling folders next to it
(assets\, scenes\, shaders\, onnxruntime.dll).

Install (playback machine)
--------------------------
Copy the entire ExtGenesis folder to:
  <PIXERA>\build_<version>\data\rxExt\ExtGenesis\
for example
  C:\Program Files\AV Stumpfl\Pixera\build_26-1_R_44\data\rxExt\ExtGenesis\
GenesisSetup does this for every build_* folder it finds.

Required files
--------------
  ExtGenesis.dll
  Genesis.manifest.json
  scenes/   (drop your .genesis / .gns shows here — fills the Scene dropdown)
  assets/   (bundled resources; assets/scenes/ is also scanned into Show)

Runtime dependency
------------------
ExtGenesis is built with MSVC and requires the Visual C++ 2015–2022 Redistributable (x64):
  https://learn.microsoft.com/en-us/cpp/windows/latest-supported-vc-redist

The Genesis Editor is NOT required on playback machines.

Scene loading
-------------
- Select shows via the RenderBridge parameter "Scene" (show_select).
- To confirm output, pick pixera_visibility_test: yellow cube, green sphere, blue stage.
- default is an empty scene. Saved editor shows keep OSC bind IP/port/listening.
- The dropdown is filled from folders next to ExtGenesis.dll:
    scenes/
    assets/scenes/
  then from the scenes of the GENESIS version installed on this machine.
- To load a scene from anywhere, put its full path in "Scene Path", for example
    D:\Shows\MyShow.genesis
  Quotes from Explorer's "Copy as path" are fine. Scene Path overrides the dropdown;
  clear it to use the dropdown again. Every playback machine needs that path.
- The PIXERA camera drives the view. Turn on "Use Scene Camera" to use the camera saved in
  the scene instead. If PIXERA supplies no camera, the scene camera is used.
- PIXERA logs the version and folder of the loaded DLL plus every scene it found.
  If the dropdown looks out of date, check there that PIXERA loaded the DLL you updated.

See docs/pixera-integration.md and docs/pixera-clean-machine-checklist.md.
