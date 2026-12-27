#pragma once
#include "viewer_appearance.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <elf3d/rendering.h>
#include <iosfwd>
#include <string_view>

namespace elf3d::viewer {
enum class VisualizationPreset : std::uint8_t {
    pbr,
    textured,
    unlit,
    solid,
    solid_wireframe,
    wireframe,
    normals,
    face_orientation,
    uv_checker
};
struct VisualizationPresetInfo {
    std::string_view id, name, description;
    RenderShadingMode mode;
};
inline constexpr std::array visualization_catalog{
    VisualizationPresetInfo{"pbr", "PBR",
                            "Authored glTF materials, lighting and optical appearance.",
                            RenderShadingMode::standard},
    VisualizationPresetInfo{"textured", "Textured",
                            "Base color under viewer light; authored alpha, no optical effects.",
                            RenderShadingMode::textured},
    VisualizationPresetInfo{"unlit", "Unlit",
                            "Base-color content without illumination; authored alpha.",
                            RenderShadingMode::unlit},
    VisualizationPresetInfo{"solid", "Solid",
                            "Opaque matte geometry; ignores textures, alpha and transmission.",
                            RenderShadingMode::solid},
    VisualizationPresetInfo{"solid_wireframe", "Solid + Wireframe",
                            "Opaque shape and antialiased triangle edges in one surface pass.",
                            RenderShadingMode::solid},
    VisualizationPresetInfo{
        "wireframe", "Wireframe",
        "Visible triangle topology; opaque background-colored surfaces hide rear edges.",
        RenderShadingMode::wireframe},
    VisualizationPresetInfo{"normals", "Normals",
                            "Geometry normals as RGB; opaque, ignores normal maps.",
                            RenderShadingMode::normals},
    VisualizationPresetInfo{"face_orientation", "Face Orientation",
                            "Front/back orientation; opaque and effectively two-sided.",
                            RenderShadingMode::face_orientation},
    VisualizationPresetInfo{
        "uv_checker", "UV Checker",
        "Procedural authored UV inspection; missing coordinates have a distinct color.",
        RenderShadingMode::uv_checker}};
inline constexpr std::size_t visualization_preset_count = visualization_catalog.size();
inline constexpr std::array<std::string_view, 3> environment_preset_names{"palace", "studio",
                                                                          "interior"};
inline constexpr std::array<std::string_view, 4> lightmap_mode_names{"auto", "realtime", "only",
                                                                     "baked-pbr"};
struct VisualizationSettings {
    RenderStyleOptions style;
    BasicLighting lighting;
    EnvironmentLighting environment;
    EnvironmentPreset environment_preset = default_environment_preset;
    DisplayTransform display;
    bool auto_baked_exposure = true;
    float baked_exposure_ev = 0.F;
    std::array<float, 4> background{1.0F, 1.0F, 1.0F, 1.0F};
    float edge_width_logical = 1.25F;
    bool custom_edge = false;
    bool custom_background = false;
    bool show_legend = true;
    bool operator==(const VisualizationSettings&) const = default;
};
struct VisualizationState {
    VisualizationPreset active = VisualizationPreset::pbr;
    std::array<VisualizationSettings, visualization_preset_count> presets;
    bool operator==(const VisualizationState&) const = default;
};
[[nodiscard]] VisualizationSettings
default_visualization_settings(VisualizationPreset preset) noexcept;
[[nodiscard]] VisualizationState default_visualization_state() noexcept;
// One conversion from logical UI width to actual render-target pixels.
[[nodiscard]] RenderStyleOptions
effective_visualization_style(const VisualizationSettings& settings, Float2 logical_area,
                              Extent2D target, float ui_scale) noexcept;
[[nodiscard]] bool valid_visualization_preset(VisualizationPreset preset) noexcept;
struct ViewerRenderingState;
[[nodiscard]] EnvironmentLighting
effective_view_environment(const ViewerRenderingState& state,
                           std::uint64_t lightmapped_primitives) noexcept;
void capture_visualization_settings(ViewerRenderingState& state) noexcept;
void restore_visualization_settings(ViewerRenderingState& state) noexcept;
void apply_visualization_preset(ViewerRenderingState& state, VisualizationPreset preset) noexcept;
void resolve_visualization_theme(ViewerRenderingState& state, ViewerTheme theme) noexcept;
void write_visualization_preferences(std::ostream& output, const VisualizationState& state);
[[nodiscard]] bool read_visualization_preference(VisualizationState& state, std::string_view line);
struct ViewerAssembly;
void synchronize_visualization_preferences(ViewerAssembly& runtime);
} // namespace elf3d::viewer
