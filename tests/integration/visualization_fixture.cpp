#include "visualization_fixture.h"
#include <algorithm>
#include <cmath>
#include <utility>
namespace elf3d::test::visualization {
namespace {
[[nodiscard]] Error failure(const char* text)
{
    return {ErrorCode::invalid_argument, text};
}
} // namespace
[[nodiscard]] PrimitiveData quad(float depth, float size, bool uv)
{
    PrimitiveData data;
    data.positions = {
        {-size, -size, depth}, {size, -size, depth}, {size, size, depth}, {-size, size, depth}};
    data.normals.assign(4, {0, 0, 1});
    data.indices = {0, 1, 2, 0, 2, 3};
    if (uv) {
        data.texcoord0 = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
        data.texcoord1 = {{0, 0}, {2, 0}, {2, 2}, {0, 2}};
    }
    return data;
}
[[nodiscard]] Result<Fixture> make_fixture(Engine& engine, bool reverse_rear)
{
    Document document;
    const auto authored = document.create_scene("Visualization fixture").value();
    const auto mesh = document.create_mesh("Occluding triangles").value();
    ModelMaterialDescription description;
    description.base_color = {0.65F, 0.15F, 0.08F, 0.45F};
    description.alpha_mode = AlphaMode::blend;
    description.transmission = ModelTransmissionDescription{0.7F};
    const auto material = document.create_material(description).value();
    const auto front = document.create_primitive(mesh, material, quad(0, 1, true));
    auto rear_surface = quad(-0.4F, 0.6F, false);
    if (reverse_rear)
        rear_surface.indices = {0, 2, 1, 0, 3, 2};
    const auto rear = document.create_primitive(mesh, material, std::move(rear_surface));
    if (!front || !rear)
        return failure("Cannot create visualization geometry");
    const auto node = document.create_node("Surface").value();
    if (!document.set_node_mesh(node, mesh) || !document.add_scene_root(authored, node))
        return failure("Cannot create visualization node");
    auto scene = engine.create_scene_from_document(std::move(document), authored);
    if (!scene)
        return scene.error();
    Fixture fixture;
    fixture.primitives = {front.value(), rear.value()};
    fixture.scene = std::move(scene).value();
    fixture.document_revision = fixture.scene->document()->revision();
    fixture.object = *fixture.scene->entity_for_document_node(node).value();
    fixture.camera = fixture.scene->create_perspective_camera_entity({}).value();
    fixture.viewport = engine.create_viewport({128, 128}).value();
    fixture.viewport->set_clear_color({0.03F, 0.04F, 0.05F, 1});
    if (!fixture.viewport->fit_to_scene(*fixture.scene, fixture.camera))
        return failure("Cannot frame visualization fixture");
    return fixture;
}
Result<Fixture> make_procedural_fixture(Engine& engine, bool with_uv)
{
    Fixture fixture;
    fixture.scene = engine.create_scene().value();
    const auto source = quad(0, 1, true);
    std::array<VertexPositionNormalTexCoord, 4> vertices;
    for (std::size_t index = 0; index < vertices.size(); ++index)
        vertices[index] = {source.positions[index], source.normals[index], source.texcoord0[index],
                           source.texcoord1[index]};
    std::array<VertexPositionNormal, 4> plain;
    for (std::size_t index = 0; index < plain.size(); ++index)
        plain[index] = {source.positions[index], source.normals[index]};
    const auto mesh =
        with_uv ? fixture.scene->create_mesh(TexturedMeshDataView{vertices, source.indices})
                : fixture.scene->create_mesh(MeshDataView{plain, source.indices});
    if (!mesh)
        return mesh.error();
    const auto material = fixture.scene->create_material({}).value();
    fixture.object = fixture.scene->create_model_entity(mesh.value(), material).value();
    fixture.camera = fixture.scene->create_perspective_camera_entity({}).value();
    fixture.viewport = engine.create_viewport({128, 128}).value();
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return failure("Cannot frame procedural UV coordinates");
    return fixture;
}
[[nodiscard]] Result<std::vector<std::uint8_t>> pixels(Fixture& fixture)
{
    auto rendered = fixture.viewport->render(*fixture.scene, fixture.camera);
    if (!rendered)
        return rendered.error();
    const auto extent = fixture.viewport->extent();
    std::vector<std::uint8_t> result(static_cast<std::size_t>(extent.width) * extent.height * 4U);
    const auto read = fixture.viewport->read_color_pixels(result);
    if (!read)
        return read.error();
    return result;
}
[[nodiscard]] Result<std::array<std::uint8_t, 4>>
sample(Fixture& fixture, std::span<const std::uint8_t> image, Float3 world)
{
    const auto projected =
        fixture.viewport->project_world_to_viewport(*fixture.scene, fixture.camera, world);
    if (!projected)
        return projected.error();
    const auto position = projected.value().position_pixels;
    const auto extent = fixture.viewport->extent();
    if (!std::isfinite(position.x) || !std::isfinite(position.y) || position.x < 0 ||
        position.y < 0 || position.x >= static_cast<float>(extent.width) ||
        position.y >= static_cast<float>(extent.height))
        return failure("Diagnostic sample projects outside the target");
    const auto offset = (static_cast<std::size_t>(position.y) * extent.width +
                         static_cast<std::size_t>(position.x)) *
                        4U;
    return std::array{image[offset], image[offset + 1], image[offset + 2], image[offset + 3]};
}
[[nodiscard]] Float4x4 orbit_matrix(float radians)
{
    Float4x4 matrix;
    const float sine = std::sin(radians), cosine = std::cos(radians);
    matrix.elements[0] = cosine;
    matrix.elements[2] = -sine;
    matrix.elements[8] = sine;
    matrix.elements[10] = cosine;
    matrix.elements[12] = sine * 3;
    matrix.elements[14] = cosine * 3;
    return matrix;
}
} // namespace elf3d::test::visualization
