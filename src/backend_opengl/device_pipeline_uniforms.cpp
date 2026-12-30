#include "device_pipeline_preparation.h"

#include <array>
#include <elf3d/core/assert.h>

namespace elf3d::backend::opengl::device_detail {
namespace {
struct UniformBinding {
    const char* name; // Immutable string literals consumed by the native C API.
    GLint UniformLocations::* location;
};
constexpr std::array<UniformBinding, 87> bindings{{
    {"u_wire_color", &UniformLocations::wire_color},
    {"u_wire_options", &UniformLocations::wire_options},
    {"u_wire_policy", &UniformLocations::wire_policy},
    {"u_checker_options", &UniformLocations::checker_options},
    {"u_checker_light", &UniformLocations::checker_light},
    {"u_checker_dark", &UniformLocations::checker_dark},
    {"u_checker_missing", &UniformLocations::checker_missing},
    {"u_texcoord_mask", &UniformLocations::texcoord_mask},
    {"u_front_face_color", &UniformLocations::front_face_color},
    {"u_back_face_color", &UniformLocations::back_face_color},
    {"u_normal_view_space", &UniformLocations::normal_view_space},
    {"u_inspection_mode", &UniformLocations::inspection_mode},
    {"u_inspection_material", &UniformLocations::inspection_material},
    {"u_inspection_color", &UniformLocations::inspection_color},
    {"u_face_normals", &UniformLocations::face_normals},
    {"u_model", &UniformLocations::model},
    {"u_view", &UniformLocations::view},
    {"u_projection", &UniformLocations::projection},
    {"u_normal_matrix", &UniformLocations::normal},
    {"u_vertex_layout", &UniformLocations::vertex_layout},
    {"u_orientation_sign", &UniformLocations::orientation_sign},
    {"u_base_color", &UniformLocations::base_color},
    {"u_camera_world_position", &UniformLocations::camera_world_position},
    {"u_light_direction", &UniformLocations::light_direction},
    {"u_light_color", &UniformLocations::light_color},
    {"u_ambient_intensity", &UniformLocations::ambient_intensity},
    {"u_diffuse_intensity", &UniformLocations::diffuse_intensity},
    {"u_environment_intensity", &UniformLocations::environment_intensity},
    {"u_environment_rotation", &UniformLocations::environment_rotation},
    {"u_metallic_factor", &UniformLocations::metallic_factor},
    {"u_roughness_factor", &UniformLocations::roughness_factor},
    {"u_emissive_factor", &UniformLocations::emissive_factor},
    {"u_occlusion_strength", &UniformLocations::occlusion_strength},
    {"u_lightmap_mode", &UniformLocations::lightmap_mode},
    {"u_lightmap_intensity", &UniformLocations::lightmap_intensity},
    {"u_normal_scale", &UniformLocations::normal_scale},
    {"u_ior", &UniformLocations::ior},
    {"u_specular_factor", &UniformLocations::specular_factor},
    {"u_specular_color_factor", &UniformLocations::specular_color_factor},
    {"u_highlight_color", &UniformLocations::highlight_color},
    {"u_highlight_strength", &UniformLocations::highlight_strength},
    {"u_has_base_color_texture", &UniformLocations::has_base_color_texture},
    {"u_has_metallic_roughness_texture", &UniformLocations::has_metallic_roughness_texture},
    {"u_has_normal_texture", &UniformLocations::has_normal_texture},
    {"u_has_occlusion_texture", &UniformLocations::has_occlusion_texture},
    {"u_has_emissive_texture", &UniformLocations::has_emissive_texture},
    {"u_base_color_texture", &UniformLocations::base_color_texture},
    {"u_metallic_roughness_texture", &UniformLocations::metallic_roughness_texture},
    {"u_normal_texture", &UniformLocations::normal_texture},
    {"u_occlusion_texture", &UniformLocations::occlusion_texture},
    {"u_emissive_texture", &UniformLocations::emissive_texture},
    {"u_diffuse_environment", &UniformLocations::diffuse_environment},
    {"u_specular_environment", &UniformLocations::specular_environment},
    {"u_environment_brdf_lut", &UniformLocations::environment_brdf_lut},
    {"u_texture_texcoord_sets[0]", &UniformLocations::texture_texcoord_sets},
    {"u_texture_offsets[0]", &UniformLocations::texture_offsets},
    {"u_texture_scales[0]", &UniformLocations::texture_scales},
    {"u_texture_rotations[0]", &UniformLocations::texture_rotations},
    {"u_alpha_mode", &UniformLocations::alpha_mode},
    {"u_alpha_cutoff", &UniformLocations::alpha_cutoff},
    {"u_unlit", &UniformLocations::unlit},
    {"u_clipping_section_plane_enabled", &UniformLocations::clipping_section_plane_enabled},
    {"u_clipping_section_plane_normal", &UniformLocations::clipping_section_plane_normal},
    {"u_clipping_section_plane_offset", &UniformLocations::clipping_section_plane_offset},
    {"u_clipping_retain_positive_half_space",
     &UniformLocations::clipping_retain_positive_half_space},
    {"u_clipping_box_count", &UniformLocations::clipping_box_count},
    {"u_clipping_box_minimums[0]", &UniformLocations::clipping_box_minimums},
    {"u_clipping_box_maximums[0]", &UniformLocations::clipping_box_maximums},
    {"u_transmission_factor", &UniformLocations::transmission_factor},
    {"u_camera_near_plane", &UniformLocations::camera_near_plane},
    {"u_thickness_factor", &UniformLocations::thickness_factor},
    {"u_attenuation_distance", &UniformLocations::attenuation_distance},
    {"u_attenuation_color", &UniformLocations::attenuation_color},
    {"u_clearcoat_factor", &UniformLocations::clearcoat_factor},
    {"u_clearcoat_roughness_factor", &UniformLocations::clearcoat_roughness_factor},
    {"u_clearcoat_normal_scale", &UniformLocations::clearcoat_normal_scale},
    {"u_clearcoat_uses_tangent_basis", &UniformLocations::clearcoat_uses_tangent_basis},
    {"u_has_extension_textures[0]", &UniformLocations::has_extension_textures},
    {"u_specular_texture", &UniformLocations::specular_texture},
    {"u_specular_color_texture", &UniformLocations::specular_color_texture},
    {"u_transmission_texture", &UniformLocations::transmission_texture},
    {"u_thickness_texture", &UniformLocations::thickness_texture},
    {"u_clearcoat_texture", &UniformLocations::clearcoat_texture},
    {"u_clearcoat_roughness_texture", &UniformLocations::clearcoat_roughness_texture},
    {"u_clearcoat_normal_texture", &UniformLocations::clearcoat_normal_texture},
    {"u_transmission_scene", &UniformLocations::transmission_scene},
    {"u_has_transmission_scene", &UniformLocations::has_transmission_scene},
}};
constexpr std::array<GLint UniformLocations::*, 16> samplers{
    &UniformLocations::base_color_texture,       &UniformLocations::metallic_roughness_texture,
    &UniformLocations::normal_texture,           &UniformLocations::occlusion_texture,
    &UniformLocations::emissive_texture,         &UniformLocations::diffuse_environment,
    &UniformLocations::specular_environment,     &UniformLocations::environment_brdf_lut,
    &UniformLocations::specular_texture,         &UniformLocations::specular_color_texture,
    &UniformLocations::transmission_texture,     &UniformLocations::thickness_texture,
    &UniformLocations::clearcoat_texture,        &UniformLocations::clearcoat_roughness_texture,
    &UniformLocations::clearcoat_normal_texture, &UniformLocations::transmission_scene,
};
} // namespace
std::size_t pipeline_uniform_count() noexcept
{
    return bindings.size();
}
void query_pipeline_uniform(GLuint program, UniformLocations& uniforms, std::size_t index) noexcept
{
    ELF3D_ASSERT(index < bindings.size());
    const auto& binding = bindings[index];
    uniforms.*(binding.location) = glGetUniformLocation(program, binding.name);
}
void set_pipeline_sampler(GLuint program, const UniformLocations& uniforms,
                          std::size_t index) noexcept
{
    // The closed sampler table contains sixteen entries, all representable as GLint.
    ELF3D_ASSERT(index < samplers.size());
    glProgramUniform1i(program, uniforms.*samplers[index], static_cast<GLint>(index));
}
void upload_indexed_frame_uniforms(const PipelineView& pipeline,
                                   const graphics::DrawIndexedDescription& description) noexcept
{
    const UniformLocations& uniforms = pipeline.uniforms;
    glUniformMatrix4fv(uniforms.view, 1, GL_FALSE, description.view_matrix.data());
    glUniformMatrix4fv(uniforms.projection, 1, GL_FALSE, description.projection_matrix.data());
    glUniform3f(uniforms.camera_world_position, description.camera_world_position.x,
                description.camera_world_position.y, description.camera_world_position.z);
    glUniform1f(uniforms.camera_near_plane, description.camera_near_plane);
    glUniform3f(uniforms.light_direction, description.light_direction.x,
                description.light_direction.y, description.light_direction.z);
    glUniform4f(uniforms.light_color, description.light_color.red, description.light_color.green,
                description.light_color.blue, description.light_color.alpha);
    glUniform1f(uniforms.ambient_intensity, description.ambient_intensity);
    glUniform1f(uniforms.diffuse_intensity, description.diffuse_intensity);
    if (!pipeline.environment_intensity->has_value() ||
        pipeline.environment_intensity->value() != description.environment_intensity) {
        glUniform1f(uniforms.environment_intensity, description.environment_intensity);
        *pipeline.environment_intensity = description.environment_intensity;
    }
    if (!pipeline.environment_rotation->has_value() ||
        pipeline.environment_rotation->value() != description.environment_rotation_radians) {
        glUniform1f(uniforms.environment_rotation, description.environment_rotation_radians);
        *pipeline.environment_rotation = description.environment_rotation_radians;
    }
}

void upload_texture_mapping_uniforms(const UniformLocations& uniforms,
                                     const graphics::DrawIndexedDescription& description) noexcept
{
    std::array<GLint, graphics::material_texture_count> texcoord_sets{};
    std::array<float, graphics::material_texture_count * 2> texture_offsets{};
    std::array<float, graphics::material_texture_count * 2> texture_scales{};
    std::array<float, graphics::material_texture_count> texture_rotations{};
    for (std::size_t index = 0; index < description.texture_mappings.size(); ++index) {
        const TextureMapping& mapping = description.texture_mappings[index];
        texcoord_sets[index] = static_cast<GLint>(mapping.texcoord_set);
        texture_offsets[index * 2] = mapping.transform.offset.x;
        texture_offsets[index * 2 + 1] = mapping.transform.offset.y;
        texture_scales[index * 2] = mapping.transform.scale.x;
        texture_scales[index * 2 + 1] = mapping.transform.scale.y;
        texture_rotations[index] = mapping.transform.rotation_radians;
    }
    const GLsizei material_count = uniforms.has_extension_textures >= 0 ? 12 : 5;
    glUniform1iv(uniforms.texture_texcoord_sets, material_count, texcoord_sets.data());
    glUniform2fv(uniforms.texture_offsets, material_count, texture_offsets.data());
    glUniform2fv(uniforms.texture_scales, material_count, texture_scales.data());
    glUniform1fv(uniforms.texture_rotations, material_count, texture_rotations.data());
}

void upload_indexed_clipping_uniforms(const UniformLocations& uniforms,
                                      const graphics::DrawIndexedDescription& description) noexcept
{
    glUniform1i(uniforms.clipping_section_plane_enabled,
                description.clipping_section_plane_enabled ? 1 : 0);
    glUniform3f(uniforms.clipping_section_plane_normal, description.clipping_section_plane_normal.x,
                description.clipping_section_plane_normal.y,
                description.clipping_section_plane_normal.z);
    glUniform1f(uniforms.clipping_section_plane_offset, description.clipping_section_plane_offset);
    glUniform1i(uniforms.clipping_retain_positive_half_space,
                description.clipping_retain_positive_half_space ? 1 : 0);
    const std::uint32_t box_count =
        std::min(description.clipping_box_count, maximum_clipping_boxes);
    std::array<float, maximum_clipping_boxes * 3> minimums{};
    std::array<float, maximum_clipping_boxes * 3> maximums{};
    for (std::uint32_t index = 0; index < box_count; ++index) {
        const Bounds3& box = description.clipping_boxes[index];
        const std::size_t base = static_cast<std::size_t>(index) * 3U;
        minimums[base] = box.minimum.x;
        minimums[base + 1U] = box.minimum.y;
        minimums[base + 2U] = box.minimum.z;
        maximums[base] = box.maximum.x;
        maximums[base + 1U] = box.maximum.y;
        maximums[base + 2U] = box.maximum.z;
    }
    glUniform1i(uniforms.clipping_box_count, static_cast<GLint>(box_count));
    glUniform3fv(uniforms.clipping_box_minimums, static_cast<GLsizei>(maximum_clipping_boxes),
                 minimums.data());
    glUniform3fv(uniforms.clipping_box_maximums, static_cast<GLsizei>(maximum_clipping_boxes),
                 maximums.data());
}

} // namespace elf3d::backend::opengl::device_detail
