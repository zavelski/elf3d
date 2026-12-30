#pragma once

#include <elf3d/clipping.h>
#include <elf3d/graphics.h>
#include <elf3d/graphics_preparation.h>
#include <elf3d/model_types.h>
#include <elf3d/rendering.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace elf3d::graphics {
enum class VertexLayout {
    position_normal_float3,
    position_normal_float3_texcoord_float2,
    position_normal_float3_texcoord2_float2_color_float4,
    position_normal_float3_texcoord2_float2_color_float4_tangent_float4,
};

struct GraphicsPipelineDescription {
    std::string_view vertex_shader_source;
    std::string_view fragment_shader_source;
    VertexLayout vertex_layout = VertexLayout::position_normal_float3;
    std::optional<ShaderPipelineKind> shader_family;
    std::string_view geometry_shader_source;
};

class StaticMesh;
class Texture2D;
class TextureCube;
inline constexpr std::size_t material_texture_count = material_texture_slot_count;
enum class TextureAddressMode {
    repeat,
    mirrored_repeat,
    clamp_to_edge,
};

struct DrawIndexedDescription {
    std::array<float, 16> model_matrix{};
    std::array<float, 16> view_matrix{};
    std::array<float, 16> projection_matrix{};
    std::array<float, 9> normal_matrix{};
    Color4 base_color;
    Float3 camera_world_position;
    float camera_near_plane = 0.0F;
    Float3 light_direction;
    Color4 light_color;
    float ambient_intensity = 0.0F;
    float diffuse_intensity = 0.0F;
    float metallic_factor = 1.0F;
    float roughness_factor = 1.0F;
    Float3 emissive_factor;
    std::optional<float> lightmap_intensity;
    LightmapMode lightmap_mode = LightmapMode::realtime;
    float occlusion_strength = 1.0F;
    float normal_scale = 1.0F;
    float ior = 1.5F;
    float specular_factor = 1.0F;
    float transmission_factor = 0.0F;
    float thickness_factor = 0.0F;
    float attenuation_distance = 0.0F; // Zero means infinite distance.
    Float3 attenuation_color{1.0F, 1.0F, 1.0F};
    float clearcoat_factor = 0.0F;
    float clearcoat_roughness_factor = 0.0F;
    float clearcoat_normal_scale = 1.0F;
    bool clearcoat_uses_tangent_basis = false;
    bool optical_queue = false;
    std::span<Texture2D* const> transmission_scene; // At most one, borrowed during the draw.
    Float3 specular_color_factor{1.0F, 1.0F, 1.0F};
    Color4 highlight_color{1.0F, 0.55F, 0.05F, 1.0F};
    float highlight_strength = 0.0F;
    float outline_width_pixels = 0;
    Float3 outline_color;
    // Temporary observers in MaterialTextureSlot order.
    std::span<Texture2D* const> textures;
    std::span<TextureCube* const> environment_cubemaps;
    std::span<Texture2D* const> environment_luts;
    float environment_intensity = 0.0F;
    float environment_rotation_radians = 0.0F;
    std::array<TextureMapping, material_texture_count> texture_mappings{};
    AlphaMode alpha_mode = AlphaMode::opaque;
    float alpha_cutoff = 0.5F;
    bool unlit = false;
    bool double_sided = false;
    bool front_face_clockwise = false;
    bool clipping_section_plane_enabled = false;
    Float3 clipping_section_plane_normal{0.0F, 1.0F, 0.0F};
    float clipping_section_plane_offset = 0.0F;
    bool clipping_retain_positive_half_space = true;
    std::array<Bounds3, maximum_clipping_boxes> clipping_boxes{};
    std::uint32_t clipping_box_count = 0;
    RenderShadingMode shading_mode = RenderShadingMode::standard;
    RenderStyleOptions style;
    Color4 inspection_color;
    std::uint32_t texcoord_mask = 0;
    bool hidden_edge_pass = false;
};

struct PickingDrawDescription {
    std::array<float, 16> model_matrix{};
    std::array<float, 16> view_matrix{};
    std::array<float, 16> projection_matrix{};
    std::uint32_t object_id = 0;
    std::uint32_t primitive_index = 0;
    bool double_sided = false;
    bool front_face_clockwise = false;
    bool clipping_section_plane_enabled = false;
    Float3 clipping_section_plane_normal{0.0F, 1.0F, 0.0F};
    float clipping_section_plane_offset = 0.0F;
    bool clipping_retain_positive_half_space = true;
    std::array<Bounds3, maximum_clipping_boxes> clipping_boxes{};
    std::uint32_t clipping_box_count = 0;
};

struct PickingPixel {
    std::uint32_t object_id = 0;
    std::uint32_t primitive_index = 0;
    std::uint32_t triangle_index = 0;
    float depth = 1.0F;
};

struct DrawOverlayDescription {
    std::array<float, 16> view_matrix{};
    std::array<float, 16> projection_matrix{};
    std::span<const OverlayLineSegment> lines;
    std::span<const OverlayPointMarker> markers;
};

// Borrowed for one synchronous submission. An opaque prefix can use its own
// shader. Positive AO strength additionally requests MRT and the AO composite
// before the sorted optical suffix and its snapshot.
struct IndexedBatch {
    std::span<StaticMesh* const> meshes;
    std::span<const DrawIndexedDescription> descriptions;
    std::optional<std::size_t> capture_scene_before;
    std::size_t opaque_count = 0;
    float occlusion_strength = 0;
};
} // namespace elf3d::graphics
