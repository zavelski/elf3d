# Elf3D 0.15.0

Elf3D 0.15.0 adds bounded input lookahead to the Model file writer for
applications that drive source reads and output work independently.

## Changes

- `ModelWriteSource::read_window` returns the number of bytes written and an
  optional continuation, allowing a bounded queue to span metadata and short geometry
  streams without a separate writer request for each stream.
- `ModelFileWriter::provide_window` consumes those frames and reports when
  a repeated pass invalidates prefetched input. Applications discard the old
  queue on restart and resume from the current writer request.
- Source replacement and revision checks, transactional output and cancellation
  remain in force. The sequential `read`/`provide` interface remains available.
- Regression coverage exercises both input interfaces with GLB and external
  glTF output, including repeated passes and source-lifetime checks.

## Windows package

Extract `elf3d-viewer-0.15.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The standard archive contains Viewer, Cmd, `elf3d.dll`,
guides and license notices. Verify it against `SHA256SUMS.txt`.

## Requirements and compatibility

- Windows x64 and Microsoft Visual C++ v14 x64 Redistributable at least as recent
  as MSVC 19.51. Viewer requires OpenGL 4.1 core; Cmd requires no graphics driver.
- Source builds require Visual Studio 2026, v145, Windows SDK 10.0.26100.0 and
  PowerShell 7.6.5 or newer.
- The Model API has new methods and input-result types. Rebuild consumers against
  matching 0.15.0 headers, libraries, toolchain and shared CRT configuration.
- Input queues and cancellation policy remain application-owned. Each packet
  stays within the existing 2 MiB bound; continuations retain no Document view.

Elf3D source is MIT licensed. Third-party software retains its own terms and
notices in `THIRD_PARTY.md` and `third_party_licenses`.
