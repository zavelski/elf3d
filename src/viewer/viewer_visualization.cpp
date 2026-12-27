#include "viewer_visualization.hpp"
#include <algorithm>

namespace elf3d::viewer {
VisualizationSettings default_visualization_settings(VisualizationPreset preset) noexcept
{
    VisualizationSettings settings;
    if (preset == VisualizationPreset::unlit || preset == VisualizationPreset::normals ||
        preset == VisualizationPreset::face_orientation ||
        preset == VisualizationPreset::uv_checker || preset == VisualizationPreset::wireframe)
        settings.display = {0, ToneMappingMode::none};
    if (preset == VisualizationPreset::solid || preset == VisualizationPreset::solid_wireframe ||
        preset == VisualizationPreset::textured) {
        settings.lighting.direction = {-0.4F, -0.5F, -1.0F};
        settings.lighting.ambient_intensity = 0.35F;
        settings.lighting.diffuse_intensity = 0.65F;
        settings.environment.intensity = 0;
        settings.display = {0, ToneMappingMode::none};
    }
    settings.style.wireframe.density_fading = preset == VisualizationPreset::solid_wireframe;
    settings.style.wireframe.enabled =
        preset == VisualizationPreset::solid_wireframe || preset == VisualizationPreset::wireframe;
    return settings;
}
RenderStyleOptions effective_visualization_style(const VisualizationSettings& settings,
                                                 Float2 logical_area, Extent2D target,
                                                 float ui_scale) noexcept
{
    auto style = settings.style;
    const float ratio = std::min(static_cast<float>(target.width) / std::max(logical_area.x, 1.F),
                                 static_cast<float>(target.height) / std::max(logical_area.y, 1.F));
    style.wireframe.width_pixels =
        std::clamp(settings.edge_width_logical * ui_scale * ratio, .01F, 64.F);
    return style;
}
VisualizationState default_visualization_state() noexcept
{
    VisualizationState state;
    for (std::size_t index = 0; index < state.presets.size(); ++index)
        state.presets[index] =
            default_visualization_settings(static_cast<VisualizationPreset>(index));
    return state;
}
bool valid_visualization_preset(VisualizationPreset preset) noexcept
{
    return static_cast<std::size_t>(preset) < visualization_preset_count;
}
} // namespace elf3d::viewer
