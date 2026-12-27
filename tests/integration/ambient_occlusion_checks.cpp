#include <elf3d/elf3d.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iostream>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace {
using namespace elf3d;

constexpr unsigned side = 256;
using Pixels = std::vector<std::uint8_t>;

struct Fixture {
    std::unique_ptr<Scene> scene;
    std::unique_ptr<Viewport> viewport;
    EntityId camera;
    EntityId wall;
    EntityId panel;
    MaterialHandle surface;
    MaterialHandle occluder;
    MeshHandle mesh;
};

[[nodiscard]] MaterialDescription matte()
{
    MaterialDescription value;
    value.base_color = {.55F, .55F, .55F, 1};
    value.metallic_factor = 0;
    value.ior = 1;
    return value;
}

[[nodiscard]] bool place(Fixture& f, float slope, float offset, float scale = 1, float distance = 3)
{
    Float4x4 transform;
    transform.elements[14] = distance * scale;
    if (!f.scene->set_local_matrix(f.camera, transform))
        return false;
    transform.elements[14] = 0;
    transform.elements[0] = transform.elements[5] = transform.elements[10] = scale;
    if (!f.scene->set_local_matrix(f.wall, transform))
        return false;
    // The panel starts at x=0. Tilt it towards the eye to form a concave corner.
    transform.elements[0] = .5F * scale;
    transform.elements[12] = scale;
    transform.elements[2] = .5F * slope * scale;
    transform.elements[14] = (slope + offset) * scale;
    return bool(f.scene->set_local_matrix(f.panel, transform));
}

[[nodiscard]] bool setup(Engine& engine, Fixture& f)
{
    auto scene = engine.create_scene();
    auto viewport = engine.create_viewport({side, side});
    if (!scene || !viewport)
        return false;
    f.scene = std::move(scene).value();
    f.viewport = std::move(viewport).value();
    constexpr std::array<VertexPositionNormalTexCoord, 4> vertices{
        {{{-2, -2, 0}, {0, 0, 1}, {0, 0}, {0, 1}},
         {{2, -2, 0}, {0, 0, 1}, {1, 0}, {1, 1}},
         {{2, 2, 0}, {0, 0, 1}, {1, 1}, {1, 0}},
         {{-2, 2, 0}, {0, 0, 1}, {0, 1}, {0, 0}}}};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    const auto mesh = f.scene->create_mesh(TexturedMeshDataView{vertices, indices});
    const auto wall = f.scene->create_material(matte());
    const auto panel = f.scene->create_material(matte());
    if (!mesh || !wall || !panel)
        return false;
    const auto camera = f.scene->create_perspective_camera_entity({});
    const auto rear = f.scene->create_model_entity(mesh.value(), wall.value());
    const auto front = f.scene->create_model_entity(mesh.value(), panel.value());
    if (!camera || !rear || !front)
        return false;
    f.wall = rear.value();
    f.panel = front.value();
    f.camera = camera.value();
    f.surface = wall.value();
    f.occluder = panel.value();
    f.mesh = mesh.value();
    BasicLighting light;
    light.ambient_intensity = .8F;
    light.diffuse_intensity = 0;
    f.viewport->set_basic_lighting(light);
    f.viewport->set_display_transform({0, ToneMappingMode::none});
    f.viewport->set_clear_color({.1F, .2F, .3F, .5F});
    return place(f, 0, -.5F);
}

[[nodiscard]] Pixels read(Fixture& f, float strength, const ViewportRenderOptions& options = {})
{
    f.viewport->set_environment_lighting({0, 0, strength});
    if (const auto drawn = f.viewport->render(*f.scene, f.camera, options); !drawn) {
        std::cerr << "AO render failed " << drawn.error().message() << '\n';
        return {};
    }
    const auto extent = f.viewport->extent();
    Pixels pixels(static_cast<std::size_t>(extent.width) * extent.height * 4);
    if (!f.viewport->read_color_pixels(pixels))
        return {};
    return pixels;
}

[[nodiscard]] bool unchanged(Fixture& f, const ViewportRenderOptions& options = {})
{
    const auto before = read(f, 0, options);
    return !before.empty() && before == read(f, .35F, options);
}

[[nodiscard]] int contrast(const Pixels& pixels)
{
    if (pixels.size() != side * side * 4)
        return -1;
    int total = 0;
    for (unsigned y = 16; y < side - 16; ++y) {
        const auto middle = (y * side + side / 2) * 4;
        total += pixels[middle - 80] - pixels[middle - 8];
    }
    return total / (side - 32);
}

[[nodiscard]] bool plane_and_separation(Fixture& f, const Pixels& baseline)
{
    if (baseline.empty() || f.viewport->render_statistics().estimated_resident_ao_bytes != 0 ||
        baseline != read(f, .35F))
        return false;
    const auto stats = f.viewport->render_statistics();
    if (stats.estimated_resident_ao_bytes != 12U * side * side + side * side / 4 ||
        stats.draw_calls != 2 || stats.render_passes != 3)
        return false;
    // Parallel surfaces farther apart than the view-space radius cast no silhouette halo.
    return place(f, 0, .8F) && unchanged(f) && place(f, 0, .035F) && contrast(read(f, .35F)) >= 2;
}

[[nodiscard]] bool scale_and_distance(Fixture& f, int normal)
{
    for (const float scale : {.1F, 1.0F, 10.0F}) {
        if (!place(f, 1, 0, scale) || std::abs(contrast(read(f, .35F)) - normal) > 1)
            return false;
    }
    for (const float distance : {2.1F, 2.6F, 3.2F}) {
        if (!place(f, 1, 0, 1, distance) || contrast(read(f, .35F)) < 3)
            return false;
    }
    return place(f, 1, 0);
}

[[nodiscard]] bool contacts(Fixture& f)
{
    const auto baseline = read(f, 0);
    if (!plane_and_separation(f, baseline) || !place(f, 1, 0))
        return false;
    const auto shaded = read(f, .35F);
    const int normal = contrast(shaded);
    return normal >= 3 && shaded == read(f, .35F) && contrast(read(f, 1)) > normal &&
           baseline == read(f, 0) && scale_and_distance(f, normal);
}

[[nodiscard]] bool set_surfaces(Fixture& f, const MaterialDescription& surface)
{
    return f.scene->set_material_description(f.surface, surface) &&
           f.scene->set_material_description(f.occluder, surface);
}

[[nodiscard]] bool authored_occlusion(Fixture& f)
{
    constexpr std::array<std::uint8_t, 4> pixel{96, 255, 255, 255};
    const auto image =
        f.scene->create_image({1, 1, PixelFormat::rgba8_unorm, std::as_bytes(std::span{pixel})});
    if (!image)
        return false;
    const auto texture = f.scene->create_texture({image.value(), {}});
    if (!texture)
        return false;
    auto surface = matte();
    surface.occlusion_texture = texture.value();
    if (!set_surfaces(f, surface) || !unchanged(f))
        return false;
    surface.occlusion_strength = 0;
    return set_surfaces(f, surface) && contrast(read(f, .35F)) >= 3;
}

[[nodiscard]] bool mask_coverage(Fixture& f)
{
    if (!f.scene->set_material_description(f.surface, matte()))
        return false;
    auto panel = matte();
    panel.alpha_mode = AlphaMode::mask;
    panel.base_color.alpha = 0;
    if (!f.scene->set_material_description(f.occluder, panel) || !unchanged(f))
        return false;
    panel.base_color.alpha = 1;
    return f.scene->set_material_description(f.occluder, panel) && contrast(read(f, .35F)) >= 3;
}

[[nodiscard]] bool optical_materials(Fixture& f)
{
    auto panel = matte();
    panel.alpha_mode = AlphaMode::blend;
    panel.base_color.alpha = .5F;
    if (!f.scene->set_material_description(f.occluder, panel) || !unchanged(f))
        return false;
    panel = matte();
    panel.transmission = TransmissionDescription{1};
    if (!f.scene->set_material_description(f.occluder, panel) || !unchanged(f) ||
        f.viewport->render_statistics().transmission_scene_copies != 1)
        return false;
    panel = matte();
    panel.clearcoat = ClearcoatDescription{.7F};
    ViewportRenderOptions edges;
    edges.style.wireframe.enabled = true;
    return f.scene->set_material_description(f.occluder, panel) &&
           contrast(read(f, .35F, edges)) >= 3;
}

[[nodiscard]] bool protected_materials(Fixture& f)
{
    auto surface = matte();
    surface.unlit = true;
    if (!set_surfaces(f, surface) || !unchanged(f))
        return false;
    surface.unlit = false;
    surface.metallic_factor = 1;
    surface.emissive_factor = {.4F, .2F, .1F};
    return set_surfaces(f, surface) && unchanged(f) && set_surfaces(f, matte());
}

[[nodiscard]] bool protected_pixels(Fixture& f)
{
    if (!protected_materials(f))
        return false;
    ViewportRenderOptions options;
    options.highlight = EntityHighlight{f.wall, {.3F, .6F, .1F, 1}, 1};
    const auto off = read(f, 0, options);
    const auto on = read(f, .35F, options);
    if (off.empty() || off.size() != on.size())
        return false;
    for (unsigned y = 0; y < side; ++y) {
        const auto start = y * side * 4;
        if (!std::equal(off.begin() + start, off.begin() + start + side * 2, on.begin() + start))
            return false;
    }
    options = {};
    options.shading_mode = RenderShadingMode::normals;
    return unchanged(f, options) && f.viewport->render_statistics().render_passes == 1;
}

[[nodiscard]] bool glass_over_contact(Fixture& f)
{
    auto glass = matte();
    glass.base_color = {1, 1, 1, 1};
    glass.roughness_factor = 0;
    glass.transmission = TransmissionDescription{1};
    const auto material = f.scene->create_material(glass);
    if (!material)
        return false;
    const auto front = f.scene->create_model_entity(f.mesh, material.value());
    Float4x4 matrix;
    matrix.elements[14] = 2.2F;
    if (!front || !f.scene->set_local_matrix(front.value(), matrix) || contrast(read(f, 0)) != 0 ||
        contrast(read(f, .35F)) < 3 ||
        f.viewport->render_statistics().transmission_scene_copies != 0)
        return false;
    // The blurred snapshot must see the already shaded opaque background.
    glass.roughness_factor = .15F;
    return f.scene->set_material_description(material.value(), glass) &&
           contrast(read(f, 0)) == 0 && contrast(read(f, .35F)) > 0 &&
           f.viewport->render_statistics().transmission_scene_copies == 1;
}

[[nodiscard]] bool independent_viewport(Engine& engine, Fixture& f, const Pixels& expected)
{
    auto other = engine.create_viewport({side, side});
    if (expected.empty() || !other)
        return false;
    auto second = std::move(other).value();
    second->set_basic_lighting(f.viewport->basic_lighting());
    second->set_display_transform(f.viewport->display_transform());
    std::swap(second, f.viewport);
    if (contrast(read(f, 0)) != 0 || f.viewport->render_statistics().estimated_resident_ao_bytes)
        return false;
    std::swap(second, f.viewport);
    return read(f, .35F) == expected;
}

[[nodiscard]] bool resize_target(Fixture& f)
{
    if (!f.viewport->resize({257, 253}) || read(f, .35F).empty() ||
        f.viewport->render_statistics().estimated_resident_ao_bytes != 12U * 257 * 253 + 129U * 127)
        return false;
    return f.viewport->resize({0, 0}) && f.viewport->resize({side, side}) &&
           contrast(read(f, 0)) == 0 &&
           !f.viewport->render_statistics().estimated_resident_ao_bytes;
}

[[nodiscard]] bool viewport_lifetime(Engine& engine, Fixture& f)
{
    const auto expected = read(f, .35F);
    if (!independent_viewport(engine, f, expected) || !resize_target(f))
        return false;
    if (!f.viewport->set_section_plane({{0, 0, 0}, {0, 0, -1}, PlaneHalfSpace::positive, true}) ||
        !unchanged(f))
        return false;
    f.viewport->clear_section_plane();
    return read(f, .35F) == expected;
}
} // namespace

bool verify_ambient_occlusion(elf3d::Engine& engine)
{
    Fixture fixture;
    if (!setup(engine, fixture) || !contacts(fixture)) {
        std::cerr << "AO contact, distance, scale or bypass failure\n";
        return false;
    }
    if (!authored_occlusion(fixture) || !mask_coverage(fixture) || !optical_materials(fixture)) {
        std::cerr << "AO authored visibility or optical material failure\n";
        return false;
    }
    if (!protected_pixels(fixture) || !viewport_lifetime(engine, fixture)) {
        std::cerr << "AO protected pixels or viewport lifetime failure\n";
        return false;
    }
    if (!glass_over_contact(fixture)) {
        std::cerr << "AO lost through a clear or blurred transmissive layer\n";
        return false;
    }
    return true;
}
