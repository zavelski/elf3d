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
[[nodiscard]] double linear_channel(std::uint8_t channel)
{
    const double value = channel / 255.0;
    return value <= .04045 ? value / 12.92 : std::pow((value + .055) / 1.055, 2.4);
}
struct EdgeProfile {
    double width = 0;
    bool antialiased = false;
};
[[nodiscard]] Result<EdgeProfile> edge_profile(Fixture& f, std::uint32_t extent, float width)
{
    if (!f.viewport->resize({extent, extent}))
        return failure("Cannot resize the edge-width target");
    auto style = f.viewport->render_style();
    style.wireframe.width_pixels = width;
    if (!f.viewport->set_render_style(style))
        return failure("Cannot set the edge width");
    const auto image = pixels(f);
    const auto point = f.viewport->project_world_to_viewport(*f.scene, f.camera, {.15F, .15F, 0});
    if (!image || !point)
        return failure("Cannot sample the diagonal edge profile");
    const auto center_x = static_cast<std::uint32_t>(point.value().position_pixels.x);
    const auto center_y = static_cast<std::uint32_t>(point.value().position_pixels.y);
    EdgeProfile result;
    for (std::uint32_t x = center_x - 8; x <= center_x + 8; ++x) {
        const auto channel = image.value()[(static_cast<std::size_t>(center_y) * extent + x) * 4];
        result.width += (1 - linear_channel(channel)) * std::sqrt(.5);
        result.antialiased |= channel > 4 && channel < 250;
    }
    if (f.viewport->render_statistics().gpu_buffer_uploads != 0)
        return failure("Framebuffer scaling re-uploaded model geometry");
    return result;
}
[[nodiscard]] Result<void> subpixel_widths(Fixture& f)
{
    const auto half = edge_profile(f, 256, .5F);
    const auto quarter = edge_profile(f, 256, .25F);
    if (!half || !quarter)
        return failure("Cannot measure subpixel topology coverage");
    if (half.value().width < .2 || half.value().width > .8 ||
        quarter.value().width > half.value().width * .8 ||
        quarter.value().width < half.value().width * .3)
        return failure("Subpixel edge opacity does not preserve requested line-width coverage");
    return {};
}
[[nodiscard]] Result<void> width_and_antialiasing(Fixture& f)
{
    const auto normal = edge_profile(f, 128, 1.25F);
    const auto scaled = edge_profile(f, 256, 1.25F);
    const auto wide = edge_profile(f, 256, 2.5F);
    if (!normal || !scaled || !wide)
        return failure("Cannot measure antialiased edge profiles");
    if (std::abs(normal.value().width - scaled.value().width) > .45 ||
        std::abs(scaled.value().width - 1.25) > .5 || std::abs(wide.value().width - 2.5) > .5 ||
        wide.value().width - scaled.value().width < .6)
        return failure("Triangle-edge width is not stable in render-target pixels");
    if (!normal.value().antialiased || !wide.value().antialiased)
        return failure("Triangle-edge coverage has no antialiased boundary");
    return subpixel_widths(f);
}
[[nodiscard]] Result<void> section_boundary(Fixture& f)
{
    const SectionPlane plane{{.1F, 0, 0}, {1, 0, 0}, PlaneHalfSpace::positive, true};
    if (!f.viewport->set_section_plane(plane))
        return failure("Cannot set edge inspection section plane");
    const auto image = pixels(f);
    if (!image)
        return image.error();
    for (float y : std::array{-.5F, -.3F, .5F}) {
        const auto face = sample(f, image.value(), {.12F, y, 0});
        if (!face || face.value()[0] < 240)
            return failure("Fragment sectioning introduced an artificial triangle edge");
    }
    f.viewport->clear_clipping();
    return {};
}
[[nodiscard]] Float3 tilted_point(float x, float y)
{
    return {std::cos(.7F) * x, y, -std::sin(.7F) * x};
}
[[nodiscard]] Result<void> near_plane_boundary(Fixture& f)
{
    auto description = f.scene->perspective_camera_description(f.camera).value();
    const auto saved = description;
    description.near_plane = 2.6F;
    description.far_plane = 10000;
    Float4x4 tilt = orbit_matrix(.7F);
    tilt.elements[12] = 0;
    tilt.elements[14] = 0;
    if (!f.scene->set_perspective_camera_description(f.camera, description) ||
        !f.scene->set_local_matrix(f.object, tilt))
        return failure("Cannot prepare near-plane clipped triangles");
    const auto image = pixels(f);
    if (!image)
        return image.error();
    for (float x : std::array{-.6F, -.4F, -.1F, .2F, .5F}) {
        for (float y : std::array{-.6F, -.3F, .1F, .5F}) {
            if (std::abs(x - y) < .2F)
                continue;
            const auto face = sample(f, image.value(), tilted_point(x, y));
            if (!face || face.value()[0] < 240)
                return failure("Near-plane rasterization introduced a clipping-fan edge");
        }
    }
    if (!f.scene->set_local_matrix(f.object, Float4x4{}))
        return failure("Cannot restore clipped object");
    return f.scene->set_perspective_camera_description(f.camera, saved);
}
[[nodiscard]] Result<void> eye_plane_boundary(Fixture& f, float camera_depth)
{
    auto description = f.scene->perspective_camera_description(f.camera).value();
    description.near_plane = .05F;
    description.far_plane = 10000;
    auto camera = orbit_matrix(0);
    camera.elements[14] = camera_depth;
    auto tilt = orbit_matrix(.7F);
    tilt.elements[12] = 0;
    tilt.elements[14] = 0;
    if (!f.scene->set_perspective_camera_description(f.camera, description) ||
        !f.scene->set_local_matrix(f.object, tilt) || !f.scene->set_local_matrix(f.camera, camera))
        return failure("Cannot prepare triangles crossing the eye plane");
    const auto image = pixels(f);
    if (!image)
        return image.error();
    for (float x : std::array{-.08F, -.04F, .04F, .08F}) {
        for (float y : std::array{-.1F, -.06F, .06F, .1F}) {
            if (std::abs(x - y) < .04F)
                continue;
            const auto face = sample(f, image.value(), tilted_point(x, y));
            if (!face || face.value()[0] < 240)
                return failure(
                    "Eye-plane clipping produced false edges or invalid surface coverage");
        }
    }
    return {};
}
[[nodiscard]] Result<void> eye_plane_boundaries(Fixture& f)
{
    // Include an original vertex at exactly w=0 as well as vertices behind it.
    for (float depth : std::array{.3F, std::sin(.7F)}) {
        if (const auto rendered = eye_plane_boundary(f, depth); !rendered)
            return rendered.error();
    }
    return {};
}

Result<void> edge_validation(Viewport& viewport)
{
    const auto original = viewport.render_style();
    const auto revision = viewport.render_revision();
    for (const float width : {0.F, -1.F, 65.F, std::numeric_limits<float>::infinity()}) {
        auto invalid = original;
        invalid.wireframe.width_pixels = width;
        if (viewport.set_render_style(invalid) || viewport.render_style() != original ||
            viewport.render_revision() != revision)
            return failure("Invalid edge width was not rejected transactionally");
    }
    auto invalid = original;
    invalid.wireframe.opacity = std::numeric_limits<float>::quiet_NaN();
    if (viewport.set_render_style(invalid) || viewport.render_revision() != revision)
        return failure("Nonfinite edge opacity changed the viewport");
    return {};
}
Result<void> prepare_edges(Fixture& fixture)
{
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    fixture.viewport->set_render_shading_mode(RenderShadingMode::solid);
    BasicLighting light;
    light.ambient_intensity = 1;
    light.diffuse_intensity = 0;
    fixture.viewport->set_basic_lighting(light);
    RenderStyleOptions style;
    style.surface.color = {1, 1, 1, 1};
    style.wireframe.enabled = true;
    style.wireframe.color = {0, 0, 0, 1};
    return fixture.viewport->set_render_style(style);
}
Result<void> opaque_edge_pixels(Fixture& fixture, const Pixels& before, const Pixels& after)
{
    const auto a = sample(fixture, before, {.25F, -.25F, 0});
    const auto b = sample(fixture, after, {.25F, -.25F, 0});
    if (!a || !b)
        return failure("Cannot sample opaque edge fill");
    if (a.value() != b.value() || b.value()[0] < 250 || b.value()[3] != 255)
        return failure("Solid + Wireframe surface is not opaque");
    return {};
}
Result<void> opaque_edges(Fixture& fixture)
{
    const auto image = pixels(fixture);
    if (!image)
        return image.error();
    const auto statistics = fixture.viewport->render_statistics();
    fixture.viewport->set_clear_color({.9F, 0, .8F, 1});
    const auto changed = pixels(fixture);
    if (!changed)
        return changed.error();
    if (const auto colors = opaque_edge_pixels(fixture, image.value(), changed.value()); !colors)
        return colors.error();
    if (statistics.draw_calls != 2 || statistics.transmission_scene_copies != 0)
        return failure("Visible edges added a separate surface pass or optical copy");
    const auto& current = fixture.viewport->render_statistics();
    if (current.gpu_buffer_uploads != 0 ||
        current.estimated_resident_geometry_bytes != statistics.estimated_resident_geometry_bytes)
        return failure("Edge frame uploaded or duplicated geometry");
    return {};
}
Result<void> pathological_pixels(Fixture& fixture)
{
    const auto image = pixels(fixture), repeated = pixels(fixture);
    if (!image || !repeated || image.value() != repeated.value())
        return failure("Thin/degenerate triangle output is unstable");
    std::size_t covered = 0;
    for (std::size_t offset = 0; offset < image.value().size(); offset += 4)
        covered += image.value()[offset + 2] != 255 || image.value()[offset] != 255;
    if (covered == 0 || covered > 512)
        return failure("Thin/degenerate triangles have invalid surface coverage");
    return {};
}
Result<void> pathological_triangles(Engine& engine)
{
    auto scene = engine.create_scene().value();
    const std::array<VertexPositionNormal, 6> vertices{{{{0, 0, 0}, {0, 0, 1}},
                                                        {{0, 0, 0}, {0, 0, 1}},
                                                        {{0, 0, 0}, {0, 0, 1}},
                                                        {{-.02F, -1, 0}, {0, 0, 1}},
                                                        {{.02F, -1, 0}, {0, 0, 1}},
                                                        {{0, 1, 0}, {0, 0, 1}}}};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 3, 4, 5};
    const auto mesh = scene->create_mesh(MeshDataView{vertices, indices});
    if (!mesh)
        return mesh.error();
    const auto material = scene->create_material({}).value();
    Fixture fixture;
    fixture.object = scene->create_model_entity(mesh.value(), material).value();
    fixture.camera = scene->create_perspective_camera_entity({}).value();
    fixture.scene = std::move(scene);
    fixture.viewport = engine.create_viewport({128, 128}).value();
    fixture.viewport->set_clear_color({1, 0, 1, 1});
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot frame thin triangles");
    if (const auto ready = prepare_edges(fixture); !ready)
        return ready.error();
    return pathological_pixels(fixture);
}
Result<void> edge_clipping(Fixture& fixture)
{
    auto density = fixture.viewport->render_style();
    density.wireframe.density_fading = true;
    if (!fixture.viewport->set_render_style(density))
        return failure("Cannot enable density for clipping probes");
    if (const auto section = section_boundary(fixture); !section)
        return section.error();
    if (const auto near = near_plane_boundary(fixture); !near)
        return near.error();
    return eye_plane_boundaries(fixture);
}
} // namespace
Result<void> verify_triangle_edges(Engine& engine) noexcept
{
    if (const auto pathological = pathological_triangles(engine); !pathological)
        return pathological.error();
    auto created = make_fixture(engine);
    if (!created)
        return created.error();
    auto& fixture = created.value();
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot set edge camera");
    if (const auto validation = edge_validation(*fixture.viewport); !validation)
        return validation.error();
    if (const auto ready = prepare_edges(fixture); !ready)
        return ready.error();
    if (const auto fill = opaque_edges(fixture); !fill)
        return fill.error();
    if (const auto width = width_and_antialiasing(fixture); !width)
        return width.error();
    return edge_clipping(fixture);
}
} // namespace elf3d::test
