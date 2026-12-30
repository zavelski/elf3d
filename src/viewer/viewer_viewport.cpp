#include "viewer_viewport.hpp"
#include "viewer_browser.hpp"
#include "viewer_color.hpp"
#include "viewer_graphics.hpp"
#include "viewer_input_math.hpp"

#include "viewer_ui.hpp"

#include <elf3d/imgui/texture.h>

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <utility>

namespace elf3d::viewer {

namespace {

[[nodiscard]] std::string viewport_window_title(const SceneSession& scene)
{
    if (!scene.is_imported()) {
        return "3D View";
    }

    return file_name_label(scene.source_path) + "###3D View";
}

[[nodiscard]] Color4 viewport_background(const ViewerRenderingState& rendering) noexcept
{
    const auto& rgba = rendering.clear_color;
    return {rgba[0], rgba[1], rgba[2], rgba[3]};
}

} // namespace

elf3d::Extent2D content_extent_in_pixels(ImVec2 logical_size) noexcept
{
    const ImVec2 scale = ImGui::GetIO().DisplayFramebufferScale;
    return content_extent_in_pixels(Float2{logical_size.x, logical_size.y},
                                    Float2{scale.x, scale.y});
}

[[nodiscard]] bool has_nonzero_extent(elf3d::Extent2D extent) noexcept
{
    return extent.width != 0 && extent.height != 0;
}
[[nodiscard]] const char* unit_name(LengthDisplayUnit unit) noexcept
{
    switch (unit) {
    case LengthDisplayUnit::automatic_metric:
        return "Automatic metric";
    case LengthDisplayUnit::meters:
        return "Meters";
    case LengthDisplayUnit::centimeters:
        return "Centimeters";
    case LengthDisplayUnit::millimeters:
        return "Millimeters";
    case LengthDisplayUnit::feet:
        return "Feet";
    case LengthDisplayUnit::inches:
        return "Inches";
    }
    return "Meters";
}

[[nodiscard]] const char* unit_suffix(LengthDisplayUnit unit) noexcept
{
    switch (unit) {
    case LengthDisplayUnit::meters:
        return "m";
    case LengthDisplayUnit::centimeters:
        return "cm";
    case LengthDisplayUnit::millimeters:
        return "mm";
    case LengthDisplayUnit::feet:
        return "ft";
    case LengthDisplayUnit::inches:
        return "in";
    case LengthDisplayUnit::automatic_metric:
        break;
    }
    return "m";
}

struct DisplayDistance {
    double value = 0.0;
    LengthDisplayUnit unit = LengthDisplayUnit::meters;
};

[[nodiscard]] DisplayDistance display_distance(double meters, LengthDisplayUnit unit) noexcept
{
    LengthDisplayUnit resolved = unit;
    if (resolved == LengthDisplayUnit::automatic_metric) {
        const double absolute = std::abs(meters);
        if (absolute >= 1.0) {
            resolved = LengthDisplayUnit::meters;
        } else if (absolute >= 0.01) {
            resolved = LengthDisplayUnit::centimeters;
        } else {
            resolved = LengthDisplayUnit::millimeters;
        }
    }

    switch (resolved) {
    case LengthDisplayUnit::meters:
        return DisplayDistance{meters, resolved};
    case LengthDisplayUnit::centimeters:
        return DisplayDistance{meters * 100.0, resolved};
    case LengthDisplayUnit::millimeters:
        return DisplayDistance{meters * 1000.0, resolved};
    case LengthDisplayUnit::feet:
        return DisplayDistance{meters * 3.280839895, resolved};
    case LengthDisplayUnit::inches:
        return DisplayDistance{meters * 39.37007874, resolved};
    case LengthDisplayUnit::automatic_metric:
        break;
    }
    return DisplayDistance{meters, LengthDisplayUnit::meters};
}

[[nodiscard]] std::string format_distance(double meters, LengthDisplayUnit unit)
{
    const DisplayDistance display = display_distance(meters, unit);
    char buffer[64]{};
    std::snprintf(buffer, sizeof(buffer), "%.4g %s", display.value, unit_suffix(display.unit));
    return std::string{buffer};
}

[[nodiscard]] bool navigation_blocked_by_modal() noexcept
{
    return ImGui::GetTopMostPopupModal() != nullptr;
}

[[nodiscard]] elf3d::NavigationInput
viewport_input_from_framework(const ViewerFrameContext& state, const InputSnapshot& snapshot,
                              const InteractionRegionInput& region) noexcept
{
    elf3d::NavigationInput input;
    input.frame_delta_seconds = static_cast<float>(state.interaction.frame_delta_seconds);
    input.pointer_position_pixels = region.pointer_position_pixels;
    input.pointer_delta_pixels = region.pointer_delta_pixels;
    input.wheel_delta = region.wheel_delta;
    input.pointer_hovered = region.hovered;
    input.region_focused = region.eligible;
    // Hover admits keyboard motion. A pointer gesture must still start in the view.
    if (region.focused || region.pointer_captured) {
        input.orbit_down = region.buttons[static_cast<std::size_t>(InputButton::left)].down;
        input.pan_down = region.buttons[static_cast<std::size_t>(InputButton::middle)].down;
        input.zoom_down = region.buttons[static_cast<std::size_t>(InputButton::right)].down;
    }
    input.pan_modifier_down = snapshot.key(InputKey::x).down;
    input.zoom_modifier_down = snapshot.key(InputKey::z).down;
    if (!snapshot.text_input_owned && (region.hovered || region.pointer_captured) &&
        !snapshot.modifiers.control && !snapshot.modifiers.alt && !snapshot.modifiers.super) {
        input.eye_orbit_modifier_down = snapshot.key(InputKey::space).down;
        input.move_forward_down = snapshot.key(InputKey::w).down;
        input.move_backward_down =
            snapshot.key(InputKey::s).down && !state.interaction.s_shortcut_held;
        input.view_left_down = snapshot.key(InputKey::a).down;
        input.view_right_down = snapshot.key(InputKey::d).down;
        input.world_down_down = snapshot.key(InputKey::q).down;
        input.world_up_down = snapshot.key(InputKey::e).down;
    }
    return input;
}

void set_viewport_error(ViewerFrameContext state, const elf3d::Error& error)
{
    state.notifications.viewport_error = error.message();
    state.rendering.framebuffer_valid = false;
}

bool color_control(const char* label, std::array<float, 4>& rgba)
{
    ImGui::PushID(label);
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(std::max(72.0F, ImGui::GetContentRegionAvail().x));
    const auto color = display_color({rgba[0], rgba[1], rgba[2], rgba[3]});
    std::array<float, 4> encoded{color.red, color.green, color.blue, color.alpha};
    const bool changed = ImGui::ColorEdit4("##value", encoded.data(), ImGuiColorEditFlags_NoInputs);
    if (changed) {
        const auto linear = linear_color({encoded[0], encoded[1], encoded[2], encoded[3]});
        rgba = {linear.red, linear.green, linear.blue, linear.alpha};
    }
    ImGui::PopID();
    return changed;
}

void draw_viewport_error_overlay(const std::string& error, ImVec2 image_min, ImVec2 area_size)
{
    if (error.empty() || area_size.x < 48.0F || area_size.y < 32.0F) {
        return;
    }

    const std::string& message = error;
    const float wrap_width = std::max(96.0F, std::min(area_size.x - 24.0F, 520.0F));
    const ImVec2 text_size = ImGui::CalcTextSize(message.c_str(), nullptr, false, wrap_width);
    const ImVec2 overlay_min{image_min.x + 8.0F, image_min.y + 8.0F};
    const ImVec2 overlay_max{overlay_min.x + text_size.x + 14.0F,
                             overlay_min.y + text_size.y + 10.0F};
    ImDrawList* draw_list = ImGui::GetWindowDrawList();
    draw_list->AddRectFilled(overlay_min, overlay_max, IM_COL32(24, 30, 34, 218), 3.0F);
    draw_list->AddRect(overlay_min, overlay_max, IM_COL32(255, 255, 255, 110), 3.0F);
    draw_list->AddText(ImGui::GetFont(), ImGui::GetFontSize(),
                       ImVec2{overlay_min.x + 7.0F, overlay_min.y + 5.0F},
                       IM_COL32(255, 255, 255, 255), message.c_str(), nullptr, wrap_width);
}

struct ViewportCanvas {
    ImVec2 area_size;
    ImVec2 image_min;
    bool has_area = false;
    bool pointer_target = false;
};

void deactivate_3d_view(const ViewPanelContext& context)
{
    if (context.tools.measurement().moving()) {
        context.tools.measurement().end_move(false);
        context.application.interaction_arbiter().release(context.interaction_owner);
    }
    context.tools.cancel_click();
    context.state.interaction.hover = {};
    context.state.interaction.orientation = {};
    context.interaction_region = {};
    context.viewport.cancel_interaction();
    if (context.state.rendering.presentation != ViewerViewPresentation::live) {
        // Hidden/minimized transition frames still own the last displayed image.
        return;
    }
    context.state.rendering.view_dimensions = {};
    context.state.rendering.render_target_dimensions = {};
    context.state.rendering.framebuffer_valid = false;
    context.state.rendering.statistics = {};
    context.state.rendering.retained_viewport_frame.reset();
    context.state.rendering.has_presented_image = false;
    const elf3d::Result<void> result = context.viewport.resize({});
    if (!result) {
        set_viewport_error(context.state, result.error());
    }
}

[[nodiscard]] ViewportCanvas begin_viewport_canvas(ViewerFrameContext& state)
{
    ViewportCanvas canvas;
    canvas.area_size = ImGui::GetContentRegionAvail();
    canvas.image_min = ImGui::GetCursorScreenPos();
    state.rendering.view_dimensions = content_extent_in_pixels(canvas.area_size);
    canvas.has_area = canvas.area_size.x > 0.0F && canvas.area_size.y > 0.0F &&
                      has_nonzero_extent(state.rendering.view_dimensions);
    if (!canvas.has_area) {
        ImGui::Dummy(
            ImVec2{std::max(canvas.area_size.x, 0.0F), std::max(canvas.area_size.y, 0.0F)});
        return canvas;
    }
    constexpr ImGuiButtonFlags input_flags = ImGuiButtonFlags_MouseButtonLeft |
                                             ImGuiButtonFlags_MouseButtonMiddle |
                                             ImGuiButtonFlags_MouseButtonRight;
    ImGui::InvisibleButton("##Elf3DViewportInteraction", canvas.area_size, input_flags);
    canvas.image_min = ImGui::GetItemRectMin();
    // The image is an ImGui item too. WantCaptureMouse alone cannot distinguish
    // it from a slider or a floating panel drawn over the same pixels.
    canvas.pointer_target =
        ImGui::IsItemHovered(ImGuiHoveredFlags_NoNavOverride) || ImGui::IsItemActive();
    return canvas;
}

[[nodiscard]] bool resize_3d_view(const ViewPanelContext& context, const ViewportCanvas& canvas)
{
    elf3d::Extent2D target_extent;
    if (canvas.has_area) {
        const std::uint32_t scale =
            static_cast<std::uint32_t>(context.state.rendering.diagnostic_render_scale_percent);
        target_extent.width = std::max(
            std::uint32_t{1}, (context.state.rendering.view_dimensions.width * scale + 99U) / 100U);
        target_extent.height =
            std::max(std::uint32_t{1},
                     (context.state.rendering.view_dimensions.height * scale + 99U) / 100U);
    }
    context.state.rendering.render_target_dimensions = target_extent;
    const elf3d::Result<void> result = context.viewport.resize(target_extent);
    if (!result) {
        set_viewport_error(context.state, result.error());
        return false;
    }
    if (canvas.has_area) {
        return true;
    }

    context.viewport.cancel_interaction();
    context.state.rendering.framebuffer_valid = false;
    context.state.rendering.statistics = {};
    return false;
}

void reset_view_camera_if_needed(const ViewPanelContext& context)
{
    if (!context.scene.camera_needs_reset) {
        return;
    }

    const elf3d::Result<void> result =
        context.viewport.reset_view(*context.scene.scene, context.scene.camera);
    context.scene.camera_needs_reset = false;
    if (!result) {
        set_viewport_error(context.state, result.error());
    }
}

[[nodiscard]] Result<InteractionRegionInput> routed_viewport_input(const ViewPanelContext& context,
                                                                   const ViewportCanvas& canvas)
{
    if (!context.interaction_owner.is_valid()) {
        return elf3d::Error{elf3d::ErrorCode::invalid_interaction_owner,
                            "The viewer viewport interaction owner is unavailable"};
    }
    InteractionArbiter& arbiter = context.application.interaction_arbiter();
    const auto owner = arbiter.snapshot(context.interaction_owner);
    const bool captured = owner.active_owner == context.interaction_owner && owner.pointer_captured;
    const bool enabled = context.state.interaction.application_focused &&
                         !navigation_blocked_by_modal() && (canvas.pointer_target || captured);
    const Result<InteractionRegionId> registered = arbiter.register_region(
        context.interaction_owner, context.interaction_region,
        InteractionRegionDescription{Float2{canvas.image_min.x, canvas.image_min.y},
                                     Float2{canvas.area_size.x, canvas.area_size.y},
                                     context.state.rendering.render_target_dimensions, enabled});
    if (!registered) {
        return registered.error();
    }
    context.interaction_region = registered.value();
    arbiter.finalize_regions();
    return arbiter.region_input(context.interaction_owner, context.interaction_region);
}

void synchronize_navigation_capture(const ViewPanelContext& context, InteractionArbiter& arbiter)
{
    const std::optional<elf3d::NavigationSnapshot> navigation =
        context.viewport.navigation_snapshot();
    const bool capture_requested = navigation.has_value() && navigation->is_pointer_captured;
    const InteractionSnapshot arbitration = arbiter.snapshot(context.interaction_owner);
    if (capture_requested) {
        const Result<void> requested = arbiter.request(
            context.interaction_owner, context.interaction_region, InteractionRequest::navigation);
        if (!requested) {
            context.viewport.cancel_interaction();
            set_viewport_error(context.state, requested.error());
        }
        return;
    }
    if (arbitration.active_owner == context.interaction_owner &&
        arbitration.state == InteractionState::navigation) {
        arbiter.release(context.interaction_owner);
    }
}

[[nodiscard]] bool camera_changed(const Result<Float4x4>& before,
                                  const Result<Float4x4>& after) noexcept
{
    return before && after && before.value() != after.value();
}

void draw_selection_hint(ImDrawList& draw, ImVec2 pointer, InputModifiers mods)
{
    const auto* label = mods.control ? (mods.shift ? "+/-" : "Pick") : "Hide";
    const ImVec2 pos{pointer.x + 15, pointer.y + 15};
    const auto size = ImGui::CalcTextSize(label);
    draw.AddRectFilled(pos, {pos.x + size.x + 8, pos.y + size.y + 4}, IM_COL32(18, 25, 32, 220), 3);
    draw.AddText({pos.x + 4, pos.y + 2}, IM_COL32_WHITE, label);
}

void pointer_feedback(const ViewPanelContext& context, const InteractionRegionInput& input)
{
    if (!input.hovered || input.pointer_captured)
        return;
    const auto mods = context.application.input().modifiers;
    const auto p = context.application.input().pointer_position_window;
    auto* draw = ImGui::GetWindowDrawList();
    if (context.tools.active_tool() == ViewerTool::distance_measurement) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_None);
        const float r = ImGui::GetFontSize() * .55F;
        for (auto width : {3.F, 1.F}) {
            const auto color = width > 2 ? IM_COL32_BLACK : IM_COL32_WHITE;
            draw->AddLine({p.x - r, p.y}, {p.x + r, p.y}, color, width);
            draw->AddLine({p.x, p.y - r}, {p.x, p.y + r}, color, width);
        }
    } else if (context.tools.active_tool() == ViewerTool::selection &&
               (mods.control || mods.shift)) {
        draw_selection_hint(*draw, {p.x, p.y}, mods);
    }
}

Result<void> update_scaled_navigation(const ViewPanelContext& context, NavigationInput input,
                                      float scale)
{
    auto& view = context.viewport;
    const auto settings = view.navigation_settings();
    auto adjusted = settings;
    adjusted.drag_threshold_pixels =
        context.tools.selection().settings().click_drag_threshold_pixels * scale;
    // Pan already derives world units from the target height. Orbit and drag-dolly use raw deltas.
    const auto nav = view.navigation_snapshot();
    const bool pan = nav && nav->is_pointer_captured
                         ? nav->is_panning
                         : input.pan_down || input.zoom_down || input.pan_modifier_down;
    if (!pan) {
        input.pointer_delta_pixels.x /= scale;
        input.pointer_delta_pixels.y /= scale;
    }
    if (settings.drag_threshold_pixels == adjusted.drag_threshold_pixels)
        return view.update_navigation(*context.scene.scene, context.scene.camera, input);
    const auto changed = view.set_navigation_settings(adjusted);
    if (!changed)
        return changed.error();
    const auto result = view.update_navigation(*context.scene.scene, context.scene.camera, input);
    const auto restored = view.set_navigation_settings(settings);
    if (!result)
        return result.error();
    if (!restored)
        return restored.error();
    return {};
}

void update_viewport_input(const ViewPanelContext& context, const ViewportCanvas& canvas)
{
    const Result<InteractionRegionInput> routed = routed_viewport_input(context, canvas);
    if (!routed) {
        set_viewport_error(context.state, routed.error());
        return;
    }
    InteractionArbiter& arbiter = context.application.interaction_arbiter();
    context.state.interaction.scene_hovered = routed.value().hovered;
    const float scale = static_cast<float>(context.viewport.extent().height) / canvas.area_size.y;
    if (route_orientation(context, canvas.image_min, canvas.area_size, routed.value())) {
        context.state.interaction.scene_hovered = false;
        return;
    }
    if (route_measurement_handle(context, canvas.area_size, routed.value()))
        return;
    if (arbiter.snapshot(context.interaction_owner).cancellation_reason !=
        InteractionCancellationReason::none) {
        context.tools.cancel_click();
        context.viewport.cancel_interaction();
    }

    const elf3d::NavigationInput input =
        viewport_input_from_framework(context.state, context.application.input(), routed.value());
    const auto camera_before = context.scene.scene->local_matrix(context.scene.camera);
    const elf3d::Result<void> result = update_scaled_navigation(context, input, scale);
    if (!result) {
        set_viewport_error(context.state, result.error());
        return;
    }

    const std::optional<elf3d::NavigationSnapshot> after = context.viewport.navigation_snapshot();
    const bool navigation_captured = after.has_value() && after->is_pointer_captured;
    const auto camera_after = context.scene.scene->local_matrix(context.scene.camera);
    const bool camera_moved = camera_changed(camera_before, camera_after);
    context.state.interaction.navigation_active = navigation_captured || camera_moved;
    const Result<void> tool_result = context.tools.update(
        *context.scene.scene, context.viewport,
        ToolUpdateInput{context.scene.camera, routed.value(), context.application.input().modifiers,
                        navigation_captured, context.selection_changes_allowed, camera_moved,
                        scale});
    if (!tool_result) {
        set_viewport_error(context.state, tool_result.error());
        return;
    }

    synchronize_navigation_capture(context, arbiter);
}

void present_viewport_texture(const ViewPanelContext& context, const ViewportCanvas& canvas)
{
    const elf3d::Result<void> image = context.application.draw_viewport_image(
        context.viewport, elf3d::Float2{canvas.image_min.x, canvas.image_min.y},
        elf3d::Float2{canvas.area_size.x, canvas.area_size.y});
    if (!image) {
        set_viewport_error(context.state, image.error());
        return;
    }

    draw_view_feedback(context, canvas.image_min, canvas.area_size);
}

Result<void> resolve_view_selection(const ViewPanelContext& context)
{
    const auto& index = context.state.hierarchy.browser.index;
    if (!index.ready() &&
        context.tools.selection().browser_domain() != BrowserSelectionDomain::objects)
        return {};
    return context.tools.selection().resolve_browser_selection(*context.scene.scene,
                                                               context.viewport, index);
}

bool queue_frame(const ViewPanelContext& context, const ViewportCanvas& canvas,
                 ViewportRenderOptions& options)
{
    options.highlight = context.tools.selection().render_feedback(context.viewport);
    const auto selection_settings = context.tools.selection().settings();
    if (context.tools.selection().enabled()) {
        options.primitive_highlight = SelectionHighlight{selection_settings.highlight_color,
                                                         selection_settings.highlight_strength};
        options.entity_selection_highlight = options.primitive_highlight;
    }
    const Result<MeasurementOverlay> measurement_overlay =
        context.tools.measurement().overlay(*context.scene.scene, context.viewport);
    if (!measurement_overlay) {
        set_viewport_error(context.state, measurement_overlay.error());
        return false;
    }

    std::array<OverlayLineSegment, measurement_pin_limit + 13> lines;
    const auto measurement_lines = measurement_overlay.value().line_span();
    std::copy(measurement_lines.begin(), measurement_lines.end(), lines.begin());
    options.overlay_lines = std::span{lines}.first(measurement_lines.size());
    auto markers = measurement_overlay.value().markers;
    const float scale = static_cast<float>(context.viewport.extent().height) / canvas.area_size.y;
    for (std::size_t i = 0; i < measurement_overlay.value().line_count; ++i)
        lines[i].thickness_pixels *= scale;
    for (std::size_t i = 0; i < measurement_overlay.value().marker_count; ++i)
        markers[i].radius_pixels *= scale;
    options.overlay_markers = std::span{markers}.first(measurement_overlay.value().marker_count);
    const elf3d::Result<void> result = context.application.queue_viewport_render(
        context.viewport, *context.scene.scene, context.scene.camera, options);
    if (!result) {
        set_viewport_error(context.state, result.error());
        return false;
    }

    return true;
}
void show_pointer_feedback(const ViewPanelContext& context)
{
    if (context.state.interaction.scene_hovered && !context.tools.measurement().moving() &&
        ImGui::GetMouseCursor() != ImGuiMouseCursor_ResizeAll) {
        const auto input = context.application.interaction_arbiter().region_input(
            context.interaction_owner, context.interaction_region);
        if (input)
            pointer_feedback(context, input.value());
    }
}
void render_3d_view(const ViewPanelContext& context, const ViewportCanvas& canvas)
{
    if (const auto resolved = resolve_view_selection(context); !resolved) {
        set_viewport_error(context.state, resolved.error());
        return;
    }
    context.viewport.set_clear_color(viewport_background(context.state.rendering));
    context.viewport.set_basic_lighting(context.state.rendering.lighting);
    context.viewport.set_environment_lighting(effective_view_environment(
        context.state.rendering, context.scene.source_statistics.lightmapped_primitives));
    context.viewport.set_environment_preset(context.state.rendering.environment_preset);
    apply_view_display_transform(context.state.rendering, context.viewport);
    context.viewport.set_render_shading_mode(context.state.rendering.shading_mode);
    const auto& settings =
        context.state.rendering.visualization
            .presets[static_cast<std::size_t>(context.state.rendering.visualization.active)];
    const float ui_scale =
        context.state.presentation.applied_appearance.value_or(ViewerAppearance{})
            .ui_scale_percent /
        100.F;
    const auto style = effective_visualization_style(
        settings, {canvas.area_size.x, canvas.area_size.y}, context.viewport.extent(), ui_scale);
    if (const auto updated = context.viewport.set_render_style(style); !updated) {
        set_viewport_error(context.state, updated.error());
        return;
    }
    context.viewport.set_backface_culling_enabled(context.state.rendering.backface_culling_enabled);
    update_linked_hover(context, ui_scale * static_cast<float>(context.viewport.extent().height) /
                                     canvas.area_size.y);
    const RetainedViewportFrameKey key =
        viewport_frame_key(context.state, context.scene, context.viewport, context.tools);
    if (viewport_frame_render_required(context.state, key, context.viewport)) {
        ViewportRenderOptions options;
        options.shading_mode = context.state.rendering.shading_mode;
        options.style = style;
        options.outline = key.outline;
        if (!queue_frame(context, canvas, options))
            return;
        context.state.rendering.retained_viewport_frame = key;
        context.state.rendering.viewport_rendered_this_frame = true;
        if (context.state.rendering.presentation == ViewerViewPresentation::holding)
            context.state.rendering.presentation = ViewerViewPresentation::first_frame;
        ++context.state.performance.rendered_3d_frame_count;
    } else {
        ++context.state.performance.reused_3d_frame_count;
    }

    present_viewport_texture(context, canvas);
    show_pointer_feedback(context);
    draw_orientation(context, canvas.image_min, canvas.area_size);
}

void draw_viewport_placeholder(const ViewerRenderingState& rendering, const ViewportCanvas& canvas)
{
    if (!canvas.has_area)
        return;

    // Match the resolved viewport texture, including its alpha over the panel backing.
    const auto color = display_color(viewport_background(rendering));
    const ImVec4 fill{color.red, color.green, color.blue, color.alpha};
    const ImVec2 end{canvas.image_min.x + canvas.area_size.x,
                     canvas.image_min.y + canvas.area_size.y};
    ImGui::GetWindowDrawList()->AddRectFilled(canvas.image_min, end, ImGui::GetColorU32(fill));
    ImGui::SetCursorScreenPos(canvas.image_min);
    ImGui::TextUnformatted(rendering.graphics_error ? "Graphics preparation failed"
                                                    : "Preparing scene graphics...");
}

void draw_previous_view(const ViewPanelContext& context, const ViewportCanvas& canvas)
{
    context.viewport.cancel_interaction();
    if (!canvas.has_area)
        return;
    if (context.state.rendering.has_presented_image && context.viewport.framebuffer_valid()) {
        const auto extent = context.viewport.extent();
        const float scale = std::min(canvas.area_size.x / static_cast<float>(extent.width),
                                     canvas.area_size.y / static_cast<float>(extent.height));
        const Float2 size{static_cast<float>(extent.width) * scale,
                          static_cast<float>(extent.height) * scale};
        const Float2 origin{canvas.image_min.x + (canvas.area_size.x - size.x) * 0.5F,
                            canvas.image_min.y + (canvas.area_size.y - size.y) * 0.5F};
        const auto drawn = context.application.draw_viewport_image(context.viewport, origin, size);
        if (!drawn)
            set_viewport_error(context.state, drawn.error());
    } else {
        draw_viewport_placeholder(context.state.rendering, canvas);
    }
    draw_viewport_error_overlay(context.state.rendering.previous_view_notice, canvas.image_min,
                                canvas.area_size);
}

void draw_3d_view_content(const ViewPanelContext& context)
{
    const ViewportCanvas canvas = begin_viewport_canvas(context.state);
    if (context.state.rendering.presentation == ViewerViewPresentation::holding &&
        (!viewer_scene_graphics_ready(context.state.rendering, context.scene) ||
         !context.scene.is_imported() || !context.state.rendering.previous_view_notice.empty())) {
        draw_previous_view(context, canvas);
        return;
    }
    if (!viewer_scene_graphics_ready(context.state.rendering, context.scene)) {
        deactivate_3d_view(context);
        draw_viewport_placeholder(context.state.rendering, canvas);
        return;
    }
    if (resize_3d_view(context, canvas)) {
        reset_view_camera_if_needed(context);
        if (context.state.rendering.presentation == ViewerViewPresentation::live)
            update_viewport_input(context, canvas);
        render_3d_view(context, canvas);
    }
    if (!context.state.notifications.viewport_error.empty()) {
        draw_viewport_error_overlay(context.state.notifications.viewport_error, canvas.image_min,
                                    canvas.area_size);
    }
}

void build_3d_view(const ViewPanelContext& context)
{
    if (!context.state.shell.show_3d_view) {
        deactivate_3d_view(context);
        return;
    }
    set_default_dock(context.state.shell.dock_center_id != 0 ? context.state.shell.dock_center_id
                                                             : context.dockspace_id,
                     context.state.shell.apply_dock_layout);
    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0F, 0.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4{1.0F, 1.0F, 1.0F, 1.0F});
    const std::string window_title = viewport_window_title(context.scene);
    const bool visible = begin_panel_window(window_title.c_str(), &context.state.shell.show_3d_view,
                                            context.state.presentation.panel_title_font, flags);
    if (visible) {
        draw_3d_view_content(context);
    } else {
        deactivate_3d_view(context);
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

} // namespace elf3d::viewer
