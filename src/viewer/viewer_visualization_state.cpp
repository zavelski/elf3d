#include "viewer_runtime_state.hpp"
#include "viewer_visualization.hpp"
#include <imgui.h>

namespace elf3d::viewer {
EnvironmentLighting effective_view_environment(const ViewerRenderingState& state,
                                               std::uint64_t lightmapped_primitives) noexcept
{
    auto lighting = state.environment_lighting;
    if (state.visualization.active != VisualizationPreset::pbr || lightmapped_primitives == 0 ||
        lighting.lightmap_mode == LightmapMode::realtime)
        return lighting;
    const auto& pbr =
        state.visualization.presets[static_cast<std::size_t>(VisualizationPreset::pbr)];
    const float exposure =
        pbr.auto_baked_exposure
            ? state.graphics_report.status.suggested_lightmap_exposure_ev.value_or(0.F)
            : pbr.baked_exposure_ev;
    // The final display transform still applies to every pixel, including mixed scenes.
    lighting.lightmap_exposure_ev = exposure - state.display_transform.exposure_ev;
    return lighting;
}
void capture_visualization_settings(ViewerRenderingState& state) noexcept
{
    auto& current =
        state.visualization.presets[static_cast<std::size_t>(state.visualization.active)];
    current.lighting = state.lighting;
    current.environment = state.environment_lighting;
    current.environment_preset = state.environment_preset;
    current.display = state.display_transform;
    current.background = state.clear_color;
}
void restore_visualization_settings(ViewerRenderingState& state) noexcept
{
    const auto index = static_cast<std::size_t>(state.visualization.active);
    auto& current = state.visualization.presets[index];
    if (state.visualization.active == VisualizationPreset::solid_wireframe ||
        state.visualization.active == VisualizationPreset::wireframe)
        current.style.wireframe.enabled = true;
    state.lighting = current.lighting;
    state.environment_lighting = current.environment;
    state.environment_preset = current.environment_preset;
    if (state.visualization.active >= VisualizationPreset::normals)
        current.display = {0, ToneMappingMode::none};
    state.display_transform = current.display;
    state.clear_color = current.background;
    state.shading_mode = visualization_catalog[index].mode;
}
void apply_visualization_preset(ViewerRenderingState& state, VisualizationPreset preset) noexcept
{
    if (!valid_visualization_preset(preset) || state.visualization.active == preset)
        return;
    capture_visualization_settings(state);
    state.visualization.active = preset;
    restore_visualization_settings(state);
}
void resolve_visualization_theme(ViewerRenderingState& state, ViewerTheme theme) noexcept
{
    for (std::size_t index = 0; index < state.visualization.presets.size(); ++index) {
        const auto preset = static_cast<VisualizationPreset>(index);
        auto& current = state.visualization.presets[index];
        if (preset == VisualizationPreset::wireframe && !current.custom_edge)
            current.style.wireframe.color = theme == ViewerTheme::dark
                                                ? Color4{.7F, .76F, .85F, 1}
                                                : Color4{.012F, .015F, .02F, 1};
        if (current.custom_background)
            continue;
        current.background = theme == ViewerTheme::dark
                                 ? std::array<float, 4>{0.035F, 0.045F, 0.06F, 1}
                                 : default_visualization_settings(preset).background;
        if (state.visualization.active == preset)
            state.clear_color = current.background;
    }
}

void synchronize_visualization_preferences(ViewerAssembly& runtime)
{
    resolve_visualization_theme(runtime.rendering, runtime.preferences.appearance.theme);
    capture_visualization_settings(runtime.rendering);
    if (ImGui::IsAnyItemActive() ||
        runtime.preferences.visualization == runtime.rendering.visualization)
        return;
    runtime.preferences.visualization = runtime.rendering.visualization;
    mark_viewer_preferences_changed(runtime.preferences);
}
} // namespace elf3d::viewer
