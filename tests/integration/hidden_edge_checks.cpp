#include "visualization_fixture.h"
#include <algorithm>
#include <cmath>
#include <limits>

namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* message)
{
    return {ErrorCode::invalid_argument, message};
}
Result<Pixels> hidden_pixels(Fixture& fixture, bool enabled)
{
    auto style = fixture.viewport->render_style();
    style.wireframe.show_hidden_edges = enabled;
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot toggle hidden edges");
    return pixels(fixture);
}
Result<void> check_depth_pick(Fixture& fixture)
{
    const auto picked = fixture.viewport->pick(*fixture.scene, fixture.camera, {64, 64});
    if (!picked || !picked.value())
        return failure("Hidden annotation lost foreground picking");
    if (picked.value()->primitive_index != 0 || std::abs(picked.value()->world_position.z) > 1e-5F)
        return failure("Hidden annotation enabled through-selection");
    return {};
}
Result<void> hidden_counters(const RenderStatistics& base, const RenderStatistics& extra)
{
    if (extra.draw_calls != base.draw_calls * 2 || extra.render_passes != base.render_passes + 1 ||
        extra.shader_switches != base.shader_switches + 1)
        return failure("Hidden edges did not submit exactly one extra batch");
    if (extra.gpu_buffer_uploads ||
        extra.estimated_resident_geometry_bytes != base.estimated_resident_geometry_bytes)
        return failure("Hidden edges uploaded or duplicated geometry");
    return {};
}
Result<void> off_on_off(Fixture& fixture)
{
    const auto visible = hidden_pixels(fixture, false);
    if (!visible)
        return visible.error();
    const auto base = fixture.viewport->render_statistics();
    const auto hidden = hidden_pixels(fixture, true);
    if (!hidden || hidden.value() == visible.value())
        return failure("Hidden edges did not annotate occluded topology");
    const auto extra = fixture.viewport->render_statistics();
    if (const auto counts = hidden_counters(base, extra); !counts)
        return counts.error();
    const auto restored = hidden_pixels(fixture, false);
    if (!restored || restored.value() != visible.value())
        return failure("Hidden-edge toggle leaked depth/blend state");
    return {};
}
Result<void> excluded_geometry(Fixture& fixture)
{
    const std::array rear{PrimitiveInstance{fixture.object, fixture.primitives[1]}};
    if (!fixture.viewport->set_primitive_local_visibility(*fixture.scene, rear, false))
        return failure("Cannot hide rear topology");
    const auto visible = hidden_pixels(fixture, false), hidden = hidden_pixels(fixture, true);
    if (!visible || !hidden || visible.value() != hidden.value())
        return failure("Hidden edges bypassed visibility");
    if (!fixture.viewport->set_primitive_local_visibility(*fixture.scene, rear, true))
        return failure("Cannot restore rear topology");
    const std::array front{PrimitiveInstance{fixture.object, fixture.primitives[0]}};
    if (!fixture.viewport->isolate_primitives(*fixture.scene, front))
        return failure("Cannot isolate front topology");
    const auto isolated = hidden_pixels(fixture, true);
    fixture.viewport->clear_isolation();
    if (!isolated || isolated.value() != visible.value())
        return failure("Hidden edges bypassed isolation");
    return {};
}
Result<void> clipping(Fixture& fixture)
{
    // Retain only z >= -.1: the rear quad at -.4 is excluded from both passes.
    const SectionPlane section{{0, 0, -.1F}, {0, 0, 1}, PlaneHalfSpace::positive, true};
    if (!fixture.viewport->set_section_plane(section))
        return failure("Cannot section hidden edges");
    const auto visible = hidden_pixels(fixture, false), hidden = hidden_pixels(fixture, true);
    fixture.viewport->clear_clipping();
    if (!visible || !hidden || visible.value() != hidden.value())
        return failure("Hidden pass bypassed section rejection");
    return {};
}
Result<void> motion_and_reflection(Fixture& fixture)
{
    for (float angle : {-.3F, 0.F, .3F}) {
        if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(angle)))
            return failure("Cannot orbit hidden edges");
        if (const auto toggled = off_on_off(fixture); !toggled)
            return toggled.error();
    }
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot restore hidden-edge camera");
    Transform mirror;
    mirror.scale = {-1, 1, 1};
    if (!fixture.scene->set_local_transform(fixture.object, mirror))
        return failure("Cannot mirror hidden topology");
    if (const auto toggled = off_on_off(fixture); !toggled)
        return toggled.error();
    if (!fixture.scene->set_local_matrix(fixture.object, Float4x4{}))
        return failure("Cannot restore hidden topology");
    return check_depth_pick(fixture);
}
Result<void> invalid_opacity(Fixture& fixture)
{
    const auto original = fixture.viewport->render_style();
    const auto revision = fixture.viewport->render_revision();
    for (float opacity : {-1.F, 1.01F, std::numeric_limits<float>::quiet_NaN()}) {
        auto invalid = original;
        invalid.wireframe.hidden_opacity = opacity;
        if (fixture.viewport->set_render_style(invalid) ||
            fixture.viewport->render_style() != original ||
            fixture.viewport->render_revision() != revision)
            return failure("Invalid hidden opacity changed the retained render state");
    }
    return {};
}
Result<void> subdued_opacity(Fixture& fixture)
{
    const auto image = hidden_pixels(fixture, true);
    const auto point = fixture.viewport->project_world_to_viewport(*fixture.scene, fixture.camera,
                                                                   {.6F, .2F, -.4F});
    if (!image || !point)
        return failure("Cannot sample hidden-edge opacity");
    const auto x = static_cast<std::uint32_t>(point.value().position_pixels.x);
    const auto y = static_cast<std::uint32_t>(point.value().position_pixels.y);
    std::uint8_t maximum = 0;
    for (std::uint32_t column = x - 2; column <= x + 2; ++column)
        maximum =
            std::max(maximum, image.value()[(static_cast<std::size_t>(y) * 128 + column) * 4]);
    if (maximum < 65 || maximum > 130)
        return failure("Default hidden edges are missing or not subdued");
    return {};
}
Result<void> backface_contract(Engine& engine)
{
    auto created = make_fixture(engine, true);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot frame hidden backfaces");
    fixture.viewport->set_render_shading_mode(RenderShadingMode::wireframe);
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    RenderStyleOptions style;
    style.wireframe.color = {1, 1, 1, 1};
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot set hidden backface style");
    const auto visible = hidden_pixels(fixture, false), hidden = hidden_pixels(fixture, true);
    if (!visible || !hidden || visible.value() != hidden.value())
        return failure("Hidden pass ignored effective backface culling");
    fixture.viewport->set_backface_culling_enabled(false);
    return off_on_off(fixture);
}
Result<void> add_crossing_surface(Fixture& fixture)
{
    const std::array<VertexPositionNormal, 4> vertices{{{{-.7F, -.7F, -.5F}, {0, 0, 1}},
                                                        {{.7F, -.7F, .5F}, {0, 0, 1}},
                                                        {{.7F, .7F, .5F}, {0, 0, 1}},
                                                        {{-.7F, .7F, -.5F}, {0, 0, 1}}}};
    const std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    const auto mesh = fixture.scene->create_mesh({vertices, indices});
    const auto material = fixture.scene->create_material({});
    if (!mesh || !material)
        return failure("Cannot create crossing topology");
    const auto object = fixture.scene->create_model_entity(mesh.value(), material.value());
    if (!object)
        return object.error();
    return {};
}
Result<void> crossing_pick(Fixture& fixture)
{
    // The nearest geometric hit must remain identical when hidden annotations are enabled.
    const auto before = fixture.viewport->pick(*fixture.scene, fixture.camera, {74, 58});
    if (!hidden_pixels(fixture, true))
        return failure("Cannot annotate crossing edges");
    const auto after = fixture.viewport->pick(*fixture.scene, fixture.camera, {74, 58});
    if (!before || !after || !before.value() || !after.value())
        return failure("Crossing pick failed");
    if (before.value()->entity != after.value()->entity ||
        std::abs(before.value()->world_position.z - after.value()->world_position.z) > 1e-6F)
        return failure("Hidden crossing annotation changed foreground picking");
    return {};
}
Result<void> crossing_surfaces(Engine& engine)
{
    auto created = make_procedural_fixture(engine);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    if (const auto added = add_crossing_surface(fixture); !added)
        return added.error();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::wireframe);
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    RenderStyleOptions style;
    style.wireframe.color = {1, 1, 1, 1};
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot style crossing edges");
    if (const auto toggled = off_on_off(fixture); !toggled)
        return toggled.error();
    return crossing_pick(fixture);
}

Result<void> hidden_contracts(Fixture& fixture)
{
    if (const auto masks = excluded_geometry(fixture); !masks)
        return masks.error();
    if (const auto section = clipping(fixture); !section)
        return section.error();
    if (const auto motion = motion_and_reflection(fixture); !motion)
        return motion.error();
    if (const auto subdued = subdued_opacity(fixture); !subdued)
        return subdued.error();
    return invalid_opacity(fixture);
}
} // namespace
Result<void> verify_hidden_edges(Engine& engine) noexcept
{
    if (const auto crossing = crossing_surfaces(engine); !crossing)
        return crossing.error();
    if (const auto backfaces = backface_contract(engine); !backfaces)
        return backfaces.error();
    auto created = make_fixture(engine);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot frame hidden edges");
    const auto pbr = pixels(fixture);
    if (!pbr)
        return pbr.error();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::wireframe);
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    RenderStyleOptions style;
    style.wireframe.color = {1, 1, 1, 1};
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot configure hidden edges");
    if (const auto checked = hidden_contracts(fixture); !checked)
        return checked.error();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::standard);
    fixture.viewport->set_display_transform({});
    const auto returned = pixels(fixture);
    if (!returned || returned.value() != pbr.value())
        return failure("Hidden-edge pass changed later PBR pixels");
    return {};
}
} // namespace elf3d::test
