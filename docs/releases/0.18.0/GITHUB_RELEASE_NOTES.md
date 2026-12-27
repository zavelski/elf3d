# Elf3D 0.18.0

PBR now adds screen-space ambient occlusion for contact shading around nearby
surfaces. In **Rendering**, **Ambient Occlusion** defaults to **0.35**. Set it
to **0** to disable the effect.

The default PBR lighting and Standard tone mapping make dark surface detail
easier to see. Transmission rendering is more stable for thin glass and
overlapping panes.

Move with **W/S**, **A/D** and **Q/E** while the pointer is over **3D View**.
During a left drag, any movement key switches rotation to the camera position
for the rest of the gesture. **Shift+S** activates **Select**.

## Windows package

Extract `elf3d-viewer-0.18.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive contains Viewer, Cmd, `elf3d.dll`, guides and
license notices. Verify it against `SHA256SUMS.txt`.

## Requirements

- Windows x64, OpenGL 4.1 core and a Microsoft Visual C++ v14 x64
  Redistributable at least as recent as MSVC 19.51.
- Source builds use Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and
  PowerShell 7.6.5 or newer.
- Rebuild C++ consumers against matching 0.18.0 headers, libraries, toolchain
  and shared CRT configuration.

Elf3D source is MIT licensed. Third-party notices are in `THIRD_PARTY.md` and
`third_party_licenses`.
