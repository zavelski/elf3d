# Changelog

## 0.22.0

- Start in Navigation Mode (`N`). Use Selection Mode (`Shift+S`) for object
  previews and Measure Mode (`M`) for distances. Each mode can use its own
  camera controls and corner widgets.
- Choose a view cube, XYZ axes or an averaged FPS counter from a viewport
  corner. The status bar leaves frame timing to the counter.
- Switch between eight visualization presets in five toolbar positions.
  Click the active icon again to change a paired preset. Use the corner
  arrow or right-click for options.
- Find Model Information below Scene Browser. Open Properties and Measurement
  from Window. Use Tools to change the theme, toolbar groups and graphics.
- Start with a dark workspace. Viewer remembers the theme, maximized window
  state and last successful Open folder automatically.
- Rebuild C++ applications with matching 0.22.0 headers and libraries.
  The application framework adds window state, icon and title bar controls.

## 0.21.0

- Preview visible geometry from Scene Browser and locate the object under
  the pointer in the tree. Hover leaves selection and scroll position intact.
- Use the view cube or XYZ axes to turn around the current center at the
  same zoom. Hold Alt while dragging the widget to snap to a standard view.
- Right-click toolbar icons for settings. A drag that starts on a control
  stays with that control. Model tooltips wait for the pointer to settle.
- Move distance endpoints and pin up to eight measurements in the current
  scene. Restore the last hidden object without changing other hidden items.
- Update Dear ImGui and the matching GLFW and OpenGL backends to docking
  revision `b8287e786bd5003f5c9f6e41949a2bf9f66ed819`.
- Rebuild C++ applications with matching 0.21.0 headers and libraries.
  `NavigationInput` and `ViewportRenderOptions` gained optional orientation
  and outline fields.

## 0.20.0

- Read and write optional material `KHR_lightmap` bindings in glTF and GLB.
  Preserve linear RGB16 PNG precision when sampling baked irradiance.
- Use Baked PBR automatically on surfaces with a lightmap and matching UVs.
  Keep environment reflections, glass transmission and emission. Apply SSAO
  only to surfaces using realtime lighting.
- Add Viewer lighting modes and independent baked exposure controls.
  Viewer can estimate exposure from the lightmaps when loading a scene.
- Import normalized signed BYTE and SHORT tangents when the asset declares
  `KHR_mesh_quantization` as both used and required.
- Rebuild C++ applications with matching 0.20.0 headers and libraries.
  The material, lighting, scene statistics and graphics preparation layouts
  have changed.

## 0.19.0

- Preserve double precision for node transforms during glTF and GLB import,
  editing, Cmd rotation and export. Add precise local and world matrix access
  to Scene. Rebuild C++ applications with matching headers and libraries.
- Preserve string values in `asset.extras` and accept mixed-case glTF and
  GLB filename extensions when exporting.
- Add optional replacement planning to the Model writer. Applications can
  reuse identical resources and keep existing buffers and textures intact
  when saving a separate glTF file.
- Let applications release decoded copies of imported PNG and JPEG images
  while retaining the encoded data for saving and later texture uploads.

## 0.18.0

- Add screen-space ambient occlusion to PBR for contact shadows. Viewer
  defaults to 0.35. Set Ambient Occlusion to 0 to disable the effect.
- Adjust default PBR lighting and Standard tone mapping to reveal dark
  surface detail. Refine transmission for thin glass and overlapping panes.
- Move with W/S, A/D and Q/E over 3D View without pressing a mouse button.
  Hold a movement key during a left drag to turn about the camera position.
- Use Shift+S to activate Select.
- Extend the SDK environment settings and frame statistics with ambient
  occlusion controls and diagnostics. Rebuild consumers with matching headers.

## 0.17.0

- Use reversed-Z and a 32-bit floating-point viewport depth buffer when the
  OpenGL driver supports them. This improves the separation of closely spaced
  surfaces in rendering, picking and navigation.
- Keep D24 as the automatic compatibility fallback. Viewer can also force it
  for the next launch through **Window > Graphics** and **Save Settings**.
- Raise the per-image encoded glTF import limit to 128 MiB and report oversized
  GLB image buffer views as image resource limit errors.

## 0.16.0

- Add Design Interior, Gothic Palace and Studio environments to Viewer PBR.
  Design Interior supplies near-neutral lighting and curved reflection
  highlights. Studio remains available as a reference preset.
- Blend across cubemap faces during OpenGL PBR draws to remove abrupt
  reflection seams on smooth and rough surfaces.
- Add a viewport-local SDK setting for selecting built-in PBR environments.
- Keep mesh views alive while counting instance triangles and pass owned
  diagnostic context strings through Cmd reporting.

## 0.15.1

- Reuse decoded image storage for repeated identical PNG/JPEG streams while
  preserving independent image records, metadata and replacement behavior.
- Buffer sequential file-writer reads and copy packed floating-point attributes
  in bounded blocks, preserving output bytes and transactional file handling.
- Improve import diagnostics and per-texture fallback for undecodable images;
  invalid references, unsupported required content and resource limits still fail.
- Refine application tool lifetimes across scene replacement and keep private
  headers self-contained. Rebuild C++ consumers with matching headers/libraries.

## 0.15.0

- Add bounded lookahead to the Model file writer with
  `ModelWriteSource::read_window` and `ModelFileWriter::provide_window`.
  Applications can fill bounded queues across metadata and geometry streams
  without waiting for an individual request for every short stream.
- Report explicit restart when a repeated writer pass invalidates prefetched
  input. Retain source identity/revision checks, transactional output, and the
  existing sequential `read`/`provide` interface.
- Extend GLB/glTF writer regression coverage for sequential and windowed input,
  repeated passes, source replacement and cancellation. Rebuild C++ consumers
  against matching headers, libraries, toolchain and CRT configuration.

## 0.14.0

- Add nine independently configurable Viewer visualization presets: PBR,
  Textured, Unlit, Solid, Solid + Wireframe, Wireframe, Normals, Face Orientation
  and UV Checker. Keep the scene canvas free of a second controls row.
- Draw antialiased triangle edges with indexed geometry and a geometry-shader
  path. Solid + Wireframe has opaque fill; Wireframe occludes rear edges by
  default and optionally annotates hidden edges. Support material edge overlays,
  screen-space width and density fading without duplicating model geometry.
- Expand Scene Browser with Mesh Tree and sortable Primitive List, stable range
  selection, filters, visibility explanations and explicit relationship reveal.
  Add structured read-only Properties and complete selected-subtree feedback.
- Route interactive saving through Save As, including Ctrl+S and Ctrl+Shift+S;
  keep destination and replacement confirmation explicit. Restore Ctrl+O.
- Save settings only through Window > Save Settings. Add Reset Settings and a
  consistent default dock layout with Scene Browser above inspector tabs.
- Default the viewport to white. Add fixed display-background composition so
  exposure and tone mapping do not gray or otherwise alter the chosen background.
- Extend public render-style, entity-selection, UV-presence and staged shader
  preparation contracts. Rebuild all C++ consumers with matching headers/libraries.

## 0.13.1

- Report the graphics-service benchmark as skipped when OpenGL 4.1 initialization,
  context availability or graphics-version support prevents startup. Other
  benchmark errors remain failures, and `-RequireGraphics` continues to reject
  unavailable graphics.

## 0.13.0

- Add explicit CPU Scene preparation and retirement owners. Applications can
  prepare a Document on an exclusive CPU worker and install its completed
  runtime data without copying canonical geometry or image payloads.
- Add budgeted graphics preparation and deferred resource retirement, including
  model geometry, textures, shader pipelines and the built-in environment.
  Expose progress, resource accounting and retained failure diagnostics.
- Increase shared defaults to 8 MiB vertex-packing portions, 32 MiB transfers
  and a 20 ms service target. Group OpenGL setup, avoid redundant decoded-image
  copies and reuse validation results for unchanged Documents.
- Add revision-bound Document and Scene hierarchy snapshots and constant-sized
  canonical index queries. Expand Viewer browsing with Objects and Meshes tabs,
  resource details, search, filtering and explicit instance actions.
- Add primitive-instance selection, highlighting, visibility, isolation and
  framing. Apply view-local backface-culling settings consistently to rendering,
  picking and navigation depth.
- Add an explicitly driven streaming Model file writer with owned input
  packets, progress, cancellation and transactional output cleanup. Preserve
  current image pixels and reuse original encoded streams when they match.
- Report completed frame presentation timestamps through the application
  framework. Rebuild C++ consumers for the expanded public structures and API.

## 0.12.1

- Replace the project-owned CMake build with checked-in Visual Studio 2026/v145
  x64 solutions and MSBuild projects. CMake, CTest and CPack are no longer
  required for supported Windows builds.
- Consolidate implementation under `src`, public headers under `include/elf3d`,
  and test sources under `tests`, preserving public include paths and the 18
  architectural component boundaries.
- Keep Dependencies, Engine, ImGui, Viewer and Cmd independently buildable.
  Engine uses Model and private Runtime archives plus the public facade DLL;
  tests and developer tools have separate solutions.
- Place production programs and libraries in `x64`, with a `D` suffix for Debug.
  Keep test/tool binaries, objects, PCH and generated files under `out` and
  retain current symbols separately.
- Add native build/test/cleanup commands and the `win/Elf3D.props` consumer
  integration sheet. Preserve CPU-only Model/Cmd builds and independent header,
  ODR, graphics, external-consumer and architecture checks.
- Build public release packages from audited source projections with compiler,
  source-tree and file-hash provenance. Cleanup previews preserve production
  outputs, current symbols, release archives, reference data and IDE settings.

## 0.12.0

- Add complete Document cloning and snapshots with fresh owner-scoped IDs.
  Snapshots share immutable image bytes while retaining independent tables,
  geometry and metadata; image replacement preserves other snapshots.
- Transfer canonical Documents into runtime Scenes and extract them again
  without copying canonical payloads. Failed creation restores the input owner;
  extraction retires runtime state and keeps the CPU Document alive.
- Support editor imports that retain supported unreferenced resources and
  detached nodes, optionally accept empty geometry, and preserve authored child
  order. Report unsupported vertex attributes explicitly.
- Add verified metadata transfer for reconstructed Documents and an explicit
  metadata-preservation policy for audited primitive replacement.
- Distinguish IDs created by independently linked Model implementations and
  support mixed static Model/runtime consumers without a global static macro.
  Rebuild all C++ consumers for the changed API and ID layout.
- Let applications defer a platform close request through `close_requested`
  while keeping normal frame processing and approved shutdown behavior.

## 0.11.5

- Render optical transmission independently of alpha coverage, with roughness
  filtering, refraction, tint and transform-aware volume absorption.
- Add clearcoat layering and complete specular strength/color texture support,
  including independent UV mappings and clearcoat normal textures.
- Correct smooth GGX highlights, dielectric specular clamp order and IOR-zero
  compatibility while retaining the HDR studio environment and display profile.
- Order blended primitives by camera depth at their actual geometry bounds.
- Preserve the new material factors, texture references and mappings through
  typed glTF/GLB round trips and expose transmission copy/memory statistics.
- Extend rendering captures with explicit projection/background settings and
  benchmark reports with transmission resource counters. Public material
  structure changes require rebuilding C++ consumers.

## 0.11.4

- Add the standalone `elf3d_cmd` application for CPU-only glTF/GLB rotation,
  validation and export through the Model SDK, with copy/adapt source and the
  fifth manual Windows solution.
- Normalize glTF/GLB JSON with shortest binary32 numbers, wrapped arrays,
  column-major matrix groups and safe identity omission. Cmd cleans bounded
  orthonormal rotation coefficients and reports the change.
- Retain supported object metadata during node-matrix edits, material-volume
  data and surviving required-extension declarations during normalized export.
- Preserve perspective camera names, authored aspect ratios, infinite far
  planes and camera metadata; retain material names, support CMYK/YCCK JPEG and
  uncompressed RGB TIFF textures, and preserve usable authored normal vectors.
- Include both Viewer and Cmd, their guides and license notices in the Windows
  x64 package.

## 0.11.3

- Preserve perspective camera names, authored aspect ratios, infinite far planes,
  and camera metadata. Retain material names, support CMYK/YCCK JPEG and
  uncompressed RGB TIFF textures, and repair only unusable authored normals
  while retaining valid vectors.

- Added `elf3d_cmd`, a public-Model-only console application for rotating and
  exporting glTF/GLB, with diagnostics, CPU tests, and copy/adapt source.
- Added the fifth manual solution, `win/cmd/Elf3D-Cmd.slnx`, using selective
  Model imports. The Windows archive includes both applications and the Cmd guide.
- Normalize glTF/GLB JSON, including retained metadata, with wrapped arrays,
  four-group column-major matrices, shortest float tokens, and safe identity
  omission. Cmd enables bounded orthonormal matrix-basis cleanup with diagnostics.
- Retain Document-owned extras and opaque extensions during node-matrix edits;
  preserve authored required-extension declarations for surviving payloads.
  Add CPU material-volume fields and texture links for normalized export, with
  validation and metadata/material-copy round-trip tests. Rendering continues
  to use the core material fallback for volume effects.
- Decode node/mesh/scene name escapes once, including Unicode surrogate pairs,
  avoiding double escaping on normalized export.
- Preserve UTF-8 sidecar URIs and native Unicode filenames during glTF export,
  including transactional staging and backup names.

- Replaced all first-party C++ Modules with self-contained conventional headers
  and explicit includes while preserving C++20, public APIs, runtime behavior,
  the 18 architectural components, and the nine internal OBJECT-library groups.
- Added private CMake-generated PCH for Windows production targets, with separate
  profiles for the engine/framework, viewer, ImGui, and ImGui integration. Public
  consumers inherit no PCH requirement or internal include directory. Other
  platforms keep PCH disabled; the standard CMake switch disables it everywhere.
- Enforce component dependencies through actual includes, including layers,
  cycles, private-header access, and CMake ownership. Lexical checks reject
  prohibited module source forms and enabled module build mechanisms.
- Added independent and repeated header inclusion plus combined compile/link
  contracts. Updated build guides and automatic regeneration of all five manual
  Windows solutions after version or shared build-configuration changes.

## 0.11.2

- Replaced duplicated Windows Debug/Release configure trees with four independent
  manual VS 2026 production solutions under `win` and two multi-configuration
  automated trees. Downstream solutions import prebuilt upstream libraries;
  Viewer deploys the matching DLL, assets and Debug symbols through file rules.
- Configure presets are now `windows-full`, `windows-model`, and four `win-*`
  presets. Existing build/test preset names remain. Removed the Study-filter
  generator; current manual solutions exclude tests, examples and developer tools.

- Breaking: removed `elf3d_embed`, `elf3d::embed`, `EmbeddedRuntime`, native
  presentation types, and `ELF3D_BUILD_EMBED`. Graphical applications, capture,
  benchmarks, and integration tests now use `elf3d_app` / `run_application()`.
- Added synchronous top-down RGBA8 `Viewport::read_color_pixels()` and completed
  Application frame statistics. Benchmark CSV schema 2 uses framework-frame
  wall timing; historical complete-frame timings are a separate baseline.

## 0.11.1

- Report embedded nulls and failed UTF-8/native file-path conversion as
  `invalid_argument` during glTF import/export and viewer file workflows.
  Invalid browser input preserves the current directory, and invalid optional
  preference paths are ignored.
- Contain escaping allocation failures at Scene and Model SDK boundaries with
  the existing fatal diagnostic. Document construction, mutation, and validation
  now explicitly declare `noexcept`; ordinary errors remain Result values or
  validation diagnostics.
- Remove repeated exception handlers from glTF helpers and non-allocating
  navigation operations, and allow allocating internal Scene operations to
  propagate exceptions to their owning boundary.
- Add isolated allocation-failure regressions for the Model SDK and Debug Scene
  DLL, plus invalid-path regressions. Standard-library operations that terminate
  internally remain an explicit limitation.
- Simplify oversized implementation files and standardize project-owned C++
  formatting while preserving module dependencies and resource ownership.

## 0.11.0

- Moved Windows source builds to Visual Studio 2026 or newer with native
  MSVC 19.50 or newer, CMake 4.4.3, and PowerShell 7.6.5 or newer. All four
  presets select v145 with x64 host and target tools.
- Adopted native CMake-generated `.slnx` solutions throughout, including
  nested dependencies and the existing `Elf3D-Study.slnf` viewer filter.
- Expanded startup, project-reference, toolchain, CRT, regeneration and
  external-application contracts, with explicit rejection of older toolchains.
- Fixed declaration visibility and include/import ordering exposed by the
  new compiler, preserving C++20, public C++ interfaces and runtime behavior.
- Updated Windows CI to the Visual Studio 2026 runner and pinned formatting
  to clang-format 23.1.0. Rebuilt binaries and dependencies with MSVC 19.51;
  the viewer requires a sufficiently recent Microsoft Visual C++ v14 x64 runtime.

## 0.10.7

- Improved Visual Studio navigation with explicit project headers and source
  filters matching repository directories, keeping module interfaces beside
  their implementations.
- Set the standalone viewer as the initial startup project, configured its
  debugger working directory beside the executable, and added a generated
  study solution filter containing the viewer's complete dependency tree.
- Added `ELF3D_BUILD_TESTING` and dependency-friendly viewer defaults so
  external applications retain their own tests, startup target, and output
  directories when building with shared Elf3D sources.
- Added a standalone public-header application example, independent Windows
  Debug CI coverage, expanded build/IDE contracts, and manual debugging guides.
- Preserved the public C++ interface, internal C++ modules, and existing product
  and third-party build structure.

## 0.10.6

- Made full Debug validation resilient to transient hosted-runner load by
  extending the byte-exact studio-environment verification timeout from two to
  five minutes without changing its verification criteria.

## 0.10.5

- Added glTF tangent-space normal mapping with authored-tangent import/export,
  deterministic MikkTSpace generation, UV transforms, normal scale, and
  mirrored-transform handling.
- Added the embedded, lazily uploaded studio IBL v3 with shaped softbox
  reflections, calibrated scene brightness, and Standard tone mapping as the
  default display path.
- Improved glTF compatibility by regenerating unusable zero-length tangents
  and approximating required `KHR_materials_pbrSpecularGlossiness` materials
  through the supported metallic-roughness path.
- Made viewer startup present an empty interface before deferred model loading,
  removed the procedural demo cube, set the default clear color to
  `(213, 227, 240, 255)`, and halved the default mouse-orbit sensitivity.
- Made the 3D viewport tab display the loaded model filename, including its
  extension.

## 0.10.3

- Added a calibrated renderer-owned neutral studio IBL profile with diffuse
  irradiance, roughness-prefiltered specular reflections, and a BRDF LUT shared
  across viewports.
- Added fixed exposure and Khronos PBR Neutral display mapping, viewport
  environment/display controls, Viewer lighting and Camera Evidence controls,
  and reproducible hidden-context render-quality capture tooling.
- Added calibrated real-pixel, OpenGL state, resource lifetime/accounting, and
  Debug/Release rendering validation for the new path.

## 0.10.2

- Halved the Examine-mode keyboard pan rate for view-left/view-right A/D and
  world-down/world-up Q/E movement while preserving frame-time scaling and the
  existing W/S dolly rate.

## 0.10.1

- Restored the bundled `DroidSans.ttf` as the viewer's primary default font
  after the application-lifecycle migration and added smoke validation for the
  configured default font.
- Doubled the Examine-mode keyboard dolly rate for both W and S while
  preserving frame-time scaling and local working-depth behavior.

## 0.10.0

- Added the `elf3d_app` Standard Application Framework with a canonical
  `run_application()` lifecycle, normalized input, deterministic interaction
  arbitration, queued viewport rendering, presentation, and teardown.
- Added the separately named `elf3d_embed` integration for applications that
  retain ownership of their native window, graphics context, event loop,
  input, presentation, and shutdown.
- Refocused the Runtime SDK on general mechanisms by adding surface anchors,
  projection, generic overlays, and explicit viewport state while moving
  concrete measurement, selection, and clipping presentation policy into
  viewer-owned Tools.
- Reorganized the reference viewer around explicit Components, typed commands,
  Tools, and file Workflows with independently owned state and bounded command
  execution.
- Expanded automated coverage for application lifecycle rollback, normalized
  input, interaction arbitration, viewer behavior, public-only Measurement
  Tool copy/adapt reuse, restored interaction regions, and all four checked-in
  build presets.

## 0.9.1

- Kept the model-only dependency checker in the public source projection so
  the independent CPU-only CTest suite can validate published snapshots.
- Made GitHub publication configure, build, and test both full-engine and
  model-only Release presets before changing remote state, with build
  parallelism capped at four jobs.
- Gave the conditional Release matrix a stable job name when it is skipped on
  ordinary push and pull-request workflows.

## 0.9.0

- Added checked-in full-engine and model-only CMake preset contracts for Debug
  and Release builds, including automated target-composition validation.
- Expanded Windows CI with independent full-engine and CPU-only model
  validation, scheduled and manually dispatched Release coverage, and pinned
  CMake 4.3.4 and clang-format 22.1.8 tool versions.
- Added repository-wide clang-format enforcement and normalized all
  project-owned C++ sources without changing runtime behavior or public APIs.
- Made the render benchmark explicitly opt-in and aligned build, testing, and
  contributor documentation with the enforced preset and CI contracts.

## 0.8.9

- Raised the bounded glTF hierarchy limit to 8,192 levels and extended the
  iterative runtime-scene regression to cover deeply nested BIM exports.
- Raised source and embedded-BIN limits to 3 GiB and added a guarded
  compatibility repair for signed 32-bit buffer-field overflow in large GLBs.
- Made imported glTF textures without an explicit minification filter use a
  complete trilinear mip chain, while preserving author-specified filters and
  accounting for every generated mip level in texture-residency statistics.
- Raised the total decoded-image budget to 2 GiB for 64-bit builds while
  retaining the 512 MiB bound for 32-bit builds.

## 0.8.7

- Reduced large-scene CPU submission cost through pass-scoped OpenGL state,
  indexed renderer caches, reusable draw packets, cached scene spatial data,
  and camera-frustum culling.
- Added compact static vertex layouts that retain source attributes while
  avoiding unused UV and color storage for position/normal-only geometry.
- Added nonblocking CPU/GPU rendering and picking diagnostics, a repeatable
  hidden-context benchmark, configurable VSync, diagnostic shading and render
  scale, and retained idle viewport frames.
- Stabilized orbit-entry and picking work with separate focus-depth and ID
  targets, bounded request arbitration, floating-point input processing, and
  deterministic frame-rate, wheel, and DPI regression coverage.

## 0.8.6

- Made `Engine::load_scene()` the single scene-loading operation, returning the
  loaded Scene together with structured compatibility diagnostics and
  preserving metadata warnings through the shared-library facade.
- Hardened Engine- and Document-scoped identities with non-address owner
  tokens and distinct machine-readable failure codes for every persistent
  Document ID family.
- Simplified the model construction and mutation surface by keeping importer
  staging private and making validated `replace_primitive()` the canonical
  geometry replacement operation.
- Tightened rendering, math, picking, tool, and test boundaries by introducing
  focused render vocabulary, containing GLM in the math boundary, removing
  shared mutable test state, and consolidating repeated bounds and framebuffer
  operations.

## 0.8.5

- Standardized public engine operation names around explicit entity creation,
  camera descriptions, local visibility, render statistics, and loaded
  Document export semantics.
- Unified identical model and runtime POD vocabulary in `model_types.h`,
  removing redundant `Model*` type families while keeping document-scoped DTOs
  distinct.
- Added six compile-checked integration examples covering embedded rendering,
  load diagnostics, procedural scenes, picking and selection, Document
  round-trips, and multiple viewports.
- Added precise `entity_has_no_camera` failures across camera-dependent Scene
  and Viewport operations and strengthened public API, module-graph, and policy
  enforcement coverage.

## 0.8.4

- Reworked the public README into a product overview with quick links, feature
  highlights, product entry points, build instructions, current scope, and a
  repository map.
- Added a Mermaid composition diagram that presents the four public products,
  nine grouped CMake module targets, and their dependency direction.
- Added a credited Elf3D Viewer screenshot of the Madame Walker Theatre model
  plus original social-preview artwork, with explicit CC BY 4.0 attribution
  and third-party notice coverage.

## 0.8.3

- Raised the glTF node limit to 131,072 and discarded delayed pointer samples
  outside the active viewport so large-model navigation no longer produces
  out-of-bounds picking errors.
- Made glTF/GLB export choose the smallest exact unsigned index width and emit
  tab-indented, human-readable JSON while preserving supported model values and
  opaque retained metadata.
- Replaced the toolbar Reload action with Save As, reduced Q/W/E/A/S/D
  navigation speed by half, and improved dark-dialog text-cursor contrast.
- Added Save As double-click activation plus shared Open/Save file context
  commands for opening, copying the quoted path, viewing properties, and using
  installed EmEditor, Notepad, or Notepad++ applications.
- Fixed clean parallel Visual Studio builds when grouped module sources share a
  basename by separating their generated module-dependency metadata.

## 0.8.2

- Removed all remaining green-profile metric allowances and reduced reviewed
  boundary allowances to 23 while preserving the existing public contracts.
- Split large model, navigation, renderer, viewport, viewer, OpenGL backend,
  and glTF implementation areas into focused private units with explicit
  ownership and dependency boundaries.
- Expanded focused regression coverage and kept the canonical Document,
  rendering, interaction, picking, tools, and viewer workflows behaviorally
  unchanged through the structural cleanup.

## 0.8.1

- Added a professional glTF Open browser and matching Save As workflow with
  `.glb`/`.gltf` output, replacement confirmation, save diagnostics, and a
  `Ctrl+Shift+S` shortcut.
- Added `Scene::save_model()` to the public engine facade so loaded scenes can
  export their retained canonical Document through the existing transactional
  glTF/GLB writer.
- Remembered the last successfully opened or saved model directory between
  viewer launches and improved modal input isolation, draggable About details,
  and scrollbar visibility.

## 0.8.0

- Added the source-integrated `elf3d_model` static library and canonical
  CPU-side `elf3d::Document` API for model construction, inspection,
  validation, and processing without configuring the engine or viewer.
- Reworked glTF/GLB loading to retain all scenes, authored default-scene
  selection, safe source-image and bounded raw-metadata fidelity, and added
  transactional Document export with structured write diagnostics.
- Made the engine derive runtime Scene state from retained Document data and
  updated renderer, picking, tools, tests, CMake presets, and public
  documentation for the new model-first architecture.

## 0.7.9

- Advanced the internal Essential C++ Lite 1.2 migration with a machine-readable
  green-profile baseline, stricter module checks, and negative enforcement
  fixtures.
- Split large facade, navigation, picking, renderer, scene, and viewport
  implementation slices while preserving the public engine, ImGui integration,
  and viewer product boundaries.
- Tightened public API ownership, result/error, scene loading, viewport, and
  validation documentation around the current same-toolchain C++ SDK contract.

## 0.7.8

- Reorganized the source build around grouped internal CMake module targets so
  generated Visual Studio solutions no longer create one production project per
  named C++ module.
- Preserved the existing public engine API, C++ module names, and CTest names
  while consolidating focused module test executables behind grouped drivers.
- Kept image decoding, glTF import, OpenGL backend, ImGui integration, and the
  viewer in boundary-sensitive build areas.

## 0.7.7

- Added Space + left-drag look-around that rotates the camera from its current
  world position for the duration of the gesture.
- Kept in-place look-around latched until the active drag ends, including when
  Space is released during the drag.
- Routed viewer mouse-wheel navigation directly from GLFW so dolly input is
  not deferred behind queued pointer events after captured navigation.

## 0.7.6

- Improved rendering reliability for valid scenes that use very small nested
  model scales.
- Added a practical viewer guide and a complete controls, menus, measurement,
  clipping, and navigation reference.
- Added a self-contained public documentation set for building, testing, glTF
  compatibility, rendering, and C++ API integration.
- Updated the Windows viewer package to include the user guide and reference.
