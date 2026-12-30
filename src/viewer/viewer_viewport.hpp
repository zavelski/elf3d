#pragma once

#include <elf3d/app/application.h>
#include <elf3d/elf3d.h>

#include <imgui.h>

#include <array>
#include <optional>
#include <string>

#include "viewer_component_state.hpp"
#include "viewer_scene_session.hpp"
#include "viewer_tools.hpp"

namespace elf3d::viewer {

struct ViewPanelContext {
    ImGuiID dockspace_id;
    ViewerFrameContext& state;
    Viewport& viewport;
    SceneSession& scene;
    ToolCoordinator& tools;
    ApplicationUiContext& application;
    InteractionOwnerId interaction_owner;
    InteractionRegionId& interaction_region;
    bool selection_changes_allowed = true;
};

[[nodiscard]] bool has_nonzero_extent(Extent2D extent) noexcept;
[[nodiscard]] bool navigation_blocked_by_modal() noexcept;
[[nodiscard]] NavigationInput
viewport_input_from_framework(const ViewerFrameContext& state, const InputSnapshot& snapshot,
                              const InteractionRegionInput& region) noexcept;
void set_viewport_error(ViewerFrameContext state, const Error& error);
[[nodiscard]] RetainedViewportFrameKey viewport_frame_key(const ViewerFrameContext& state,
                                                          const SceneSession& scene,
                                                          const Viewport& viewport,
                                                          const ToolCoordinator& tools);
[[nodiscard]] bool viewport_frame_render_required(const ViewerFrameContext& state,
                                                  const RetainedViewportFrameKey& key,
                                                  const Viewport& viewport) noexcept;
[[nodiscard]] bool
viewport_frame_render_required(const std::optional<RetainedViewportFrameKey>& previous_frame,
                               const RetainedViewportFrameKey& key, bool framebuffer_valid,
                               bool pointer_navigation_captured) noexcept;
bool color_control(const char* label, std::array<float, 4>& rgba);
void apply_view_display_transform(ViewerRenderingState& state, Viewport& viewport) noexcept;
[[nodiscard]] std::string format_distance(double meters, LengthDisplayUnit unit);
void draw_view_feedback(const ViewPanelContext& context, ImVec2 origin, ImVec2 size);
[[nodiscard]] bool route_measurement_handle(const ViewPanelContext& context, ImVec2 size,
                                            const InteractionRegionInput& input);
struct BrowserPanelContext;
void update_linked_hover(const ViewPanelContext& context, float pixel_scale);
void observe_hover_row(BrowserPanelContext& context, const BrowserRow& row);
void draw_hover_row(ImDrawList& draw, const LinkedHover& hover);

[[nodiscard]] OrbitOrientation standard_view(Float3 towards_eye) noexcept;
[[nodiscard]] OrbitOrientation snap_view(OrbitOrientation free_pose, Float3& snapped) noexcept;
struct WidgetLayout {
    ImVec2 center;
    float radius = 0;
};
[[nodiscard]] Float3 orientation_geometry(OrientationWidget widget, OrbitOrientation pose,
                                          WidgetLayout bounds, ImVec2 pointer, bool paint);
void build_orientation_menu(ViewerFrameContext& state, ViewerTool tool, bool enabled);
bool route_orientation(const ViewPanelContext& context, ImVec2 origin, ImVec2 size,
                       const InteractionRegionInput& input);
void draw_orientation(const ViewPanelContext& context, ImVec2 origin, ImVec2 size);
void build_3d_view(const ViewPanelContext& context);

} // namespace elf3d::viewer
