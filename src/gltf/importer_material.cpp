#include <gltf/gltf.h>

#include <elf3d/core/error.h>
#include <elf3d/core/result.h>
#include <elf3d/model.h>

#include "importer_internal.hpp"
#include "json_document.h"

#include <cgltf.h>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <elf3d/core/diagnostics.h>
#include <limits>
#include <math/math.h>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace elf3d::gltf::importer_detail {

void generate_normals(std::span<const Float3> positions, std::vector<Float3>& normals,
                      std::span<const std::uint32_t> indices, std::uint64_t& degenerate_count,
                      std::uint64_t& fallback_count)
{
    std::vector<Float3> accumulated(positions.size());
    for (std::size_t index = 0; index < indices.size(); index += 3) {
        const Float3 a = positions[indices[index]];
        const Float3 b = positions[indices[index + 1]];
        const Float3 c = positions[indices[index + 2]];
        const Float3 ab{b.x - a.x, b.y - a.y, b.z - a.z};
        const Float3 ac{c.x - a.x, c.y - a.y, c.z - a.z};
        const Float3 face{ab.y * ac.z - ab.z * ac.y, ab.z * ac.x - ab.x * ac.z,
                          ab.x * ac.y - ab.y * ac.x};
        const float length_squared = face.x * face.x + face.y * face.y + face.z * face.z;
        if (!std::isfinite(length_squared) || length_squared <= 0.000000000001F) {
            ++degenerate_count;
            continue;
        }
        for (std::size_t offset = 0; offset < 3; ++offset) {
            Float3& normal = accumulated[indices[index + offset]];
            normal.x += face.x;
            normal.y += face.y;
            normal.z += face.z;
        }
    }

    normals.resize(positions.size());
    for (std::size_t index = 0; index < positions.size(); ++index) {
        const Float3 normal = accumulated[index];
        const float length_squared =
            normal.x * normal.x + normal.y * normal.y + normal.z * normal.z;
        if (!std::isfinite(length_squared) || length_squared <= 0.000000000001F) {
            normals[index] = Float3{0.0F, 1.0F, 0.0F};
            ++fallback_count;
            continue;
        }

        const float inverse_length = 1.0F / std::sqrt(length_squared);
        normals[index] =
            Float3{normal.x * inverse_length, normal.y * inverse_length, normal.z * inverse_length};
    }
}

struct MaterialBuildState {
    ImportState& import_state;
    const cgltf_material& source;
    const TexcoordAvailability& available_texcoords;
    std::size_t index;
    std::string context;
    ModelMaterialDescription description;
    bool primitive_specific_fallback = false;
};

[[nodiscard]] Result<MaterialId> default_material_for(ImportState& state)
{
    if (!state.default_material.has_value()) {
        const Result<MaterialId> created =
            state.builder.create_material(ModelMaterialDescription{});
        if (!created) {
            return created.error();
        }
        state.default_material = created.value();
    }
    return *state.default_material;
}

[[nodiscard]] Result<ImportedTextureView> import_material_texture(MaterialBuildState& state,
                                                                  const cgltf_texture_view& view,
                                                                  std::string_view slot,
                                                                  std::string_view context_suffix)
{
    PrimitiveTextureState primitive_state{state.available_texcoords,
                                          state.primitive_specific_fallback};
    return import_texture_view(state.import_state, primitive_state, view, slot,
                               state.context + std::string{context_suffix});
}

[[nodiscard]] Result<void> apply_metallic_roughness(MaterialBuildState& state)
{
    const cgltf_pbr_metallic_roughness& pbr = state.source.pbr_metallic_roughness;
    state.description.base_color = Color4{pbr.base_color_factor[0], pbr.base_color_factor[1],
                                          pbr.base_color_factor[2], pbr.base_color_factor[3]};
    state.description.metallic_factor = pbr.metallic_factor;
    state.description.roughness_factor = pbr.roughness_factor;
    if (pbr.base_color_texture.texture != nullptr) {
        Result<ImportedTextureView> texture = import_material_texture(
            state, pbr.base_color_texture, "Base-color", " base-color texture");
        if (!texture) {
            return texture.error();
        }
        state.description.base_color_texture = texture.value().texture;
        state.description.base_color_texture_mapping = texture.value().mapping;
    }
    if (pbr.metallic_roughness_texture.texture != nullptr) {
        Result<ImportedTextureView> texture =
            import_material_texture(state, pbr.metallic_roughness_texture, "Metallic-roughness",
                                    " metallic-roughness texture");
        if (!texture) {
            return texture.error();
        }
        state.description.metallic_roughness_texture = texture.value().texture;
        state.description.metallic_roughness_texture_mapping = texture.value().mapping;
    }
    return {};
}

[[nodiscard]] Result<void> apply_specular_glossiness(MaterialBuildState& state)
{
    const cgltf_pbr_specular_glossiness& pbr = state.source.pbr_specular_glossiness;
    state.description.base_color = Color4{pbr.diffuse_factor[0], pbr.diffuse_factor[1],
                                          pbr.diffuse_factor[2], pbr.diffuse_factor[3]};
    state.description.metallic_factor = 0.0F;
    state.description.roughness_factor = 1.0F - pbr.glossiness_factor;
    if (pbr.diffuse_texture.texture != nullptr) {
        Result<ImportedTextureView> texture =
            import_material_texture(state, pbr.diffuse_texture, "Specular-glossiness diffuse",
                                    " specular-glossiness diffuse texture");
        if (!texture) {
            return texture.error();
        }
        state.description.base_color_texture = texture.value().texture;
        state.description.base_color_texture_mapping = texture.value().mapping;
    }

    const std::string message =
        pbr.specular_glossiness_texture.texture != nullptr
            ? "KHR_materials_pbrSpecularGlossiness was approximated as a dielectric "
              "metallic-roughness material; its specular-glossiness texture is ignored"
            : "KHR_materials_pbrSpecularGlossiness was approximated as a dielectric "
              "metallic-roughness material";
    add_diagnostic(state.import_state.diagnostics, ModelLoadDiagnosticCategory::material,
                   ModelLoadDiagnosticCode::material_fallback, message, state.context);
    return {};
}

[[nodiscard]] Result<void> apply_primary_material(MaterialBuildState& state)
{
    if (state.source.has_pbr_metallic_roughness) {
        return apply_metallic_roughness(state);
    }
    if (state.source.has_pbr_specular_glossiness) {
        return apply_specular_glossiness(state);
    }
    return {};
}

void apply_material_factors(MaterialBuildState& state)
{
    const cgltf_material& source = state.source;
    state.description.name = source.name != nullptr ? source.name : "";
    state.description.emissive_factor = {source.emissive_factor[0], source.emissive_factor[1],
                                         source.emissive_factor[2]};
    if (source.has_emissive_strength) {
        state.description.emissive_strength = source.emissive_strength.emissive_strength;
    }
    state.description.unlit = source.unlit != 0;
    state.description.ior = source.has_ior ? source.ior.ior : 1.5F;
    if (source.has_specular) {
        state.description.specular_factor = source.specular.specular_factor;
        state.description.specular_color_factor = {source.specular.specular_color_factor[0],
                                                   source.specular.specular_color_factor[1],
                                                   source.specular.specular_color_factor[2]};
    }
}

[[nodiscard]] Result<void> apply_auxiliary_textures(MaterialBuildState& state)
{
    const cgltf_material& source = state.source;
    if (source.normal_texture.texture != nullptr) {
        Result<ImportedTextureView> texture =
            import_material_texture(state, source.normal_texture, "Normal", " normal texture");
        if (!texture) {
            return texture.error();
        }
        state.description.normal_texture = texture.value().texture;
        state.description.normal_texture_mapping = texture.value().mapping;
        state.description.normal_scale = source.normal_texture.scale;
    }
    if (source.occlusion_texture.texture != nullptr) {
        Result<ImportedTextureView> texture = import_material_texture(
            state, source.occlusion_texture, "Occlusion", " occlusion texture");
        if (!texture) {
            return texture.error();
        }
        state.description.occlusion_texture = texture.value().texture;
        state.description.occlusion_texture_mapping = texture.value().mapping;
        state.description.occlusion_strength = source.occlusion_texture.scale;
    }
    if (source.emissive_texture.texture != nullptr) {
        Result<ImportedTextureView> texture = import_material_texture(
            state, source.emissive_texture, "Emissive", " emissive texture");
        if (!texture) {
            return texture.error();
        }
        state.description.emissive_texture = texture.value().texture;
        state.description.emissive_texture_mapping = texture.value().mapping;
    }
    return {};
}

[[nodiscard]] Result<void> bind_optical_texture(MaterialBuildState& state,
                                                const cgltf_texture_view& view, TextureId& id,
                                                TextureMapping& mapping, std::string_view name)
{
    if (!view.texture)
        return {};
    auto imported = import_material_texture(state, view, name, name);
    if (!imported)
        return imported.error();
    id = imported.value().texture;
    mapping = imported.value().mapping;
    return {};
}
[[nodiscard]] Result<void> apply_specular_material(MaterialBuildState& state)
{
    const auto& source = state.source;
    if (!source.has_specular)
        return {};
    auto& target = state.description;

    auto strength =
        bind_optical_texture(state, source.specular.specular_texture, target.specular_texture,
                             target.specular_texture_mapping, " specular texture");
    if (!strength)
        return strength.error();
    auto color = bind_optical_texture(
        state, source.specular.specular_color_texture, target.specular_color_texture,
        target.specular_color_texture_mapping, " specular color texture");
    if (!color)
        return color.error();

    return {};
}

[[nodiscard]] Result<void> apply_transmission_material(MaterialBuildState& state)
{
    const auto& source = state.source;
    if (!source.has_transmission)
        return {};
    auto& target = state.description;

    target.transmission = ModelTransmissionDescription{};
    target.transmission->factor = source.transmission.transmission_factor;
    auto texture = bind_optical_texture(
        state, source.transmission.transmission_texture, target.transmission->texture,
        target.transmission->texture_mapping, " transmission texture");
    if (!texture)
        return texture.error();

    return {};
}

[[nodiscard]] Result<void> apply_clearcoat_material(MaterialBuildState& state)
{
    const auto& source = state.source;
    if (!source.has_clearcoat)
        return {};
    auto& target = state.description;

    target.clearcoat = ModelClearcoatDescription{};
    auto& coat = *target.clearcoat;
    coat.factor = source.clearcoat.clearcoat_factor;
    coat.roughness_factor = source.clearcoat.clearcoat_roughness_factor;
    if (source.clearcoat.clearcoat_normal_texture.texture)
        coat.normal_scale = source.clearcoat.clearcoat_normal_texture.scale;
    auto factor = bind_optical_texture(state, source.clearcoat.clearcoat_texture, coat.texture,
                                       coat.texture_mapping, " clearcoat texture");
    if (!factor)
        return factor.error();
    auto roughness = bind_optical_texture(state, source.clearcoat.clearcoat_roughness_texture,
                                          coat.roughness_texture, coat.roughness_texture_mapping,
                                          " clearcoat roughness texture");
    if (!roughness)
        return roughness.error();
    auto normal =
        bind_optical_texture(state, source.clearcoat.clearcoat_normal_texture, coat.normal_texture,
                             coat.normal_texture_mapping, " clearcoat normal texture");
    if (!normal)
        return normal.error();

    return {};
}

[[nodiscard]] Result<void> apply_optical_material(MaterialBuildState& state)
{
    const auto specular = apply_specular_material(state);
    if (!specular)
        return specular.error();
    const auto transmission = apply_transmission_material(state);
    if (!transmission)
        return transmission.error();
    return apply_clearcoat_material(state);
}

[[nodiscard]] Result<void> apply_volume(MaterialBuildState& state)
{
    if (!state.source.has_volume) {
        return {};
    }
    const cgltf_volume& source = state.source.volume;
    ModelVolumeDescription volume;
    volume.thickness_factor = source.thickness_factor;
    volume.attenuation_color = {source.attenuation_color[0], source.attenuation_color[1],
                                source.attenuation_color[2]};
    // cgltf uses FLT_MAX for the unspecified (+Infinity) glTF distance.
    if (source.attenuation_distance != std::numeric_limits<float>::max()) {
        volume.attenuation_distance = source.attenuation_distance;
    }
    if (source.thickness_texture.texture != nullptr) {
        const Result<ImportedTextureView> texture = import_material_texture(
            state, source.thickness_texture, "Volume thickness", " volume thickness texture");
        if (!texture) {
            return texture.error();
        }
        volume.thickness_texture = texture.value().texture;
        volume.thickness_texture_mapping = texture.value().mapping;
    }
    state.description.volume = volume;
    return {};
}

[[nodiscard]] Result<void> apply_alpha_mode(MaterialBuildState& state)
{
    switch (state.source.alpha_mode) {
    case cgltf_alpha_mode_opaque:
        state.description.alpha_mode = AlphaMode::opaque;
        break;
    case cgltf_alpha_mode_mask:
        state.description.alpha_mode = AlphaMode::mask;
        break;
    case cgltf_alpha_mode_blend:
        state.description.alpha_mode = AlphaMode::blend;
        break;
    default:
        return Error{ErrorCode::scene_import_failed,
                     state.context + " contains an invalid alpha mode"};
    }
    state.description.alpha_cutoff = state.source.alpha_cutoff;
    return {};
}

[[nodiscard]] bool
base_material_factors_are_finite(const ModelMaterialDescription& description) noexcept
{
    return std::isfinite(description.base_color.red) &&
           std::isfinite(description.base_color.green) &&
           std::isfinite(description.base_color.blue) &&
           std::isfinite(description.base_color.alpha) &&
           std::isfinite(description.metallic_factor) &&
           std::isfinite(description.roughness_factor);
}

[[nodiscard]] bool
extension_material_factors_are_finite(const ModelMaterialDescription& description) noexcept
{
    return math::is_finite(description.emissive_factor) &&
           std::isfinite(description.normal_scale) &&
           std::isfinite(description.occlusion_strength) && std::isfinite(description.ior) &&
           std::isfinite(description.specular_factor) &&
           math::is_finite(description.specular_color_factor) &&
           std::isfinite(description.alpha_cutoff);
}

void normalize_imported_base_color(MaterialBuildState& state)
{
    auto& color = state.description.base_color;
    const Color4 normalized{std::clamp(color.red, 0.0F, 1.0F), std::clamp(color.green, 0.0F, 1.0F),
                            std::clamp(color.blue, 0.0F, 1.0F),
                            std::clamp(color.alpha, 0.0F, 1.0F)};
    if (color == normalized)
        return;
    color = normalized;
    add_diagnostic(state.import_state.diagnostics, ModelLoadDiagnosticCategory::material,
                   ModelLoadDiagnosticCode::material_fallback,
                   "Base-color factors outside [0,1] were clamped", state.context);
}

[[nodiscard]] bool material_factors_are_finite(const ModelMaterialDescription& description) noexcept
{
    return base_material_factors_are_finite(description) &&
           extension_material_factors_are_finite(description);
}

[[nodiscard]] Result<TextureId> lightmap_texture(ImportState& state, const json::Document& data,
                                                 std::size_t info)
{
    const auto index = json::member(data, info, "index");
    if (!index)
        return Error{ErrorCode::gltf_validation_failed, "Missing KHR_lightmap texture index"};
    const auto id = json::unsigned_value(data, *index);
    if (!id || id.value() >= state.data.textures_count)
        return Error{ErrorCode::gltf_validation_failed, "Invalid KHR_lightmap texture index"};
    return texture_for(state, &state.data.textures[id.value()]);
}

[[nodiscard]] Result<float> lightmap_intensity(const json::Document& data)
{
    const auto member = json::member(data, 0, "intensity");
    if (!member)
        return 1.0F;

    const auto& value = data.values[*member];
    float intensity = 0;
    const auto end = value.token.data() + value.token.size();
    const auto parsed = std::from_chars(value.token.data(), end, intensity);
    if (value.kind != json::Kind::number || parsed.ec != std::errc{} || parsed.ptr != end ||
        !std::isfinite(intensity) || intensity < 0)
        return Error{ErrorCode::gltf_validation_failed, "Invalid KHR_lightmap intensity"};
    return intensity;
}

[[nodiscard]] Result<ModelLightmapDescription> import_lightmap(ImportState& state,
                                                               std::string_view text)
{
    const auto parsed = json::parse(text);
    if (!parsed)
        return parsed.error();

    const auto& data = parsed.value();
    const auto info = json::member(data, 0, "lightmapTexture");
    if (!info || data.values[*info].kind != json::Kind::object)
        return Error{ErrorCode::gltf_validation_failed, "Missing KHR_lightmap texture info"};
    const auto texture = lightmap_texture(state, data, *info);
    if (!texture)
        return texture.error();

    ModelLightmapDescription result;
    if (const auto uv = json::member(data, *info, "texCoord")) {
        const auto set = json::unsigned_value(data, *uv);
        if (!set || set.value() >= maximum_texture_coordinate_sets)
            return Error{ErrorCode::invalid_texcoord, "Unsupported KHR_lightmap texCoord"};
        result.texcoord_set = static_cast<std::uint32_t>(set.value());
    }
    const auto intensity = lightmap_intensity(data);
    if (!intensity)
        return intensity.error();
    result.texture = texture.value();
    result.intensity = intensity.value();
    return result;
}

[[nodiscard]] Result<void> apply_baked_lighting(MaterialBuildState& state)
{
    for (std::size_t index = 0; index < state.source.extensions_count; ++index) {
        const auto& extension = state.source.extensions[index];
        const std::string_view name = extension.name ? extension.name : "";
        const std::string_view data = extension.data ? extension.data : "";
        if (name == "KHR_lightmap") {
            const auto map = import_lightmap(state.import_state, data);
            if (!map)
                return map.error();
            state.description.lightmap = map.value();
        }
    }
    return {};
}

[[nodiscard]] Result<MaterialId> store_material(MaterialBuildState& state)
{
    if (const auto lighting = apply_baked_lighting(state); !lighting)
        return lighting.error();
    state.description.double_sided = state.source.double_sided != 0;
    const Result<MaterialId> created =
        state.import_state.builder.create_material(state.description);
    if (!created) {
        return created.error();
    }
    if (!state.primitive_specific_fallback) {
        state.import_state.ids.material_cache[state.index] = created.value();
    }
    state.import_state.ids.materials[state.index].push_back(created.value());
    return created.value();
}

[[nodiscard]] std::string material_context(const cgltf_material& material, std::size_t index)
{
    return "material " +
           (material.name != nullptr ? std::string{material.name} : std::to_string(index));
}

[[nodiscard]] Result<MaterialId> build_material(MaterialBuildState& state)
{
    if (const Result<void> primary = apply_primary_material(state); !primary) {
        return primary.error();
    }

    apply_material_factors(state);
    if (const auto optics = apply_optical_material(state); !optics)
        return optics.error();
    if (const Result<void> textures = apply_auxiliary_textures(state); !textures) {
        return textures.error();
    }
    if (const Result<void> alpha = apply_alpha_mode(state); !alpha) {
        return alpha.error();
    }
    if (const Result<void> volume = apply_volume(state); !volume) {
        return volume.error();
    }
    if (!material_factors_are_finite(state.description)) {
        return Error{ErrorCode::scene_import_failed,
                     state.context + " contains a non-finite material factor"};
    }
    normalize_imported_base_color(state);
    return store_material(state);
}

[[nodiscard]] Result<MaterialId> material_for(ImportState& state, const cgltf_material* material,
                                              const TexcoordAvailability& available_texcoords)
{
    const cgltf_data& data = state.data;
    auto& materials = state.ids.material_cache;
    if (material == nullptr) {
        return default_material_for(state);
    }

    const std::size_t index = static_cast<std::size_t>(material - data.materials);
    if (index >= materials.size()) {
        return Error{ErrorCode::scene_import_failed,
                     "A glTF primitive references a material outside the material table"};
    }

    const std::string context = material_context(*material, index);
    Result<bool> primitive_specific =
        material_uses_unavailable_texcoord(*material, available_texcoords, context);
    if (!primitive_specific) {
        return primitive_specific.error();
    }
    if (materials[index].has_value() && !primitive_specific.value()) {
        return materials[index].value();
    }
    MaterialBuildState build{state,   *material, available_texcoords,       index,
                             context, {},        primitive_specific.value()};
    return build_material(build);
}

} // namespace elf3d::gltf::importer_detail
