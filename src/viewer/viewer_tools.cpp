#include "viewer_tools.hpp"
#include "viewer_tool_style.hpp"

#include <algorithm>
#include <cmath>
#include <optional>

namespace elf3d::viewer {
using namespace tool_detail;
namespace {

[[nodiscard]] bool valid_selection_settings(const SelectionToolSettings& settings) noexcept
{
    return std::isfinite(settings.click_drag_threshold_pixels) &&
           settings.click_drag_threshold_pixels >= 0.0F && finite_color(settings.highlight_color) &&
           std::isfinite(settings.highlight_strength) && settings.highlight_strength >= 0.0F &&
           settings.highlight_strength <= 1.0F;
}

[[nodiscard]] float pointer_distance_squared(Float2 first, Float2 second) noexcept
{
    const float x = second.x - first.x;
    const float y = second.y - first.y;
    return x * x + y * y;
}

[[nodiscard]] bool accepts_primary_click(const ToolUpdateInput& context, ViewerTool tool) noexcept
{
    if (!context.input.hovered || context.navigation_captured)
        return false;
    return tool != ViewerTool::navigation ||
           !(context.modifiers.control || context.modifiers.shift);
}

[[nodiscard]] bool requests_direct_selection(const ToolUpdateInput& context,
                                             ViewerTool active_tool) noexcept
{
    return active_tool == ViewerTool::selection && context.modifiers.control;
}

} // namespace

Result<void> SelectionTool::set_settings(const SelectionToolSettings& settings) noexcept
{
    if (!valid_selection_settings(settings)) {
        return Error{ErrorCode::invalid_argument,
                     "Selection Mode settings require finite color, non-negative click threshold, "
                     "and highlight strength in [0, 1]"};
    }
    settings_ = settings;
    settings_.highlight_color = sanitized_color(settings.highlight_color);
    return {};
}

SelectionToolSettings SelectionTool::settings() const noexcept
{
    return settings_;
}

void SelectionTool::set_enabled(bool enabled) noexcept
{
    enabled_ = enabled;
}

bool SelectionTool::enabled() const noexcept
{
    return enabled_;
}

std::optional<EntityHighlight>
SelectionTool::render_feedback(const Viewport& viewport) const noexcept
{
    const std::optional<EntityId> selected = enabled_ ? viewport.selected_entity() : std::nullopt;
    if (!selected.has_value()) {
        return std::nullopt;
    }
    return EntityHighlight{*selected, settings_.highlight_color, settings_.highlight_strength};
}

ViewerTool ToolCoordinator::active_tool() const noexcept
{
    return active_tool_;
}

void ToolCoordinator::activate(ViewerTool tool) noexcept
{
    if (active_tool_ != tool) {
        measurement_.end_move(false);
        measurement_.clear_preview();
        cancel_click();
    }
    active_tool_ = tool;
}

void ToolCoordinator::cancel() noexcept
{
    measurement_.cancel_incomplete();
    primary_press_position_.reset();
}

void ToolCoordinator::clear_scene(SceneId scene) noexcept
{
    if (hidden_scene_ == scene)
        last_hidden_.reset();
    selection_.clear_scene(scene);
    measurement_.clear_scene(scene);
    primary_press_position_.reset();
}

std::optional<EntityId> ToolCoordinator::last_hidden(SceneId scene) const noexcept
{
    return hidden_scene_ == scene ? last_hidden_ : std::nullopt;
}

void ToolCoordinator::check_hidden(const Scene& scene) noexcept
{
    if (!last_hidden_)
        return;
    if (scene.id() != hidden_scene_) {
        last_hidden_.reset();
        return;
    }
    const auto visible = scene.entity_local_visibility(*last_hidden_);
    if (!visible || visible.value())
        last_hidden_.reset();
}

Result<void> ToolCoordinator::update(Scene& scene, Viewport& viewport,
                                     const ToolUpdateInput& context) noexcept
{
    const InputTransition& primary =
        context.input.buttons[static_cast<std::size_t>(InputButton::left)];
    if (primary.pressed && context.input.hovered) {
        primary_press_position_ = context.input.pointer_position_pixels;
    }

    const float click_threshold =
        selection_.settings().click_drag_threshold_pixels * context.target_pixels_per_unit;
    if ((primary.down || primary.released) && primary_press_position_.has_value() &&
        (context.camera_moved ||
         pointer_distance_squared(*primary_press_position_, context.input.pointer_position_pixels) >
             click_threshold * click_threshold)) {
        primary_press_position_.reset();
    }

    if (primary.released) {
        const Result<void> release = handle_primary_release(scene, viewport, context);
        if (!release) {
            return release.error();
        }
    }

    return update_measurement_preview(scene, viewport, context, primary.down);
}

Result<void> ToolCoordinator::handle_primary_release(Scene& scene, Viewport& viewport,
                                                     const ToolUpdateInput& context) noexcept
{
    const bool is_click =
        primary_press_position_.has_value() && accepts_primary_click(context, active_tool_);
    primary_press_position_.reset();
    if (!is_click) {
        return {};
    }

    if (requests_direct_selection(context, active_tool_)) {
        if (!context.selection_changes_allowed) {
            return {};
        }
        const Result<std::optional<PickHit>> selected =
            selection_.select_at(scene, viewport, context.camera,
                                 context.input.pointer_position_pixels, context.modifiers.shift);
        return selected ? Result<void>{} : Result<void>{selected.error()};
    }

    Result<std::optional<PickHit>> hit =
        viewport.pick(scene, context.camera, context.input.pointer_position_pixels);
    if (!hit || !hit.value().has_value()) {
        return hit ? Result<void>{} : Result<void>{hit.error()};
    }

    return apply_primary_hit(scene, viewport, context, *hit.value());
}

Result<void> ToolCoordinator::apply_primary_hit(Scene& scene, Viewport& viewport,
                                                const ToolUpdateInput& context,
                                                const PickHit& hit) noexcept
{
    if (active_tool_ == ViewerTool::distance_measurement) {
        return measurement_.place_hit(scene, hit);
    }
    if (active_tool_ == ViewerTool::selection && context.modifiers.shift) {
        if (!context.selection_changes_allowed)
            return {};
        auto result = scene.set_entity_local_visibility(hit.entity, false);
        if (result) {
            hidden_scene_ = scene.id();
            last_hidden_ = hit.entity;
        }
        return result;
    }
    auto result = viewport.set_examine_pivot(scene, context.camera, hit.world_position);
    if (result)
        ++pivot_revision_;
    return result;
}

Result<void> ToolCoordinator::update_measurement_preview(Scene& scene, Viewport& viewport,
                                                         const ToolUpdateInput& context,
                                                         bool primary_down) noexcept
{
    if (active_tool_ != ViewerTool::distance_measurement) {
        measurement_.clear_preview();
        return {};
    }

    const bool preview_allowed = context.input.hovered && !primary_down &&
                                 !context.navigation_captured && !context.camera_moved;
    if (!measurement_.wants_preview_pick(scene, viewport, context.input.pointer_position_pixels,
                                         preview_allowed)) {
        if (!preview_allowed) {
            measurement_.clear_preview();
        }
        return {};
    }

    measurement_.record_preview_pick(scene, viewport, context.input.pointer_position_pixels);
    Result<std::optional<PickHit>> preview =
        viewport.pick(scene, context.camera, context.input.pointer_position_pixels);
    if (!preview) {
        return preview.error();
    }
    if (!preview.value().has_value()) {
        measurement_.clear_preview();
        return {};
    }

    return measurement_.update_preview(scene, *preview.value());
}

MeasurementTool& ToolCoordinator::measurement() noexcept
{
    return measurement_;
}

const MeasurementTool& ToolCoordinator::measurement() const noexcept
{
    return measurement_;
}

SelectionTool& ToolCoordinator::selection() noexcept
{
    return selection_;
}

const SelectionTool& ToolCoordinator::selection() const noexcept
{
    return selection_;
}
const char* tool_name(ViewerTool tool) noexcept
{
    switch (tool) {
    case ViewerTool::navigation:
        return "Navigation Mode";
    case ViewerTool::selection:
        return "Selection Mode";
    case ViewerTool::distance_measurement:
        return "Measure Mode";
    }
    return "Navigation Mode";
}

const char* measurement_state_name(DistanceMeasurementState state) noexcept
{
    switch (state) {
    case DistanceMeasurementState::empty:
        return "Empty";
    case DistanceMeasurementState::awaiting_first_point:
        return "Select first point";
    case DistanceMeasurementState::awaiting_second_point:
        return "Select second point";
    case DistanceMeasurementState::complete:
        return "Complete";
    }
    return "Empty";
}

} // namespace elf3d::viewer
