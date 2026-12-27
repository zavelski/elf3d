# Elf3D 0.20.0

Viewer now combines baked light and shadows with reflections on polished
surfaces, clearcoat, emission and glass transmission. Open **Rendering >
PBR > Lighting** and leave **Lightmaps** on **Auto**. Surfaces with a usable
lightmap use **Baked PBR**. The others keep realtime lighting and the
configured ambient occlusion. Baked surfaces skip this extra darkening.

## Lighting controls

- Use **Lightmap Only** to inspect irradiance on white or **Realtime** to
  preview the model without its lightmaps.
- **Auto baked exposure** estimates the brightness once during scene
  preparation. Turn it off to adjust baked exposure independently of
  realtime exposure. Rotate the environment to move reflections.

## glTF and GLB

- Open and save optional material `KHR_lightmap` bindings with UV0 or UV1
  and an intensity factor. Linear RGB16 PNG maps retain their precision.
  A second UV set alone does not enable baked lighting.
- Import normalized signed BYTE and SHORT tangents in files that declare
  `KHR_mesh_quantization` as both used and required.

## C++ applications

Rebuild with matching 0.20.0 headers and libraries. The layouts of
`ModelMaterialDescription`, `EnvironmentLighting`, `SceneStatistics` and
`SceneGraphicsPreparationStatus` have changed. The preparation status
can report an absolute exposure estimate. The viewport accepts a baked
exposure offset relative to the display exposure.

## Windows package

Extract `elf3d-viewer-0.20.0-windows-x64.zip` and keep `assets` beside
`elf3d_viewer.exe`. The archive includes Viewer, Cmd, `elf3d.dll`, guides
and license notices. Verify the archive against `SHA256SUMS.txt`.

## Requirements

- Windows x64, OpenGL 4.1 core and a Microsoft Visual C++ v14 x64
  Redistributable at least as recent as MSVC 19.52.
- Source builds use Visual Studio 2026, v145, Windows SDK 10.0.26100.0
  and PowerShell 7.6.5 or newer.

Elf3D source is MIT licensed. Third-party notices are in `THIRD_PARTY.md`
and `third_party_licenses`.
