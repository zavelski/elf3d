#pragma once

#include <cstddef>
#include <elf3d/model_types.h>
#include <string>

#include <renderer/renderer.h>

namespace elf3d::renderer {
// Normal remains available for Textured inspection.
[[nodiscard]] inline bool baked_texture_slot(std::size_t index) noexcept
{
    const auto slot = static_cast<MaterialTextureSlot>(index);
    return slot == MaterialTextureSlot::base_color || slot == MaterialTextureSlot::normal ||
           slot == MaterialTextureSlot::occlusion;
}

[[nodiscard]] bool active_material_texture(std::size_t index,
                                           const scene::RuntimeMaterialView& material,
                                           bool standard_lit) noexcept;

[[nodiscard]] std::string_view main_vertex_shader_source() noexcept;
[[nodiscard]] std::string_view main_fragment_shader_source() noexcept;
[[nodiscard]] std::string inspection_fragment_shader_source();
[[nodiscard]] std::string_view triangle_geometry_shader_source() noexcept;
[[nodiscard]] std::string triangle_edge_fragment_source(std::string source);
[[nodiscard]] ShaderPipelineKind render_pipeline_kind(const RenderRequest& request, bool extended,
                                                      bool selection_edges) noexcept;
[[nodiscard]] bool opaque_inspection(RenderShadingMode mode) noexcept;
void configure_lightmap_draw(const EnvironmentLighting& lighting, float authored_scale,
                             graphics::DrawIndexedDescription& draw) noexcept;
void configure_inspection_draw(const RenderRequest& request, const RenderItem& item,
                               std::uint64_t canonical_mesh,
                               graphics::DrawIndexedDescription& draw) noexcept;

[[nodiscard]] graphics::TextureAddressMode
runtime_address_mode(scene::RuntimeTextureWrap wrap) noexcept;
[[nodiscard]] graphics::TextureFilterMode
runtime_filter_mode(scene::RuntimeTextureFilter filter) noexcept;
[[nodiscard]] AlphaMode runtime_alpha_mode(scene::RuntimeAlphaMode mode) noexcept;
[[nodiscard]] MaterialDescription
runtime_material_description(const scene::RuntimeMaterialView& source) noexcept;

} // namespace elf3d::renderer
