#include "viewer_input_math.hpp"
#include "viewer_viewport.hpp"
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

namespace elf3d::viewer {
namespace {
struct ViewLabels {
    ImVec2 origin, size;
    std::array<ImRect, measurement_pin_limit + 3> occupied{};
    std::size_t count = 0;
};

std::optional<Float2> projected_position(const ViewPanelContext& context, Float3 world, ImVec2 size)
{
    const auto value = context.viewport.project_world_to_viewport(*context.scene.scene,
                                                                  context.scene.camera, world);
    if (!value || !value.value().is_in_front)
        return {};
    return target_to_window(value.value().position_pixels, context.viewport.extent(),
                            {size.x, size.y});
}

void place_label(ViewLabels& area, Float2 point, const char* label, ImU32 color)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float gap = ImGui::GetFontSize() * .6F;
    const auto text = ImGui::CalcTextSize(label);
    const float w = text.x + 8, h = text.y + 4;
    if (w + 4 > area.size.x || h + 4 > area.size.y)
        return;
    const float x = area.origin.x + std::clamp(point.x - w * .5F, 2.F, area.size.x - w - 2);
    for (float dy : {-gap - h, gap, -gap - 2 * h - 3, gap + h + 3}) {
        const float y = area.origin.y + std::clamp(point.y + dy, 2.F, area.size.y - h - 2);
        ImRect rect{x, y, x + w, y + h};
        bool covered = false;
        for (std::size_t i = 0; i < area.count; ++i)
            covered |= rect.Overlaps(area.occupied[i]);
        if (covered)
            continue;
        area.occupied[area.count++] = rect;
        draw->AddRectFilled(rect.Min, rect.Max, IM_COL32(19, 24, 29, 220), 4.F);
        draw->AddText({x + 4, y + 2}, color, label);
        return;
    }
}

bool on_screen(const std::optional<Float2>& p, ImVec2 size)
{
    return p && p->x >= 0 && p->y >= 0 && p->x <= size.x && p->y <= size.y;
}

std::optional<Float2> visible_midpoint(Float2 a, Float2 b, ImVec2 size)
{
    // Position the number at the middle of the visible part, even with both ends off-screen.
    float lo = 0, hi = 1;
    const auto axis = [&](float from, float to, float limit) {
        if (from == to)
            return from >= 0 && from <= limit;
        const float p = -from / (to - from), q = (limit - from) / (to - from);
        lo = std::max(lo, std::min(p, q));
        hi = std::min(hi, std::max(p, q));
        return hi >= lo;
    };

    if (!axis(a.x, b.x, size.x) || !axis(a.y, b.y, size.y))
        return {};
    const float t = (lo + hi) * .5F;
    return Float2{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t};
}

void label_ends(ViewLabels& area, const std::optional<Float2>& a, const std::optional<Float2>& b,
                bool active)
{
    if (!active)
        return;
    if (on_screen(a, area.size))
        place_label(area, *a, "A", IM_COL32(133, 239, 164, 255));
    if (on_screen(b, area.size))
        place_label(area, *b, "B", IM_COL32(255, 172, 111, 255));
}

void measurement_labels(const ViewPanelContext& context, ViewLabels& area,
                        const DistanceMeasurementSnapshot& value, bool active)
{
    if (!value.overlay_visible || !value.first_point)
        return;
    const auto& end = value.second_point ? value.second_point : value.preview_point;
    auto a = projected_position(context, value.first_point->world_position, area.size);
    auto b = end ? projected_position(context, end->world_position, area.size) : std::nullopt;

    if (a && b) {
        auto middle = visible_midpoint(*a, *b, area.size);
        if (middle) {
            const auto distance =
                value.second_point ? value.distance_meters : value.preview_distance_meters;
            const auto text =
                format_distance(distance, context.tools.measurement().settings().display_unit);

            place_label(area, *middle, text.c_str(),
                        active ? IM_COL32_WHITE : IM_COL32(183, 209, 221, 255));
        }
    }
    label_ends(area, a, b, active);
}

void draw_pivot(const ViewPanelContext& context, ImVec2 origin, ImVec2 size)
{
    auto& interaction = context.state.interaction;
    auto* draw = ImGui::GetWindowDrawList();
    const double now = ImGui::GetTime();
    if (interaction.pivot_revision != context.tools.pivot_revision()) {
        interaction.pivot_revision = context.tools.pivot_revision();
        interaction.pivot_time = now;
    }
    const auto nav = context.viewport.navigation_snapshot();
    if (context.state.shell.display_for(context.tools.active_tool()).show_pivot && nav &&
        (nav->is_orbiting || now - interaction.pivot_time < .9)) {
        const auto pivot = projected_position(context, nav->pivot, size);
        if (pivot) {
            const auto alpha =
                nav->is_orbiting
                    ? 255
                    : static_cast<int>(
                          255 * std::clamp((interaction.pivot_time + .9 - now) * 3., 0., 1.));
            const ImVec2 p{origin.x + pivot->x, origin.y + pivot->y};
            const float r = ImGui::GetFontSize() * .48F;
            for (float stroke : {3.F, 1.4F}) {
                const auto color =
                    stroke > 2 ? IM_COL32(15, 26, 34, alpha) : IM_COL32(82, 226, 250, alpha);
                draw->AddCircle(p, r, color, 24, stroke);
                draw->AddLine({p.x - r * 1.4F, p.y}, {p.x + r * 1.4F, p.y}, color, stroke);
                draw->AddLine({p.x, p.y - r * 1.4F}, {p.x, p.y + r * 1.4F}, color, stroke);
            }
        }
    }
}

bool move_on_surface(const ViewPanelContext& context, Float2 pointer)
{
    auto& tool = context.tools.measurement();
    bool valid = false;
    const auto hit = context.viewport.pick(*context.scene.scene, context.scene.camera, pointer);
    if (hit && hit.value()) {
        const auto moved = tool.move_to(*context.scene.scene, *hit.value());
        valid = static_cast<bool>(moved);
        if (!moved)
            set_viewport_error(context.state, moved.error());
    } else if (!hit)
        set_viewport_error(context.state, hit.error());
    return valid;
}

bool move_end(const ViewPanelContext& context, const InteractionRegionInput& input)
{
    auto& tool = context.tools.measurement();
    const auto left = input.buttons[static_cast<std::size_t>(InputButton::left)];
    auto& arbiter = context.application.interaction_arbiter();
    auto& interaction = context.state.interaction;
    const bool captured = input.pointer_captured && context.selection_changes_allowed;
    const bool valid =
        captured && input.hovered && move_on_surface(context, input.pointer_position_pixels);
    if (!captured || left.released || !left.down) {
        tool.end_move(valid);
        interaction.waiting_measure_release =
            context.application.input().button(InputButton::left).down;
        arbiter.release(context.interaction_owner);
    }
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    return true;
}

std::optional<bool> nearest_end(const ViewPanelContext& context, ImVec2 size,
                                const InteractionRegionInput& input)
{
    const auto& tool = context.tools.measurement();
    const auto measurement = tool.snapshot(*context.scene.scene, context.viewport, true);
    if (!measurement.overlay_visible || !measurement.second_point || !measurement.first_point)
        return {};
    const auto pointer = target_to_window(input.pointer_position_pixels, context.viewport.extent(),
                                          {size.x, size.y});
    const auto distance = [&](Float3 world) {
        auto p = projected_position(context, world, size);
        return p ? std::hypot(pointer.x - p->x, pointer.y - p->y) : 1.e10F;
    };
    const float a = distance(measurement.first_point->world_position);
    const float b = distance(measurement.second_point->world_position);
    if (std::min(a, b) >
        std::max(tool.settings().marker_radius_pixels + 3, ImGui::GetFontSize() * .6F))
        return {};

    return b < a;
}
} // namespace

void draw_view_feedback(const ViewPanelContext& context, ImVec2 origin, ImVec2 size)
{
    const auto& tool = context.tools.measurement();
    ViewLabels area{origin, size};
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(origin, {origin.x + size.x, origin.y + size.y}, true);
    measurement_labels(
        context, area,
        tool.snapshot(*context.scene.scene, context.viewport,
                      context.tools.active_tool() == ViewerTool::distance_measurement),
        true);
    for (std::size_t i = 0; i < tool.pin_count(); ++i)
        measurement_labels(context, area, tool.pinned(*context.scene.scene, context.viewport, i),
                           false);

    draw_pivot(context, origin, size);
    draw->PopClipRect();
}

static bool can_edit_end(const ViewPanelContext& context, const InteractionRegionInput& input)
{
    return !(!input.hovered || input.pointer_captured || !context.selection_changes_allowed ||
             context.tools.active_tool() != ViewerTool::distance_measurement);
}

bool route_measurement_handle(const ViewPanelContext& context, ImVec2 size,
                              const InteractionRegionInput& input)
{
    auto& interaction = context.state.interaction;
    auto& tool = context.tools.measurement();
    const auto left = input.buttons[static_cast<std::size_t>(InputButton::left)];
    auto& arbiter = context.application.interaction_arbiter();
    if (interaction.waiting_measure_release) {
        interaction.waiting_measure_release =
            context.application.input().button(InputButton::left).down;
        return true;
    }

    if (tool.moving())
        return move_end(context, input);
    if (!can_edit_end(context, input))
        return false;

    const auto second = nearest_end(context, size, input);
    if (!second)
        return false;
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    if (!left.pressed || !left.down ||
        !arbiter.request(context.interaction_owner, context.interaction_region,
                         InteractionRequest::exclusive_tool))
        return false;
    context.viewport.cancel_interaction();
    context.tools.cancel_click();
    tool.begin_move(*second);
    return true;
}

} // namespace elf3d::viewer
