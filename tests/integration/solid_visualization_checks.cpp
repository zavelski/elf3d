#include "visualization_fixture.h"
#include <cmath>
#include <limits>

namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* message)
{
    return {ErrorCode::invalid_argument, message};
}
Result<void> style_validation(Viewport& viewport)
{
    const auto original = viewport.render_style();
    const auto revision = viewport.render_revision();
    if (!viewport.set_render_style(original) || viewport.render_revision() != revision)
        return failure("Identical style invalidated the viewport");
    auto invalid = original;
    invalid.surface.color.red = std::numeric_limits<float>::quiet_NaN();
    if (viewport.set_render_style(invalid) || viewport.render_style() != original)
        return failure("Nonfinite style changed the valid value");
    invalid = original;
    invalid.surface.color_source = static_cast<SurfaceColorSource>(255);
    if (viewport.set_render_style(invalid) || viewport.render_revision() != revision)
        return failure("Invalid style enum changed the render revision");
    return {};
}
Result<void> prepare(Engine& engine, Fixture& fixture)
{
    GraphicsPreparationBudget budget;
    budget.work_units = 1;
    budget.driver_calls = 32;
    for (unsigned unit = 0; unit < 10000; ++unit) {
        const auto report = engine.advance_scene_graphics(*fixture.scene, budget);
        if (!report)
            return report.error();
        if (report.value().activity.work_units > budget.work_units ||
            report.value().activity.driver_calls > budget.driver_calls)
            return failure("Solid preparation exceeded its bounded allowance");
        if (report.value().status.state == GraphicsPreparationState::ready)
            return report.value().status.pipelines_ready
                       ? Result<void>{}
                       : Result<void>{failure("Ready scene lacks required surface pipelines")};
    }
    return failure("Bounded preparation did not reach ready for Solid");
}
bool solid_center(const std::array<std::uint8_t, 4>& color)
{
    return std::abs(static_cast<int>(color[0]) - 137) <= 2 &&
           std::abs(static_cast<int>(color[1]) - 188) <= 2 &&
           std::abs(static_cast<int>(color[2]) - 225) <= 2 && color[3] == 255;
}
Result<void> background_independence(Fixture& fixture, const std::array<std::uint8_t, 4>& center)
{
    fixture.viewport->set_clear_color({0.8F, 0.1F, 0.2F, 1});
    const auto changed = pixels(fixture);
    if (!changed)
        return changed.error();
    const auto changed_center = sample(fixture, changed.value(), {0.2F, 0.1F, 0});
    if (!changed_center || changed_center.value() != center)
        return failure("Solid leaked authored blend/transmission/background through its fill");
    return {};
}
Result<void> opaque_fill(Fixture& fixture)
{
    fixture.viewport->set_render_shading_mode(RenderShadingMode::solid);
    RenderStyleOptions style;
    style.surface.color = {0.25F, 0.5F, 0.75F, 0};
    if (!fixture.viewport->set_render_style(style))
        return failure("Valid Solid style rejected");
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    const auto center = sample(fixture, image.value(), {0.2F, 0.1F, 0});
    if (!center)
        return center.error();
    if (!solid_center(center.value()))
        return failure("Solid fill is not opaque linear color encoded once");
    if (fixture.viewport->render_statistics().transmission_scene_copies != 0)
        return failure("Opaque Solid performed a transmission scene copy");
    return background_independence(fixture, center.value());
}
Result<void> identity_colors(Fixture& fixture, RenderStyleOptions style)
{
    for (const auto source :
         {SurfaceColorSource::object, SurfaceColorSource::mesh, SurfaceColorSource::material}) {
        style.surface.color_source = source;
        if (!fixture.viewport->set_render_style(style))
            return failure("Identity color style rejected");
        const auto first = pixels(fixture), second = pixels(fixture);
        if (!first || !second || first.value() != second.value())
            return failure("Identity colors are unstable across unchanged frames");
    }
    return {};
}
Result<void> color_sources(Fixture& fixture)
{
    auto style = fixture.viewport->render_style();
    style.surface.color_source = SurfaceColorSource::material_factor;
    if (!fixture.viewport->set_render_style(style))
        return failure("Material factor style rejected");
    const auto factor = pixels(fixture);
    if (!factor)
        return factor.error();
    const auto color = sample(fixture, factor.value(), {0.2F, 0.1F, 0});
    if (!color || color.value()[0] < 200 || color.value()[1] > 120 || color.value()[3] != 255)
        return failure("Solid material factor did not ignore optical alpha");
    return identity_colors(fixture, style);
}
Result<void> switching(Fixture& fixture, const Pixels& pbr, std::uint64_t residency)
{
    auto style = fixture.viewport->render_style();
    style.surface.normals = SurfaceNormals::face;
    if (!fixture.viewport->set_render_style(style))
        return failure("Face normal style rejected");
    if (const auto image = pixels(fixture); !image)
        return image.error();
    const auto& statistics = fixture.viewport->render_statistics();
    if (statistics.gpu_buffer_uploads != 0 ||
        statistics.estimated_resident_geometry_bytes != residency)
        return failure("Solid setting regenerated or duplicated geometry");
    fixture.viewport->set_clear_color({0.03F, 0.04F, 0.05F, 1});
    fixture.viewport->set_render_shading_mode(RenderShadingMode::standard);
    const auto returned = pixels(fixture);
    if (!returned || returned.value() != pbr)
        return failure("Returning from Solid changed PBR output");
    if (fixture.scene->document()->revision() != fixture.document_revision)
        return failure("Visualization modified the canonical Document");
    return {};
}
} // namespace
Result<void> verify_solid_visualization(Engine& engine) noexcept
{
    auto created = make_fixture(engine);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    BasicLighting lighting;
    lighting.ambient_intensity = 1;
    lighting.diffuse_intensity = 0;
    fixture.viewport->set_basic_lighting(lighting);
    if (const auto checked = style_validation(*fixture.viewport); !checked)
        return checked.error();
    if (const auto ready = prepare(engine, fixture); !ready)
        return ready.error();
    const auto pbr = pixels(fixture);
    if (!pbr)
        return pbr.error();
    const auto residency = fixture.viewport->render_statistics().estimated_resident_geometry_bytes;
    if (const auto fill = opaque_fill(fixture); !fill)
        return fill.error();
    if (const auto colors = color_sources(fixture); !colors)
        return colors.error();
    return switching(fixture, pbr.value(), residency);
}
} // namespace elf3d::test
