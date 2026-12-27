#include "visualization_fixture.h"
#include <cmath>

namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* message)
{
    return {ErrorCode::invalid_argument, message};
}
Result<void> expected_normal(Fixture& fixture, Float3 expected)
{
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    const auto actual = sample(fixture, image.value(), {0, 0, 0});
    if (!actual)
        return actual.error();
    const std::array channels{expected.x, expected.y, expected.z};
    for (std::size_t index = 0; index < 3; ++index)
        if (std::abs(static_cast<float>(actual.value()[index]) -
                     (channels[index] * .5F + .5F) * 255.F) > 2)
            return failure("Normals did not encode the expected geometry direction once");
    if (fixture.viewport->render_statistics().transmission_scene_copies)
        return failure("Normals performed optical work");
    return {};
}
Result<void> spaces_and_transform(Fixture& fixture)
{
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(1)))
        return failure("Cannot orbit normal fixture");
    if (const auto checked = expected_normal(fixture, {0, 0, 1}); !checked)
        return checked.error();
    auto style = fixture.viewport->render_style();
    style.normal_space = NormalSpace::view;
    style.material.normal_mapping = true;
    if (!fixture.viewport->set_render_style(style))
        return failure("Normal-space style rejected");
    const Float3 direction{-std::sin(1.F), 0, std::cos(1.F)};
    if (const auto checked = expected_normal(fixture, direction); !checked)
        return checked.error();
    Transform transform;
    transform.scale = {-1, 2, .5F};
    if (!fixture.scene->set_local_transform(fixture.object, transform))
        return failure("Cannot reflect normal fixture");
    if (const auto checked = expected_normal(fixture, direction); !checked)
        return checked.error();
    style.surface.normals = SurfaceNormals::face;
    if (!fixture.viewport->set_render_style(style))
        return failure("Face normal style rejected");
    return expected_normal(fixture, direction);
}
Result<void> invalid_space(Fixture& fixture)
{
    const auto before = fixture.viewport->render_style();
    const auto revision = fixture.viewport->render_revision();
    auto invalid = before;
    invalid.normal_space = static_cast<NormalSpace>(255);
    if (fixture.viewport->set_render_style(invalid) || fixture.viewport->render_style() != before ||
        fixture.viewport->render_revision() != revision)
        return failure("Invalid normal space changed transactional Viewport style");
    return {};
}
Result<void> nonuniform_normal(Engine& engine)
{
    ColorFixtureOptions options;
    options.geometry_normal = {.70710678F, 0, .70710678F};
    auto made = make_color_fixture(engine, options);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    Transform scale;
    scale.scale = {-2, 3, .5F};
    if (!fixture.scene->set_local_transform(fixture.object, scale))
        return failure("Cannot install nonuniform normal transform");
    fixture.viewport->set_render_shading_mode(RenderShadingMode::normals);
    // Inverse transpose of diag(-2,3,.5) maps (1,0,1) to (-.5,0,2).
    if (const auto checked = expected_normal(fixture, {-.2425356F, 0, .9701425F}); !checked)
        return checked.error();
    auto style = fixture.viewport->render_style();
    style.surface.normals = SurfaceNormals::face;
    if (!fixture.viewport->set_render_style(style))
        return failure("Face style rejected");
    return expected_normal(fixture, {0, 0, 1});
}
} // namespace
Result<void> verify_normal_visualization(Engine& engine) noexcept
{
    if (const auto checked = nonuniform_normal(engine); !checked)
        return checked.error();
    auto made = make_color_fixture(engine, {AlphaMode::mask});
    if (!made)
        return made.error();
    auto& fixture = made.value();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::normals);
    if (const auto checked = expected_normal(fixture, {0, 0, 1}); !checked)
        return checked.error();
    const auto residency = fixture.viewport->render_statistics().estimated_resident_geometry_bytes;
    if (const auto checked = spaces_and_transform(fixture); !checked)
        return checked.error();
    const auto stats = fixture.viewport->render_statistics();
    if (stats.gpu_buffer_uploads || stats.estimated_resident_geometry_bytes != residency ||
        fixture.scene->document()->revision() != fixture.document_revision)
        return failure("Normal options changed geometry residency or canonical materials");
    return invalid_space(fixture);
}
} // namespace elf3d::test
