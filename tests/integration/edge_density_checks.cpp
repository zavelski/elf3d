#include "visualization_fixture.h"
#include <cmath>
namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* text)
{
    return {ErrorCode::invalid_argument, text};
}
double ink(const Pixels& image)
{
    double sum = 0;
    for (std::size_t i = 0; i < image.size(); i += 4) {
        double c = image[i] / 255.;
        c = c <= .04045 ? c / 12.92 : std::pow((c + .055) / 1.055, 2.4);
        sum += 1 - c;
    }
    return sum;
}
Result<double> density_ratio(Fixture& fixture, float depth)
{
    auto camera = orbit_matrix(0);
    camera.elements[14] = depth;
    if (!fixture.scene->set_local_matrix(fixture.camera, camera))
        return failure("Cannot frame dense edges");
    auto style = fixture.viewport->render_style();
    style.wireframe.density_fading = false;
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot disable density fade");
    const auto ordinary = pixels(fixture);
    style.wireframe.density_fading = true;
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot enable density fade");
    const auto faded = pixels(fixture);
    if (!ordinary || !faded || ink(ordinary.value()) <= .01)
        return failure("Cannot measure projected edge density");
    if (fixture.viewport->render_statistics().gpu_buffer_uploads)
        return failure("Density toggle uploaded geometry");
    return ink(faded.value()) / ink(ordinary.value());
}
} // namespace
Result<void> verify_edge_density(Engine& engine) noexcept
{
    auto created = make_procedural_fixture(engine);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::wireframe);
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    fixture.viewport->set_clear_color({1, 1, 1, 1});
    RenderStyleOptions style;
    style.wireframe.color = {0, 0, 0, 1};
    if (!fixture.viewport->set_render_style(style))
        return failure("Cannot set density style");
    double previous = 1.01;
    bool intermediate = false;
    for (float depth : {3.F, 30.F, 45.F, 60.F, 90.F, 140.F}) {
        const auto ratio = density_ratio(fixture, depth);
        if (!ratio)
            return ratio.error();
        if (ratio.value() > previous + .04 || ratio.value() < 0)
            return failure("Projected density fade pops or reverses with distance");
        intermediate |= ratio.value() > .1 && ratio.value() < .9;
        previous = ratio.value();
    }
    if (!intermediate || previous > .1)
        return failure("Density fade lacks a continuous transition to suppressed tiny topology");
    return {};
}
} // namespace elf3d::test
