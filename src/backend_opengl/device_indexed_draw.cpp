#include <backend_opengl/backend_opengl.h>

#include <elf3d/clipping.h>
#include <elf3d/graphics.h>

#include <glad/gl.h>

#include "device_internal.hpp"
#include "device_occlusion.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <graphics/graphics.h>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

// Use the imported graphics types; global-fragment forward declarations create different types.
namespace elf3d::backend::opengl::device_detail {
[[nodiscard]] Result<RenderTargetView> render_target_view(graphics::RenderTarget& target) noexcept;
void mark_render_target_stale(graphics::RenderTarget& target) noexcept;
[[nodiscard]] Result<MeshView> mesh_view(graphics::StaticMesh& mesh) noexcept;
[[nodiscard]] Result<PipelineView> pipeline_view(graphics::GraphicsPipeline& pipeline) noexcept;
[[nodiscard]] Result<GLuint> texture_object(const graphics::Texture2D* texture) noexcept;
[[nodiscard]] Result<GLuint> texture_cube_object(const graphics::TextureCube* texture) noexcept;
} // namespace elf3d::backend::opengl::device_detail

namespace elf3d::backend::opengl::device_detail {
namespace {

struct IndexedDrawResources {
    RenderTargetView target;
    PipelineView pipeline;
    MeshView mesh;
    std::array<GLuint, graphics::material_texture_count> textures{};
    GLuint transmission_scene = 0;
};

struct EnvironmentDrawResources final {
    GLuint diffuse = 0;
    GLuint specular = 0;
    GLuint brdf_lut = 0;
};

enum class IndexedBlendMode { opaque, source_over, transmission };

struct IndexedBatchStateCache {
    std::optional<IndexedBlendMode> blend_mode;
    bool depth_mode_valid{false};
    bool hidden_depth{false};
    bool culling_valid{false};
    bool culling{false};
    bool front_face_valid{false};
    bool front_face_clockwise{false};
    bool vertex_array_valid{false};
    GLuint vertex_array{0};
    bool textures_valid{false};
    std::array<GLuint, graphics::material_texture_count> textures{};
    GLuint transmission_scene = 0;
};

[[nodiscard]] Result<GLuint>
transmission_object(std::span<graphics::Texture2D* const> textures) noexcept
{
    if (textures.size() > 1)
        return Error{ErrorCode::invalid_argument,
                     "Transmission sampling accepts at most one scene texture"};
    return texture_object(textures.empty() ? nullptr : textures.front());
}

[[nodiscard]] Result<IndexedDrawResources>
indexed_draw_resources(graphics::RenderTarget& target, graphics::GraphicsPipeline& pipeline,
                       graphics::StaticMesh& mesh,
                       const graphics::DrawIndexedDescription& description) noexcept
{
    if (description.textures.size() != graphics::material_texture_count) {
        return Error{ErrorCode::invalid_argument,
                     "Indexed drawing requires twelve ordered material texture observers"};
    }

    Result<RenderTargetView> target_result = render_target_view(target);
    if (!target_result) {
        return target_result.error();
    }

    Result<PipelineView> pipeline_result = pipeline_view(pipeline);
    if (!pipeline_result) {
        return pipeline_result.error();
    }

    Result<MeshView> mesh_result = mesh_view(mesh);
    if (!mesh_result) {
        return mesh_result.error();
    }

    IndexedDrawResources resources{target_result.value(), pipeline_result.value(),
                                   mesh_result.value()};
    for (std::size_t index = 0; index < resources.textures.size(); ++index) {
        Result<GLuint> texture_result = texture_object(description.textures[index]);
        if (!texture_result) {
            return texture_result.error();
        }
        resources.textures[index] = texture_result.value();
    }
    const auto snapshot = transmission_object(description.transmission_scene);
    if (!snapshot)
        return snapshot.error();
    resources.transmission_scene = snapshot.value();
    return resources;
}

void configure_indexed_pass_state(const IndexedDrawResources& resources) noexcept
{
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resources.target.framebuffer);
    glViewport(0, 0, static_cast<GLsizei>(resources.target.extent.width),
               static_cast<GLsizei>(resources.target.extent.height));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_CLAMP);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_PRIMITIVE_RESTART);
    glDisable(GL_RASTERIZER_DISCARD);
    glEnable(GL_DEPTH_TEST);
    glDepthRange(0.0, 1.0);
    glCullFace(GL_BACK);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(resources.pipeline.program);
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

void upload_base_material_uniforms(const UniformLocations& uniforms,
                                   const graphics::DrawIndexedDescription& description,
                                   const graphics::DrawIndexedDescription* previous) noexcept
{
    if (!previous || previous->base_color != description.base_color)
        glUniform4f(uniforms.base_color, description.base_color.red, description.base_color.green,
                    description.base_color.blue, description.base_color.alpha);
    if (!previous || previous->metallic_factor != description.metallic_factor)
        glUniform1f(uniforms.metallic_factor, description.metallic_factor);
    if (!previous || previous->roughness_factor != description.roughness_factor)
        glUniform1f(uniforms.roughness_factor, description.roughness_factor);
    if (!previous || previous->emissive_factor != description.emissive_factor)
        glUniform3f(uniforms.emissive_factor, description.emissive_factor.x,
                    description.emissive_factor.y, description.emissive_factor.z);
}

[[nodiscard]] GLint lightmap_mode(const graphics::DrawIndexedDescription& description) noexcept
{
    if (!description.lightmap_intensity)
        return 0;
    if (description.lightmap_mode == LightmapMode::baked_pbr)
        return 3;
    return description.lightmap_mode == LightmapMode::lightmap_only ? 2 : 1;
}

void upload_surface_material_uniforms(const UniformLocations& uniforms,
                                      const graphics::DrawIndexedDescription& description,
                                      const graphics::DrawIndexedDescription* previous) noexcept
{
    if (!previous || lightmap_mode(*previous) != lightmap_mode(description))
        glUniform1i(uniforms.lightmap_mode, lightmap_mode(description));
    if (!previous || previous->lightmap_intensity != description.lightmap_intensity)
        glUniform1f(uniforms.lightmap_intensity, description.lightmap_intensity.value_or(0.0F));
    if (!previous || previous->occlusion_strength != description.occlusion_strength)
        glUniform1f(uniforms.occlusion_strength, description.occlusion_strength);
    if (!previous || previous->normal_scale != description.normal_scale)
        glUniform1f(uniforms.normal_scale, description.normal_scale);
}

void upload_specular_material_uniforms(const UniformLocations& uniforms,
                                       const graphics::DrawIndexedDescription& description,
                                       const graphics::DrawIndexedDescription* previous) noexcept
{
    if (!previous || previous->ior != description.ior)
        glUniform1f(uniforms.ior, description.ior);
    if (!previous || previous->specular_factor != description.specular_factor)
        glUniform1f(uniforms.specular_factor, description.specular_factor);
    if (!previous || previous->specular_color_factor != description.specular_color_factor)
        glUniform3f(uniforms.specular_color_factor, description.specular_color_factor.x,
                    description.specular_color_factor.y, description.specular_color_factor.z);
}

void upload_volume_material_uniforms(const UniformLocations& uniforms,
                                     const graphics::DrawIndexedDescription& description,
                                     const graphics::DrawIndexedDescription* previous) noexcept
{
    if (!previous || previous->transmission_factor != description.transmission_factor)
        glUniform1f(uniforms.transmission_factor, description.transmission_factor);
    if (!previous || previous->thickness_factor != description.thickness_factor)
        glUniform1f(uniforms.thickness_factor, description.thickness_factor);
    if (!previous || previous->attenuation_distance != description.attenuation_distance)
        glUniform1f(uniforms.attenuation_distance, description.attenuation_distance);
    if (!previous || previous->attenuation_color != description.attenuation_color)
        glUniform3f(uniforms.attenuation_color, description.attenuation_color.x,
                    description.attenuation_color.y, description.attenuation_color.z);
}

void upload_clearcoat_material_uniforms(const UniformLocations& uniforms,
                                        const graphics::DrawIndexedDescription& description,
                                        const graphics::DrawIndexedDescription* previous) noexcept
{
    if (!previous || previous->clearcoat_factor != description.clearcoat_factor)
        glUniform1f(uniforms.clearcoat_factor, description.clearcoat_factor);
    if (!previous || previous->clearcoat_roughness_factor != description.clearcoat_roughness_factor)
        glUniform1f(uniforms.clearcoat_roughness_factor, description.clearcoat_roughness_factor);
    if (!previous || previous->clearcoat_normal_scale != description.clearcoat_normal_scale)
        glUniform1f(uniforms.clearcoat_normal_scale, description.clearcoat_normal_scale);
    if (!previous ||
        previous->clearcoat_uses_tangent_basis != description.clearcoat_uses_tangent_basis)
        glUniform1i(uniforms.clearcoat_uses_tangent_basis,
                    description.clearcoat_uses_tangent_basis ? 1 : 0);
}

void upload_coverage_material_uniforms(const UniformLocations& uniforms,
                                       const graphics::DrawIndexedDescription& description,
                                       const graphics::DrawIndexedDescription* previous) noexcept
{
    if (!previous || previous->alpha_mode != description.alpha_mode)
        glUniform1i(uniforms.alpha_mode, static_cast<GLint>(description.alpha_mode));
    if (!previous || previous->alpha_cutoff != description.alpha_cutoff)
        glUniform1f(uniforms.alpha_cutoff, description.alpha_cutoff);
    if (!previous || previous->unlit != description.unlit)
        glUniform1i(uniforms.unlit, description.unlit ? 1 : 0);
}
void upload_checker_uniforms(const UniformLocations& uniforms,
                             const graphics::DrawIndexedDescription& draw) noexcept
{
    const auto& checker = draw.style.checker;
    glUniform3f(uniforms.checker_options, static_cast<float>(checker.coordinates),
                checker.frequency, checker.axes ? 1.F : 0.F);
    glUniform1i(uniforms.texcoord_mask, static_cast<GLint>(draw.texcoord_mask));
    glUniform4f(uniforms.checker_light, checker.light.red, checker.light.green, checker.light.blue,
                1);
    glUniform4f(uniforms.checker_dark, checker.dark.red, checker.dark.green, checker.dark.blue, 1);
    glUniform4f(uniforms.checker_missing, checker.missing.red, checker.missing.green,
                checker.missing.blue, 1);
}
void upload_edge_uniforms(const UniformLocations& uniforms,
                          const graphics::DrawIndexedDescription& description) noexcept
{
    if (uniforms.wire_options < 0)
        return;
    const auto& wire = description.style.wireframe;
    const bool overlay = wire.enabled || description.shading_mode == RenderShadingMode::wireframe;
    glUniform2f(uniforms.wire_policy, wire.density_fading ? 1.F : 0.F, overlay ? 1.F : 0.F);
    glUniform4f(uniforms.wire_color, wire.color.red, wire.color.green, wire.color.blue,
                wire.color.alpha);
    glUniform4f(uniforms.wire_options, wire.width_pixels, wire.opacity, wire.hidden_opacity,
                description.hidden_edge_pass ? 1.F : 0.F);
}
void upload_inspection_uniforms(const UniformLocations& uniforms,
                                const graphics::DrawIndexedDescription& description) noexcept
{
    if (uniforms.inspection_color >= 0) {
        upload_checker_uniforms(uniforms, description);
        const auto& orientation = description.style.orientation;
        glUniform4f(uniforms.front_face_color, orientation.front.red, orientation.front.green,
                    orientation.front.blue, 1);
        glUniform4f(uniforms.back_face_color, orientation.back.red, orientation.back.green,
                    orientation.back.blue, 1);
        glUniform1i(uniforms.normal_view_space,
                    description.style.normal_space == NormalSpace::view);
        glUniform1i(uniforms.inspection_mode, static_cast<GLint>(description.shading_mode));
        const auto material = description.style.material;
        glUniform3f(uniforms.inspection_material, material.textures ? 1.F : 0.F,
                    material.vertex_colors ? 1.F : 0.F, material.normal_mapping ? 1.F : 0.F);
        const auto color = description.inspection_color;
        glUniform4f(uniforms.inspection_color, color.red, color.green, color.blue, color.alpha);
        glUniform1i(uniforms.face_normals,
                    description.style.surface.normals == SurfaceNormals::face ? 1 : 0);
    }
}

void upload_indexed_item_uniforms(const UniformLocations& uniforms,
                                  const graphics::DrawIndexedDescription& description,
                                  const IndexedDrawResources& resources,
                                  const graphics::DrawIndexedDescription* previous) noexcept
{
    glUniformMatrix4fv(uniforms.model, 1, GL_FALSE, description.model_matrix.data());
    glUniformMatrix3fv(uniforms.normal, 1, GL_FALSE, description.normal_matrix.data());
    glUniform1i(uniforms.vertex_layout, static_cast<GLint>(resources.mesh.vertex_layout));
    glUniform1f(uniforms.orientation_sign, description.front_face_clockwise ? -1.0F : 1.0F);
    glUniform4f(uniforms.highlight_color, description.highlight_color.red,
                description.highlight_color.green, description.highlight_color.blue,
                description.highlight_color.alpha);
    glUniform1f(uniforms.highlight_strength, description.highlight_strength);
    upload_inspection_uniforms(uniforms, description);
    upload_edge_uniforms(uniforms, description);
    upload_base_material_uniforms(uniforms, description, previous);
    upload_surface_material_uniforms(uniforms, description, previous);
    upload_specular_material_uniforms(uniforms, description, previous);
    upload_volume_material_uniforms(uniforms, description, previous);
    upload_clearcoat_material_uniforms(uniforms, description, previous);
    upload_coverage_material_uniforms(uniforms, description, previous);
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

[[nodiscard]] Result<EnvironmentDrawResources>
environment_draw_resources(const graphics::DrawIndexedDescription& description) noexcept
{
    graphics::TextureCube* diffuse_resource = description.environment_cubemaps.size() > 0U
                                                  ? description.environment_cubemaps[0]
                                                  : nullptr;
    Result<GLuint> diffuse = texture_cube_object(diffuse_resource);
    if (!diffuse) {
        return diffuse.error();
    }
    graphics::TextureCube* specular_resource = description.environment_cubemaps.size() > 1U
                                                   ? description.environment_cubemaps[1]
                                                   : nullptr;
    Result<GLuint> specular = texture_cube_object(specular_resource);
    if (!specular) {
        return specular.error();
    }
    graphics::Texture2D* brdf_resource =
        description.environment_luts.empty() ? nullptr : description.environment_luts.front();
    Result<GLuint> brdf_lut = texture_object(brdf_resource);
    if (!brdf_lut) {
        return brdf_lut.error();
    }
    return EnvironmentDrawResources{diffuse.value(), specular.value(), brdf_lut.value()};
}

void bind_environment_textures(const EnvironmentDrawResources& resources) noexcept
{
    glActiveTexture(GL_TEXTURE5);
    glBindTexture(GL_TEXTURE_CUBE_MAP, resources.diffuse);
    glActiveTexture(GL_TEXTURE6);
    glBindTexture(GL_TEXTURE_CUBE_MAP, resources.specular);
    glActiveTexture(GL_TEXTURE7);
    glBindTexture(GL_TEXTURE_2D, resources.brdf_lut);
}

void set_capability(GLenum capability, bool enabled) noexcept
{
    if (enabled) {
        glEnable(capability);
    } else {
        glDisable(capability);
    }
}

void configure_indexed_blending(IndexedBlendMode mode, IndexedBatchStateCache& cache) noexcept
{
    if (cache.blend_mode == mode)
        return;
    const bool blending = mode != IndexedBlendMode::opaque;
    set_capability(GL_BLEND, blending);
    glDepthMask(blending ? GL_FALSE : GL_TRUE);
    if (mode == IndexedBlendMode::transmission)
        glBlendFuncSeparate(GL_ONE, GL_SRC1_COLOR, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    else if (blending)
        glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    cache.blend_mode = mode;
}

void configure_indexed_culling(bool culling, IndexedBatchStateCache& cache) noexcept
{
    if (!cache.culling_valid || cache.culling != culling) {
        set_capability(GL_CULL_FACE, culling);
        cache.culling_valid = true;
        cache.culling = culling;
    }
}

void configure_indexed_front_face(bool clockwise, IndexedBatchStateCache& cache) noexcept
{
    if (!cache.front_face_valid || cache.front_face_clockwise != clockwise) {
        glFrontFace(clockwise ? GL_CW : GL_CCW);
        cache.front_face_valid = true;
        cache.front_face_clockwise = clockwise;
    }
}

void configure_indexed_vertex_array(GLuint vertex_array, IndexedBatchStateCache& cache) noexcept
{
    if (!cache.vertex_array_valid || cache.vertex_array != vertex_array) {
        glBindVertexArray(vertex_array);
        cache.vertex_array_valid = true;
        cache.vertex_array = vertex_array;
    }
}

void configure_indexed_depth(bool hidden, DepthRasterState depth,
                             IndexedBatchStateCache& cache) noexcept
{
    if (!cache.depth_mode_valid || cache.hidden_depth != hidden) {
        glDepthFunc(hidden != depth.reversed() ? GL_GREATER : GL_LESS);
        cache.depth_mode_valid = true;
        cache.hidden_depth = hidden;
    }
}
void configure_indexed_item_state(const IndexedDrawResources& resources,
                                  const graphics::DrawIndexedDescription& description,
                                  IndexedBatchStateCache& cache) noexcept
{
    const bool optical_blending = resources.pipeline.uniforms.transmission_factor >= 0 &&
                                  description.transmission_factor > 0 && !description.unlit &&
                                  !description.hidden_edge_pass;
    auto blend_mode = IndexedBlendMode::opaque;
    if (optical_blending)
        blend_mode = IndexedBlendMode::transmission;
    else if (description.optical_queue || description.alpha_mode == AlphaMode::blend ||
             description.hidden_edge_pass)
        blend_mode = IndexedBlendMode::source_over;
    configure_indexed_blending(blend_mode, cache);
    configure_indexed_depth(description.hidden_edge_pass, resources.target.depth, cache);
    configure_indexed_culling(!description.double_sided, cache);
    configure_indexed_front_face(description.front_face_clockwise, cache);
    configure_indexed_vertex_array(resources.mesh.vertex_array, cache);
}

void bind_extension_textures(const IndexedDrawResources& resources, IndexedBatchStateCache& cache,
                             bool extension_changed) noexcept
{
    const auto& uniforms = resources.pipeline.uniforms;
    if (extension_changed) {
        std::array<GLint, 7> present{};
        for (std::size_t i = 0; i < present.size(); ++i)
            present[i] = resources.textures[i + 5] != 0 ? 1 : 0;
        glUniform1iv(uniforms.has_extension_textures, 7, present.data());
    }
    if (!cache.textures_valid || cache.transmission_scene != resources.transmission_scene) {
        glActiveTexture(GL_TEXTURE15);
        glBindTexture(GL_TEXTURE_2D, resources.transmission_scene);
        glUniform1i(uniforms.has_transmission_scene, resources.transmission_scene != 0 ? 1 : 0);
        cache.transmission_scene = resources.transmission_scene;
    }
    cache.textures_valid = true;
}
void bind_material_textures(const IndexedDrawResources& resources,
                            IndexedBatchStateCache& cache) noexcept
{
    constexpr std::array<GLenum, graphics::material_texture_count> texture_units{
        GL_TEXTURE0, GL_TEXTURE1,  GL_TEXTURE2,  GL_TEXTURE3,  GL_TEXTURE4,  GL_TEXTURE8,
        GL_TEXTURE9, GL_TEXTURE10, GL_TEXTURE11, GL_TEXTURE12, GL_TEXTURE13, GL_TEXTURE14};
    const auto& uniforms = resources.pipeline.uniforms;
    const std::array<GLint, 5> presence_locations{
        uniforms.has_base_color_texture, uniforms.has_metallic_roughness_texture,
        uniforms.has_normal_texture, uniforms.has_occlusion_texture, uniforms.has_emissive_texture};
    bool extension_changed = !cache.textures_valid;
    for (std::size_t index = 0; index < resources.textures.size(); ++index) {
        if (!cache.textures_valid || cache.textures[index] != resources.textures[index]) {
            glActiveTexture(texture_units[index]);
            glBindTexture(GL_TEXTURE_2D, resources.textures[index]);
            cache.textures[index] = resources.textures[index];
            if (index < presence_locations.size())
                glUniform1i(presence_locations[index], resources.textures[index] != 0 ? 1 : 0);
            else
                extension_changed = true;
        }
    }
    bind_extension_textures(resources, cache, extension_changed);
}

void submit_indexed_draw(const IndexedDrawResources& resources,
                         const graphics::DrawIndexedDescription& description,
                         IndexedBatchStateCache& cache,
                         const graphics::DrawIndexedDescription* previous) noexcept
{
    configure_indexed_item_state(resources, description, cache);
    upload_indexed_item_uniforms(resources.pipeline.uniforms, description, resources, previous);
    if (!previous || previous->texture_mappings != description.texture_mappings)
        upload_texture_mapping_uniforms(resources.pipeline.uniforms, description);
    bind_material_textures(resources, cache);
    glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(resources.mesh.index_count), GL_UNSIGNED_INT,
                   nullptr);
}

[[nodiscard]] Result<IndexedDrawResources>
batch_item_resources(const RenderTargetView& target, const PipelineView& pipeline,
                     graphics::StaticMesh* mesh,
                     const graphics::DrawIndexedDescription& description) noexcept
{
    if (mesh == nullptr || description.textures.size() != graphics::material_texture_count) {
        return Error{ErrorCode::invalid_argument,
                     "Indexed draw batches require a mesh and twelve ordered textures per item"};
    }

    Result<MeshView> mesh_result = mesh_view(*mesh);
    if (!mesh_result) {
        return mesh_result.error();
    }
    IndexedDrawResources resources{target, pipeline, mesh_result.value()};
    for (std::size_t index = 0; index < resources.textures.size(); ++index) {
        Result<GLuint> texture_result = texture_object(description.textures[index]);
        if (!texture_result) {
            return texture_result.error();
        }
        resources.textures[index] = texture_result.value();
    }
    const auto snapshot = transmission_object(description.transmission_scene);
    if (!snapshot)
        return snapshot.error();
    resources.transmission_scene = snapshot.value();
    return resources;
}

[[nodiscard]] Result<void> submit_indexed_batch_items(
    const IndexedDrawResources& batch, std::span<graphics::StaticMesh* const> meshes,
    std::span<const graphics::DrawIndexedDescription> descriptions,
    graphics::RenderTarget& render_target, std::optional<std::size_t> capture_scene_before) noexcept
{
    IndexedBatchStateCache cache;
    const graphics::DrawIndexedDescription* previous = nullptr;

    for (std::size_t index = 0; index < meshes.size(); ++index) {
        if (capture_scene_before && index == *capture_scene_before) {
            auto copied = render_target.capture_transmission_scene();
            if (!copied)
                return copied.error();
        }
        Result<IndexedDrawResources> resources =
            batch_item_resources(batch.target, batch.pipeline, meshes[index], descriptions[index]);
        if (!resources) {
            return resources.error();
        }
        if (resources.value().mesh.index_count != 0) {
            submit_indexed_draw(resources.value(), descriptions[index], cache, previous);
            previous = &descriptions[index];
        }
    }
    return {};
}

[[nodiscard]] Result<void>
validate_batch_counts(std::size_t mesh_count, std::size_t description_count,
                      std::optional<std::size_t> capture_scene_before) noexcept
{
    if (mesh_count != description_count) {
        return Error{ErrorCode::invalid_argument,
                     "Indexed draw batch meshes and descriptions must have equal counts"};
    }
    if (capture_scene_before && *capture_scene_before >= mesh_count) {
        return Error{ErrorCode::invalid_argument,
                     "Transmission capture index is outside the draw batch"};
    }
    return {};
}

} // namespace

Result<void> draw_indexed(graphics::RenderTarget& target, graphics::GraphicsPipeline& pipeline,
                          graphics::StaticMesh& mesh,
                          const graphics::DrawIndexedDescription& description) noexcept
{
    Result<IndexedDrawResources> resources_result =
        indexed_draw_resources(target, pipeline, mesh, description);
    if (!resources_result) {
        return resources_result.error();
    }

    const IndexedDrawResources& resources = resources_result.value();
    if (!resources.target.valid || resources.mesh.index_count == 0) {
        return {};
    }

    RenderStateGuard state_guard;
    state_guard.configure_clip_space(resources.target.depth);
    configure_indexed_pass_state(resources);
    Result<EnvironmentDrawResources> environment = environment_draw_resources(description);
    if (!environment) {
        return environment.error();
    }

    upload_indexed_frame_uniforms(resources.pipeline, description);
    upload_indexed_clipping_uniforms(resources.pipeline.uniforms, description);
    if (environment.value().specular != 0)
        state_guard.enable_seamless_cube_map();
    bind_environment_textures(environment.value());
    IndexedBatchStateCache cache;
    submit_indexed_draw(resources, description, cache, nullptr);

    if (glGetError() != GL_NO_ERROR) {
        return Error{ErrorCode::draw_submission_failed,
                     "OpenGL reported an error while submitting an indexed draw"};
    }

    mark_render_target_stale(target);
    return {};
}

namespace {
[[nodiscard]] Result<void> submit_surfaces(graphics::RenderTarget& target, RenderTargetView view,
                                           graphics::GraphicsPipeline& pipeline,
                                           const graphics::IndexedBatch& batch)
{
    const auto selected = pipeline_view(pipeline);
    if (!selected)
        return selected.error();
    const IndexedDrawResources resources{view, selected.value(), {}};
    configure_indexed_pass_state(resources);
    if (batch.occlusion_count) {
        // A zero view depth identifies the background. Diffuse is only read at valid depths.
        constexpr std::array<GLfloat, 4> zero{};
        glClearBufferfv(GL_COLOR, 2, zero.data());
    }
    upload_indexed_frame_uniforms(selected.value(), batch.descriptions.front());
    upload_indexed_clipping_uniforms(selected.value().uniforms, batch.descriptions.front());
    return submit_indexed_batch_items(resources, batch.meshes, batch.descriptions, target,
                                      batch.capture_scene_before);
}

[[nodiscard]] Result<void> submit_occluded_batch(graphics::RenderTarget& target,
                                                 RenderTargetView view,
                                                 graphics::GraphicsPipeline& pipeline,
                                                 const graphics::IndexedBatch& batch,
                                                 graphics::GraphicsPipeline* optical)
{
    const auto count = batch.occlusion_count;
    if (count > batch.meshes.size() || (count < batch.meshes.size() && !optical) ||
        (batch.capture_scene_before && *batch.capture_scene_before < count))
        return Error{ErrorCode::invalid_argument, "Invalid SSAO surface batch split"};
    const auto framebuffer = prepare_occlusion_target(target);
    if (!framebuffer)
        return framebuffer.error();
    auto mrt = view;
    mrt.framebuffer = framebuffer.value();
    const auto opaque = submit_surfaces(target, mrt, pipeline,
                                        {batch.meshes.first(count),
                                         batch.descriptions.first(count),
                                         {},
                                         count,
                                         batch.occlusion_strength});
    if (!opaque)
        return opaque.error();
    const auto& projection = batch.descriptions.front().projection_matrix;
    apply_occlusion(target, {projection[0], projection[5]}, batch.occlusion_strength);
    if (count == batch.meshes.size())
        return {};

    auto copy = batch.capture_scene_before;
    if (copy)
        *copy -= count;
    return submit_surfaces(target, view, *optical,
                           {batch.meshes.subspan(count), batch.descriptions.subspan(count), copy});
}
} // namespace

Result<void> draw_indexed_batch(graphics::RenderTarget& target,
                                graphics::GraphicsPipeline& pipeline,
                                const graphics::IndexedBatch& batch,
                                graphics::GraphicsPipeline* optical) noexcept
{
    const auto view = render_target_view(target);
    if (!view)
        return view.error();
    const auto validation = validate_batch_counts(batch.meshes.size(), batch.descriptions.size(),
                                                  batch.capture_scene_before);
    if (!validation)
        return validation.error();
    if (!view.value().valid || batch.meshes.empty())
        return {};

    RenderStateGuard state_guard;
    state_guard.configure_clip_space(view.value().depth);
    const auto environment = environment_draw_resources(batch.descriptions.front());
    if (!environment)
        return environment.error();
    if (environment.value().specular != 0)
        state_guard.enable_seamless_cube_map();
    bind_environment_textures(environment.value());
    const auto submitted =
        batch.occlusion_count
            ? submit_occluded_batch(target, view.value(), pipeline, batch, optical)
            : submit_surfaces(target, view.value(), pipeline, batch);
    if (!submitted)
        return submitted.error();
    if (glGetError() != GL_NO_ERROR)
        return Error{ErrorCode::draw_submission_failed,
                     "OpenGL reported an error while submitting an indexed draw batch"};
    mark_render_target_stale(target);
    return {};
}

} // namespace elf3d::backend::opengl::device_detail
