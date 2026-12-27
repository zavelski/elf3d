#include <elf3d/model.h>

#include <model/document_storage.h>

#include <array>
#include <optional>

namespace elf3d::model::detail {

[[nodiscard]] bool valid_mapping(TextureMapping mapping) noexcept
{
    return mapping.texcoord_set < maximum_texture_coordinate_sets &&
           finite(mapping.transform.offset) && finite(mapping.transform.scale) &&
           finite(mapping.transform.rotation_radians);
}

[[nodiscard]] bool
valid_material_color_factors(const ModelMaterialDescription& description) noexcept
{
    return finite(description.base_color) && finite(description.emissive_factor) &&
           finite(description.specular_color_factor);
}

[[nodiscard]] bool
valid_material_scalar_factors(const ModelMaterialDescription& description) noexcept
{
    return finite(description.metallic_factor) && finite(description.roughness_factor) &&
           finite(description.alpha_cutoff) && finite(description.emissive_strength) &&
           finite(description.normal_scale) && finite(description.occlusion_strength) &&
           finite(description.ior) && finite(description.specular_factor);
}

[[nodiscard]] bool valid_volume_factors(const ModelVolumeDescription& volume) noexcept
{
    const auto in_unit_range = [](float value) noexcept {
        return finite(value) && value >= 0.0F && value <= 1.0F;
    };
    const bool valid_distance =
        !volume.attenuation_distance ||
        (finite(*volume.attenuation_distance) && *volume.attenuation_distance > 0.0F);
    return finite(volume.thickness_factor) && volume.thickness_factor >= 0.0F && valid_distance &&
           in_unit_range(volume.attenuation_color.x) && in_unit_range(volume.attenuation_color.y) &&
           in_unit_range(volume.attenuation_color.z);
}

[[nodiscard]] bool valid_transmission_factors(const ModelTransmissionDescription& value) noexcept
{
    return finite(value.factor) && value.factor >= 0 && value.factor <= 1;
}
[[nodiscard]] bool valid_clearcoat_factors(const ModelClearcoatDescription& value) noexcept
{
    return finite(value.factor) && value.factor >= 0 && value.factor <= 1 &&
           finite(value.roughness_factor) && value.roughness_factor >= 0 &&
           value.roughness_factor <= 1 && finite(value.normal_scale);
}

[[nodiscard]] bool valid_lightmap(const std::optional<ModelLightmapDescription>& map) noexcept
{
    return !map || (map->texture.is_valid() && finite(map->intensity) && map->intensity >= 0);
}

[[nodiscard]] bool valid_material_factors(const ModelMaterialDescription& description) noexcept
{
    return valid_lightmap(description.lightmap) && valid_material_color_factors(description) &&
           valid_material_scalar_factors(description) && valid_alpha(description.alpha_mode) &&
           (!description.volume || valid_volume_factors(*description.volume)) &&
           (!description.transmission || valid_transmission_factors(*description.transmission)) &&
           (!description.clearcoat || valid_clearcoat_factors(*description.clearcoat));
}

[[nodiscard]] bool valid_material_mappings(const ModelMaterialDescription& description) noexcept
{
    if (description.lightmap &&
        description.lightmap->texcoord_set >= maximum_texture_coordinate_sets)
        return false;
    const std::array<TextureMapping, material_texture_slot_count> mappings{
        description.base_color_texture_mapping,
        description.metallic_roughness_texture_mapping,
        description.normal_texture_mapping,
        description.occlusion_texture_mapping,
        description.emissive_texture_mapping,
        description.specular_texture_mapping,
        description.specular_color_texture_mapping,
        description.transmission ? description.transmission->texture_mapping : TextureMapping{},
        description.volume ? description.volume->thickness_texture_mapping : TextureMapping{},
        description.clearcoat ? description.clearcoat->texture_mapping : TextureMapping{},
        description.clearcoat ? description.clearcoat->roughness_texture_mapping : TextureMapping{},
        description.clearcoat ? description.clearcoat->normal_texture_mapping : TextureMapping{}};
    for (const auto mapping : mappings)
        if (!valid_mapping(mapping))
            return false;
    return true;
}

} // namespace elf3d::model::detail
