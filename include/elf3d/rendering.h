#ifndef ELF3D_RENDERING_H
#define ELF3D_RENDERING_H

#include <elf3d/assets.h>
#include <elf3d/graphics.h>
#include <elf3d/model_ids.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <variant>

namespace elf3d {

inline constexpr std::size_t maximum_viewport_overlay_lines = 1024;
inline constexpr std::size_t maximum_viewport_overlay_markers = 1024;

struct BasicLighting {
    // Direction in which light travels in world space.
    Float3 direction{-0.5F, -1.0F, -0.3F};
    Color4 color{1.0F, 1.0F, 1.0F, 1.0F};
    float ambient_intensity = 0.0F;
    float diffuse_intensity = 3.0F;
    bool operator==(const BasicLighting&) const = default;
};

// Built-in image-based lighting used by the standard PBR shading mode.
enum class EnvironmentPreset : std::uint8_t { palace, studio, interior };
inline constexpr EnvironmentPreset default_environment_preset = EnvironmentPreset::interior;

enum class ToneMappingMode : std::uint8_t {
    none,
    pbr_neutral,
    standard,
};

// Standard PBR uses baked irradiance only on surfaces with a usable binding.
// Realtime restores the ordinary PBR material including its occlusion map.
// Baked PBR keeps the material's optical response and environment reflections
// while using the baked irradiance as its only diffuse lighting.
enum class LightmapMode : std::uint8_t { automatic, realtime, lightmap_only, baked_pbr };

struct EnvironmentLighting {
    float intensity = 1.35F;
    float rotation_radians = 0.0F;
    // PBR contact shading of indirect diffuse light, in [0, 1]. Zero bypasses SSAO.
    float screen_space_ao_strength = 0.35F;
    LightmapMode lightmap_mode = LightmapMode::automatic;
    // Multiplier [0, 4] on the authored irradiance scale.
    float lightmap_intensity = 1.0F;
    // Relative to display exposure, in stops [-16, 16]. Only affects baked surfaces.
    float lightmap_exposure_ev = 0.0F;

    bool operator==(const EnvironmentLighting&) const = default;
};

enum class BackgroundDisplayMode : std::uint8_t {
    scene, // Exposure and tone mapping also affect the background (legacy default).
    fixed, // Composite the linear background after foreground exposure/tone mapping.
};

struct DisplayTransform {
    float exposure_ev = 0.0F;
    ToneMappingMode tone_mapping = ToneMappingMode::standard;
    BackgroundDisplayMode background_mode = BackgroundDisplayMode::scene;

    bool operator==(const DisplayTransform&) const = default;
};

enum class RenderShadingMode : std::uint8_t {
    standard = 0,
    unlit = 1,
    textured = 2,
    solid = 3,
    wireframe = 4,
    normals = 5,
    face_orientation = 6,
    uv_checker = 7,
};

enum class SurfaceColorSource : std::uint8_t { uniform, material_factor, object, mesh, material };
enum class NormalSpace : std::uint8_t { world, view };
enum class SurfaceNormals : std::uint8_t { smooth, face };
struct SurfaceStyleOptions {
    SurfaceColorSource color_source = SurfaceColorSource::uniform;
    SurfaceNormals normals = SurfaceNormals::smooth;
    // Linear RGB, matching the existing render color contract. Inspection is opaque.
    Color4 color{0.55F, 0.58F, 0.62F, 1.0F};
    bool camera_relative_light = true;
    bool operator==(const SurfaceStyleOptions&) const = default;
};
struct OrientationStyleOptions {
    Color4 front{.045F, .32F, .9F, 1};
    Color4 back{1, .22F, .16F, 1};
    bool operator==(const OrientationStyleOptions&) const = default;
};
enum class CheckerCoordinates : std::uint8_t { uv0, uv1, base_color_mapping };
struct CheckerStyleOptions {
    CheckerCoordinates coordinates = CheckerCoordinates::uv0;
    float frequency = 8;
    Color4 light{.8F, .8F, .8F, 1};
    Color4 dark{.06F, .06F, .06F, 1};
    Color4 missing{1, .02F, .35F, 1};
    bool axes = true;
    bool operator==(const CheckerStyleOptions&) const = default;
};
struct WireframeStyleOptions {
    bool enabled = false;
    Color4 color{.012F, .015F, .02F, 1};
    // Width in render-target pixels. Application logical pixels require conversion.
    float width_pixels = 1.25F;
    float opacity = 1;
    bool show_hidden_edges = false;
    float hidden_opacity = .15F;
    // Smoothly suppress edges on triangles smaller than their useful screen footprint.
    bool density_fading = false;
    bool operator==(const WireframeStyleOptions&) const = default;
};
struct RenderStyleOptions {
    SurfaceStyleOptions surface;
    NormalSpace normal_space = NormalSpace::world;
    OrientationStyleOptions orientation;
    CheckerStyleOptions checker;
    WireframeStyleOptions wireframe;
    struct MaterialInspection {
        bool textures = true;
        bool vertex_colors = true;
        bool normal_mapping = false;
        bool operator==(const MaterialInspection&) const = default;
    } material;
    bool operator==(const RenderStyleOptions&) const = default;
};

struct RenderStatistics {
    std::uint64_t draw_calls = 0;
    std::uint64_t triangles = 0;
    std::uint64_t vertices = 0;
    std::uint64_t indices = 0;
    // Activity caused by the latest render call.
    std::uint64_t texture_bindings = 0;
    std::uint64_t gpu_texture_uploads = 0;
    // Current renderer cache contents after the latest render call.
    std::uint64_t unique_gpu_textures = 0;
    std::uint64_t overlay_lines = 0;
    std::uint64_t overlay_markers = 0;
    std::uint64_t clipping_bounds_tested = 0;
    std::uint64_t clipping_bounds_rejected = 0;
    std::uint64_t clipping_bounds_intersecting = 0;

    // Latest render-call workload and resource activity.
    std::uint64_t candidate_primitives = 0;
    std::uint64_t visible_primitives = 0;
    std::uint64_t frustum_culled_primitives = 0;
    std::uint64_t material_switches = 0;
    std::uint64_t shader_switches = 0;
    std::uint64_t instanced_draw_calls = 0;
    std::uint64_t gpu_buffer_uploads = 0;
    std::uint64_t gpu_buffer_uploaded_bytes = 0;
    std::uint64_t render_passes = 0;
    std::uint64_t draw_packet_rebuilds = 0;

    // Current renderer-owned residency estimates after the latest render call.
    std::uint64_t estimated_resident_geometry_bytes = 0;
    std::uint64_t estimated_resident_texture_bytes = 0;
    std::uint64_t estimated_resident_environment_bytes = 0;
    // One only on the render call that lazily prepares the shared studio IBL.
    std::uint64_t environment_preparations = 0;

    // CPU timings cover the latest render call. GPU timings are delayed and are
    // valid only when the matching availability flag is true.
    double cpu_render_list_milliseconds = 0.0;
    double cpu_resource_preparation_milliseconds = 0.0;
    double cpu_gl_submission_milliseconds = 0.0;
    double cpu_total_milliseconds = 0.0;
    double gpu_main_pass_milliseconds = 0.0;
    double gpu_resolve_milliseconds = 0.0;
    bool gpu_main_pass_timing_available = false;
    bool gpu_resolve_timing_available = false;

    // Current render work and viewport-owned RGBA16F mip-chain residency.
    std::uint64_t transmission_scene_copies = 0;
    std::uint64_t estimated_resident_transmission_bytes = 0;
    std::uint64_t estimated_resident_ao_bytes = 0;

    bool operator==(const RenderStatistics&) const = default;
};

struct EntityHighlight {
    EntityId entity;
    Color4 color{1.0F, 0.55F, 0.05F, 1.0F};
    float strength = 0.0F;

    bool operator==(const EntityHighlight&) const = default;
};

struct SelectionHighlight {
    Color4 color{1.0F, 0.55F, 0.05F, 1.0F};
    float strength = 0.0F;
    bool operator==(const SelectionHighlight&) const = default;
};

// Transient feedback on visible surfaces. A resource identifies all of its
// visible instances. Entity descendants are included only when requested.
struct ViewportOutline {
    std::variant<EntityId, MeshId, PrimitiveId> target;
    bool include_descendants = false;
    float width_pixels = 1.5F;
    Float3 linear_color{0.01F, 0.55F, 1.0F};
    bool operator==(const ViewportOutline&) const = default;
};

struct ViewportRenderOptions {
    std::optional<EntityHighlight> highlight;
    // Applies to the Viewport's selected canonical primitive instances. Every
    // runtime material group of an instance receives the same highlight.
    std::optional<SelectionHighlight> primitive_highlight;
    std::span<const OverlayLineSegment> overlay_lines;
    std::span<const OverlayPointMarker> overlay_markers;
    RenderShadingMode shading_mode = RenderShadingMode::standard;
    // Applies to selected entity roots and their renderable subtree union.
    std::optional<SelectionHighlight> entity_selection_highlight;
    RenderStyleOptions style;
    std::optional<ViewportOutline> outline;

    [[nodiscard]] bool operator==(const ViewportRenderOptions& other) const noexcept
    {
        return highlight == other.highlight && primitive_highlight == other.primitive_highlight &&
               overlay_lines.data() == other.overlay_lines.data() &&
               overlay_lines.size() == other.overlay_lines.size() &&
               overlay_markers.data() == other.overlay_markers.data() &&
               overlay_markers.size() == other.overlay_markers.size() &&
               shading_mode == other.shading_mode &&
               entity_selection_highlight == other.entity_selection_highlight &&
               style == other.style && outline == other.outline;
    }
};

} // namespace elf3d

#endif
