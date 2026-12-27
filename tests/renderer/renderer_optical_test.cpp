#include <renderer/renderer.h>
#include <scene/scene.h>

#include "renderer_test_support.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <optional>

namespace {
using namespace elf3d;
using namespace elf3d::renderer::tests;
constexpr std::uint64_t token = 17;

PrimitiveData quad(float depth)
{
    PrimitiveData data;
    data.positions = {{-1, -1, depth}, {1, -1, depth}, {1, 1, depth}, {-1, 1, depth}};
    data.normals = {{0, 0, 1}, {0, 0, 1}, {0, 0, 1}, {0, 0, 1}};
    data.texcoord0 = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    data.texcoord1 = {{0, 1}, {1, 1}, {1, 0}, {0, 0}};
    data.indices = {0, 1, 2, 0, 2, 3};
    return data;
}

int prepare_ordering_scene(scene::Storage& scene, std::array<PrimitiveId, 3>& primitives,
                           EntityId& entity)
{
    Document document;
    auto mesh = document.create_mesh();
    ModelMaterialDescription blend;
    blend.alpha_mode = AlphaMode::blend;
    blend.double_sided = true;
    auto material = document.create_material(blend);
    if (!mesh || !material)
        return 1;
    for (std::size_t i = 0; i < 3; ++i) {
        auto p = document.create_primitive(mesh.value(), material.value(),
                                           quad(static_cast<float>(i) - 1));
        if (!p)
            return 1;
        primitives[i] = p.value();
    }
    if (!scene.set_document(std::move(document)))
        return 1;
    auto model = scene.create_entity();
    if (!model || !scene.set_model_document_primitives(model.value(), primitives))
        return 1;
    entity = model.value();
    return 0;
}
int verify_reverse_order(scene::Storage& scene, EntityId camera, EntityId entity,
                         std::array<PrimitiveId, 3> primitives)
{
    Float4x4 matrix;
    matrix.elements[0] = -1;
    matrix.elements[10] = -1;
    matrix.elements[14] = -4;
    if (!scene.set_local_matrix(camera, matrix))
        return 1;
    auto back = renderer::build_render_list(scene, camera, {640, 360});
    if (!back || back.value().items.size() != 3)
        return 4;
    for (std::size_t i = 0; i < 3; ++i)
        if (back.value().items[i].primitive_index != 2 - i)
            return 5;
    // Same origin, actual geometry differs; changing submitted primitive order remains correct.
    std::swap(primitives[0], primitives[2]);
    if (!scene.set_model_document_primitives(entity, primitives))
        return 1;
    auto reordered = renderer::build_render_list(scene, camera, {640, 360});
    if (!reordered || reordered.value().items.front().primitive_index != 0)
        return 6;
    return 0;
}
int verify_ordering()
{
    scene::Storage scene(detail::SceneHandleAccess::create_scene(token, 81));
    std::array<PrimitiveId, 3> primitives{};
    EntityId entity;
    if (prepare_ordering_scene(scene, primitives, entity))
        return 1;
    auto camera = scene.create_perspective_camera({});
    if (!camera)
        return 1;
    Float4x4 matrix;
    matrix.elements[14] = 4;
    if (!scene.set_local_matrix(camera.value(), matrix))
        return 1;
    auto front = renderer::build_render_list(scene, camera.value(), {640, 360});
    if (!front || front.value().items.size() != 3)
        return 2;
    for (std::size_t i = 0; i < 3; ++i)
        if (front.value().items[i].primitive_index != i)
            return 3;
    return verify_reverse_order(scene, camera.value(), entity, primitives);
}

int bind_optical_scene(scene::Storage& scene, std::array<PrimitiveId, 4> primitives,
                       EntityId& model_entity, EntityId& camera_entity)
{
    PerspectiveCameraDescription optics;
    optics.near_plane = .025F;
    auto model = scene.create_entity(), camera = scene.create_perspective_camera(optics);
    if (!model || !camera || !scene.set_model_document_primitives(model.value(), primitives))
        return 10;
    Float4x4 matrix;
    matrix.elements[14] = 4;
    if (!scene.set_local_matrix(camera.value(), matrix))
        return 10;
    model_entity = model.value();
    camera_entity = camera.value();
    return 0;
}

std::optional<std::array<PrimitiveId, 4>>
create_optical_primitives(Document& document, const ModelMaterialDescription& rough)
{
    ModelMaterialDescription smooth;
    smooth.transmission = ModelTransmissionDescription{1};
    smooth.metallic_factor = smooth.roughness_factor = 0;
    ModelMaterialDescription blend;
    blend.alpha_mode = AlphaMode::blend;
    const std::array materials{rough, smooth, blend, ModelMaterialDescription{}};
    constexpr std::array depths{0.0F, 1.0F, -1.0F, -2.0F};
    std::array<PrimitiveId, 4> primitives;
    const auto mesh = document.create_mesh();
    if (!mesh)
        return {};
    for (std::size_t i = 0; i < primitives.size(); ++i) {
        const auto material = document.create_material(materials[i]);
        if (!material)
            return {};
        const auto primitive =
            document.create_primitive(mesh.value(), material.value(), quad(depths[i]));
        if (!primitive)
            return {};
        primitives[i] = primitive.value();
    }
    return primitives;
}

ModelMaterialDescription rough_optical_material(TextureId texture)
{
    ModelMaterialDescription description;
    description.metallic_factor = 0;
    description.ior = 0;
    description.specular_color_factor = {30, 2, .5F};
    description.base_color_texture = texture;
    description.normal_texture = texture;
    description.specular_texture = description.specular_color_texture = texture;
    description.specular_texture_mapping.texcoord_set = 1;
    description.transmission = ModelTransmissionDescription{1, texture, {1}};
    description.volume =
        ModelVolumeDescription{1, texture, {1}, .3F, {.007843F, .007843F, .007843F}};
    description.clearcoat = ModelClearcoatDescription{};
    auto& coat = *description.clearcoat;
    coat.factor = .7F;
    coat.roughness_factor = .2F;
    coat.texture = coat.roughness_texture = coat.normal_texture = texture;
    coat.normal_texture_mapping.texcoord_set = 1;
    coat.normal_scale = .4F;
    return description;
}

int prepare_optical_scene(scene::Storage& scene, EntityId& model_entity, EntityId& camera_entity)
{
    Document document;
    const std::array<std::byte, 4> pixel{std::byte{64}, std::byte{128}, std::byte{192},
                                         std::byte{32}};
    const auto image = document.create_image({1, 1, PixelFormat::rgba8_unorm, pixel});
    const auto sampler = document.create_sampler();
    if (!image || !sampler)
        return 10;
    const auto texture = document.create_texture({image.value(), sampler.value()});
    if (!texture)
        return 10;
    const auto primitives =
        create_optical_primitives(document, rough_optical_material(texture.value()));
    if (!primitives || !scene.set_document(std::move(document)))
        return 10;
    return bind_optical_scene(scene, primitives.value(), model_entity, camera_entity);
}
bool verify_optical_draw(const FakeDeviceState& state)
{
    if (state.indexed_batch_count != 1 || state.draws.size() != 4 ||
        state.draw_transmission_presence.size() != 4)
        return false;
    const auto& draw = state.draws[2];
    const std::array checks{!state.draws[0].optical_queue,
                            state.draws[1].alpha_mode == AlphaMode::blend,
                            state.draws[3].roughness_factor == 0,
                            state.draws[3].transmission_factor > 0,
                            draw.optical_queue,
                            draw.alpha_mode == AlphaMode::opaque,
                            draw.ior == 0,
                            draw.specular_color_factor.x == 30,
                            !draw.clearcoat_uses_tangent_basis,
                            draw.texture_mappings[11].texcoord_set == 1,
                            state.texture_upload_count == 3,
                            draw.camera_near_plane == .025F,
                            !state.draw_transmission_presence[0],
                            !state.draw_transmission_presence[1],
                            state.draw_transmission_presence[2],
                            !state.draw_transmission_presence[3]};
    return std::all_of(checks.begin(), checks.end(), [](bool value) { return value; });
}
int verify_independent_optical_target(renderer::Renderer& renderer, scene::Storage& scene,
                                      renderer::RenderRequest request)
{
    Result<RenderStatistics> rendered = RenderStatistics{};
    FakeRenderTarget other;
    request.options.shading_mode = RenderShadingMode::standard;
    other.fail_snapshot = true;
    if (renderer.render(scene, other, request))
        return 18;
    other.fail_snapshot = false;
    rendered = renderer.render(scene, other, request);
    if (!rendered || other.snapshot_copies != 1 || other.snapshot.extent() != other.extent())
        return 19;
    return 0;
}

int verify_optical_lifetimes(renderer::Renderer& renderer, scene::Storage& scene,
                             FakeRenderTarget& target, renderer::RenderRequest request)
{
    auto rendered = renderer.render(scene, target, request);
    if (!rendered || rendered.value().gpu_texture_uploads != 0 || target.snapshot_copies != 2)
        return 16;
    request.options.shading_mode = RenderShadingMode::unlit;
    rendered = renderer.render(scene, target, request);
    if (!rendered || rendered.value().transmission_scene_copies != 0 || target.snapshot_copies != 2)
        return 17;
    return verify_independent_optical_target(renderer, scene, request);
}
int verify_optical_frame(const Result<RenderStatistics>& rendered, const FakeRenderTarget& target,
                         const FakeDeviceState& state)
{
    if (!rendered || target.snapshot_copies != 1 ||
        rendered.value().transmission_scene_copies != 1 ||
        rendered.value().estimated_resident_transmission_bytes !=
            target.transmission_scene_bytes() ||
        !verify_optical_draw(state))
        return 13;
    for (std::size_t i : {0U, 2U, 5U, 6U, 7U, 8U, 9U, 10U, 11U})
        if (!state.draw_texture_presence[2][i])
            return 14;
    if (state.texture_upload_count != 3)
        return 15; // LUT + shared image in linear/sRGB roles.
    return 0;
}

int verify_optical_transport()
{
    scene::Storage scene(detail::SceneHandleAccess::create_scene(token, 82));
    EntityId model, camera;
    if (prepare_optical_scene(scene, model, camera))
        return 10;
    auto primitive = scene.runtime_primitive(model, 0);
    if (!primitive || !primitive.value().has_tangent_basis() ||
        primitive.value().material_view.transmission_factor != 1 ||
        primitive.value().material_view.thickness_factor != 1)
        return 11;
    auto device = std::make_unique<FakeDevice>();
    auto* state = &device->state();
    auto renderer =
        renderer::Renderer::create(std::move(device), token, make_test_studio_environment_source());
    if (!renderer)
        return 12;
    FakeRenderTarget target;
    renderer::RenderRequest request;
    request.camera = camera;
    auto rendered = renderer.value()->render(scene, target, request);
    if (const auto frame = verify_optical_frame(rendered, target, *state))
        return frame;
    return verify_optical_lifetimes(*renderer.value(), scene, target, request);
}

Result<EntityId> prepare_scalar_coat_scene(scene::Storage& scene)
{
    Document document;
    const auto mesh = document.create_mesh().value();
    std::array<PrimitiveId, 3> primitives;
    for (std::size_t index = 0; index < primitives.size(); ++index) {
        ModelMaterialDescription material;
        if (index != 0) {
            material.clearcoat = ModelClearcoatDescription{};
            material.clearcoat->factor = index == 1 ? 0.0F : .045F;
            material.clearcoat->roughness_factor = 1;
        }
        const auto owner = document.create_material(material).value();
        auto data = quad(static_cast<float>(index) - 1);
        data.texcoord0.clear();
        data.texcoord1.clear();
        primitives[index] = document.create_primitive(mesh, owner, std::move(data)).value();
    }
    if (const auto installed = scene.set_document(std::move(document)); !installed)
        return installed.error();
    const auto model = scene.create_entity().value();
    const auto camera = scene.create_perspective_camera({}).value();
    Float4x4 matrix;
    matrix.elements[14] = 4;
    if (!scene.set_model_document_primitives(model, primitives) ||
        !scene.set_local_matrix(camera, matrix))
        return Error{ErrorCode::invalid_argument, "Scalar coat runtime fixture"};
    return camera;
}

int inspect_scalar_coat_draws(const FakeDeviceState& state)
{
    unsigned zero_rough = 0, zero_smooth = 0, active = 0;
    for (const auto& draw : state.draws) {
        zero_rough += draw.clearcoat_factor == 0 && draw.clearcoat_roughness_factor == 1;
        zero_smooth += draw.clearcoat_factor == 0 && draw.clearcoat_roughness_factor == 0;
        active += draw.clearcoat_factor == .045F && draw.clearcoat_roughness_factor == 1;
        if (draw.clearcoat_uses_tangent_basis)
            return 23;
    }
    return zero_rough == 1 && zero_smooth == 1 && active == 1 ? 0 : 24;
}

int verify_scalar_coat_transport()
{
    scene::Storage scene(detail::SceneHandleAccess::create_scene(token, 83));
    const auto camera = prepare_scalar_coat_scene(scene);
    if (!camera)
        return 20;
    auto device = std::make_unique<FakeDevice>();
    const auto* state = &device->state();
    auto renderer =
        renderer::Renderer::create(std::move(device), token, make_test_studio_environment_source());
    if (!renderer)
        return 21;
    FakeRenderTarget target;
    renderer::RenderRequest request;
    request.camera = camera.value();
    if (!renderer.value()->render(scene, target, request) || state->draws.size() != 3)
        return 22;
    return inspect_scalar_coat_draws(*state);
}
} // namespace

int elf3d_renderer_optical_test()
{
    const int ordering = verify_ordering();
    if (ordering)
        return ordering;
    if (const auto scalar = verify_scalar_coat_transport())
        return scalar;
    const int optical = verify_optical_transport();
    if (!optical)
        std::cout << "Primitive bounds sorting, optical queue, all texture slots and snapshot "
                     "scheduling passed\n";
    return optical;
}
