#include "visualization_fixture.h"
#include <limits>

namespace elf3d::test {
namespace {
using namespace visualization;
Error failure(const char* message)
{
    return {ErrorCode::invalid_argument, message};
}
Result<void> checker_setup(Fixture& fixture, CheckerCoordinates coordinates)
{
    RenderStyleOptions style;
    style.checker.coordinates = coordinates;
    style.checker.frequency = 1;
    style.checker.axes = false;
    style.checker.light = {1, 1, 1, 1};
    style.checker.dark = {0, 0, 0, 1};
    style.checker.missing = {1, 0, 1, 1};
    fixture.viewport->set_render_shading_mode(RenderShadingMode::uv_checker);
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    return fixture.viewport->set_render_style(style);
}
Result<std::array<std::uint8_t, 4>> center(Fixture& fixture)
{
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    return sample(fixture, image.value(), {0, 0, 0});
}
bool magenta(const std::array<std::uint8_t, 4>& color)
{
    return color[0] > 250 && color[1] < 3 && color[2] > 250;
}
Result<void> presence(Engine& engine, unsigned mask)
{
    auto made = make_uv_fixture(engine, {mask, true});
    if (!made)
        return made.error();
    auto& fixture = made.value();
    for (const auto set : {CheckerCoordinates::uv0, CheckerCoordinates::uv1}) {
        if (!checker_setup(fixture, set))
            return failure("Cannot configure UV presence");
        const auto color = center(fixture);
        const bool missing = (mask & (1U << static_cast<unsigned>(set))) == 0;
        if (!color || magenta(color.value()) != missing)
            return failure("Missing UVs masquerade as valid zero coordinates");
    }
    return {};
}
Result<void> mapping(Engine& engine, UvFixtureOptions options, bool white)
{
    auto made = make_uv_fixture(engine, options);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    if (!checker_setup(fixture, CheckerCoordinates::base_color_mapping))
        return failure("UV mapping style rejected");
    const auto color = center(fixture);
    if (!color || magenta(color.value()) || (white ? color.value()[1] < 250 : color.value()[1] > 3))
        return failure("UV checker lost authored mapping or applied backend atlas placement");
    return {};
}
Result<void> material_groups(Engine& engine)
{
    UvFixtureOptions options;
    options.second_material = true;
    auto made = make_uv_fixture(engine, options);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    if (!checker_setup(fixture, CheckerCoordinates::base_color_mapping))
        return failure("Multi-material UV style rejected");
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    const auto left = sample(fixture, image.value(), {-.5F, 0, 0});
    const auto right = sample(fixture, image.value(), {.5F, 0, .1F});
    if (!left || !right || left.value()[1] < 250 || right.value()[1] > 3)
        return failure("Checker mapping leaked across material groups");
    return {};
}
Result<void> runtime_coordinates(Engine& engine, bool with_uv)
{
    auto made = make_procedural_fixture(engine, with_uv);
    if (!made)
        return made.error();
    auto& fixture = made.value();
    if (!checker_setup(fixture, CheckerCoordinates::uv1))
        return failure("Runtime checker style rejected");
    const auto color = center(fixture);
    if (!color || magenta(color.value()) == with_uv)
        return failure("Procedural layout UV presence is incorrect");
    const auto before = fixture.viewport->render_style();
    auto invalid = before;
    invalid.checker.frequency = std::numeric_limits<float>::infinity();
    if (fixture.viewport->set_render_style(invalid) || fixture.viewport->render_style() != before)
        return failure("Invalid checker frequency changed stored style");
    return {};
}
Result<void> mapping_cases(Engine& engine)
{
    UvFixtureOptions options;
    options.mapping.texcoord_set = 1;
    if (const auto checked = mapping(engine, options, false); !checked)
        return checked.error();
    options.mapping.transform.offset.x = -1;
    if (const auto checked = mapping(engine, options, true); !checked)
        return checked.error();
    options.mapping.texcoord_set = 0;
    options.mapping.transform.offset.x = 1;
    if (const auto checked = mapping(engine, options, false); !checked)
        return checked.error();
    return material_groups(engine);
}
} // namespace
Result<void> verify_uv_visualization(Engine& engine) noexcept
{
    for (unsigned mask = 0; mask < 4; ++mask)
        if (const auto checked = presence(engine, mask); !checked)
            return checked.error();
    if (const auto checked = mapping_cases(engine); !checked)
        return checked.error();
    if (const auto checked = runtime_coordinates(engine, true); !checked)
        return checked.error();
    return runtime_coordinates(engine, false);
}
} // namespace elf3d::test
