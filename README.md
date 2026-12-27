<div align="center">

# Elf3D

**A focused C++20 3D visualization engine and Windows viewer for glTF 2.0.**

[![CI](https://github.com/zavelski/elf3d/actions/workflows/ci.yml/badge.svg)](https://github.com/zavelski/elf3d/actions/workflows/ci.yml)
[![Latest release](https://img.shields.io/github/v/release/zavelski/elf3d?display_name=tag&sort=semver)](https://github.com/zavelski/elf3d/releases/latest)
[![License](https://img.shields.io/github/license/zavelski/elf3d)](LICENSE)
![C++20](https://img.shields.io/badge/C%2B%2B-20-00599C)
![Platform](https://img.shields.io/badge/validated-Windows%20x64-0078D4)

[Download the viewer](https://github.com/zavelski/elf3d/releases/latest)
Р’В· [Viewer guide](docs/GUIDE.md)
Р’В· [C++ API](docs/PUBLIC_API.md)
Р’В· [glTF compatibility](docs/GLTF.md)

</div>

![Elf3D Viewer inspecting the Madame Walker Theatre scene](docs/assets/readme/elf3d-viewer-madame-walker-theatre.png)

<div align="center">
<sub>
Scene: <a href="https://sketchfab.com/3d-models/madame-walker-theatre-98ba4154bbb644bb9cb4d9c68d7dd87b">Madame Walker Theatre</a>
by <a href="https://sketchfab.com/iupuiul">IUPUI University Library</a>,
licensed under <a href="https://creativecommons.org/licenses/by/4.0/">CC BY 4.0</a>.
</sub>
</div>

## What is Elf3D?

Elf3D is a ready-to-run model inspector and a reusable 3D application platform.
Open a `.gltf` or `.glb`, explore its hierarchy and materials, select or hide
objects, measure surfaces, and inspect rendering and model statistics.

The standard application framework owns the native window, event loop, OpenGL
context, normalized input, frame sequence, final presentation, and teardown.
Applications own composition and concrete Components, Tools, and Workflows.
All graphical applications, including hidden capture and benchmark tools, use
`elf3d_app` and `run_application()`. CPU-only processing uses `elf3d_model`.

## Highlights

- **Model-first workflow** РІР‚вЂќ load and save `.gltf`/`.glb`, retain every scene,
  inspect canonical `elf3d::Document` data, validate references, replace
  primitives, and preserve safe source image and JSON metadata.
- **Interactive inspection** РІР‚вЂќ hierarchy browsing, orbit/pan/dolly navigation,
  GPU-assisted picking, selection, visibility, isolation, visible bounds, and
  model statistics.
- **Analysis tools** РІР‚вЂќ point-to-point surface measurement with
  backend-neutral line and marker overlays.
- **OpenGL 4.1 rendering** РІР‚вЂќ metallic/roughness material values, base-color,
  emissive and occlusion textures, vertex color, unlit materials, alpha mask
  and blend paths, and off-screen viewport output.
- **One graphical lifecycle** РІР‚вЂќ `elf3d_app` owns desktop execution for the viewer,
  capture tools, benchmarks, and graphical integration tests. Public RGBA8
  readback supports captures without native graphics handles.
- **Bounded input handling** РІР‚вЂќ structured compatibility diagnostics and
  reviewed limits for files, buffers, images, hierarchy depth, and geometry.

## Choose your entry point

| Target | Use it when you need |
| --- | --- |
| `elf3d_cmd` | A console application rotating and exporting glTF/GLB through the CPU-only Model SDK. |
| `elf3d_viewer` | A Windows desktop application for opening, inspecting, and exporting models. |
| `elf3d_app` | The canonical desktop lifecycle with normalized input and queued viewport rendering. |
| `elf3d` | The shared Runtime SDK: Scene, Viewport, rendering, picking, navigation, and general mechanisms. |
| `elf3d_model` | A static CPU-only `Document` library for construction, validation, processing, and glTF/GLB import/export. |
| `elf3d_imgui` | Named Dear ImGui presentation integration used by the standard desktop framework. |

## Download the viewer

This source version is **0.20.0**. Download a published
[Windows x64 viewer package](https://github.com/zavelski/elf3d/releases/latest),
extract it, and run `elf3d_viewer.exe`.

Requirements:

- Windows x64;
- an OpenGL 4.1-capable graphics driver;
- Microsoft Visual C++ v14 x64 Redistributable, at least as recent as the
  MSVC 19.52 build tools used for this release. The IDE is not required to run it.

Open a model from **File > Open...**, pass its path as the first command-line
argument, or drop it onto the viewer. Use **File > Save As...** to export the
retained model as `.gltf` or `.glb`.

## Build from source

Install Visual Studio 2026 with Desktop C++, v145, Windows SDK 10.0.26100.0,
and PowerShell 7.6.5 or newer. `.vsconfig` lists the required VS components.
The checked-in `.slnx` and `.vcxproj` files build directly through MSBuild.

```powershell
.\tools\build.ps1 -Configuration Debug
.\tools\test.ps1 -Configuration Debug -Build -Headers
```

For manual builds, open the five solutions in `win`: Dependencies, Engine,
ImGui, Viewer, and Cmd. Engine and ImGui can be built in either order after
Dependencies. Production EXE, DLL and LIB files appear in `x64`; Debug files
have a `D` suffix. Tests and intermediate files stay under `out`.

See [Building](docs/BUILDING.md) for independent component builds, external
application integration and cleanup, and [Testing](docs/TESTING.md) for checks.

## Architecture

Elf3D preserves 18 architectural components through conventional headers and
source files, explicit dependencies, and private implementation boundaries.
Model and a private Runtime archive group the components into native MSBuild
projects, with a separate public facade DLL. C++ Modules are prohibited; C++20 remains the language baseline.

```mermaid
flowchart TD
    Viewer["elf3d_viewer<br/>Components Р’В· Tools Р’В· Workflows"] --> App["elf3d_app<br/>standard lifecycle"]
    Viewer --> ImGui["elf3d_imgui<br/>named UI integration"]
    Viewer --> Engine["elf3d<br/>Runtime SDK"]
    App --> ImGui
    App --> Engine

    ModelProduct["elf3d_model<br/>static model library"] --> Foundation["elf3d_foundation_modules<br/>core Р’В· math"]
    ModelProduct --> Image["elf3d_image_modules<br/>PNG Р’В· JPEG boundary"]
    ModelProduct --> Model["elf3d_model_modules<br/>Document"]
    ModelProduct --> Gltf["elf3d_gltf_modules<br/>glTF Р’В· GLB"]

    Engine --> Foundation
    Engine --> Domain["elf3d_domain_modules<br/>interaction Р’В· assets Р’В· clipping Р’В· scene"]
    Engine --> Image
    Engine --> Model
    Engine --> Gltf
    Engine --> Graphics["elf3d_graphics_modules<br/>backend-neutral graphics"]
    Engine --> OpenGL["elf3d_opengl_modules<br/>OpenGL 4.1 backend"]
    Engine --> Interaction["elf3d_interaction_modules<br/>navigation Р’В· picking Р’В· view mechanisms"]
    Engine --> View["elf3d_view_modules<br/>renderer Р’В· viewport"]

    View --> Interaction
    View --> Graphics
    Interaction --> Domain
    OpenGL --> Graphics
    Graphics --> Domain
    Domain --> Model
    Domain --> Foundation
    Gltf --> Image
    Gltf --> Model
    Image --> Foundation
    Model --> Foundation
```

The dependency direction is intentionally one-way:

- engine and domain modules do not depend on Dear ImGui, GLFW, or application
  GUI code;
- Scene remains independent of Renderer and concrete graphics backends;
- native OpenGL and third-party types stay inside named boundary adapters;
- `elf3d_model` configures without Scene, Renderer, OpenGL, ImGui, GLFW, or the
  viewer.

See the [C++ API guide](docs/PUBLIC_API.md) for ownership and shutdown rules.

## Current scope

Elf3D concentrates on static glTF inspection. The supported path includes all
scenes, perspective cameras, indexed and non-indexed triangle geometry,
triangle strip/fan conversion, two UV sets, vertex color, core PBR values,
selected material extensions, PNG/JPEG images, hierarchy, transforms, model
diagnostics, tangent-space normal mapping with MikkTSpace fallback, and
transactional export.

Animation playback, skinning, morph deformation, orthographic rendering,
authored scene lights, shadows, external HDR environments and skyboxes,
automatic exposure, compressed geometry, KTX2/BasisU/WebP, and
order-independent transparency are outside the current
rendering scope. Standard PBR uses three built-in image-based lighting
environments. Design Interior is the default, with neutral daylight and
rounded reflections. Gothic Palace and Studio provide expressive and
reference lighting respectively. Standard tone mapping is the default
display transform, with PBR Neutral available as an option. Windows x64 is the validated platform; other platforms remain
portability targets.

The detailed support matrix is in [glTF compatibility](docs/GLTF.md), and the
graphics behavior is in [Rendering reference](docs/RENDERING.md).

## Repository map

| Path | Responsibility |
| --- | --- |
| `include/elf3d/` | Public C++ headers |
| `src/engine/` | Shared-library entry points and public/internal conversion |
| `src/` | Logical components and private implementation headers |
| `src/app/` | Standard desktop application lifecycle and normalized input |
| `src/imgui/` | Named Dear ImGui presentation integration |
| `src/viewer/` | Reference application assembly and runtime assets |
| `examples/` | Compile-checked public integration examples |
| `tests/` | Public API, external copy/adapt, and real OpenGL integration tests |
| `win/` | Permanent VS solutions, native projects and shared MSBuild settings |
| `third_party/` | Pinned vendored dependencies and license notices |
| `docs/` | Viewer, API, format, rendering, build, and testing documentation |

## Documentation

- [Practical viewer guide](docs/GUIDE.md)
- [Viewer controls and reference](docs/VIEWER.md)
- [C++ API guide](docs/PUBLIC_API.md)
- [glTF compatibility](docs/GLTF.md)
- [Rendering reference](docs/RENDERING.md)
- [Building](docs/BUILDING.md)
- [Testing](docs/TESTING.md)
- [Support](SUPPORT.md)

## Contributing

Bug reports and focused contributions are welcome. See
[CONTRIBUTING.md](CONTRIBUTING.md), and do not upload confidential,
customer-owned, or license-restricted models with an issue.

## License

Elf3D source is available under the [MIT License](LICENSE). Vendored
dependencies, runtime assets, and README visuals retain their respective
licenses and notices; see [THIRD_PARTY.md](THIRD_PARTY.md) and the
[README visual attribution](docs/assets/readme/ATTRIBUTION.md).

## Process models from the console

The Windows archive includes `elf3d_cmd.exe` beside the viewer. Cmd uses the
CPU-only Model SDK and needs no graphics driver, engine DLL, or viewer assets.

```powershell
elf3d_cmd --input building.glb --output rotated.glb --rotate 0 90 0
```

Matrix edits retain owned extras and opaque extensions; the CPU SDK also retains
material-volume factors and thickness textures for export.
Read [CMD.md](docs/CMD.md) for diagnostics, metadata fidelity, output sidecars,
and copying the processing source into an external application. The fifth manual
solution is `win/Elf3D-Cmd.slnx`; CPU-only automation uses `tools/build.ps1 -Scope Model`.
