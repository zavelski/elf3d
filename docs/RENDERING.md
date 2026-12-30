# Rendering Reference

Elf3D renders glTF scenes into an off-screen viewport texture that the host
application presents in its interface.

## Transient outlines

Set `ViewportRenderOptions::outline` to an entity, retained mesh or retained
primitive using `ViewportOutline`. Enable `include_descendants` for a whole
entity subtree. All visible instances of the specified resource contribute to
a single silhouette. Its stroke lies inside the visible surface. The outline
uses display-linear RGB and a target-pixel width. It is independent of the
selection tint, lighting and exposure. Omit the option on the next render to
remove the outline. See [the rendering example](../examples/picking_and_selection.cpp).

## Displayed Content

The renderer supports:

- triangle geometry with node transforms;
- base color, metallic, roughness, emissive, and occlusion material values;
- UV0 and UV1 texture coordinates and texture transforms;
- tangent-space normal maps on imported glTF triangle meshes;
- vertex colors;
- opaque, alpha-mask, and alpha-blend materials;
- double-sided and unlit materials;
- selection highlighting;
- distance-measurement overlays;
- section-plane and clipping-box filtering.

Standard PBR combines a directional key light (default intensity `3.0`)
with image-based lighting (default intensity `1.35`).
Design Interior is the default environment. Its HDR panorama gives near-neutral
fill and reflections shaped by arched openings, curved coves and rounded
pendants. Gothic Palace supplies colorful stained glass and candlelight.
Studio supplies neutral fill and analytic rectangular highlights for reference
work. The viewport background has its own controls.

In Standard shading, `automatic` selects `baked_pbr` on each surface with a
supported material lightmap and matching UVs. Other surfaces use realtime
PBR with screen-space ambient occlusion (SSAO) enabled by default. A second
UV set by itself has no effect on lighting.

Auto and Baked PBR combine baked diffuse light and shadows with normal
mapping, metallic and roughness factors, Fresnel reflections, clearcoat,
emission and transmission. The selected environment provides specular
reflections. These reflections do not include local scene geometry.
On mapped surfaces the lightmap replaces directional, ambient and environment
diffuse light. Separate material AO and SSAO do not darken these surfaces.
A fully lightmapped opaque scene skips the SSAO pass. Fully metallic areas
have no diffuse response. Check the metallic factor and texture if an
expected matte surface reflects the environment instead.

Set `EnvironmentLighting::lightmap_mode` to `realtime` to ignore lightmaps
or `lightmap_only` to inspect the baked contribution on diffuse white.
Unlit inspection still shows base color.

`lightmap_intensity` scales the authored irradiance.
`lightmap_exposure_ev` adjusts only baked surfaces in stops relative to
the final display exposure. See [baked lighting controls](PUBLIC_API.md#baked-lighting-controls)
for using a fixed scene estimate.

Screen-space ambient occlusion (SSAO) adds contact shading to indirect diffuse
light in PBR. The default strength is `0.35`. Use `0` for the original lighting
without contact shading. Where a glTF occlusion map already shades a surface,
the darker visibility wins. Direct light, specular reflections, clearcoat
highlights and emission retain their original contributions.

Opaque surfaces and surviving alpha-mask fragments supply the depth samples.
Glass and alpha-blended surfaces see the shaded scene behind them. They do
not supply samples. Unlit colors, the background, selection colors and tool
overlays bypass the effect. Only geometry visible in the viewport can
contribute, so contact shading can fade at the screen edge and change with
framing. Very thin features can fall between half-resolution samples.

PBR glass transmits, tints and filters the image at the current screen position.
Smooth glass composites over farther translucent objects as well as solid
surfaces. Rough glass blurs the frame captured before the first rough
transmissive draw. Reflections, tint, absorption and blur fade smoothly as the
surface approaches the camera's near plane over the last 0.03 world units.

`Viewport::set_environment_preset()` selects `EnvironmentPreset::interior`,
`EnvironmentPreset::palace` or `EnvironmentPreset::studio` per viewport.
Each profile uses an offline-baked
1,622,000-byte RGBA16F payload with a 32-pixel diffuse cube, a 128-pixel
specular cube with eight mip levels and a 256 by 256 BRDF LUT. The renderer
uploads a profile on demand and shares it between viewports. Explicit scene
graphics preparation warms the default profile.

OpenGL enables seamless cubemap filtering for PBR surface draws and restores
the host's previous state afterward.

The default display transform uses fixed `0 EV` exposure and Standard tone
mapping before one sRGB encoding step. Standard gently lifts dark colors after
the exponential curve, using the same gain for all three channels. Black stays
black. The lift ends when the brightest mapped channel reaches `0.04` in
display-linear space (about 56 in 8-bit sRGB). This applies to every viewport
using Standard, including those with custom lighting. Khronos PBR Neutral
and a diagnostic no-tone-map path remain selectable. The reference
viewer exposes directional intensity, environment intensity and rotation,
exposure, tone mapping, and the compatibility-only **Legacy ambient** value in
the **Rendering** panel. Automatic exposure and external HDR environments are
not supported.

`DisplayTransform::background_mode` defaults to `BackgroundDisplayMode::scene`,
which includes the clear color in exposure and tone mapping as before. Select
`BackgroundDisplayMode::fixed` to keep the chosen linear background color fixed
in display space while applying exposure and tone mapping to model colors.
The final sRGB encoding still happens once. The fixed mode composites BLEND
coverage after the foreground transform and preserves the requested background
alpha. Changing this mode only requires resolving the retained HDR image.

## Transparency

`RenderShadingMode::solid` provides opaque geometry inspection with simple
ambient/directional lighting. `RenderStyleOptions::surface` selects a uniform
linear color, material base factor, or stable object/mesh/material identity color,
smooth or face normals, and camera-relative or world-relative lighting. Material
textures, alpha and transmission do not affect Solid. Clipping, visibility,
selection and authored sidedness still apply. Inspection never modifies Document.

`Viewport::set_render_style` validates a copied value transactionally; invalid
enums/non-finite/out-of-range color channels leave the previous style and revision
unchanged. Identical assignments do not advance the render revision. Explicit
`ViewportRenderOptions` carry their own style; the application queue owns that
value. Existing standard/unlit enum values remain 0/1; Solid is 3.

Core/extended material programs and a separate inspection program use the
existing indexed geometry. Solid and ordinary PBR have no geometry stage, and
switching between them does not upload geometry or regenerate tangents. Display
transforms remain independent public settings; the reference Viewer stores them independently per preset.

`RenderShadingMode::textured` uses base factor × optional base texture × optional
vertex color under simple ambient/directional lighting. `style.material` controls
textures, vertex colors and optional normal mapping; existing UV sets/transforms
and prepared tangent bases are used. It preserves OPAQUE/MASK/BLEND base alpha,
while ignoring metallic/roughness, emission, IBL, clearcoat and transmission
appearance. It shares the inspection family with Solid and has no geometry stage.

Unlit (1) uses that inspection family for base-factor/texture/vertex-color content
without light, normal mapping, environment or optical appearance. Authored alpha
still applies. The caller retains display-transform control; use `none` for neutral
color inspection. Authored unlit materials in Standard retain the material path.

Normals (5) is opaque geometry inspection. `RenderStyleOptions::normal_space`
selects world or view coordinates; `surface.normals` selects smooth or derivative
face normals. Texture normal maps do not affect this diagnostic. RGB encodes
`(normal + 1) / 2` as display color; use a neutral display transform to preserve
that encoding. Invalid enum values fail style assignment transactionally.

Opaque and masked geometry is rendered before blended geometry. Blended
objects are ordered from back to front using their scene placement. Results are
most predictable for separated transparent surfaces.

## Visibility and Clipping

Scene visibility, viewport isolation, the section plane, and clipping boxes are
applied consistently to display, picking, measurement placement, visible
bounds, and camera fitting.

## Presentation Integration

The standard application framework owns the graphics context, queued rendering,
display resolve, and presentation. Applications queue Viewport rendering during
`build_ui`. `Viewport::read_color_pixels()` reads the last rendered display image
into caller-owned RGBA8 storage without exposing native graphics handles. Read
it in the following `update`, before queueing another render.

Face Orientation (6) renders front/back colors from `style.orientation`, ignores
material alpha/optics, and is effectively two-sided. Set the persistent viewport
shading mode for matching geometric picking/navigation. Explicit render options
are per-submission overrides and do not change the stored viewport mode. The
stored culling preference remains available through its existing getter.

UV Checker (7) uses `style.checker`: UV0, UV1 or the base-color binding's authored
set/transform, frequency, light/dark/missing colors and axis/tile emphasis. It is
opaque, procedural and antialiased; no checker texture is decoded. Absent UV sets
are distinct from present zero coordinates. Internal atlas placement is excluded.
Document spans and compatibility vertex layouts supply a cached presence mask.

`RenderStyleOptions::wireframe` enables single-pass triangle edges with Solid, inspection and PBR
material modes. Color is linear, opacity is in [0,1], and width is
measured in render-target pixels (>0 through 64). The application may convert
logical UI width before submission. Edge values are validated transactionally.
Indexed buffers are reused; clipping does not create artificial fan edges.
No strokes are expanded beyond the real triangle silhouette. Material overlays preserve authored alpha and optical semantics.

`RenderShadingMode::wireframe` (4) draws visible triangle edges over an opaque
clear-color occluder. It activates edges regardless of the optional overlay flag.
The fill receives the same display conversion as the background and no lighting
or selection tint. Geometric picking still hits the foreground surface.

`wireframe.show_hidden_edges` adds a single occluded edge-only batch in Wireframe
mode. `hidden_opacity` is finite in [0,1], defaults to .15, and multiplies the
ordinary edge opacity/color alpha. Depth writes remain disabled in this pass;
normal geometric picking, effective sidedness and clipping remain unchanged.

`wireframe.density_fading` smoothly reduces opacity when projected triangles
become too small relative to the requested edge width. It defaults off in the
public value. Diagnostic selection uses edge feedback while preserving face
colors; an empty effective selection incurs no diagnostic geometry stage.
