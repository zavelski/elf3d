#include "visualization_fixture.h"
#include <cmath>

namespace elf3d::test {
namespace {
using namespace visualization;
using Pixel = std::array<std::uint8_t, 4>;
Error failure(const char* text)
{
    return {ErrorCode::invalid_argument, text};
}
Result<Pixel> center(Fixture& fixture)
{
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    return sample(fixture, image.value(), {0, 0, 0});
}
bool near_byte(std::uint8_t actual, int expected)
{
    return std::abs(static_cast<int>(actual) - expected) <= 2;
}
bool red_pixel(const Pixel& color, int red)
{
    return near_byte(color[0], red) && color[1] <= 2 && color[2] <= 2 && color[3] == 255;
}
bool factor_vertex_pixel(const Pixel& color)
{
    return near_byte(color[0], 170) && near_byte(color[1], 89) && near_byte(color[2], 124);
}
Result<void> material_toggles(Fixture& fixture)
{
    fixture.viewport->set_render_shading_mode(RenderShadingMode::textured);
    const auto composed = center(fixture);
    // .8 base factor * 1 red texel * .5 vertex red = .4 linear = 170 sRGB.
    if (!composed || !red_pixel(composed.value(), 170))
        return failure("Textured did not compose factor, texture and vertex color once");
    RenderStyleOptions style;
    style.material.vertex_colors = false;
    if (!fixture.viewport->set_render_style(style))
        return failure("Textured style rejected");
    const auto no_vertex = center(fixture);
    if (!no_vertex || !red_pixel(no_vertex.value(), 231))
        return failure("Textured vertex color toggle did not expose the base factor");
    style.material = {false, true, false};
    if (!fixture.viewport->set_render_style(style))
        return failure("Texture toggle rejected");
    const auto no_texture = center(fixture);
    if (!no_texture || !factor_vertex_pixel(no_texture.value()))
        return failure("Textured texture toggle lost the authored factor/vertex product");
    return fixture.viewport->set_render_style({});
}
Result<void> mapped_coordinates(Engine& engine, bool transform)
{
    ColorFixtureOptions options;
    options.mapping.texcoord_set = 1;
    if (transform)
        options.mapping.transform.offset.x = -.5F;
    auto created = make_color_fixture(engine, options);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::textured);
    const auto color = center(fixture);
    if (!color)
        return color.error();
    if (transform ? !red_pixel(color.value(), 170)
                  : (color.value()[0] > 2 || !near_byte(color.value()[1], 89)))
        return failure("Textured ignored UV1 or its authored texture transform");
    return {};
}
Result<void> alpha_coverage(Engine& engine, AlphaMode mode)
{
    auto created = make_color_fixture(engine, {mode});
    if (!created)
        return created.error();
    auto& fixture = created.value();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::textured);
    const auto color = center(fixture);
    if (!color)
        return color.error();
    // Blend: .4 * (.75 * .8 * 128/255) = .12047 linear, about 97 sRGB.
    const int expected = mode == AlphaMode::mask ? 0 : 97;
    if (!red_pixel(color.value(), expected) ||
        fixture.viewport->render_statistics().transmission_scene_copies != 0)
        return failure("Textured alpha coverage or optical bypass is incorrect");
    if (mode != AlphaMode::mask)
        return {};
    auto style = fixture.viewport->render_style();
    style.material.textures = false;
    if (!fixture.viewport->set_render_style(style))
        return failure("Alpha style rejected");
    const auto visible = center(fixture);
    if (!visible || !near_byte(visible.value()[0], 170))
        return failure("Masked Textured surface did not use the toggled base alpha");
    return {};
}
Result<void> normal_mapping(Fixture& fixture)
{
    BasicLighting light;
    light.direction = {-1, 0, 0};
    light.ambient_intensity = .05F;
    light.diffuse_intensity = .95F;
    fixture.viewport->set_basic_lighting(light);
    RenderStyleOptions style;
    style.surface.camera_relative_light = false;
    if (!fixture.viewport->set_render_style(style))
        return failure("World light rejected");
    const auto smooth = center(fixture);
    style.material.normal_mapping = true;
    if (!fixture.viewport->set_render_style(style))
        return failure("Normal map option rejected");
    const auto mapped = center(fixture);
    if (!smooth || !mapped || static_cast<int>(mapped.value()[0]) - smooth.value()[0] < 90)
        return failure("Textured normal mapping did not use the authored tangent basis");
    Transform mirrored;
    mirrored.scale = {-1, 2, .5F};
    if (!fixture.scene->set_local_transform(fixture.object, mirrored))
        return failure("Cannot mirror the normal mapping fixture");
    const auto reflected = center(fixture);
    if (!reflected || reflected.value()[0] > 60)
        return failure("Mirrored/nonuniform normal mapping lost tangent orientation or culling");
    return fixture.scene->set_local_transform(fixture.object, {});
}
Result<void> light_anchor(Fixture& fixture)
{
    BasicLighting light;
    light.direction = {0, 0, -1};
    light.ambient_intensity = 0;
    light.diffuse_intensity = 1;
    fixture.viewport->set_basic_lighting(light);
    RenderStyleOptions style;
    style.surface.camera_relative_light = false;
    if (!fixture.viewport->set_render_style(style) ||
        !fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(1)))
        return failure("Cannot orbit light-anchor fixture");
    const auto world = center(fixture);
    style.surface.camera_relative_light = true;
    if (!fixture.viewport->set_render_style(style))
        return failure("Camera light rejected");
    const auto camera = center(fixture);
    if (!world || !camera || static_cast<int>(world.value()[0]) - camera.value()[0] < 25)
        return failure("Textured camera/world light anchoring is indistinguishable");
    return fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0));
}
Result<void> restored_surface(Fixture& fixture, const Pixels& pbr, BasicLighting lighting,
                              std::uint64_t residency)
{
    const auto stats = fixture.viewport->render_statistics();
    if (stats.gpu_buffer_uploads || stats.estimated_resident_geometry_bytes != residency)
        return failure("Textured options duplicated or uploaded geometry");
    fixture.viewport->set_basic_lighting(lighting);
    fixture.viewport->set_render_shading_mode(RenderShadingMode::standard);
    const auto restored = pixels(fixture);
    if (!restored || restored.value() != pbr ||
        fixture.scene->document()->revision() != fixture.document_revision)
        return failure("Textured changed canonical materials or return-to-PBR output");
    return {};
}
Result<void> textured_surface(Engine& engine)
{
    auto created = make_color_fixture(engine);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    const auto lighting = fixture.viewport->basic_lighting();
    const auto pbr = pixels(fixture);
    if (!pbr)
        return pbr.error();
    const auto residency = fixture.viewport->render_statistics().estimated_resident_geometry_bytes;
    if (const auto checked = material_toggles(fixture); !checked)
        return checked.error();
    if (const auto checked = normal_mapping(fixture); !checked)
        return checked.error();
    if (const auto checked = light_anchor(fixture); !checked)
        return checked.error();
    return restored_surface(fixture, pbr.value(), lighting, residency);
}
Result<void> first_textured_normal(Engine& engine, bool authored_unlit)
{
    ColorFixtureOptions options;
    options.authored_unlit = authored_unlit;
    options.authored_tangents = !authored_unlit;
    auto created = make_color_fixture(engine, options);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    fixture.viewport->set_render_shading_mode(RenderShadingMode::textured);
    // No preceding PBR render or explicit graphics warmup may hide a missing normal binding.
    return normal_mapping(fixture);
}
} // namespace
Result<void> verify_textured_visualization(Engine& engine) noexcept
{
    if (const auto surface = textured_surface(engine); !surface)
        return surface.error();
    if (const auto normal = first_textured_normal(engine, false); !normal)
        return normal.error();
    if (const auto normal = first_textured_normal(engine, true); !normal)
        return normal.error();
    if (const auto uv = mapped_coordinates(engine, false); !uv)
        return uv.error();
    if (const auto uv = mapped_coordinates(engine, true); !uv)
        return uv.error();
    if (const auto alpha = alpha_coverage(engine, AlphaMode::mask); !alpha)
        return alpha.error();
    return alpha_coverage(engine, AlphaMode::blend);
}
} // namespace elf3d::test
