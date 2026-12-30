#include "viewer_components.hpp"

#include "viewer_browser.hpp"
#include "viewer_rendering_controls.hpp"
#include "viewer_ui.hpp"
#include "viewer_viewport.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace elf3d::viewer {
namespace {

} // namespace

namespace {
bool parameter_label(const char* label)
{
    const float em = ImGui::GetFontSize();
    const float available = ImGui::GetContentRegionAvail().x;
    const float column = std::max({10.5F * em, ImGui::CalcTextSize("Environment intensity").x + em,
                                   ImGui::CalcTextSize(label).x + em});
    const float left = ImGui::GetCursorPosX();
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(label);
    const bool reset = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
    if (available >= column + 8 * em)
        ImGui::SameLine(left + column);
    ImGui::SetNextItemWidth(-1);
    return reset;
}
} // namespace

bool parameter_combo(const char* label, int* value, const char* const items[], int count)
{
    ImGui::PushID(label);
    parameter_label(label);
    const bool edited = ImGui::Combo("##value", value, items, count);
    ImGui::PopID();
    return edited;
}

namespace {
bool mouse_adjusting()
{
    const auto id = ImGui::GetID("##value");
    return ImGui::GetActiveID() == id && ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
           !ImGui::TempInputIsActive(id);
}
bool precision_click()
{
    const auto& io = ImGui::GetIO();
    return io.KeyShift && ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !io.KeyCtrl;
}
bool hold_slider_position(float& value, ParameterRange range, bool slider)
{
    auto* storage = ImGui::GetStateStorage();
    const auto& io = ImGui::GetIO();
    const auto fine = ImGui::GetID("precision");
    if (!mouse_adjusting()) {
        return slider && precision_click();
    }
    if (!slider || !(io.KeyShift || storage->GetBool(fine)))
        return false;
    const float delta = io.MouseDelta.x * (range.maximum - range.minimum) *
                        (io.KeyShift ? .1F : 1.F) / std::max(1.F, ImGui::CalcItemWidth());
    value = std::clamp(value + delta, range.minimum, range.maximum);
    storage->SetBool(fine, true);
    return true;
}
} // namespace

bool parameter_slider(const char* label, float& value, ParameterRange range, const char* format,
                      float drag_speed)
{
    ImGui::PushID(label);
    const float before = value;
    if (parameter_label(label))
        value = range.initial;
    tooltip("Double-click the label to reset. Shift for precision, Ctrl+click to type.");
    const auto& io = ImGui::GetIO();
    ImGuiSliderFlags flags = ImGuiSliderFlags_AlwaysClamp | ImGuiSliderFlags_NoSpeedTweaks;
    // Feed the actual fine value into the native widget before it paints its grab and number.
    if (hold_slider_position(value, range, drag_speed == 0))
        flags |= ImGuiSliderFlags_ReadOnly;
    if (drag_speed > 0) {
        ImGui::DragFloat("##value", &value, drag_speed * (io.KeyShift ? .1F : 1.F), range.minimum,
                         range.maximum, format, flags);
    } else {
        ImGui::SliderFloat("##value", &value, range.minimum, range.maximum, format, flags);
    }
    // SliderFloat and DragFloat both restore their activation value on Escape.
    if (ImGui::IsItemActivated())
        ImGui::GetStateStorage()->SetBool(ImGui::GetID("precision"), io.KeyShift && !io.KeyCtrl);
    ImGui::PopID();
    return before != value;
}

void build_view_settings(ViewerFrameContext& state, ViewerCommandDispatcher&)
{
    if (ImGui::Button("Graphics options...")) {
        state.shell.show_options = true;
        ImGui::CloseCurrentPopup();
    }
}

[[nodiscard]] float radians_to_degrees(float radians) noexcept
{
    return radians * 57.2957795131F;
}

[[nodiscard]] const char* interaction_mode_name(elf3d::NavigationInteractionMode mode) noexcept
{
    switch (mode) {
    case elf3d::NavigationInteractionMode::none:
        return "None";
    case elf3d::NavigationInteractionMode::orbit:
        return "Orbit";
    case elf3d::NavigationInteractionMode::pan:
        return "Pan";
    case elf3d::NavigationInteractionMode::zoom:
        return "Zoom";
    }
    return "None";
}

void build_tool_display_settings(ViewerFrameContext& state, ViewerTool tool)
{
    auto& display = state.shell.display_for(tool);
    for (std::size_t i = 0; i < corner_names.size(); ++i) {
        const auto corner = static_cast<ViewCorner>(i);
        int current = static_cast<int>(display.widget_at(corner));
        if (parameter_combo(corner_names[i], &current, widget_names.data(),
                            static_cast<int>(widget_names.size())))
            display.place(corner, static_cast<CornerWidget>(current));
    }
    ImGui::TextWrapped("Right-click a corner in the 3D view to change its widget.");
    ImGui::Checkbox("Show orbit center", &display.show_pivot);
}

void build_navigation_settings(ViewerFrameContext& state, Viewport& viewport, ViewerTool tool,
                               ViewerTool active)
{
    auto& shell = state.shell;
    auto& display = shell.display_for(tool);
    const bool secondary = tool != ViewerTool::navigation;
    bool changed = false;
    bool linked = display.linked;
    if (secondary && ImGui::Checkbox("Use Navigation Mode settings", &linked)) {
        display.link(linked, shell.tool_displays.navigation.tuning);
        changed = true;
    }
    auto& settings = shell.tuning_for(tool);
    ImGui::BeginDisabled(secondary && display.linked);
    changed |= ImGui::Checkbox("Enable Navigation", &settings.enabled);
    changed |=
        parameter_slider("Orbit sensitivity", settings.orbit, {0, .05F, .0025F}, "%.4f", .0001F);
    changed |= parameter_slider("Pan sensitivity", settings.pan, {0, 10, 1}, "%.2f", .01F);
    changed |= parameter_slider("Zoom sensitivity", settings.zoom, {0, 1, .12F}, "%.3f", .005F);
    changed |= ImGui::Checkbox("Invert vertical orbit", &settings.invert);
    changed |= ImGui::Checkbox("Focus-depth orbit anchor", &settings.anchor);
    if (ImGui::Button("Reset Navigation Settings")) {
        settings = {};
        changed = true;
    }
    ImGui::EndDisabled();
    if (changed && (tool == active || &settings == &shell.tuning_for(active))) {
        if (const auto result = apply_tool_navigation(shell, viewport, active); !result)
            set_viewport_error(state, result.error());
    }
}

void build_additional_diagnostics(ViewerFrameContext& state, const SceneSession& scene,
                                  const Viewport& engine_viewport)
{
    build_camera_evidence(state, scene, engine_viewport);
    if (ImGui::CollapsingHeader("Navigation")) {
        const std::optional<elf3d::NavigationSnapshot> snapshot =
            engine_viewport.navigation_snapshot();
        if (!snapshot.has_value()) {
            ImGui::TextUnformatted("Navigation state unavailable");
        } else {
            ImGui::Text("Pivot: %.4g, %.4g, %.4g", snapshot->pivot.x, snapshot->pivot.y,
                        snapshot->pivot.z);
            ImGui::Text("Distance: %.4g", snapshot->distance);
            ImGui::Text("Yaw: %.2f deg", radians_to_degrees(snapshot->yaw_radians));
            ImGui::Text("Pitch: %.2f deg", radians_to_degrees(snapshot->pitch_radians));
            ImGui::Text("Interaction: %s", interaction_mode_name(snapshot->interaction_mode));
        }
    }
}

[[nodiscard]] std::string entity_label(const SceneSession& scene, elf3d::EntityId entity)
{
    const elf3d::Result<std::string_view> name = scene.scene->entity_name(entity);
    if (name && !name.value().empty()) {
        const std::string_view text = name.value();
        return std::string{text};
    }
    return std::string{"Entity "} + std::to_string(entity.debug_value());
}

[[nodiscard]] std::string selected_entity_label(const SceneSession& scene,
                                                const elf3d::SelectionSnapshot& selection)
{
    return selection.entity.has_value() ? entity_label(scene, *selection.entity) : "none";
}

void build_selection_settings(ViewerFrameContext& state, elf3d::Viewport& viewport,
                              SelectionTool& selection)
{
    bool enabled = selection.enabled();
    if (ImGui::Checkbox("Enable Viewport Selection", &enabled)) {
        selection.set_enabled(enabled);
        if (!enabled) {
            selection.clear(viewport);
        }
    }
    SelectionToolSettings settings = selection.settings();
    bool changed = parameter_slider("Click threshold", settings.click_drag_threshold_pixels,
                                    {0, 32, 4}, "%.1f px", .1F);
    std::array<float, 4> color{settings.highlight_color.red, settings.highlight_color.green,
                               settings.highlight_color.blue, settings.highlight_color.alpha};
    if (ImGui::ColorEdit4("Highlight color", color.data(), ImGuiColorEditFlags_NoInputs)) {
        settings.highlight_color = {color[0], color[1], color[2], color[3]};
        changed = true;
    }
    changed |= parameter_slider("Highlight strength", settings.highlight_strength, {0, 1, .45F});
    if (!changed) {
        return;
    }

    const elf3d::Result<void> result = selection.set_settings(settings);
    if (!result) {
        set_viewport_error(state, result.error());
    }
}

void draw_selected_entity(const SceneSession& scene, const elf3d::SelectionSnapshot& selection)
{
    if (!selection.entity.has_value()) {
        ImGui::TextUnformatted("Selected: none");
        return;
    }

    const std::string label = selected_entity_label(scene, selection);
    ImGui::Text("Selected: %s", label.c_str());
    ImGui::Text("Entity ID: %llu",
                static_cast<unsigned long long>(selection.entity->debug_value()));
    if (!selection.pick_hit.has_value()) {
        ImGui::TextUnformatted("Pick hit: none");
        return;
    }

    const elf3d::PickHit& hit = *selection.pick_hit;
    ImGui::Text("Mesh ID: %llu", static_cast<unsigned long long>(hit.mesh.debug_value()));
    ImGui::Text("Primitive: %u", hit.primitive_index);
    ImGui::Text("Triangle: %u", hit.triangle_index);
    ImGui::Text("Hit position: %.4g, %.4g, %.4g", hit.world_position.x, hit.world_position.y,
                hit.world_position.z);
    ImGui::Text("Hit normal: %.4g, %.4g, %.4g", hit.world_normal.x, hit.world_normal.y,
                hit.world_normal.z);
    ImGui::Text("Barycentric: %.4g, %.4g, %.4g", hit.barycentric_coordinates.x,
                hit.barycentric_coordinates.y, hit.barycentric_coordinates.z);
    ImGui::Text("Distance: %.4g", hit.world_distance);
}

void draw_picking_statistics(ViewerFrameContext& state, elf3d::Viewport& viewport)
{
    const elf3d::Result<elf3d::PickingStatistics> result = viewport.picking_statistics();
    if (!result) {
        set_viewport_error(state, result.error());
        ImGui::TextUnformatted("Picking statistics unavailable");
        return;
    }

    const elf3d::PickingStatistics& picking = result.value();
    ImGui::Text("GPU pick requests: %llu",
                static_cast<unsigned long long>(picking.latest_gpu_requests));
    ImGui::Text("GPU pick hits / misses: %llu / %llu",
                static_cast<unsigned long long>(picking.latest_gpu_hits),
                static_cast<unsigned long long>(picking.latest_gpu_misses));
    ImGui::Text("GPU pick draw calls: %llu",
                static_cast<unsigned long long>(picking.latest_gpu_draw_calls));
    ImGui::Text("GPU pixels read: %llu",
                static_cast<unsigned long long>(picking.latest_gpu_pixels_read));
    ImGui::Text("CPU refinements / fallbacks: %llu / %llu",
                static_cast<unsigned long long>(picking.latest_cpu_refinements),
                static_cast<unsigned long long>(picking.latest_cpu_fallbacks));
    ImGui::Text("Pick pass / readback: %.3f / %.3f ms", picking.latest_pass_milliseconds,
                picking.latest_readback_milliseconds);
    ImGui::Text("Pick allocation / total CPU: %.3f / %.3f ms",
                picking.latest_allocation_milliseconds, picking.latest_cpu_milliseconds);
    ImGui::Text("Pick target allocations latest / lifetime: %llu / %llu",
                static_cast<unsigned long long>(picking.latest_target_allocations),
                static_cast<unsigned long long>(picking.lifetime_target_allocations));
    if (picking.latest_gpu_timing_available) {
        ImGui::Text("Delayed GPU pick: %.3f ms", picking.latest_gpu_milliseconds);
    } else {
        ImGui::TextUnformatted("Delayed GPU pick: unavailable");
    }
    ImGui::Separator();
    ImGui::Text("Instance bounds tests: %llu",
                static_cast<unsigned long long>(picking.latest_instance_bounds_tests));
    ImGui::Text("Mesh bounds tests: %llu",
                static_cast<unsigned long long>(picking.latest_mesh_bounds_tests));
    ImGui::Text("BVH node tests: %llu",
                static_cast<unsigned long long>(picking.latest_bvh_node_tests));
    ImGui::Text("Triangle tests: %llu",
                static_cast<unsigned long long>(picking.latest_triangle_tests));
    ImGui::Text("BVH builds this pick: %llu",
                static_cast<unsigned long long>(picking.latest_bvh_builds));
    ImGui::Text("Lifetime BVH builds: %llu",
                static_cast<unsigned long long>(picking.lifetime_bvh_builds));
    ImGui::Text("Cached mesh BVHs: %llu",
                static_cast<unsigned long long>(picking.cached_mesh_bvhs));
}

void draw_properties_selection(ViewerFrameContext& state, const SceneSession& scene,
                               Viewport& viewport, SelectionTool& selection)
{
    const bool document_properties = draw_browser_properties(state, scene, viewport, selection);
    if (!document_properties) {
        ImGui::Text("Selected objects: %zu", selection.selected_count());
        draw_selected_entity(scene, viewport.selection_snapshot());
    }
    if (document_properties && viewport.selected_entity() &&
        ImGui::CollapsingHeader("Viewport Highlight")) {
        draw_selected_entity(scene, viewport.selection_snapshot());
    }
}

void draw_properties_settings(ViewerFrameContext& state, Viewport& viewport)
{
    if (ImGui::CollapsingHeader("Picking Diagnostics")) {
        draw_picking_statistics(state, viewport);
    }
}

void build_selection_panel(ImGuiID dockspace_id, const SelectionActionContext& context)
{
    auto& state = context.frame;
    if (!state.shell.show_selection_panel)
        return;
    set_default_dock(state.shell.dock_right_bottom_id != 0 ? state.shell.dock_right_bottom_id
                                                           : dockspace_id,
                     state.shell.apply_dock_layout);
    if (begin_panel_window("Properties", &state.shell.show_selection_panel,
                           state.presentation.panel_title_font)) {
        const ScopedFont panel_font{state.presentation.panel_content_font};
        draw_selection_action_buttons(context);
        draw_properties_selection(state, context.scene, context.viewport, context.selection);
        draw_properties_settings(state, context.viewport);
    }
    ImGui::End();
}

void draw_measurement_point(const char* label, const SceneSession& scene,
                            const std::optional<MeasurementPoint>& point)
{
    if (!point.has_value()) {
        ImGui::Text("%s: none", label);
        return;
    }

    const std::string entity = entity_label(scene, point->entity);
    ImGui::Text("%s: %s", label, entity.c_str());
    ImGui::Text("  Entity ID: %llu", static_cast<unsigned long long>(point->entity.debug_value()));
    ImGui::Text("  Mesh ID: %llu", static_cast<unsigned long long>(point->mesh.debug_value()));
    ImGui::Text("  Position: %.4g, %.4g, %.4g", point->world_position.x, point->world_position.y,
                point->world_position.z);
    ImGui::Text("  Normal: %.4g, %.4g, %.4g", point->world_normal.x, point->world_normal.y,
                point->world_normal.z);
}

[[nodiscard]] DistanceMeasurementSettings edit_measurement_settings(ViewerFrameContext& state,
                                                                    MeasurementTool& measurement)
{
    DistanceMeasurementSettings settings = measurement.settings();
    bool changed = false;
    const char* unit_names[] = {"Automatic metric", "Meters", "Centimeters",
                                "Millimeters",      "Feet",   "Inches"};
    int unit_index = static_cast<int>(settings.display_unit);
    if (parameter_combo("Display unit", &unit_index, unit_names,
                        static_cast<int>(std::size(unit_names)))) {
        settings.display_unit = static_cast<LengthDisplayUnit>(unit_index);
        changed = true;
    }

    const char* depth_names[] = {"Depth tested", "Always visible"};
    int depth_index = static_cast<int>(settings.depth_mode);
    if (parameter_combo("Overlay depth", &depth_index, depth_names,
                        static_cast<int>(std::size(depth_names)))) {
        settings.depth_mode = static_cast<elf3d::OverlayDepthMode>(depth_index);
        changed = true;
    }

    std::array<float, 4> line{settings.line_color.red, settings.line_color.green,
                              settings.line_color.blue, settings.line_color.alpha};
    if (ImGui::ColorEdit4("Line color", line.data(), ImGuiColorEditFlags_NoInputs)) {
        settings.line_color = {line[0], line[1], line[2], line[3]};
        changed = true;
    }

    std::array<float, 4> first{settings.first_point_color.red, settings.first_point_color.green,
                               settings.first_point_color.blue, settings.first_point_color.alpha};
    if (ImGui::ColorEdit4("First marker color", first.data(), ImGuiColorEditFlags_NoInputs)) {
        settings.first_point_color = {first[0], first[1], first[2], first[3]};
        changed = true;
    }

    std::array<float, 4> second{settings.second_point_color.red, settings.second_point_color.green,
                                settings.second_point_color.blue,
                                settings.second_point_color.alpha};
    if (ImGui::ColorEdit4("Second marker color", second.data(), ImGuiColorEditFlags_NoInputs)) {
        settings.second_point_color = {second[0], second[1], second[2], second[3]};
        changed = true;
    }
    changed |= parameter_slider("Line thickness", settings.line_thickness_pixels, {.5F, 16, 2},
                                "%.1f px", .1F);
    changed |= parameter_slider("Marker radius", settings.marker_radius_pixels, {1, 32, 6},
                                "%.1f px", .1F);
    if (changed) {
        const elf3d::Result<void> result = measurement.set_settings(settings);
        if (!result) {
            set_viewport_error(state, result.error());
        }
    }
    return settings;
}

[[nodiscard]] bool measurement_has_points(const DistanceMeasurementSnapshot& measurement) noexcept
{
    return measurement.first_point.has_value() || measurement.second_point.has_value() ||
           measurement.preview_point.has_value();
}

namespace {
void offer_pin(ToolCoordinator& tools, const DistanceMeasurementSnapshot& measurement)
{
    if (measurement.second_point) {
        ImGui::SameLine();
        ImGui::BeginDisabled(tools.measurement().pin_count() >= measurement_pin_limit ||
                             tools.measurement().moving());
        if (ImGui::SmallButton("Pin measurement"))
            (void)tools.measurement().pin();
        ImGui::EndDisabled();
    }
}

void draw_measurement_result(ToolCoordinator& tools, const DistanceMeasurementSnapshot& measurement,
                             LengthDisplayUnit unit)
{
    if (measurement.first_point && (measurement.second_point || measurement.preview_point)) {
        const auto meters = measurement.second_point ? measurement.distance_meters
                                                     : measurement.preview_distance_meters;
        const auto result = format_distance(meters, unit);
        ImGui::PushFont(nullptr, ImGui::GetFontSize() * 1.35F);
        ImGui::TextUnformatted(result.c_str());
        ImGui::PopFont();
        if (ImGui::SmallButton("Copy"))
            ImGui::SetClipboardText(result.c_str());
        offer_pin(tools, measurement);
        const auto a = measurement.first_point->world_position;
        const auto b =
            (measurement.second_point ? measurement.second_point : measurement.preview_point)
                ->world_position;
        ImGui::TextWrapped("X  %s     Y  %s     Z  %s", format_distance(b.x - a.x, unit).c_str(),
                           format_distance(b.y - a.y, unit).c_str(),
                           format_distance(b.z - a.z, unit).c_str());
        if (!measurement.anchors_currently_visible)
            ImGui::TextWrapped("Measurement hidden with its geometry.");
    } else
        ImGui::TextWrapped("%s", measurement.first_point ? "Pick point B on a visible surface."
                                                         : "Pick point A on a visible surface.");
}
void draw_pins(const SceneSession& scene, Viewport& viewport, ToolCoordinator& tools,
               LengthDisplayUnit unit)
{
    auto& tool = tools.measurement();
    if (tool.pin_count())
        ImGui::SeparatorText("Pinned");
    for (std::size_t i = 0; i < tool.pin_count(); ++i) {
        const auto pin = tool.pinned(*scene.scene, viewport, i);
        ImGui::PushID(static_cast<int>(i));
        if (ImGui::SmallButton("Remove")) {
            tool.remove_pin(i);
            ImGui::PopID();
            break;
        }
        ImGui::SameLine();
        const auto label = pin.first_point ? format_distance(pin.distance_meters, unit)
                                           : std::string{"Unavailable"};
        if (ImGui::Selectable(label.c_str()) && pin.first_point)
            ImGui::SetClipboardText(label.c_str());
        ImGui::PopID();
    }
}
} // namespace
void draw_measurement_snapshot(const SceneSession& scene, elf3d::Viewport& viewport,
                               ToolCoordinator& tools, LengthDisplayUnit unit)
{
    const DistanceMeasurementSnapshot measurement = tools.measurement().snapshot(
        *scene.scene, viewport, tools.active_tool() == ViewerTool::distance_measurement);
    draw_measurement_result(tools, measurement, unit);
    draw_pins(scene, viewport, tools, unit);
    if (ImGui::CollapsingHeader("Anchor details")) {
        draw_measurement_point("A", scene, measurement.first_point);
        draw_measurement_point("B", scene, measurement.second_point);
        draw_measurement_point("Preview", scene, measurement.preview_point);
    }
    if (measurement.diagnostic.has_value()) {
        ImGui::TextWrapped("Diagnostic: %s", measurement.diagnostic->message());
    }

    const bool incomplete = measurement.state == DistanceMeasurementState::awaiting_second_point;
    const bool present = measurement_has_points(measurement);
    ImGui::BeginDisabled(!incomplete);
    if (ImGui::Button("Cancel Current")) {
        tools.measurement().cancel_incomplete();
    }
    ImGui::EndDisabled();
    if (ImGui::GetContentRegionAvail().x >
        ImGui::CalcTextSize("Cancel Current  Clear Measurement").x + ImGui::GetFontSize())
        ImGui::SameLine();
    ImGui::BeginDisabled(!present);
    if (ImGui::Button("Clear Measurement")) {
        tools.measurement().clear();
    }
    ImGui::EndDisabled();
}

void draw_measurement_statistics(const MeasurementTool& measurement)
{
    const MeasurementStatistics stats = measurement.statistics();
    ImGui::Text("Committed points: %llu", static_cast<unsigned long long>(stats.committed_points));
    ImGui::Text("Preview picks: %llu", static_cast<unsigned long long>(stats.preview_picks));
    ImGui::Text("Anchor resolutions: %llu",
                static_cast<unsigned long long>(stats.anchor_resolutions));
    ImGui::Text("Overlay lines: %llu", static_cast<unsigned long long>(stats.overlay_lines));
    ImGui::Text("Overlay markers: %llu", static_cast<unsigned long long>(stats.overlay_markers));
}

void build_measurement_panel(ImGuiID dockspace_id, ViewerFrameContext& state,
                             const SceneSession& scene, elf3d::Viewport& engine_viewport,
                             ToolCoordinator& tools)
{
    if (!state.shell.show_measurement_panel) {
        return;
    }
    set_default_dock(state.shell.dock_right_bottom_id != 0 ? state.shell.dock_right_bottom_id
                                                           : dockspace_id,
                     state.shell.apply_dock_layout);
    if (begin_panel_window("Measurement", &state.shell.show_measurement_panel,
                           state.presentation.panel_title_font)) {
        const ScopedFont panel_font{state.presentation.panel_content_font};
        draw_measurement_snapshot(scene, engine_viewport, tools,
                                  tools.measurement().settings().display_unit);
        if (ImGui::CollapsingHeader("Diagnostics"))
            draw_measurement_statistics(tools.measurement());
    }
    ImGui::End();
}

} // namespace elf3d::viewer
