# Elf3D 0.17.0

Viewer uses reversed-Z with a 32-bit floating-point viewport depth buffer on
supported OpenGL drivers. Closely spaced surfaces remain more distinguishable
at a distance, and picking and navigation use the same depth convention.

D24 remains the automatic fallback. **Window > Graphics** shows the active
mode and offers **Force D24 depth buffer**. Use **Window > Save Settings** and
restart Viewer to apply the preference. Surfaces on the same geometric plane
still need an explicit layering decision in the model.

glTF import accepts up to 128 MiB of encoded data per image and reports oversized
GLB image buffer views as image resource limit errors.

## Windows package

Extract `elf3d-viewer-0.17.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive contains Viewer, Cmd, `elf3d.dll`, guides and
license notices. Verify it against `SHA256SUMS.txt`.

## Requirements

- Windows x64, OpenGL 4.1 core and a Microsoft Visual C++ v14 x64
  Redistributable at least as recent as MSVC 19.51.
- Source builds use Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and
  PowerShell 7.6.5 or newer.
- Rebuild C++ consumers against matching 0.17.0 headers, libraries, toolchain
  and shared CRT configuration.

Elf3D source is MIT licensed. Third-party notices are in `THIRD_PARTY.md` and
`third_party_licenses`.
