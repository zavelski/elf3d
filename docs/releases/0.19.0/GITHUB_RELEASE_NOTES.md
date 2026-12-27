# Elf3D 0.19.0

Node transforms now keep double precision when you open and save a glTF or
GLB file. This preserves small offsets in models with large coordinates.
Cmd also uses double precision when rotating the model. The writer preserves
string values in `asset.extras` and accepts mixed-case file extensions.

## C++ applications

- Rebuild with matching 0.19.0 headers and libraries. `NodeView::local_matrix`
  uses `Double4x4`. Scene adds precise local and world matrix access and
  keeps its existing float accessors.
- Call `ModelFileWriter::plan_replacements()` before writing JSON to
  review which file would be replaced. With this option, a separate glTF
  export reuses identical resources or chooses free names for new ones.
  Other models can keep using their original buffers and textures.
- Use `release_decoded_image_pixels()` on a Document or Scene to free
  eligible decoded PNG and JPEG pixels. Encoded image data stays available
  for export and texture uploads.

## Windows package

Extract `elf3d-viewer-0.19.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive contains Viewer, Cmd, `elf3d.dll`, guides and
license notices. Verify it against `SHA256SUMS.txt`.

## Requirements

- Windows x64, OpenGL 4.1 core and a Microsoft Visual C++ v14 x64
  Redistributable at least as recent as MSVC 19.52.
- Source builds use Visual Studio 2026, v145, Windows SDK 10.0.26100.0
  and PowerShell 7.6.5 or newer.

Elf3D source is MIT licensed. Third-party notices are in `THIRD_PARTY.md` and
`third_party_licenses`.
