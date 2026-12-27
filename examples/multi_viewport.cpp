#include <elf3d/app/application.h>
#include <elf3d/elf3d.h>

#include <memory>
#include <utility>

namespace elf3d_examples {

// Surface inspection is view-local; it does not change source material/export data.
[[nodiscard]] elf3d::Result<void> use_solid_inspection(elf3d::Viewport& viewport) noexcept
{
    elf3d::RenderStyleOptions style;
    style.surface.color = {0.55F, 0.58F, 0.62F, 1};
    style.surface.normals = elf3d::SurfaceNormals::smooth;
    const auto applied = viewport.set_render_style(style);
    if (!applied)
        return applied.error();
    viewport.set_render_shading_mode(elf3d::RenderShadingMode::solid);
    return {};
}

// Pass the ready status for the current scene. Keep normal PBR exposure independent.
void apply_baked_exposure(elf3d::Viewport& viewport,
                          const elf3d::SceneGraphicsPreparationStatus& status,
                          elf3d::LightmapMode mode = elf3d::LightmapMode::automatic) noexcept
{
    auto lighting = viewport.environment_lighting();
    lighting.lightmap_mode = mode;
    lighting.lightmap_exposure_ev =
        status.suggested_lightmap_exposure_ev
            ? *status.suggested_lightmap_exposure_ev - viewport.display_transform().exposure_ev
            : 0.F;
    viewport.set_environment_lighting(lighting);
}

// Retain both viewports in the Application and release them during stop.
struct TwoViewports {
    std::unique_ptr<elf3d::Viewport> first;
    std::unique_ptr<elf3d::Viewport> second;
};

[[nodiscard]] elf3d::Result<TwoViewports> create_two_viewports(elf3d::Engine& engine) noexcept
{
    elf3d::Result<std::unique_ptr<elf3d::Viewport>> first_result =
        engine.create_viewport({640, 480});
    if (!first_result) {
        return first_result.error();
    }

    std::unique_ptr<elf3d::Viewport> first = std::move(first_result).value();

    elf3d::Result<std::unique_ptr<elf3d::Viewport>> second_result =
        engine.create_viewport({320, 240});
    if (!second_result) {
        return second_result.error();
    }

    std::unique_ptr<elf3d::Viewport> second = std::move(second_result).value();

    // Keep the first view on the default PBR lighting and Standard display transform.
    // Compare with a dimmer, rotated environment and PBR Neutral without screen-space AO.
    elf3d::EnvironmentLighting lighting{1.0F, 3.14159265359F};
    lighting.screen_space_ao_strength = 0.0F;
    second->set_environment_lighting(lighting);
    second->set_display_transform({-0.5F, elf3d::ToneMappingMode::pbr_neutral});

    return TwoViewports{std::move(first), std::move(second)};
}

[[nodiscard]] elf3d::Result<void> use_textured_inspection(elf3d::Viewport& viewport) noexcept
{
    elf3d::RenderStyleOptions style;
    style.material.normal_mapping = true;
    style.surface.camera_relative_light = true;
    if (const auto changed = viewport.set_render_style(style); !changed)
        return changed.error();
    viewport.set_render_shading_mode(elf3d::RenderShadingMode::textured);
    viewport.set_display_transform({0, elf3d::ToneMappingMode::none});
    return {};
}

// Call from Application::build_ui; queued references survive until frame completion.
[[nodiscard]] elf3d::Result<void> queue_two_viewports(elf3d::ApplicationUiContext& context,
                                                      const TwoViewports& viewports,
                                                      const elf3d::Scene& scene,
                                                      elf3d::EntityId camera_entity) noexcept
{
    const auto first_queued = context.queue_viewport_render(*viewports.first, scene, camera_entity);
    if (!first_queued) {
        return first_queued.error();
    }
    return context.queue_viewport_render(*viewports.second, scene, camera_entity);
}

} // namespace elf3d_examples
