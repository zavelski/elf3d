#include "visualization_fixture.h"
#include <utility>

namespace elf3d::test::visualization {
namespace {
Result<MaterialId> material(Document& document, const UvFixtureOptions& options)
{
    constexpr std::array<std::byte, 4> bytes{std::byte{255}, std::byte{255}, std::byte{255},
                                             std::byte{255}};
    const auto image = document.create_image({1, 1, PixelFormat::rgba8_unorm, bytes});
    const auto sampler = document.create_sampler({});
    if (!image || !sampler)
        return Error{ErrorCode::invalid_argument, "Cannot create UV source image"};
    const auto texture = document.create_texture({image.value(), sampler.value()});
    if (!texture)
        return texture.error();
    ModelMaterialDescription description;
    description.base_color_texture = texture.value();
    description.base_color_texture_mapping = options.mapping;
    return document.create_material(description);
}
PrimitiveData coordinates(const UvFixtureOptions& options)
{
    auto data = quad(0, 1, false);
    if (options.uv_mask & 1)
        data.texcoord0.assign(4, options.zero ? Float2{} : Float2{.25F, .25F});
    if (options.uv_mask & 2)
        data.texcoord1.assign(4, options.zero ? Float2{} : Float2{1.25F, .25F});
    return data;
}
Result<void> second_material(Document& document, MeshId mesh, UvFixtureOptions options)
{
    options.mapping.transform.offset.x = 1;
    const auto second = material(document, options);
    if (!second)
        return second.error();
    auto data = coordinates(options);
    // A foreground right half with a different authored mapping.
    for (auto& position : data.positions) {
        position.x = position.x * .5F + .5F;
        position.z = .1F;
    }
    const auto primitive = document.create_primitive(mesh, second.value(), std::move(data));
    return primitive ? Result<void>{} : Result<void>{primitive.error()};
}
} // namespace
Result<Fixture> make_uv_fixture(Engine& engine, UvFixtureOptions options)
{
    Document document;
    const auto authored = document.create_scene("UV inspection").value();
    const auto mesh = document.create_mesh("UV coordinates").value();
    const auto surface = material(document, options);
    if (!surface)
        return surface.error();
    const auto primitive = document.create_primitive(mesh, surface.value(), coordinates(options));
    if (!primitive)
        return primitive.error();
    if (options.second_material) {
        if (const auto added = second_material(document, mesh, options); !added)
            return added.error();
    }
    const auto node = document.create_node("UV plane").value();
    if (!document.set_node_mesh(node, mesh) || !document.add_scene_root(authored, node))
        return Error{ErrorCode::invalid_argument, "Cannot install UV plane"};
    auto scene = engine.create_scene_from_document(std::move(document), authored);
    if (!scene)
        return scene.error();
    Fixture fixture;
    fixture.scene = std::move(scene).value();
    fixture.object = *fixture.scene->entity_for_document_node(node).value();
    fixture.document_revision = fixture.scene->document()->revision();
    fixture.primitives[0] = primitive.value();
    fixture.camera = fixture.scene->create_perspective_camera_entity({}).value();
    fixture.viewport = engine.create_viewport({128, 128}).value();
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return Error{ErrorCode::invalid_argument, "Cannot frame UV plane"};
    return fixture;
}
} // namespace elf3d::test::visualization
