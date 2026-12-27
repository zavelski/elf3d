#include "visualization_fixture.h"
#include <cmath>

namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* message)
{
    return {ErrorCode::invalid_argument, message};
}
Result<void> expect_face(Fixture& fixture, bool back)
{
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    const auto pixel = sample(fixture, image.value(), {0, 0, 0});
    if (!pixel || pixel.value()[back ? 2 : 0] < 253 || pixel.value()[1] > 2 ||
        pixel.value()[back ? 0 : 2] > 2)
        return failure("Face Orientation misclassified winding, reflection or diagnostic color");
    return {};
}
Result<void> pick_visible(Fixture& fixture, bool expected)
{
    const auto picked = fixture.viewport->pick(*fixture.scene, fixture.camera, {64, 64});
    if (!picked || picked.value().has_value() != expected)
        return failure("Picking disagrees with effective Face Orientation sidedness");
    return {};
}
Result<void> navigation_depth(Fixture& fixture, bool expected)
{
    fixture.viewport->cancel_interaction();
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)) ||
        !fixture.viewport->synchronize_navigation(*fixture.scene, fixture.camera))
        return failure("Cannot reset orientation navigation");
    NavigationInput input;
    input.region_focused = true;
    input.pointer_hovered = true;
    input.orbit_down = true;
    input.pointer_position_pixels = {64, 64};
    if (!fixture.viewport->update_navigation(*fixture.scene, fixture.camera, input))
        return failure("Cannot begin diagnostic orbit");
    input.pointer_position_pixels = {72, 64};
    input.pointer_delta_pixels = {8, 0};
    if (!fixture.viewport->update_navigation(*fixture.scene, fixture.camera, input))
        return failure("Cannot advance diagnostic orbit");
    const auto stats = fixture.viewport->picking_statistics();
    fixture.viewport->cancel_interaction();
    if (!stats || stats.value().latest_gpu_pixels_read == 0 ||
        (stats.value().latest_gpu_hits != 0) != expected)
        return failure("Navigation depth disagrees with diagnostic sidedness");
    return fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0));
}
Result<void> restoration(Fixture& fixture, const ColorFixtureOptions& options)
{
    if (!fixture.viewport->backface_culling_enabled())
        return failure("Orientation overwrote stored culling preference");
    fixture.viewport->set_render_shading_mode(RenderShadingMode::solid);
    const bool ordinary_visible = !options.reversed || options.double_sided;
    if (const auto checked = pick_visible(fixture, ordinary_visible); !checked)
        return checked.error();
    if (const auto checked = navigation_depth(fixture, ordinary_visible); !checked)
        return checked.error();
    fixture.viewport->set_backface_culling_enabled(false);
    fixture.viewport->set_render_shading_mode(RenderShadingMode::face_orientation);
    fixture.viewport->set_render_shading_mode(RenderShadingMode::solid);
    if (fixture.viewport->backface_culling_enabled())
        return failure("Stored disabled culling was lost");
    return pick_visible(fixture, true);
}
Result<void> orientation_case(Engine& engine, ColorFixtureOptions options)
{
    auto made = make_color_fixture(engine, options);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    auto style = fixture.viewport->render_style();
    style.orientation = {{1, 0, 0, 1}, {0, 0, 1, 1}};
    if (!fixture.viewport->set_render_style(style))
        return failure("Orientation style rejected");
    fixture.viewport->set_render_shading_mode(RenderShadingMode::face_orientation);
    if (const auto checked = expect_face(fixture, options.reversed); !checked)
        return checked.error();
    Transform mirror;
    mirror.scale = {-1, 2, .5F};
    if (!fixture.scene->set_local_transform(fixture.object, mirror))
        return failure("Cannot mirror orientation fixture");
    if (const auto checked = expect_face(fixture, options.reversed); !checked)
        return checked.error();
    if (const auto checked = pick_visible(fixture, true); !checked)
        return checked.error();
    if (const auto checked = navigation_depth(fixture, true); !checked)
        return checked.error();
    return restoration(fixture, options);
}
} // namespace
Result<void> verify_orientation_visualization(Engine& engine) noexcept
{
    for (const bool reversed : {false, true}) {
        for (const bool double_sided : {false, true}) {
            ColorFixtureOptions options;
            options.reversed = reversed;
            options.double_sided = double_sided;
            if (const auto checked = orientation_case(engine, options); !checked)
                return checked.error();
        }
    }
    return {};
}
} // namespace elf3d::test
