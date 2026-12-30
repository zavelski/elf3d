#pragma once

#include <elf3d/app/application.h>
#include <elf3d/elf3d.h>

#include <imgui.h>

#include <span>
#include <string>

#include "viewer_commands.hpp"
#include "viewer_component_state.hpp"
#include "viewer_scene_session.hpp"
#include "viewer_selection_actions.hpp"
#include "viewer_tools.hpp"

namespace elf3d::viewer {

[[nodiscard]] std::string entity_label(const SceneSession& scene, EntityId entity);
[[nodiscard]] std::string selected_entity_label(const SceneSession& scene,
                                                const SelectionSnapshot& selection);
void build_model_information(ImGuiID dockspace_id, ViewerFrameContext& state,
                             const SceneSession& scene);
void build_tool_display_settings(ViewerFrameContext& state, ViewerTool tool);
void build_navigation_settings(ViewerFrameContext& state, Viewport& viewport, ViewerTool tool,
                               ViewerTool active);
void build_selection_settings(ViewerFrameContext& state, Viewport& viewport,
                              SelectionTool& selection);
[[nodiscard]] DistanceMeasurementSettings edit_measurement_settings(ViewerFrameContext& state,
                                                                    MeasurementTool& measurement);
void build_view_settings(ViewerFrameContext& state, ViewerCommandDispatcher& commands);
void build_additional_diagnostics(ViewerFrameContext& state, const SceneSession& scene,
                                  const Viewport& viewport);
void build_workspace_dialogs(ViewerFrameContext& state, ViewerPreferencesState& preferences);
void build_selection_panel(ImGuiID dockspace_id, const SelectionActionContext& context);
void build_measurement_panel(ImGuiID dockspace_id, ViewerFrameContext& state,
                             const SceneSession& scene, Viewport& viewport, ToolCoordinator& tools);
void build_scene_hierarchy_panel(ViewerFrameContext& state, SceneSession& scene, Viewport& viewport,
                                 ToolCoordinator& tools, ViewerCommandDispatcher& commands);

void build_error_modal(ViewerFrameContext& state);
void build_save_error_modal(ViewerFrameContext& state);
void build_status_bar(const ViewerFrameContext& state, const Engine& engine,
                      const SceneSession& scene, const Viewport& viewport,
                      const ToolCoordinator& tools);
[[nodiscard]] std::span<const WindowIconImage> viewer_window_icon(const ViewerFrameContext& state);
void build_about_window(ViewerFrameContext& state);
void build_help_window(ViewerFrameContext& state, const SceneSession& scene,
                       const Viewport& viewport);

} // namespace elf3d::viewer
