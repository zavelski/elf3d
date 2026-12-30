#include "renderer_cache.hpp"
#include "renderer_detail.h"

#include <cmath>
#include <variant>

namespace elf3d::renderer {
namespace {
bool valid_color(Color4 color) noexcept
{
    const auto channel = [](float value) {
        return std::isfinite(value) && value >= 0 && value <= 1;
    };
    return channel(color.red) && channel(color.green) && channel(color.blue) &&
           channel(color.alpha);
}
Color4 identity_color(std::uint64_t identity) noexcept
{
    identity ^= identity >> 30;
    identity *= 0xbf58476d1ce4e5b9ULL;
    identity ^= identity >> 27;
    identity *= 0x94d049bb133111ebULL;
    identity ^= identity >> 31;
    const auto component = [](std::uint64_t bits) {
        return 0.18F + 0.55F * static_cast<float>(bits & 255U) / 255.0F;
    };
    return {component(identity), component(identity >> 8), component(identity >> 16), 1};
}
Color4 surface_color(const RenderItem& item, std::uint64_t canonical_mesh,
                     const graphics::DrawIndexedDescription& draw) noexcept
{
    switch (draw.style.surface.color_source) {
    case SurfaceColorSource::material_factor:
        return draw.base_color;
    case SurfaceColorSource::object:
        return identity_color(item.entity.debug_value());
    case SurfaceColorSource::mesh:
        return identity_color(canonical_mesh ? canonical_mesh : item.mesh.debug_value());
    case SurfaceColorSource::material:
        return identity_color(item.material_identity);
    default:
        return draw.style.surface.color;
    }
}
} // namespace
bool opaque_inspection(RenderShadingMode mode) noexcept
{
    return mode == RenderShadingMode::solid || mode == RenderShadingMode::wireframe ||
           mode == RenderShadingMode::normals || mode == RenderShadingMode::face_orientation ||
           mode == RenderShadingMode::uv_checker;
}
bool valid_checker(const CheckerStyleOptions& checker) noexcept
{
    return checker.coordinates <= CheckerCoordinates::base_color_mapping &&
           std::isfinite(checker.frequency) && checker.frequency >= .01F &&
           checker.frequency <= 4096 && valid_color(checker.light) && valid_color(checker.dark) &&
           valid_color(checker.missing);
}
bool unit_interval(float value) noexcept
{
    return std::isfinite(value) && value >= 0 && value <= 1;
}
bool valid_wireframe(const WireframeStyleOptions& wire) noexcept
{
    return valid_color(wire.color) && std::isfinite(wire.width_pixels) && wire.width_pixels > 0 &&
           wire.width_pixels <= 64 && unit_interval(wire.opacity) &&
           unit_interval(wire.hidden_opacity);
}
bool valid_render_style(const RenderStyleOptions& style) noexcept
{
    return style.surface.color_source <= SurfaceColorSource::material &&
           style.surface.normals <= SurfaceNormals::face && valid_color(style.surface.color) &&
           style.normal_space <= NormalSpace::view && valid_color(style.orientation.front) &&
           valid_color(style.orientation.back) && valid_checker(style.checker) &&
           valid_wireframe(style.wireframe);
}
bool valid_shading_mode(RenderShadingMode mode) noexcept
{
    switch (mode) {
    case RenderShadingMode::standard:
    case RenderShadingMode::unlit:
    case RenderShadingMode::solid:
    case RenderShadingMode::wireframe:
    case RenderShadingMode::uv_checker:
    case RenderShadingMode::face_orientation:
    case RenderShadingMode::normals:
    case RenderShadingMode::textured:
        return true;
    default:
        return false;
    }
}
bool valid_render_options(const ViewportRenderOptions& options) noexcept
{
    if (options.outline) {
        const auto& outline = *options.outline;
        const auto rgb = outline.linear_color;
        if (!(outline.width_pixels > 0 && outline.width_pixels <= 16) ||
            !valid_color({rgb.x, rgb.y, rgb.z, 1}) ||
            !std::visit([](auto id) { return id.is_valid(); }, outline.target) ||
            (outline.include_descendants && !std::holds_alternative<EntityId>(outline.target)))
            return false;
    }
    return valid_shading_mode(options.shading_mode) && valid_render_style(options.style);
}
ShaderPipelineKind render_pipeline_kind(const RenderRequest& request, bool extended,
                                        bool selection_edges) noexcept
{
    if (request.options.shading_mode == RenderShadingMode::wireframe)
        return ShaderPipelineKind::inspection_edges;
    if (request.options.shading_mode != RenderShadingMode::standard)
        return (request.options.style.wireframe.enabled || selection_edges)
                   ? ShaderPipelineKind::inspection_edges
                   : ShaderPipelineKind::inspection;
    if (request.options.style.wireframe.enabled)
        return extended ? ShaderPipelineKind::extended_edges : ShaderPipelineKind::core_edges;
    return extended ? ShaderPipelineKind::extended : ShaderPipelineKind::core;
}
void configure_inspection_draw(const RenderRequest& request, const RenderItem& item,
                               std::uint64_t canonical_mesh,
                               graphics::DrawIndexedDescription& draw) noexcept
{
    draw.shading_mode = request.options.shading_mode;
    draw.style = request.options.style;
    draw.inspection_color = draw.shading_mode == RenderShadingMode::wireframe
                                ? request.clear_color
                                : surface_color(item, canonical_mesh, draw);
    if (draw.shading_mode == RenderShadingMode::standard)
        return;
    if (opaque_inspection(draw.shading_mode))
        draw.alpha_mode = AlphaMode::opaque;
    draw.optical_queue = draw.alpha_mode == AlphaMode::blend;
    draw.transmission_factor = 0;
    if (draw.shading_mode == RenderShadingMode::face_orientation)
        draw.double_sided = true;
    if (draw.style.surface.camera_relative_light) {
        const auto& matrix = draw.view_matrix;
        const auto direction = draw.light_direction;
        draw.light_direction = {
            matrix[0] * direction.x + matrix[1] * direction.y + matrix[2] * direction.z,
            matrix[4] * direction.x + matrix[5] * direction.y + matrix[6] * direction.z,
            matrix[8] * direction.x + matrix[9] * direction.y + matrix[10] * direction.z};
    }
}
Result<void> Renderer::outline_surfaces(const scene::Storage& scene,
                                        const std::optional<ViewportOutline>& requested,
                                        std::span<const PreparedDraw> prepared,
                                        std::span<graphics::DrawIndexedDescription> descriptions,
                                        RenderStatistics& statistics)
{
    if (!requested)
        return {};
    const auto& outline = *requested;
    const auto* entity = std::get_if<EntityId>(&outline.target);
    std::optional<scene::VisibilityFilter> subtree;
    if (entity && outline.include_descendants) {
        auto filter = scene::make_visibility_filter(scene, *entity);
        if (!filter)
            return filter.error();
        subtree = std::move(filter).value();
    }

    // Mark only transient submissions, never the atlas cache or selection.
    bool outlined = false;
    for (std::size_t i = 0; i < prepared.size(); ++i) {
        const auto& draw = prepared[i];
        if (draw.matches(outline) ||
            (subtree && scene::entity_visible_in_filter(scene, *subtree, draw.entity))) {
            descriptions[i].outline_width_pixels = outline.width_pixels;
            descriptions[i].outline_color = outline.linear_color;
            ++statistics.draw_calls;
            outlined = true;
        }
    }
    if (outlined)
        ++statistics.render_passes;
    return {};
}
} // namespace elf3d::renderer
