#include "viewer_document_browser_ui.hpp"
#include "viewer_viewport.hpp"

#include <algorithm>
#include <cmath>

namespace elf3d::viewer {
namespace {
constexpr double dwell = 0.20;

bool hover_allowed(const ViewerFrameContext& state, const ToolCoordinator& tools)
{
    const auto& input = state.interaction;
    return state.rendering.presentation == ViewerViewPresentation::live &&
           input.application_focused && !input.navigation_active &&
           tools.active_tool() == ViewerTool::selection && !ImGui::IsAnyMouseDown() &&
           !ImGui::IsAnyItemActive() &&
           !ImGui::IsPopupOpen(nullptr,
                               ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel) &&
           ImGui::GetIO().MouseWheel == 0 && ImGui::GetIO().MouseWheelH == 0;
}

std::optional<ViewportOutline> row_outline(const Scene& scene, const BrowserRow& row)
{
    if (!row.key)
        return {};
    if (const auto* mesh = std::get_if<MeshId>(&*row.key))
        return ViewportOutline{*mesh};
    if (const auto* primitive = std::get_if<PrimitiveId>(&*row.key))
        return ViewportOutline{*primitive};
    if (const auto* node = std::get_if<NodeId>(&*row.key)) {
        const auto id = scene.entity_for_document_node(*node);
        if (!id || !id.value())
            return {};
        return ViewportOutline{*id.value(), row.expandable};
    }
    return ViewportOutline{browser_row_id<EntityId>(row), row.expandable};
}

void trace_hit(LinkedHover& hover, const Scene& scene, const DocumentBrowserState& browser,
               const PickHit& hit)
{
    hover.outline = ViewportOutline{hit.entity};
    if (const auto name = scene.entity_name(hit.entity); name)
        hover.label = name.value();
    std::optional<EntityId> id = hit.entity;
    std::size_t distance = 0;
    while (id) {
        hover.path.push_back({*id, distance});
        if (const auto node = scene.document_node(*id); node && node.value())
            hover.path.push_back({*node.value(), distance});
        const auto info = scene.entity_info(*id);
        if (!info)
            break;
        id = info.value().parent;
        ++distance;
    }
    const auto primitive = scene.document_primitive(hit);
    if (!primitive || !primitive.value())
        return;
    hover.path.push_back({*primitive.value(), 0});
    if (browser.index.ready()) {
        const auto info = browser.index.primitive(*primitive.value());
        if (info)
            hover.path.push_back({info.value().mesh, 1});
    }
}

void sample_scene(const ViewPanelContext& context, LinkedHover& hover)
{
    const auto& scene = *context.scene.scene;
    const auto& browser = context.state.hierarchy.browser;
    const auto input = context.application.interaction_arbiter().region_input(
        context.interaction_owner, context.interaction_region);
    if (!input || input.value().pointer_captured)
        return;
    const auto point = input.value().pointer_position_pixels;
    const HoverSample key{scene.id(),
                          context.scene.camera,
                          context.viewport.extent(),
                          {std::floor(point.x) + .5F, std::floor(point.y) + .5F},
                          scene.revision(),
                          context.viewport.render_revision(),
                          browser.index.ready()};
    hover.sampled = ImGui::GetFrameCount();
    if (hover.sample == key)
        return; // Also memoize a miss on background pixels.
    hover.sample = key;
    hover.path.clear();
    hover.label.clear();
    hover.outline.reset();
    const auto hit = context.viewport.pick(scene, key.camera, key.pixel);
    if (hit && hit.value()) {
        trace_hit(hover, scene, browser, *hit.value());
        std::sort(hover.path.begin(), hover.path.end(), [](const auto& a, const auto& b) {
            return BrowserSelectionSummary::KeyLess{}(a.key, b.key);
        });
    }
}

bool shared(const ViewportOutline& outline)
{
    return outline.include_descendants || !std::holds_alternative<EntityId>(outline.target);
}

void consider_row(LinkedHover& hover, const BrowserRow& row, ImVec2 min, ImVec2 max)
{
    if (hover.sampled != ImGui::GetFrameCount() || !row.key || max.x <= min.x || max.y - min.y < 3)
        return;
    const auto found = std::lower_bound(
        hover.path.begin(), hover.path.end(), *row.key, [](const auto& item, const auto& key) {
            return BrowserSelectionSummary::KeyLess{}(item.key, key);
        });
    if (found == hover.path.end() || found->key != *row.key ||
        hover.nearest.value_or(found->distance + 1) <= found->distance)
        return;
    hover.nearest = found->distance;
    hover.line_min = {min.x, max.y - 1.5F};
    hover.line_max = {max.x, max.y - 1.5F};
}
void track_row(LinkedHover& hover, const Scene& scene, const BrowserRow& row, ImVec2 min,
               ImVec2 max)
{
    const auto candidate = row_outline(scene, row);
    const auto cursor = ImGui::GetMousePos();
    if (hover.row != candidate || hover.submitted != ImGui::GetFrameCount() - 1 ||
        hover.cursor.x != cursor.x || hover.cursor.y != cursor.y || hover.row_min.y != min.y ||
        hover.row_scene != scene.id())
        hover.since = ImGui::GetTime();
    hover.submitted = ImGui::GetFrameCount();
    hover.row_scene = scene.id();
    hover.row = candidate;
    hover.row_min = min;
    hover.row_max = max;
    hover.cursor = cursor;
}

bool row_ready(const LinkedHover& hover, SceneId scene)
{
    const auto p = ImGui::GetMousePos();
    if (!hover.row || hover.row_scene != scene || hover.submitted != ImGui::GetFrameCount() - 1 ||
        !ImGui::IsMouseHoveringRect(hover.row_min, hover.row_max, false))
        return false;
    return !shared(*hover.row) || (p.x == hover.cursor.x && p.y == hover.cursor.y &&
                                   ImGui::GetTime() - hover.since >= dwell);
}
} // namespace

void observe_hover_row(BrowserPanelContext& context, const BrowserRow& row)
{
    if (!row.key || !ImGui::IsItemVisible())
        return;
    auto& hover = context.frame.interaction.hover;
    const auto& draw = *ImGui::GetWindowDrawList();
    auto min = ImGui::GetItemRectMin();
    auto max = ImGui::GetItemRectMax();
    min.x = std::max(min.x, draw.GetClipRectMin().x);
    min.y = std::max(min.y, draw.GetClipRectMin().y);
    max.x = std::min(max.x, draw.GetClipRectMax().x);
    max.y = std::min(max.y, draw.GetClipRectMax().y);
    consider_row(hover, row, min, max);
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_NoNavOverride) ||
        !hover_allowed(context.frame, context.tools))
        return;
    track_row(hover, *context.scene.scene, row, min, max);
}

void update_linked_hover(const ViewPanelContext& context, float pixel_scale)
{
    auto& hover = context.state.interaction.hover;
    if (!context.selection_changes_allowed || !hover_allowed(context.state, context.tools)) {
        hover = {};
        return;
    }
    if (context.state.interaction.scene_hovered) {
        hover.row.reset();
        sample_scene(context, hover);
    } else {
        hover.sample.reset();
        hover.outline.reset();
        // The clipped browser is submitted after the image. Revalidate the last
        // frame's cell, scene and stationary pointer before using its identity.
        if (context.state.shell.show_scene_hierarchy && row_ready(hover, context.scene.scene->id()))
            hover.outline = hover.row;
    }
    if (hover.outline)
        hover.outline->width_pixels = std::clamp(2.1F * pixel_scale, 1.F, 6.F);
}

void draw_hover_row(ImDrawList& draw, const LinkedHover& hover)
{
    if (!hover.nearest)
        return;
    const auto color = ImGui::GetStyleColorVec4(ImGuiCol_Text).x < .5F
                           ? IM_COL32(0, 112, 171, 255)
                           : IM_COL32(77, 206, 255, 255);
    const float stroke = std::max(1.5F, ImGui::GetFontSize() * .11F);
    const auto a = hover.line_min, b = hover.line_max;
    draw.PushClipRect({a.x, a.y - stroke}, {b.x, b.y + stroke});
    if (*hover.nearest == 0)
        draw.AddLine(a, b, color, stroke);
    else
        for (float x = a.x; x < b.x; x += stroke * 4)
            draw.AddLine({x, a.y}, {x + stroke * 2, a.y}, color, stroke);
    draw.PopClipRect();
}
} // namespace elf3d::viewer
