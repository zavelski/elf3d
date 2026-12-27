# Elf3D 0.14.0

Elf3D 0.14.0 expands interactive scene inspection, visualization and deliberate
file/settings workflows in the reference Viewer.

## Changes

- Nine toolbar presets with independent options: PBR, Textured, Unlit, Solid,
  Solid + Wireframe, Wireframe, Normals, Face Orientation and UV Checker.
- Opaque Solid + Wireframe with antialiased triangle edges. Optional hidden edges,
  density fading and material overlays use the existing indexed geometry;
  ordinary PBR without edges does not acquire a geometry shader.
- Mesh Tree and Primitive List, sortable resource tables, filtered range selection,
  read-only aggregate Properties, relationship reveal and selected-subtree feedback.
- Save As for every interactive save entry point; Ctrl+O opens a model,
  Ctrl+S and Ctrl+Shift+S open Save As. Existing destinations require confirmation.
- Explicit Save Settings and Reset Settings, independent preset state, and the
  default Scene Browser/inspector split. Unsaved session settings are not autosaved.
- White default viewport background, composed independently of exposure and
  tone mapping. Preserve authored material appearance and geometric picking semantics.

## Windows package

Extract `elf3d-viewer-0.14.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The standard archive contains Viewer, Cmd, `elf3d.dll`,
guides and license notices. Verify it against `SHA256SUMS.txt`.

## Requirements and compatibility

- Windows x64 and Microsoft Visual C++ v14 x64 Redistributable at least as recent
  as MSVC 19.51. Viewer requires OpenGL 4.1 core; Cmd requires no graphics driver.
- Source builds require Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and
  PowerShell 7.6.5 or newer.
- Public C++ structures and methods have expanded. Rebuild every consumer against
  matching 0.14.0 headers, libraries, toolchain and shared CRT configuration.
- Geometry diagnostics are opaque; Textured/Unlit retain base-color alpha modes.
  Hidden-edge annotation does not enable picking through foreground geometry.
  Picking remains geometric and does not test texture alpha.

Elf3D source is MIT licensed. Third-party software retains its own terms and
notices in `THIRD_PARTY.md` and `third_party_licenses`.
