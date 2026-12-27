# Elf3D 0.15.1

Elf3D 0.15.1 improves Model image loading, file output and import diagnostics.
It also includes the bounded writer lookahead introduced in the 0.15.0 source.

## Changes

- Repeated identical PNG/JPEG streams reuse decoded storage during one load.
  Image records and metadata remain distinct, and replacing one image leaves
  other records unchanged. Resource limits still count every logical image.
- File output buffers sequential reads and writes packed floating-point
  attributes in bounded blocks without changing their emitted representation.
- Import reports clearer diagnostics and applies per-texture fallback to
  undecodable images. Invalid references, unsupported required content and
  resource-limit violations remain errors.
- Application tools receive scene and viewport references within each operation;
  temporary presentation state expires before scene replacement.

## Windows package

Extract `elf3d-viewer-0.15.1-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive contains Viewer, Cmd, `elf3d.dll`, guides and
license notices. Verify the archive against `SHA256SUMS.txt`.

## Requirements and compatibility

- Windows x64 and Microsoft Visual C++ v14 x64 Redistributable at least as recent
  as MSVC 19.51. Viewer requires OpenGL 4.1 core; Cmd requires no graphics driver.
- Source builds use Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and
  PowerShell 7.6.5 or newer.
- Rebuild C++ consumers against matching 0.15.1 headers, libraries, toolchain
  and shared CRT configuration. The sequential and windowed writer interfaces
  retain their source identity, revision and cancellation checks.

Elf3D source is MIT licensed. Third-party software retains its own terms and
notices in `THIRD_PARTY.md` and `third_party_licenses`.
