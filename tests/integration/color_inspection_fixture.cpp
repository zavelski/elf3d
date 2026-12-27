#include "visualization_fixture.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>

namespace elf3d::test::visualization {
namespace {
Result<TextureId> color_texture(Document& document, bool normal)
{
    // Constant red/green texels (half alpha), or a tangent-space +X normal.
    const std::array<std::byte, 8> colors{std::byte{255}, std::byte{0},  std::byte{0},
                                          std::byte{128}, std::byte{0},  std::byte{255},
                                          std::byte{0},   std::byte{128}};
    const std::array<std::byte, 4> direction{std::byte{255}, std::byte{128}, std::byte{128},
                                             std::byte{255}};
    const auto bytes =
        normal ? std::span<const std::byte>{direction} : std::span<const std::byte>{colors};
    const auto image =
        document.create_image({normal ? 1U : 2U, 1, PixelFormat::rgba8_unorm, bytes});
    const auto sampler = document.create_sampler({});
    if (!image || !sampler)
        return Error{ErrorCode::invalid_argument, "Cannot create color inspection texture"};
    return document.create_texture({image.value(), sampler.value()});
}
Result<TextureId> baked_texture(Document& document)
{
    // At UV0 the red code is 65535, at UV1 it is 64. Eight-bit reduction
    // cannot reproduce the expected irradiance at intensity 1600.
    constexpr std::array<std::uint8_t, 73> png{
        {137, 80,  78, 71,  13,  10, 26,  10,  0,   0,  0,  13,  73,  72,  68, 82, 0,  0,  0,
         2,   0,   0,  0,   1,   16, 2,   0,   0,   0,  43, 208, 52,  158, 0,  0,  0,  16, 73,
         68,  65,  84, 120, 156, 99, 248, 255, 159, 1,  4,  28,  64,  36,  0,  24, 54, 2,  63,
         85,  148, 17, 61,  0,   0,  0,   0,   73,  69, 78, 68,  174, 66,  96, 130}};
    const std::array<std::uint8_t, 8> rgba{255, 0, 0, 255, 3, 0, 0, 255};
    const auto image =
        document.create_image({2, 1, PixelFormat::rgba8_unorm, std::as_bytes(std::span{rgba}),
                               ModelImageMimeType::png, std::as_bytes(std::span{png})});
    if (!image)
        return image.error();
    const auto sampler = document.create_sampler({});
    if (!sampler)
        return sampler.error();
    return document.create_texture({image.value(), sampler.value()});
}

Result<MaterialId> color_material(Document& document, const ColorFixtureOptions& options)
{
    const auto texture = color_texture(document, false), normal = color_texture(document, true);
    if (!texture || !normal)
        return Error{ErrorCode::invalid_argument, "Cannot create inspection texture bindings"};
    ModelMaterialDescription material;
    material.base_color = {.8F, .4F, .2F, .75F};
    material.base_color_texture = texture.value();
    material.base_color_texture_mapping = options.mapping;
    material.normal_texture = normal.value();
    if (!options.authored_tangents)
        material.normal_texture_mapping.texcoord_set = 1;
    material.alpha_mode = options.alpha;
    material.double_sided = options.double_sided;
    material.unlit = options.authored_unlit;
    if (options.baked) {
        const auto light = baked_texture(document);
        if (!light)
            return light.error();
        material.lightmap = ModelLightmapDescription{light.value(), 1, 1600};
        material.occlusion_texture = texture.value();
        // Isolate linear irradiance on a matte receiver. The PBR swatches test optics.
        material.metallic_factor = 0;
        material.specular_factor = 0;
    } else {
        material.transmission = ModelTransmissionDescription{.9F};
        material.clearcoat = ModelClearcoatDescription{};
        material.clearcoat->factor = 1;
    }
    return document.create_material(material);
}

Result<PrimitiveId> color_geometry(Document& document, MeshId mesh, MaterialId material,
                                   const ColorFixtureOptions& options)
{
    auto geometry = quad(0, 1, true);
    geometry.normals.assign(4, options.geometry_normal);
    if (options.reversed)
        geometry.indices = {2, 1, 0, 3, 2, 0};
    geometry.texcoord0.assign(4, {.25F, .5F});
    geometry.texcoord1.assign(4, {.75F, .5F});
    geometry.colors.assign(4, {.5F, .25F, 1, .8F});
    if (options.authored_tangents)
        geometry.tangents.assign(4, {1, 0, 0, 1});
    else
        geometry.texcoord1 = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const auto primitive = document.create_primitive(mesh, material, std::move(geometry));
    if (!primitive)
        return primitive.error();
    if (options.baked) {
        // A foreground patch shares the material but lacks its required UV1.
        auto patch = quad(.1F, .15F, true);
        patch.texcoord0.assign(4, {.25F, .5F});
        patch.texcoord1.clear();
        for (auto& vertex : patch.positions)
            vertex.x += .5F;
        const auto plain = document.create_primitive(mesh, material, std::move(patch));
        if (!plain)
            return plain.error();
    }
    return primitive.value();
}

struct Swatch {
    Float3 center;
    float metallic = 0;
    float roughness = .15F;
    float specular = 0;
    float ior = 1.5F;
    bool coated = false;
    bool glass = false;
    bool emissive = false;
    bool mapped = true;
};

Result<PrimitiveId> add_swatch(Document& document, MeshId mesh, TextureId light,
                               const Swatch& swatch)
{
    ModelMaterialDescription material;
    material.base_color = {.4F, .4F, .4F, 1};
    material.metallic_factor = swatch.metallic;
    material.roughness_factor = swatch.roughness;
    material.specular_factor = swatch.specular;
    material.ior = swatch.ior;
    if (swatch.coated)
        material.clearcoat = ModelClearcoatDescription{1, .2F};
    if (swatch.glass) {
        material.base_color = {1, 1, 1, 1};
        material.transmission = ModelTransmissionDescription{1};
    }
    if (swatch.emissive)
        material.emissive_factor = {0, 0, .25F};
    if (swatch.mapped)
        material.lightmap = ModelLightmapDescription{light, 1, 1600};
    const auto id = document.create_material(material);
    if (!id)
        return id.error();

    auto geometry = quad(swatch.center.z, swatch.mapped ? .27F : .12F, true);
    geometry.texcoord1.assign(4, {.75F, .5F});
    for (auto& vertex : geometry.positions) {
        vertex.x += swatch.center.x;
        vertex.y += swatch.center.y;
    }
    return document.create_primitive(mesh, id.value(), std::move(geometry));
}

Result<PrimitiveId> color_plane(Document& document, MeshId mesh, const ColorFixtureOptions& options)
{
    if (!options.pbr_swatches) {
        const auto material = color_material(document, options);
        if (!material)
            return material.error();
        return color_geometry(document, mesh, material.value(), options);
    }

    // One ordinary foreground patch forces a real SSAO pass next to the matte receiver.
    constexpr std::array swatches{
        Swatch{.center = baked_probe::matte},
        Swatch{.center = baked_probe::dielectric, .specular = 1},
        Swatch{.center = baked_probe::high_ior, .specular = 1, .ior = 3},
        Swatch{.center = baked_probe::polished, .metallic = 1},
        Swatch{.center = baked_probe::rough, .metallic = 1, .roughness = 1},
        Swatch{.center = baked_probe::coat, .coated = true},
        Swatch{.center = baked_probe::glass, .specular = 1, .glass = true},
        Swatch{.center = baked_probe::emission, .emissive = true},
        Swatch{.center = baked_probe::plain, .mapped = false}};
    const auto light = baked_texture(document);
    if (!light)
        return light.error();
    PrimitiveId first;
    for (const auto& swatch : swatches) {
        const auto id = add_swatch(document, mesh, light.value(), swatch);
        if (!id)
            return id.error();
        if (!first.is_valid())
            first = id.value();
    }
    return first;
}
} // namespace
Result<Fixture> make_color_fixture(Engine& engine, ColorFixtureOptions options)
{
    Document document;
    const auto authored = document.create_scene("Known colors").value();
    const auto mesh = document.create_mesh("Color plane").value();
    const auto primitive = color_plane(document, mesh, options);
    if (!primitive)
        return primitive.error();
    const auto node = document.create_node("Color plane").value();
    if (!document.set_node_mesh(node, mesh) || !document.add_scene_root(authored, node))
        return Error{ErrorCode::invalid_argument, "Cannot install color inspection plane"};
    auto scene = engine.create_scene_from_document(std::move(document), authored);
    if (!scene)
        return scene.error();
    Fixture fixture;
    fixture.scene = std::move(scene).value();
    fixture.document_revision = fixture.scene->document()->revision();
    fixture.object = *fixture.scene->entity_for_document_node(node).value();
    fixture.primitives[0] = primitive.value();
    fixture.camera = fixture.scene->create_perspective_camera_entity({}).value();
    fixture.viewport = engine.create_viewport({128, 128}).value();
    fixture.viewport->set_display_transform({0, ToneMappingMode::none});
    fixture.viewport->set_clear_color({0, 0, 0, 1});
    BasicLighting lighting;
    lighting.ambient_intensity = 1;
    lighting.diffuse_intensity = 0;
    fixture.viewport->set_basic_lighting(lighting);
    if (!fixture.scene->set_local_matrix(fixture.camera, orbit_matrix(0)))
        return Error{ErrorCode::invalid_argument, "Cannot frame color inspection plane"};
    return fixture;
}
} // namespace elf3d::test::visualization
