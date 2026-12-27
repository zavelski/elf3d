# Elf3D 0.16.0

Viewer now offers three built-in PBR environments under **Rendering → Lighting
→ Environment**. Design Interior is the default.

- **Design Interior** gives near-neutral lighting from a contemporary interior
  with arched openings, curved ceiling lighting and rounded pendants.
- **Gothic Palace** adds colored stained-glass and candlelight reflections.
- **Studio** provides calibrated reference lighting with shaped softbox
  highlights.

OpenGL blends reflections across cubemap faces to remove abrupt seams.
**Save Settings** keeps the selected environment across launches.
**Reset Lighting** restores Design Interior.

## Windows package

Extract `elf3d-viewer-0.16.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive contains Viewer, Cmd, `elf3d.dll`, guides and
license notices. Verify it against `SHA256SUMS.txt`.

## Requirements

- Windows x64 and a Microsoft Visual C++ v14 x64 Redistributable at least as
  recent as MSVC 19.51. Viewer requires OpenGL 4.1 core.
- Source builds use Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and
  PowerShell 7.6.5 or newer.
- Rebuild C++ consumers against matching 0.16.0 headers, libraries, toolchain
  and shared CRT configuration.

Elf3D source is MIT licensed. Third-party notices are in `THIRD_PARTY.md` and
`third_party_licenses`.
