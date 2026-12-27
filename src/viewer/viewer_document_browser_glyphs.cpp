#include "viewer_document_browser_ui.hpp"
#include <algorithm>
#include <imgui.h>

namespace elf3d::viewer {
namespace {
BrowserGlyph node_glyph(const DocumentHierarchyNode& node)
{
    if (node.has_camera)
        return BrowserGlyph::camera;
    if (node.has_areal_light)
        return BrowserGlyph::light;
    return node.mesh ? BrowserGlyph::object_mesh : BrowserGlyph::group;
}
void cube(ImDrawList& draw, ImVec2 a, float edge, ImU32 color, bool filled)
{
    const ImVec2 top{a.x + edge * 0.5F, a.y}, left{a.x, a.y + edge * 0.25F},
        center{a.x + edge * 0.5F, a.y + edge * 0.5F}, right{a.x + edge, left.y},
        bottom{center.x, a.y + edge};
    if (filled)
        draw.AddQuadFilled(left, center, bottom, {a.x, a.y + edge * 0.75F}, color);
    draw.AddQuad(left, top, right, center, color);
    draw.AddQuad(left, center, bottom, {a.x, a.y + edge * 0.75F}, color);
    draw.AddQuad(center, right, {a.x + edge, a.y + edge * 0.75F}, bottom, color);
    if (!filled)
        draw.AddLine(center, {a.x + edge, a.y + edge * 0.75F}, color);
}
void light(ImDrawList& draw, ImVec2 a, float edge, ImU32 color)
{
    const ImVec2 center{a.x + edge * 0.5F, a.y + edge * 0.45F};
    draw.AddCircle(center, edge * 0.23F, color, 12);
    draw.AddLine({center.x - edge * 0.14F, a.y + edge * 0.85F},
                 {center.x + edge * 0.14F, a.y + edge * 0.85F}, color, 1.5F);
    draw.AddLine({center.x, a.y}, {center.x, a.y + edge * 0.12F}, color);
    draw.AddLine({a.x, center.y}, {a.x + edge * 0.15F, center.y}, color);
    draw.AddLine({a.x + edge * 0.85F, center.y}, {a.x + edge, center.y}, color);
}
} // namespace
BrowserGlyph browser_row_glyph(const BrowserRow& row, const DocumentBrowserState& state,
                               const Scene& scene)
{
    if (row.kind == BrowserRowKind::scene)
        return BrowserGlyph::scene;
    if (row.kind == BrowserRowKind::mesh)
        return BrowserGlyph::mesh_resource;
    if (row.kind == BrowserRowKind::primitive)
        return BrowserGlyph::primitive;
    if (row.kind == BrowserRowKind::runtime) {
        const auto info = scene.entity_info(browser_row_id<EntityId>(row));
        return info && info.value().has_camera ? BrowserGlyph::camera : BrowserGlyph::runtime;
    }
    if (row.kind == BrowserRowKind::node)
        return node_glyph(state.index.node(browser_row_id<NodeId>(row)).value());
    return BrowserGlyph::group;
}
void draw_browser_glyph(BrowserGlyph glyph, ImVec2 minimum, float size)
{
    auto& draw = *ImGui::GetWindowDrawList();
    const auto color = ImGui::GetColorU32(ImGuiCol_Text);
    const float edge = size * 0.68F;
    const float x = minimum.x + (size - edge) * 0.5F;
    const float y = minimum.y + (size - edge) * 0.5F;
    switch (glyph) {
    case BrowserGlyph::scene:
        draw.AddRect({x, y}, {x + edge, y + edge}, color, 1);
        draw.AddLine({x, y + edge * 0.28F}, {x + edge, y + edge * 0.28F}, color);
        draw.AddCircleFilled({x + edge * 0.25F, y + edge * 0.65F}, edge * 0.1F, color);
        break;
    case BrowserGlyph::group:
        draw.AddLine({x + edge * 0.2F, y}, {x + edge * 0.2F, y + edge * 0.8F}, color);
        draw.AddLine({x + edge * 0.2F, y + edge * 0.35F}, {x + edge * 0.65F, y + edge * 0.35F},
                     color);
        draw.AddLine({x + edge * 0.2F, y + edge * 0.8F}, {x + edge * 0.65F, y + edge * 0.8F},
                     color);
        draw.AddRectFilled({x + edge * 0.6F, y + edge * 0.2F}, {x + edge, y + edge * 0.5F}, color,
                           1);
        draw.AddRectFilled({x + edge * 0.6F, y + edge * 0.65F}, {x + edge, y + edge * 0.95F}, color,
                           1);
        break;
    case BrowserGlyph::object_mesh:
        cube(draw, {x, y}, edge, color, true);
        break;
    case BrowserGlyph::mesh_resource:
        cube(draw, {x, y}, edge, color, false);
        break;
    case BrowserGlyph::primitive:
        draw.AddTriangle({x + edge * 0.5F, y}, {x + edge, y + edge}, {x, y + edge}, color, 1.5F);
        break;
    case BrowserGlyph::camera:
        draw.AddRect({x, y + edge * 0.2F}, {x + edge * 0.65F, y + edge * 0.8F}, color, 1);
        draw.AddTriangle({x + edge * 0.65F, y + edge * 0.5F}, {x + edge, y}, {x + edge, y + edge},
                         color);
        break;
    case BrowserGlyph::light:
        light(draw, {x, y}, edge, color);
        break;
    case BrowserGlyph::runtime:
        draw.AddQuad({x + edge * 0.5F, y}, {x + edge, y + edge * 0.5F}, {x + edge * 0.5F, y + edge},
                     {x, y + edge * 0.5F}, color, 1.5F);
        draw.AddCircleFilled({x + edge * 0.5F, y + edge * 0.5F}, edge * 0.1F, color);
        break;
    case BrowserGlyph::unknown:
        draw.AddCircle({x + edge * 0.5F, y + edge * 0.5F}, edge * 0.45F, color, 12);
        break;
    }
}
void draw_browser_eye(BrowserVisibility local, BrowserVisibility effective)
{
    const auto a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
    const ImVec2 center{(a.x + b.x) * 0.5F, (a.y + b.y) * 0.5F};
    const float radius = std::min(b.x - a.x, b.y - a.y) * 0.34F;
    const ImVec2 left{center.x - radius, center.y}, right{center.x + radius, center.y};
    auto& draw = *ImGui::GetWindowDrawList();
    const auto color = ImGui::GetColorU32(ImGuiCol_Text);
    draw.AddBezierCubic(left, {center.x - radius * 0.35F, center.y - radius},
                        {center.x + radius * 0.35F, center.y - radius}, right, color, 1.2F);
    draw.AddBezierCubic(left, {center.x - radius * 0.35F, center.y + radius},
                        {center.x + radius * 0.35F, center.y + radius}, right, color, 1.2F);
    if (effective == BrowserVisibility::mixed || local == BrowserVisibility::mixed)
        draw.AddRectFilled({center.x - radius * 0.3F, center.y - radius * 0.3F},
                           {center.x, center.y + radius * 0.3F}, color);
    else if (effective == BrowserVisibility::visible)
        draw.AddCircleFilled(center, radius * 0.28F, color, 8);
    else
        draw.AddCircle(center, radius * 0.28F, color, 8);
    if (local == BrowserVisibility::hidden)
        draw.AddLine({left.x, center.y + radius * 0.75F}, {right.x, center.y - radius * 0.75F},
                     color, 1.5F);
}
} // namespace elf3d::viewer
