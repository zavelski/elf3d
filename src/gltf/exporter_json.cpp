#include <gltf/gltf.h>

#include <elf3d/core/error.h>
#include <elf3d/core/result.h>
#include <elf3d/model.h>

#include "exporter_internal.hpp"
#include "exporter_json_internal.hpp"

#include <algorithm>
#include <array>
#include <limits>
namespace elf3d::gltf::exporter_detail {
namespace {

struct GeneratedExtensions {
    bool texture_transform = false;
    bool unlit = false;
    bool ior = false;
    bool specular = false;
    bool emissive_strength = false;
    bool volume = false;
    bool transmission = false;
    bool clearcoat = false;
};

[[nodiscard]] bool uses_texture_transform(const ModelMaterialDescription& material) noexcept
{
    const std::array<TextureMapping, material_texture_slot_count> mappings{
        material.base_color_texture_mapping,
        material.metallic_roughness_texture_mapping,
        material.normal_texture_mapping,
        material.occlusion_texture_mapping,
        material.emissive_texture_mapping,
        material.specular_texture_mapping,
        material.specular_color_texture_mapping,
        material.transmission ? material.transmission->texture_mapping : TextureMapping{},
        material.volume ? material.volume->thickness_texture_mapping : TextureMapping{},
        material.clearcoat ? material.clearcoat->texture_mapping : TextureMapping{},
        material.clearcoat ? material.clearcoat->roughness_texture_mapping : TextureMapping{},
        material.clearcoat ? material.clearcoat->normal_texture_mapping : TextureMapping{}};
    return std::any_of(mappings.begin(), mappings.end(), has_nondefault_transform);
}

void update_generated_extensions(GeneratedExtensions& extensions,
                                 const ModelMaterialDescription& material) noexcept
{
    extensions.texture_transform |= uses_texture_transform(material);
    extensions.unlit |= material.unlit;
    extensions.volume |= material.volume.has_value();
    extensions.transmission |= material.transmission.has_value();
    extensions.clearcoat |= material.clearcoat.has_value();
    extensions.specular |=
        material.specular_texture.is_valid() || material.specular_color_texture.is_valid() ||
        material.specular_factor != 1.0F || material.specular_color_factor != Float3{1, 1, 1};
    extensions.ior |= material.ior != 1.5F;
    extensions.emissive_strength |= material.emissive_strength != 1.0F;
}

void add_generated_extensions(std::vector<std::string_view>& destination,
                              const ExportData& document)
{
    GeneratedExtensions generated;
    for (const MaterialView& material : document.materials) {
        update_generated_extensions(generated, material.description);
    }
    if (generated.texture_transform) {
        add_extension_used(destination, "KHR_texture_transform");
    }
    if (generated.unlit) {
        add_extension_used(destination, "KHR_materials_unlit");
    }
    if (generated.ior) {
        add_extension_used(destination, "KHR_materials_ior");
    }
    if (generated.specular) {
        add_extension_used(destination, "KHR_materials_specular");
    }
    if (generated.emissive_strength) {
        add_extension_used(destination, "KHR_materials_emissive_strength");
    }
    if (generated.transmission)
        add_extension_used(destination, "KHR_materials_transmission");
    if (generated.clearcoat)
        add_extension_used(destination, "KHR_materials_clearcoat");
    if (generated.volume) {
        add_extension_used(destination, "KHR_materials_volume");
    }
}

void add_object_extensions(std::vector<std::string_view>& destination, const ExportData& document)
{
    for (const DocumentSceneView& value : document.scenes) {
        add_preserved_extensions_used(destination, value.metadata);
    }
    for (const NodeView& value : document.nodes) {
        add_preserved_extensions_used(destination, value.metadata);
        add_preserved_extensions_used(destination, value.camera_properties.metadata);
    }
    for (const MeshView& value : document.meshes) {
        add_preserved_extensions_used(destination, value.metadata);
    }
    for (const PrimitiveView& value : document.primitives) {
        add_preserved_extensions_used(destination, value.metadata);
    }
    for (const MaterialView& value : document.materials) {
        if (value.description.lightmap)
            add_extension_used(destination, "KHR_lightmap");
        add_preserved_extensions_used(destination, value.metadata);
    }
    for (const ImageView& value : document.images) {
        add_preserved_extensions_used(destination, value.metadata);
    }
    for (const TextureView& value : document.textures) {
        add_preserved_extensions_used(destination, value.metadata);
    }
    for (const SamplerView& value : document.samplers) {
        add_preserved_extensions_used(destination, value.metadata);
    }
}

void append_extension_names(std::string& output, std::string_view key,
                            std::span<const std::string_view> names)
{
    if (names.empty()) {
        return;
    }
    output.push_back(',');
    append_string(output, key);
    output.append(":[");
    for (std::size_t index = 0; index < names.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        append_string(output, names[index]);
    }
    output.push_back(']');
}

void append_extensions_used(std::string& output, const ExportData& document)
{
    std::vector<std::string_view> extensions;
    add_generated_extensions(extensions, document);
    add_preserved_extensions_used(extensions, document.root_metadata);
    add_preserved_extensions_used(extensions, document.asset_metadata);
    add_object_extensions(extensions, document);
    append_extension_names(output, "extensionsUsed", extensions);
    std::vector<std::string_view> required;
    for (const std::string& name : document.required_extensions) {
        if (std::find(extensions.begin(), extensions.end(), name) != extensions.end()) {
            required.push_back(name);
        }
    }
    append_extension_names(output, "extensionsRequired", required);
}

[[nodiscard]] Result<std::optional<std::uint32_t>> default_scene_index(const ExportData& document)
{
    if (!document.default_scene.has_value()) {
        return std::optional<std::uint32_t>{};
    }

    const auto scene = std::find_if(document.scenes.begin(), document.scenes.end(),
                                    [&document](const DocumentSceneView& value) noexcept {
                                        return value.id == *document.default_scene;
                                    });
    if (scene == document.scenes.end()) {
        return Error{ErrorCode::invalid_argument,
                     "Document default scene is not in the scene table"};
    }

    const std::size_t index = static_cast<std::size_t>(scene - document.scenes.begin());
    if (index > std::numeric_limits<std::uint32_t>::max()) {
        return Error{ErrorCode::size_overflow, "glTF output exceeds the 32-bit index limit"};
    }
    return std::optional<std::uint32_t>{static_cast<std::uint32_t>(index)};
}

[[nodiscard]] Result<void> append_scene_roots(std::string& output, const ExportData& document,
                                              const DocumentSceneView& scene, bool& has_member)
{
    if (scene.roots.empty()) {
        return {};
    }
    if (has_member) {
        output.push_back(',');
    }

    output.append("\"nodes\":[");
    for (std::size_t index = 0; index < scene.roots.size(); ++index) {
        const std::optional<std::uint32_t> node =
            find_index(document.node_indices, scene.roots[index]);
        if (!node) {
            return Error{ErrorCode::invalid_argument, "Scene root is not in this document"};
        }
        if (index != 0U) {
            output.push_back(',');
        }
        append_unsigned(output, *node);
    }
    output.push_back(']');
    has_member = true;
    return {};
}

[[nodiscard]] Result<void> append_scene(std::string& output, const ExportData& document,
                                        const DocumentSceneView& scene)
{
    output.push_back('{');
    bool has_member = false;
    if (!scene.name.empty()) {
        append_string(output, "name");
        output.push_back(':');
        append_string(output, scene.name);
        has_member = true;
    }
    if (const Result<void> roots = append_scene_roots(output, document, scene, has_member);
        !roots) {
        return roots.error();
    }
    append_preserved_metadata(output, scene.metadata, has_member);
    output.push_back('}');
    return {};
}

[[nodiscard]] Result<void> append_scenes(std::string& output, const ExportData& document)
{
    if (document.scenes.empty()) {
        return {};
    }

    const Result<std::optional<std::uint32_t>> selected = default_scene_index(document);
    if (!selected) {
        return selected.error();
    }
    if (selected.value().has_value()) {
        output.append(",\"scene\":");
        append_unsigned(output, *selected.value());
    }

    output.append(",\"scenes\":[");
    for (std::size_t index = 0; index < document.scenes.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        if (const Result<void> scene = append_scene(output, document, document.scenes[index]);
            !scene) {
            return scene.error();
        }
    }
    output.push_back(']');
    return {};
}

void append_node_matrix(std::string& output, const NodeView& node)
{
    output.append("\"matrix\":[");
    for (std::size_t index = 0; index < node.local_matrix.elements.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        append_matrix_element(output, node.local_matrix.elements[index]);
    }
    output.push_back(']');
}

[[nodiscard]] Result<void> append_node_children(std::string& output, const ExportData& document,
                                                const NodeView& node)
{
    if (node.children.empty()) {
        return {};
    }

    output.append(",\"children\":[");
    for (std::size_t index = 0; index < node.children.size(); ++index) {
        const std::optional<std::uint32_t> child =
            find_index(document.node_indices, node.children[index]);
        if (!child) {
            return Error{ErrorCode::invalid_argument, "Node child is not in this document"};
        }
        if (index != 0U) {
            output.push_back(',');
        }
        append_unsigned(output, *child);
    }
    output.push_back(']');
    return {};
}

[[nodiscard]] Result<void> append_node(std::string& output, const ExportData& document,
                                       const NodeView& node, std::uint32_t& camera)
{
    output.push_back('{');
    bool first = true;
    const auto separator = [&output, &first]() {
        if (!first) {
            output.push_back(',');
        }
        first = false;
    };
    if (!node.name.empty()) {
        separator();
        append_string(output, "name");
        output.push_back(':');
        append_string(output, node.name);
    }
    if (node.mesh) {
        const std::optional<std::uint32_t> mesh = find_index(document.mesh_indices, *node.mesh);
        if (!mesh) {
            return Error{ErrorCode::invalid_argument, "Node mesh is not in this document"};
        }
        separator();
        output.append("\"mesh\":");
        append_unsigned(output, *mesh);
    }
    if (node.perspective_camera) {
        separator();
        output.append("\"camera\":");
        append_unsigned(output, camera++);
    }

    separator();
    append_node_matrix(output, node);
    if (const Result<void> children = append_node_children(output, document, node); !children) {
        return children.error();
    }

    append_preserved_metadata(output, node.metadata);
    output.push_back('}');
    return {};
}

[[nodiscard]] Result<void> append_nodes(std::string& output, const ExportData& document)
{
    if (document.nodes.empty()) {
        return {};
    }

    output.append(",\"nodes\":[");
    std::uint32_t camera = 0;
    for (std::size_t index = 0; index < document.nodes.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        if (const Result<void> node = append_node(output, document, document.nodes[index], camera);
            !node) {
            return node.error();
        }
    }
    output.push_back(']');
    return {};
}

void append_primitive_attributes(std::string& output, const PrimitiveOutput& primitive)
{
    output.append("{\"attributes\":{\"POSITION\":");
    append_unsigned(output, primitive.positions);
    const auto optional_attribute = [&output](std::string_view name,
                                              std::optional<std::uint32_t> value) {
        if (value) {
            output.append(",\"");
            output.append(name);
            output.append("\":");
            append_unsigned(output, *value);
        }
    };
    optional_attribute("NORMAL", primitive.normals);
    optional_attribute("TANGENT", primitive.tangents);
    optional_attribute("TEXCOORD_0", primitive.texcoord0);
    optional_attribute("TEXCOORD_1", primitive.texcoord1);
    optional_attribute("COLOR_0", primitive.colors);
    output.append("},\"indices\":");
    append_unsigned(output, primitive.indices);
    output.append(",\"material\":");
    append_unsigned(output, primitive.material);
    output.append(",\"mode\":4");
}

[[nodiscard]] Result<void> append_mesh(std::string& output, const ExportPackage& package,
                                       const MeshView& mesh)
{
    output.push_back('{');
    if (!mesh.name.empty()) {
        append_string(output, "name");
        output.push_back(':');
        append_string(output, mesh.name);
        output.push_back(',');
    }

    output.append("\"primitives\":[");
    for (std::size_t index = 0; index < mesh.primitives.size(); ++index) {
        const std::optional<std::uint32_t> primitive =
            find_index(package.document.primitive_indices, mesh.primitives[index]);
        if (!primitive || *primitive >= package.primitives.size()) {
            return Error{ErrorCode::invalid_argument, "Mesh primitive is not in this document"};
        }
        if (index != 0U) {
            output.push_back(',');
        }
        append_primitive_attributes(output, package.primitives[*primitive]);
        append_preserved_metadata(output, package.document.primitives[*primitive].metadata);
        output.push_back('}');
    }
    output.push_back(']');
    append_preserved_metadata(output, mesh.metadata);
    output.push_back('}');
    return {};
}

[[nodiscard]] Result<void> append_meshes(std::string& output, const ExportPackage& package)
{
    if (package.document.meshes.empty()) {
        return {};
    }

    output.append(",\"meshes\":[");
    for (std::size_t index = 0; index < package.document.meshes.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        if (const Result<void> mesh = append_mesh(output, package, package.document.meshes[index]);
            !mesh) {
            return mesh.error();
        }
    }
    output.push_back(']');
    return {};
}

[[nodiscard]] Result<void> append_textures(std::string& output, const ExportData& document)
{
    if (document.textures.empty()) {
        return {};
    }

    output.append(",\"textures\":[");
    for (std::size_t index = 0; index < document.textures.size(); ++index) {
        const ModelTextureDescription& texture = document.textures[index].description;
        const std::optional<std::uint32_t> image =
            find_index(document.image_indices, texture.image);
        const std::optional<std::uint32_t> sampler =
            find_index(document.sampler_indices, texture.sampler);
        if (!image || !sampler) {
            return Error{ErrorCode::invalid_argument, "Texture source is not in this document"};
        }
        if (index != 0U) {
            output.push_back(',');
        }
        output.append("{\"sampler\":");
        append_unsigned(output, *sampler);
        output.append(",\"source\":");
        append_unsigned(output, *image);
        append_preserved_metadata(output, document.textures[index].metadata);
        output.push_back('}');
    }
    output.push_back(']');
    return {};
}

[[nodiscard]] Result<void> append_image(std::string& output, const ExportPackage& package,
                                        std::size_t index)
{
    if (package.image_views[index]) {
        if (index >= package.image_mime_types.size()) {
            return Error{ErrorCode::invalid_argument, "Embedded image output MIME type is missing"};
        }
        output.append("{\"bufferView\":");
        append_unsigned(output, *package.image_views[index]);
        output.append(",\"mimeType\":");
        append_string(output, image_mime_text(package.image_mime_types[index]));
    } else {
        if (index >= package.image_uris.size()) {
            return Error{ErrorCode::invalid_argument, "External image output URI is missing"};
        }
        output.append("{\"uri\":");
        append_string(output, package.image_uris[index]);
        if (package.document.images[index].source_mime_type == ModelImageMimeType::exr ||
            package.document.images[index].source_mime_type == ModelImageMimeType::tiff) {
            output.append(",\"mimeType\":");
            append_string(output, image_mime_text(package.image_mime_types[index]));
        }
    }

    append_preserved_metadata(output, package.document.images[index].metadata);
    output.push_back('}');
    return {};
}

[[nodiscard]] Result<void> append_images(std::string& output, const ExportPackage& package)
{
    if (package.document.images.empty()) {
        return {};
    }

    output.append(",\"images\":[");
    for (std::size_t index = 0; index < package.document.images.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        if (const Result<void> image = append_image(output, package, index); !image) {
            return image.error();
        }
    }
    output.push_back(']');
    return {};
}

void append_samplers(std::string& output, const ExportData& document)
{
    if (document.samplers.empty()) {
        return;
    }

    output.append(",\"samplers\":[");
    for (std::size_t index = 0; index < document.samplers.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        const SamplerDescription& sampler = document.samplers[index].description;
        output.append("{\"magFilter\":");
        append_unsigned(output, filter_value(sampler.mag_filter));
        output.append(",\"minFilter\":");
        append_unsigned(output, filter_value(sampler.min_filter));
        output.append(",\"wrapS\":");
        append_unsigned(output, wrap_value(sampler.wrap_u));
        output.append(",\"wrapT\":");
        append_unsigned(output, wrap_value(sampler.wrap_v));
        append_preserved_metadata(output, document.samplers[index].metadata);
        output.push_back('}');
    }
    output.push_back(']');
}

void append_buffers(std::string& output, const ExportPackage& package)
{
    if (package.views.empty()) {
        return;
    }

    std::uint32_t byte_length = 0;
    for (const ByteRange& view : package.views) {
        byte_length = std::max(byte_length, view.offset + view.length);
    }

    output.append(",\"buffers\":[{");
    if (!package.glb) {
        output.append("\"uri\":");
        append_string(output, package.buffer_uri);
        output.push_back(',');
    }
    output.append("\"byteLength\":");
    append_unsigned(output, byte_length);
    output.append("}],\"bufferViews\":[");

    for (std::size_t index = 0; index < package.views.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        const ByteRange& view = package.views[index];
        output.append("{\"buffer\":0");
        if (view.offset != 0U) {
            output.append(",\"byteOffset\":");
            append_unsigned(output, view.offset);
        }
        output.append(",\"byteLength\":");
        append_unsigned(output, view.length);
        output.push_back('}');
    }
    output.push_back(']');
}

void append_accessors(std::string& output, const std::vector<Accessor>& accessors)
{
    if (accessors.empty()) {
        return;
    }

    output.append(",\"accessors\":[");
    for (std::size_t index = 0; index < accessors.size(); ++index) {
        if (index != 0U) {
            output.push_back(',');
        }
        const Accessor& accessor = accessors[index];
        output.append("{\"bufferView\":");
        append_unsigned(output, accessor.view);
        output.append(",\"componentType\":");
        append_unsigned(output, accessor.component_type);
        output.append(",\"count\":");
        append_unsigned(output, accessor.count);
        output.append(",\"type\":");
        append_string(output, accessor.type);
        if (accessor.bounds) {
            output.append(",\"min\":");
            append_float3(output, accessor.bounds->minimum);
            output.append(",\"max\":");
            append_float3(output, accessor.bounds->maximum);
        }
        output.push_back('}');
    }
    output.push_back(']');
}

[[nodiscard]] Result<void> append_scene_sections(std::string& output, const ExportPackage& package)
{
    if (const Result<void> scenes = append_scenes(output, package.document); !scenes) {
        return scenes.error();
    }
    if (const Result<void> nodes = append_nodes(output, package.document); !nodes) {
        return nodes.error();
    }

    if (const auto cameras = append_cameras(output, package.document); !cameras) {
        return cameras.error();
    }
    return append_meshes(output, package);
}

[[nodiscard]] Result<void> append_asset_sections(std::string& output, const ExportPackage& package)
{
    if (const Result<void> materials = append_materials(output, package.document); !materials) {
        return materials.error();
    }
    if (const Result<void> textures = append_textures(output, package.document); !textures) {
        return textures.error();
    }
    return append_images(output, package);
}

} // namespace

Result<std::string> build_json(ExportPackage& package)
{
    std::string output{"{\"asset\":{\"version\":\"2.0\",\"generator\":\"Elf3D\""};
    append_preserved_metadata(output, package.document.asset_metadata);
    output.push_back('}');
    append_extensions_used(output, package.document);
    if (const Result<void> scenes = append_scene_sections(output, package); !scenes) {
        return scenes.error();
    }
    if (const Result<void> assets = append_asset_sections(output, package); !assets) {
        return assets.error();
    }

    append_samplers(output, package.document);
    append_buffers(output, package);
    append_accessors(output, package.accessors);
    append_preserved_metadata(output, package.document.root_metadata);
    output.push_back('}');
    auto formatted = format_json(output, package.numeric_policy);
    if (!formatted) {
        return formatted.error();
    }
    package.cleaned_matrices = formatted.value().cleaned_matrices;
    return std::move(formatted.value().text);
}

} // namespace elf3d::gltf::exporter_detail
