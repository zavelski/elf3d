#include "viewer_viewport.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>

namespace elf3d::viewer {
namespace {
constexpr float pi = std::numbers::pi_v<float>;

OrbitOrientation current_pose(const NavigationSnapshot& snapshot)
{
    return {snapshot.yaw_radians, snapshot.pitch_radians};
}

bool right_side(ViewCorner corner)
{
    return corner == ViewCorner::top_right || corner == ViewCorner::bottom_right;
}
bool bottom_side(ViewCorner corner)
{
    return corner == ViewCorner::bottom_left || corner == ViewCorner::bottom_right;
}

ImVec2 corner_point(ViewCorner corner, ImVec2 origin, ImVec2 size, float x, float y)
{
    return {origin.x + (right_side(corner) ? size.x - x : x),
            origin.y + (bottom_side(corner) ? size.y - y : y)};
}

ViewCorner corner_hit(const ViewPanelContext& context, ImVec2 origin, ImVec2 size)
{
    const auto& display = context.state.shell.display_for(context.tools.active_tool());
    const auto p = ImGui::GetMousePos();
    const float em = ImGui::GetFontSize();
    for (unsigned i = 0; i < corner_names.size(); ++i) {
        const auto corner = static_cast<ViewCorner>(i);
        const auto type = display.widget_at(corner);
        const bool fps = type == CornerWidget::fps;
        const auto point = corner_point(corner, origin, size, 0, 0);
        const float width = fps ? 5.2F : 1.25F;
        const float height = fps ? 1.85F : 1.25F;
        if (std::abs(p.x - point.x) <= em * width && std::abs(p.y - point.y) <= em * height)
            return corner;
    }
    return ViewCorner::none;
}

void draw_fps(const ViewPanelContext& context, ImVec2 center, bool hover, bool hint)
{
    auto* draw = ImGui::GetWindowDrawList();
    const float em = ImGui::GetFontSize();
    const auto fps = context.state.performance.rate.fps;
    std::array<char, 32> text{};
    if (fps > 0)
        std::snprintf(text.data(), text.size(), "%.0f FPS", fps);
    else
        std::snprintf(text.data(), text.size(), "-- FPS");
    const auto label = ImGui::CalcTextSize(text.data());
    draw->AddRectFilled({center.x - 2.36F * em, center.y - .7F * em},
                        {center.x + 2.36F * em, center.y + .7F * em},
                        IM_COL32(12, 18, 24, hover ? 205 : 145), .26F * em);
    draw->AddText({center.x - label.x * .5F, center.y - label.y * .5F},
                  IM_COL32(244, 248, 255, 235), text.data());
    const auto& view = context.state.rendering;
    if (hover && hint)
        ImGui::SetTooltip("OpenGL   %.2f ms\nViewport %u x %u   FBO %s\n%llu draws   %llu "
                          "triangles\nRight-click to change widget",
                          fps > 0 ? 1000.0 / fps : 0.0, view.view_dimensions.width,
                          view.view_dimensions.height,
                          view.framebuffer_valid ? "valid" : "inactive",
                          static_cast<unsigned long long>(view.statistics.draw_calls),
                          static_cast<unsigned long long>(view.statistics.triangles));
}
ViewCorner hovered_corner(const ViewPanelContext& context, ImVec2 origin, ImVec2 size)
{
    const auto hot = ImGui::IsWindowHovered() && !ImGui::IsAnyMouseDown()
                         ? corner_hit(context, origin, size)
                         : ViewCorner::none;
    auto& motion = context.state.interaction.orientation;
    if (motion.hovered_corner != hot || ImGui::GetIO().MouseDelta.x ||
        ImGui::GetIO().MouseDelta.y) {
        motion.hover_start = ImGui::GetTime();
        motion.hovered_corner = hot;
    }
    return hot;
}
void draw_corners(const ViewPanelContext& context, ImVec2 origin, ImVec2 size)
{
    const auto& display = context.state.shell.display_for(context.tools.active_tool());
    const auto hot = hovered_corner(context, origin, size);
    const auto& motion = context.state.interaction.orientation;
    const bool hint = ImGui::GetTime() - motion.hover_start >= ImGui::GetStyle().HoverDelayShort;
    const auto em = ImGui::GetFontSize();
    auto* draw = ImGui::GetWindowDrawList();
    draw->PushClipRect(origin, {origin.x + size.x, origin.y + size.y}, true);
    for (unsigned i = 0; i < corner_names.size(); ++i) {
        const auto corner = static_cast<ViewCorner>(i);
        const auto type = display.widget_at(corner);
        const bool hover = hot == corner;
        if (type == CornerWidget::off) {
            const auto p = corner_point(corner, origin, size, .36F * em, .36F * em);
            const auto q = corner_point(corner, origin, size, .88F * em, .88F * em);
            const auto ink = ImGui::GetColorU32(ImGuiCol_Text, hover ? .9F : .28F);
            draw->AddLine(p, {q.x, p.y}, ink, hover ? 2.F : 1.5F);
            draw->AddLine(p, {p.x, q.y}, ink, hover ? 2.F : 1.5F);
            if (hover && hint)
                ImGui::SetTooltip("Right-click to choose a widget");
        } else if (type == CornerWidget::fps) {
            const auto center = corner_point(corner, origin, size, 2.77F * em, 1.08F * em);
            draw_fps(context, center, hover, hint);
        }
    }
    draw->PopClipRect();
}

Float3 widget(const ViewPanelContext& context, ImVec2 origin, ImVec2 size, OrbitOrientation pose,
              bool paint)
{
    const float font = ImGui::GetFontSize();
    const float radius = std::min(font * 2.95F, .24F * std::min(size.x, size.y));
    if (radius < font * 2)
        return {};
    const float margin = radius + .65F * font;
    const auto& display = context.state.shell.display_for(context.tools.active_tool());
    const ImVec2 center = corner_point(display.orientation, origin, size, margin, margin);
    const auto& state = context.state;
    const auto point =
        (!paint || state.interaction.orientation.hot) ? ImGui::GetMousePos() : origin;
    if (paint)
        ImGui::GetWindowDrawList()->PushClipRect(origin, {origin.x + size.x, origin.y + size.y},
                                                 true);
    const auto result = orientation_geometry(display.widget, pose, {center, radius}, point, paint);
    if (paint)
        ImGui::GetWindowDrawList()->PopClipRect();
    return result;
}

void apply_pose(const ViewPanelContext& context, OrbitOrientation pose)
{
    NavigationInput input;
    input.orientation = pose;
    const auto result =
        context.viewport.update_navigation(*context.scene.scene, context.scene.camera, input);
    if (!result) {
        set_viewport_error(context.state, result.error());
        context.state.interaction.orientation.animating = false;
    }
    context.state.interaction.navigation_active = true;
}

void advance_animation(const ViewPanelContext& context)
{
    auto& motion = context.state.interaction.orientation;
    const float t =
        std::clamp(static_cast<float>((ImGui::GetTime() - motion.start_time) / .16), 0.F, 1.F);
    const float s = t * t * (3.F - 2.F * t);
    const auto start = motion.start;
    const auto end = motion.destination;
    const float turn = std::remainder(end.yaw_radians - start.yaw_radians, 2.F * pi);
    const OrbitOrientation pose{start.yaw_radians + turn * s,
                                std::lerp(start.pitch_radians, end.pitch_radians, s)};
    motion.animating = t < 1.F;
    apply_pose(context, motion.animating ? pose : end);
}

void drag_widget(const ViewPanelContext& context, OrbitOrientation current, ImVec2 point)
{
    auto& motion = context.state.interaction.orientation;
    const auto settings = context.viewport.navigation_settings();
    const bool alt = context.application.input().modifiers.alt;
    if (!alt && motion.snapped != Float3{}) {
        motion.free_pose = current;
        motion.snapped = {};
    }
    auto& pose = motion.free_pose;
    const float speed = settings.orbit_sensitivity * 4.F;
    pose.yaw_radians =
        std::remainder(pose.yaw_radians - (point.x - motion.previous.x) * speed, 2.F * pi);
    const float dy =
        (point.y - motion.previous.y) * (settings.invert_vertical_orbit ? speed : -speed);
    pose.pitch_radians = std::clamp(pose.pitch_radians + dy, -pi * .5F, pi * .5F);
    motion.previous = point;
    const auto next = alt ? snap_view(pose, motion.snapped) : pose;
    if (next != current)
        apply_pose(context, next);
    ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
}

void begin_turn(OrientationInteraction& motion, OrbitOrientation target)
{
    motion.destination = target;
    motion.requested.reset();
    motion.start_time = ImGui::GetTime();
    motion.animating = true;
}

void finish_click(OrientationInteraction& motion, Float3 hit, bool released)
{
    if (!motion.dragging && released && motion.pressed == hit) {
        if (motion.context_click)
            ImGui::OpenPopup("##standard-views");
        else
            begin_turn(motion, standard_view(hit));
    }
}

void track_widget(const ViewPanelContext& context, const InteractionRegionInput& input,
                  OrbitOrientation current, Float3 hit)
{
    auto& motion = context.state.interaction.orientation;
    const auto point = ImGui::GetMousePos();
    const auto button = motion.context_click ? InputButton::right : InputButton::left;
    const auto transition = input.buttons[static_cast<std::size_t>(button)];
    const float threshold = context.tools.selection().settings().click_drag_threshold_pixels;
    if (std::hypot(point.x - motion.origin.x, point.y - motion.origin.y) > threshold)
        motion.dragging = true;
    if (motion.dragging && !motion.context_click)
        drag_widget(context, current, point);
    if (transition.down && !transition.released)
        return;
    context.application.interaction_arbiter().release(context.interaction_owner);
    motion.tracking = false;
    finish_click(motion, hit, transition.released);
    motion.wait_release = ImGui::IsAnyMouseDown();
}

bool begin_widget(const ViewPanelContext& context, const InteractionRegionInput& input,
                  OrbitOrientation current, Float3 hit)
{
    const auto left = input.buttons[static_cast<std::size_t>(InputButton::left)];
    const auto right = input.buttons[static_cast<std::size_t>(InputButton::right)];
    if (!left.pressed && !right.pressed)
        return false;
    auto& arbiter = context.application.interaction_arbiter();
    if (!arbiter.request(context.interaction_owner, context.interaction_region,
                         InteractionRequest::exclusive_tool))
        return false;
    auto& motion = context.state.interaction.orientation;
    context.tools.cancel_click();
    motion.animating = false;
    motion.tracking = true;
    motion.dragging = false;
    motion.context_click = right.pressed;
    motion.pressed = hit;
    motion.start = motion.free_pose = current;
    motion.snapped = {};
    motion.origin = motion.previous = ImGui::GetMousePos();
    track_widget(context, input, current, hit);
    return true;
}

bool can_continue(const ViewerInteractionFrameState& frame, const InteractionRegionInput& input)
{
    return frame.application_focused && !frame.escape_pressed && !navigation_blocked_by_modal() &&
           (!frame.orientation.tracking || input.pointer_captured);
}

bool cancel_widget(const ViewPanelContext& context, const InteractionRegionInput& input,
                   bool enabled)
{
    auto& motion = context.state.interaction.orientation;
    if (motion.wait_release) {
        motion.wait_release = ImGui::IsAnyMouseDown();
        return true;
    }
    if (!motion.tracking && !motion.animating)
        return false;
    if (enabled && can_continue(context.state.interaction, input))
        return false;
    if (motion.tracking)
        context.application.interaction_arbiter().release(context.interaction_owner);
    if (enabled && (!motion.tracking || !motion.context_click))
        apply_pose(context, motion.start);
    motion = {};
    motion.wait_release = ImGui::IsAnyMouseDown();
    return true;
}

bool scene_gesture(const ViewPanelContext& context, const InteractionRegionInput& input,
                   const NavigationSnapshot& nav)
{
    return input.pointer_captured || nav.is_pointer_captured ||
           context.tools.measurement().moving() ||
           context.state.interaction.waiting_measure_release;
}

bool interrupts_animation(const InputSnapshot& input, const InteractionRegionInput& region)
{
    constexpr std::array movement{InputKey::home, InputKey::f, InputKey::w, InputKey::a,
                                  InputKey::s,    InputKey::d, InputKey::q, InputKey::e};
    for (auto k : movement)
        if (input.key(k).down)
            return true;
    return ImGui::IsAnyMouseDown() || region.wheel_delta != 0;
}

bool handle_widget(const ViewPanelContext& context, const InteractionRegionInput& input,
                   OrbitOrientation current, ImVec2 origin, ImVec2 size)
{
    auto& motion = context.state.interaction.orientation;
    const bool pressed = input.buttons[static_cast<std::size_t>(InputButton::left)].pressed ||
                         input.buttons[static_cast<std::size_t>(InputButton::right)].pressed;
    if (interrupts_animation(context.application.input(), input))
        motion.animating = false;
    if (input.hovered && (pressed || !ImGui::IsAnyMouseDown())) {
        const auto hit = widget(context, origin, size, current, false);
        motion.hot = hit != Float3{};
        if (motion.hot) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            motion.corner =
                context.state.shell.display_for(context.tools.active_tool()).orientation;
            if (begin_widget(context, input, current, hit))
                return true;
        }
    }
    if (motion.requested) {
        motion.start = current;
        begin_turn(motion, *motion.requested);
    }
    if (motion.animating) {
        advance_animation(context);
        return true;
    }
    return motion.hot;
}

void synchronize_scene(const ViewPanelContext& context, SceneId scene)
{
    auto& motion = context.state.interaction.orientation;
    if (motion.scene.is_valid() && motion.scene != scene) {
        if (motion.tracking)
            context.application.interaction_arbiter().release(context.interaction_owner);
        motion = {};
    }
    motion.scene = scene;
}

bool navigation_available(const ViewPanelContext& context, bool has_pose)
{
    return has_pose && context.viewport.navigation_enabled() && context.selection_changes_allowed;
}

bool handle_corner(const ViewPanelContext& context, const InteractionRegionInput& input,
                   ViewCorner corner)
{
    auto& motion = context.state.interaction.orientation;
    if (motion.tracking && motion.context_click && motion.pressed == Float3{}) {
        track_widget(context, input, {}, corner == motion.corner ? Float3{} : Float3{1, 0, 0});
        return true;
    }
    if (input.hovered && !input.pointer_captured && !motion.tracking &&
        corner != ViewCorner::none &&
        input.buttons[static_cast<std::size_t>(InputButton::right)].pressed) {
        motion.corner = corner;
        return begin_widget(context, input, {}, {});
    }
    return false;
}

void popup(const ViewPanelContext& context, ImVec2 origin, ImVec2 size)
{
    constexpr auto name = "##standard-views";
    if (!ImGui::IsPopupOpen(name))
        return;
    // The viewport uses zero window padding. Give the popup its own insets
    // and keep the cube and browser visible while choosing a direction.
    const auto& work = *ImGui::GetWindowViewport();
    const float em = ImGui::GetFontSize();
    const float width =
        std::max(1.F, std::min(work.WorkSize.x - em,
                               ImGui::CalcTextSize("Navigation Settings...").x + 3.1F * em));
    const auto corner = context.state.interaction.orientation.corner;
    const auto& display = context.state.shell.display_for(context.tools.active_tool());
    const bool orient = display.widget_at(corner) == CornerWidget::cube ||
                        display.widget_at(corner) == CornerWidget::axes;
    const float offset = std::min(size.y * .38F, (orient ? 6.65F : 1.95F) * em);
    const auto anchor = corner_point(corner, origin, size, .55F * em, offset);
    const float available = std::max(em, size.y - offset - .4F * em);
    ImGui::SetNextWindowPos(anchor, ImGuiCond_Appearing,
                            {right_side(corner) ? 1.F : 0.F, bottom_side(corner) ? 1.F : 0.F});
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, available});
    auto background = ImGui::GetStyleColorVec4(ImGuiCol_PopupBg);
    background.w = 1.F;
    ImGui::PushStyleColor(ImGuiCol_PopupBg, background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding,
                        {std::round(em * .65F), std::round(em * .45F)});
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, em * .18F);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoSavedSettings;
    if (ImGui::BeginPopup(name, flags)) {
        build_orientation_menu(
            context.state, context.tools.active_tool(),
            navigation_available(context, context.viewport.navigation_snapshot().has_value()));
        ImGui::SeparatorText("Corner widget");
        auto& current = context.state.shell.display_for(context.tools.active_tool());
        for (std::size_t i = 0; i < widget_names.size(); ++i) {
            const auto choice = static_cast<CornerWidget>(i);
            if (ImGui::MenuItem(widget_names[i], nullptr, current.widget_at(corner) == choice))
                current.place(corner, choice);
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Navigation Settings..."))
            context.state.shell.request_navigation(context.tools.active_tool());
        ImGui::EndPopup();
    }
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}
} // namespace

void build_orientation_menu(ViewerFrameContext& state, ViewerTool, bool enabled)
{
    const auto choice = [&](const char* name, Float3 direction) {
        if (ImGui::MenuItem(name, nullptr, false, enabled))
            state.interaction.orientation.requested = standard_view(direction);
    };
    choice("Front", {0, 0, 1});
    choice("Back", {0, 0, -1});
    choice("Left", {-1, 0, 0});
    choice("Right", {1, 0, 0});
    choice("Top", {0, 1, 0});
    choice("Bottom", {0, -1, 0});
    choice("Isometric", {1, 1, 1});
}

bool route_orientation(const ViewPanelContext& context, ImVec2 origin, ImVec2 size,
                       const InteractionRegionInput& input)
{
    auto& motion = context.state.interaction.orientation;
    motion.hot = false;
    const auto scene = context.scene.scene->id();
    synchronize_scene(context, scene);
    const auto nav = context.viewport.navigation_snapshot();
    const bool enabled = navigation_available(context, nav.has_value());
    if (cancel_widget(context, input, enabled || (motion.tracking && motion.context_click)))
        return true;
    popup(context, origin, size);
    if (ImGui::IsPopupOpen("##standard-views"))
        return true;
    if (handle_corner(context, input, corner_hit(context, origin, size)))
        return true;
    if (!enabled) {
        motion.requested.reset();
        return false;
    }
    const auto current = current_pose(*nav);
    if (motion.tracking) {
        track_widget(context, input, current, widget(context, origin, size, current, false));
        return true;
    }
    if (scene_gesture(context, input, *nav))
        return false;
    return handle_widget(context, input, current, origin, size);
}

void draw_orientation(const ViewPanelContext& context, ImVec2 origin, ImVec2 size)
{
    const auto nav = context.viewport.navigation_snapshot();
    if (context.state.rendering.presentation != ViewerViewPresentation::live)
        return;
    draw_corners(context, origin, size);
    if (nav)
        widget(context, origin, size, current_pose(*nav), true);
}
} // namespace elf3d::viewer
