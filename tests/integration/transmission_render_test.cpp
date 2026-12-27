#include <elf3d/elf3d.h>

#include <array>
#include <cmath>
#include <memory>

namespace {
using namespace elf3d;

struct OpticalFixture {
    std::unique_ptr<Scene> scene;
    std::unique_ptr<Viewport> viewport;
    EntityId camera;
    MaterialHandle glass;
    EntityId front;
    MeshHandle quad;
};

[[nodiscard]] Result<void> create_optical_geometry(OpticalFixture& fixture, bool curved)
{
    constexpr std::array<VertexPositionNormalTexCoord, 4> vertices{
        {{{-1, -1, 0}, {0, 0, 1}, {0, 0}, {0, 1}},
         {{1, -1, 0}, {0, 0, 1}, {1, 0}, {1, 1}},
         {{1, 1, 0}, {0, 0, 1}, {1, 1}, {1, 0}},
         {{-1, 1, 0}, {0, 0, 1}, {0, 1}, {0, 0}}}};
    constexpr std::array<std::uint32_t, 6> indices{0, 1, 2, 0, 2, 3};
    const auto mesh = fixture.scene->create_mesh(TexturedMeshDataView{vertices, indices});
    MaterialDescription background;
    background.metallic_factor = 0;
    background.base_color = {1, 0, 0, 1};
    background.unlit = true;
    const auto red = fixture.scene->create_material(background);
    if (!mesh || !red)
        return Error{ErrorCode::invalid_argument, "Optical test background creation failed"};
    fixture.quad = mesh.value();
    const auto rear = fixture.scene->create_model_entity(mesh.value(), red.value());
    MaterialDescription glass;
    glass.metallic_factor = 0;
    glass.roughness_factor = .045F;
    glass.ior = 1;
    glass.transmission = TransmissionDescription{1};
    glass.volume = VolumeDescription{1, {}, {}, 1.0F, {1, 1, 1}};
    const auto material = fixture.scene->create_material(glass);
    if (!rear || !material)
        return Error{ErrorCode::invalid_argument, "Optical test glass creation failed"};
    MeshHandle glass_mesh = fixture.quad;
    if (curved) {
        std::array<VertexPositionNormalTexCoord, 6> bowed{vertices[0], vertices[1], vertices[2],
                                                          vertices[3], vertices[0], vertices[3]};
        bowed[4].position.x = bowed[5].position.x = 0;
        bowed[4].position.z = bowed[5].position.z = .2F;
        bowed[0].normal = bowed[3].normal = {-.2F, 0, 1};
        bowed[1].normal = bowed[2].normal = {.2F, 0, 1};
        constexpr std::array<std::uint32_t, 12> facets{0, 4, 5, 0, 5, 3, 4, 1, 2, 4, 2, 5};
        const auto curved_mesh = fixture.scene->create_mesh(TexturedMeshDataView{bowed, facets});
        if (!curved_mesh)
            return curved_mesh.error();
        glass_mesh = curved_mesh.value();
    }
    const auto front = fixture.scene->create_model_entity(glass_mesh, material.value());
    if (!front)
        return front.error();
    Float4x4 transform;
    transform.elements[14] = .5F;
    fixture.glass = material.value();
    fixture.front = front.value();
    return fixture.scene->set_local_matrix(front.value(), transform);
}

[[nodiscard]] Result<OpticalFixture> create_fixture(Engine& engine, bool curved = false)
{
    auto scene = engine.create_scene();
    auto viewport = engine.create_viewport({64, 64});
    if (!scene)
        return scene.error();
    if (!viewport)
        return viewport.error();
    OpticalFixture fixture{std::move(scene).value(), std::move(viewport).value()};
    const auto geometry = create_optical_geometry(fixture, curved);
    if (!geometry)
        return geometry.error();
    const auto camera = fixture.scene->create_perspective_camera_entity({});
    if (!camera)
        return camera.error();
    fixture.camera = camera.value();
    Float4x4 transform;
    transform.elements[14] = 3;
    const auto positioned = fixture.scene->set_local_matrix(fixture.camera, transform);
    if (!positioned)
        return positioned.error();
    DisplayTransform display;
    display.tone_mapping = ToneMappingMode::none;
    fixture.viewport->set_display_transform(display);
    fixture.viewport->set_environment_lighting({0, 0});
    BasicLighting lighting;
    lighting.diffuse_intensity = 0;
    lighting.ambient_intensity = 0;
    fixture.viewport->set_basic_lighting(lighting);
    return fixture;
}

[[nodiscard]] bool center_is_red(Viewport& viewport)
{
    std::array<std::uint8_t, 64 * 64 * 4> pixels{};
    if (!viewport.read_color_pixels(pixels))
        return false;
    const std::size_t center = (32 * 64 + 32) * 4;
    return pixels[center] >= 250 && pixels[center + 1] <= 2 && pixels[center + 2] <= 2;
}

[[nodiscard]] int srgb_byte(float linear) noexcept
{
    const float srgb =
        linear <= .0031308F ? 12.92F * linear : 1.055F * std::pow(linear, 1.0F / 2.4F) - .055F;
    return static_cast<int>(std::lround(srgb * 255));
}

using OpticalPixels = std::array<std::uint8_t, 64 * 64 * 4>;

[[nodiscard]] bool render_optical(OpticalFixture& fixture, OpticalPixels& pixels)
{
    return fixture.viewport->render(*fixture.scene, fixture.camera) &&
           fixture.viewport->read_color_pixels(pixels);
}

[[nodiscard]] bool pixel_matches(const OpticalPixels& pixels, int x, int y,
                                 std::array<float, 3> linear)
{
    const auto offset = static_cast<std::size_t>((y * 64 + x) * 4);
    for (std::size_t channel = 0; channel < linear.size(); ++channel)
        if (std::abs(pixels[offset + channel] - srgb_byte(linear[channel])) > 2)
            return false;
    return true;
}

[[nodiscard]] bool render_center(OpticalFixture& fixture, std::array<float, 3> linear)
{
    OpticalPixels pixels{};
    return render_optical(fixture, pixels) && pixel_matches(pixels, 32, 32, linear);
}

[[nodiscard]] bool add_optical_surface(OpticalFixture& fixture, const MaterialDescription& material,
                                       float depth, float width = 1.0F)
{
    const auto handle = fixture.scene->create_material(material);
    if (!handle)
        return false;
    const auto entity = fixture.scene->create_model_entity(fixture.quad, handle.value());
    Float4x4 transform;
    transform.elements[0] = width;
    transform.elements[14] = depth;
    return entity && fixture.scene->set_local_matrix(entity.value(), transform);
}

[[nodiscard]] MaterialDescription smooth_glass()
{
    MaterialDescription glass;
    glass.metallic_factor = glass.roughness_factor = glass.specular_factor = 0;
    glass.ior = 1.52F;
    glass.transmission = TransmissionDescription{1};
    glass.volume = VolumeDescription{1, {}, {}, 1.0F, {1, 1, 1}};
    return glass;
}

[[nodiscard]] bool add_composition_layers(OpticalFixture& fixture)
{
    MaterialDescription blend;
    blend.unlit = true;
    blend.alpha_mode = AlphaMode::blend;
    blend.base_color = {0, 0, 1, .5F};
    if (!add_optical_surface(fixture, blend, .9F))
        return false;
    blend.base_color = {0, 1, 0, .5F};
    return add_optical_surface(fixture, blend, .2F);
}

[[nodiscard]] bool verify_sorted_composition(OpticalFixture& fixture)
{
    auto glass = smooth_glass();
    glass.base_color = {1, .5F, 1, 1};
    if (!fixture.scene->set_material_description(fixture.glass, glass) ||
        !add_composition_layers(fixture))
        return false;
    if (!render_center(fixture, {.25F, .125F, .5F}) ||
        fixture.viewport->render_statistics().transmission_scene_copies != 0)
        return false;
    if (!add_optical_surface(fixture, glass, .7F) || !render_center(fixture, {.25F, .0625F, .5F}))
        return false;

    glass.alpha_mode = AlphaMode::blend;
    glass.base_color.alpha = .5F;
    return fixture.scene->set_material_description(fixture.glass, glass) &&
           render_center(fixture, {.25F, .09375F, .5F});
}

[[nodiscard]] bool verify_fade_ramp(OpticalFixture& fixture, PerspectiveCameraDescription camera)
{
    constexpr std::array distances{.0375F, .0225F, .015F, .0075F, .0002F, -.0002F};
    constexpr std::array weights{1.0F, .84375F, .5F, .15625F, 0.0F, 0.0F};
    for (float near : {.001F, .005F}) {
        camera.near_plane = near;
        if (!fixture.scene->set_perspective_camera_description(fixture.camera, camera))
            return false;
        for (std::size_t step = 0; step < distances.size(); ++step) {
            Float4x4 transform;
            transform.elements[14] = .5F + near + distances[step];
            if (!fixture.scene->set_local_matrix(fixture.camera, transform) ||
                !render_center(fixture, {1 - .75F * weights[step], 0, 0}))
                return false;
        }
    }
    return true;
}

[[nodiscard]] bool verify_close_transmission(OpticalFixture& fixture)
{
    auto glass = smooth_glass();
    glass.base_color = {.25F, 1, 1, 1};
    const auto camera = fixture.scene->perspective_camera_description(fixture.camera);
    if (!camera || !fixture.scene->set_material_description(fixture.glass, glass) ||
        !verify_fade_ramp(fixture, camera.value()))
        return false;
    // At the clip plane a half-transmitting surface restores half of the rear color.
    glass.transmission->factor = .5F;
    Float4x4 transform;
    transform.elements[14] = .5F + .005F + .0002F;
    return fixture.scene->set_material_description(fixture.glass, glass) &&
           fixture.scene->set_local_matrix(fixture.camera, transform) &&
           render_center(fixture, {.5F, 0, 0});
}

[[nodiscard]] bool matches_unfiltered_background(OpticalFixture& fixture, OpticalPixels& smooth)
{
    OpticalPixels reference{};
    return fixture.scene->set_entity_local_visibility(fixture.front, false) &&
           render_optical(fixture, reference) &&
           fixture.scene->set_entity_local_visibility(fixture.front, true) &&
           render_optical(fixture, smooth) && smooth == reference;
}

[[nodiscard]] bool verify_background_sampling(OpticalFixture& fixture)
{
    auto glass = smooth_glass();
    glass.volume->thickness_factor = 8;
    if (!fixture.scene->set_material_description(fixture.glass, glass))
        return false;
    MaterialDescription stripe;
    stripe.unlit = true;
    stripe.alpha_mode = AlphaMode::blend;
    stripe.base_color = {0, 1, 0, .5F};
    if (!add_optical_surface(fixture, stripe, .2F, .31F))
        return false;
    OpticalPixels smooth{}, rough{};
    if (!matches_unfiltered_background(fixture, smooth))
        return false;

    glass.roughness_factor = 1;
    if (!fixture.scene->set_material_description(fixture.glass, glass) ||
        !render_optical(fixture, rough) ||
        fixture.viewport->render_statistics().transmission_scene_copies != 1)
        return false;
    // At high LOD the BLEND color spreads beyond its original silhouette.
    constexpr auto center = (32 * 64 + 32) * 4;
    constexpr auto beside = (32 * 64 + 15) * 4;
    return rough[center + 1] > 4 && rough[center + 1] + 4 < smooth[center + 1] &&
           rough[beside + 1] > smooth[beside + 1] + 4;
}

[[nodiscard]] bool verify_optical_modes(OpticalFixture& fixture)
{
    auto description = fixture.scene->material_description(fixture.glass);
    if (!description)
        return false;
    for (AlphaMode mode : {AlphaMode::opaque, AlphaMode::mask, AlphaMode::blend}) {
        description.value().alpha_mode = mode;
        if (!fixture.scene->set_material_description(fixture.glass, description.value()))
            return false;
        if (!fixture.viewport->render(*fixture.scene, fixture.camera) ||
            !center_is_red(*fixture.viewport))
            return false;
        const auto statistics = fixture.viewport->render_statistics();
        if (statistics.transmission_scene_copies != 1 || statistics.draw_calls != 2)
            return false;
    }
    return true;
}

[[nodiscard]] bool verify_scaled_absorption(OpticalFixture& fixture)
{
    auto original = fixture.scene->material_description(fixture.glass);
    if (!original)
        return false;
    auto absorbing = original.value();
    absorbing.alpha_mode = AlphaMode::opaque;
    absorbing.volume->attenuation_distance = .3F;
    absorbing.volume->attenuation_color = {.0078431377F, .0078431377F, .0078431377F};
    Float4x4 transform;
    transform.elements[0] = transform.elements[5] = transform.elements[10] = .3048F;
    transform.elements[14] = .5F;
    if (!fixture.scene->set_local_matrix(fixture.front, transform) ||
        !fixture.scene->set_material_description(fixture.glass, absorbing) ||
        !fixture.viewport->render(*fixture.scene, fixture.camera))
        return false;
    std::array<std::uint8_t, 64 * 64 * 4> pixels{};
    if (!fixture.viewport->read_color_pixels(pixels))
        return false;
    constexpr std::size_t center = (32 * 64 + 32) * 4;
    const bool dark = pixels[center] >= 18 && pixels[center] <= 23 && pixels[center + 1] == 0;
    transform = Float4x4{};
    transform.elements[14] = .5F;
    if (!fixture.scene->set_local_matrix(fixture.front, transform) ||
        !fixture.scene->set_material_description(fixture.glass, original.value()))
        return false;
    return dark;
}

[[nodiscard]] bool verify_clearcoat_layer(OpticalFixture& fixture)
{
    auto material = fixture.scene->material_description(fixture.glass);
    if (!material)
        return false;
    material.value().alpha_mode = AlphaMode::opaque;
    material.value().clearcoat = ClearcoatDescription{};
    if (!fixture.scene->set_material_description(fixture.glass, material.value()) ||
        !fixture.viewport->render(*fixture.scene, fixture.camera) ||
        !center_is_red(*fixture.viewport))
        return false;
    material.value().clearcoat->factor = 1;
    material.value().clearcoat->roughness_factor = .2F;
    if (!fixture.scene->set_material_description(fixture.glass, material.value()) ||
        !fixture.viewport->render(*fixture.scene, fixture.camera))
        return false;
    std::array<std::uint8_t, 64 * 64 * 4> pixels{};
    if (!fixture.viewport->read_color_pixels(pixels))
        return false;
    constexpr std::size_t center = (32 * 64 + 32) * 4;
    // No incident light: the coat transmits 96% of the base at normal incidence.
    return pixels[center] >= 249 && pixels[center] <= 252 && pixels[center + 1] == 0;
}

[[nodiscard]] bool verify_transactional_optical_resize(OpticalFixture& fixture)
{
    const auto texture = fixture.viewport->color_texture();
    const auto rejected = fixture.viewport->resize({0xffffffffU, 64});
    if (rejected || fixture.viewport->color_texture() != texture)
        return false;
    return fixture.viewport->render(*fixture.scene, fixture.camera) &&
           fixture.viewport->render_statistics().transmission_scene_copies == 1;
}

[[nodiscard]] bool verify_optical_zero_extent(OpticalFixture& fixture)
{
    if (!fixture.viewport->resize({0, 0}) || fixture.viewport->framebuffer_valid())
        return false;
    return fixture.viewport->resize({64, 64}) &&
           fixture.viewport->render(*fixture.scene, fixture.camera);
}

[[nodiscard]] bool verify_optical_resize(Engine& engine, OpticalFixture& fixture)
{
    auto second = engine.create_viewport({32, 16});
    if (!second)
        return false;
    if (!second.value()->render(*fixture.scene, fixture.camera))
        return false;
    if (second.value()->render_statistics().estimated_resident_transmission_bytes ==
        fixture.viewport->render_statistics().estimated_resident_transmission_bytes)
        return false;
    const auto original = fixture.viewport->color_texture();
    if (!fixture.viewport->resize({16, 32}) ||
        !fixture.viewport->render(*fixture.scene, fixture.camera))
        return false;
    const auto expected = second.value()->render_statistics().estimated_resident_transmission_bytes;
    if (fixture.viewport->color_texture() == original ||
        fixture.viewport->render_statistics().estimated_resident_transmission_bytes != expected)
        return false;
    return verify_optical_zero_extent(fixture);
}

[[nodiscard]] bool verify_metallic_transmission_endpoint(OpticalFixture& fixture)
{
    auto material = fixture.scene->material_description(fixture.glass);
    if (!material)
        return false;
    material.value().metallic_factor = 1;
    material.value().alpha_mode = AlphaMode::opaque;
    if (!fixture.scene->set_material_description(fixture.glass, material.value()) ||
        !fixture.viewport->render(*fixture.scene, fixture.camera))
        return false;
    if (fixture.viewport->render_statistics().transmission_scene_copies != 0)
        return false;
    material.value().metallic_factor = 0;
    return fixture.scene->set_material_description(fixture.glass, material.value()) &&
           fixture.viewport->render(*fixture.scene, fixture.camera);
}

[[nodiscard]] bool verify_optical_bypass(OpticalFixture& fixture)
{
    fixture.viewport->set_render_shading_mode(RenderShadingMode::unlit);
    if (!fixture.viewport->render(*fixture.scene, fixture.camera))
        return false;
    if (fixture.viewport->render_statistics().transmission_scene_copies != 0)
        return false;
    fixture.viewport->set_render_shading_mode(RenderShadingMode::standard);
    auto description = fixture.scene->material_description(fixture.glass);
    if (!description)
        return false;
    description.value().transmission->factor = 0;
    if (!fixture.scene->set_material_description(fixture.glass, description.value()))
        return false;
    if (!fixture.viewport->render(*fixture.scene, fixture.camera))
        return false;
    return fixture.viewport->render_statistics().transmission_scene_copies == 0;
}
bool verify_optical_scene_replacement(Engine& engine, Viewport& viewport)
{
    auto replacement = engine.create_scene();
    if (!replacement)
        return false;
    auto camera = replacement.value()->create_perspective_camera_entity({});
    if (!camera || !viewport.render(*replacement.value(), camera.value()))
        return false;
    return viewport.render_statistics().transmission_scene_copies == 0;
}

bool verify_optical_fixture(Engine& engine, OpticalFixture& fixture)
{
    if (!verify_optical_modes(fixture) || !verify_scaled_absorption(fixture) ||
        !verify_clearcoat_layer(fixture) || !verify_transactional_optical_resize(fixture) ||
        !verify_optical_resize(engine, fixture) ||
        !verify_metallic_transmission_endpoint(fixture) || !verify_optical_bypass(fixture))
        return false;
    return true;
}
} // namespace

bool verify_transmission_rendering(elf3d::Engine& engine)
{
    auto created = create_fixture(engine);
    if (!created)
        return false;
    auto fixture = std::move(created).value();
    if (!verify_optical_fixture(engine, fixture))
        return false;
    if (!verify_optical_scene_replacement(engine, *fixture.viewport))
        return false;
    struct OpticalCase {
        bool (*verify)(OpticalFixture&);
        bool curved = false;
    };
    constexpr std::array cases{
        OpticalCase{verify_sorted_composition}, OpticalCase{verify_close_transmission},
        OpticalCase{verify_background_sampling}, OpticalCase{verify_background_sampling, true}};
    for (const auto& test : cases) {
        auto current = create_fixture(engine, test.curved);
        if (!current || !test.verify(current.value()))
            return false;
    }
    return true;
}
