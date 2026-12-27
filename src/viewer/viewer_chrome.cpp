#include "viewer_chrome.hpp"
#include "viewer_browser.hpp"
#include "viewer_layout.hpp"

#include "viewer_ui.hpp"
#include "viewer_viewport.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>

namespace elf3d::viewer {

void command_menu_item(const char* label, const char* shortcut, const ViewerCommand& command,
                       ViewerCommandDispatcher& commands, bool selected = false)
{
    const auto& capabilities = commands.capabilities();
    const bool enabled = viewer_command_enabled(command, capabilities);
    if (ImGui::MenuItem(label, shortcut, selected, enabled))
        commands.emit(command);
    if (!enabled)
        tooltip(viewer_command_disabled_reason(command, capabilities));
}

void build_file_menu(ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("File"))
        return;
    command_menu_item("Open...", "Ctrl+O", ShowOpenDialogCommand{}, commands);
    command_menu_item("Save As...", "Ctrl+S", ShowSaveDialogCommand{}, commands);
    ImGui::Separator();
    command_menu_item("Reload", nullptr, ReloadSceneCommand{}, commands);
    command_menu_item("Close Scene", nullptr, CloseSceneCommand{}, commands);
    ImGui::Separator();
    command_menu_item("Exit", nullptr, ExitViewerCommand{}, commands);
    ImGui::EndMenu();
}

void build_graphics_menu(ViewerPreferencesState& preferences,
                         const ViewerGraphicsDiagnosticsState& diagnostics)
{
    if (!ImGui::BeginMenu("Graphics"))
        return;
    if (ImGui::MenuItem("Force D24 depth buffer", nullptr, &preferences.force_d24_depth_buffer))
        mark_viewer_preferences_changed(preferences);
    tooltip("Use Window > Save Settings, then restart Viewer. Clearing this setting restores "
            "automatic selection unless ELF3D_FORCE_D24=1 is set.");
    ImGui::TextDisabled("Active viewport depth  %s",
                        diagnostics.viewport_uses_reversed_z ? "Reversed-Z / D32F" : "D24");
    ImGui::EndMenu();
}

void build_window_menu(ViewerFrameContext& state, ViewerCommandDispatcher& commands,
                       ViewerPreferencesState& preferences)
{
    if (!ImGui::BeginMenu("Window")) {
        return;
    }
    ImGui::MenuItem("3D View", nullptr, &state.shell.show_3d_view);
    ImGui::MenuItem("Scene Browser", nullptr, &state.shell.show_scene_hierarchy);
    ImGui::MenuItem("Model Information", nullptr, &state.shell.show_model_information);
    ImGui::MenuItem("Rendering", nullptr, &state.shell.show_rendering_panel);
    ImGui::MenuItem("Properties", nullptr, &state.shell.show_selection_panel);
    ImGui::MenuItem("Measurement", nullptr, &state.shell.show_measurement_panel);
    ImGui::MenuItem("Status Bar", nullptr, &state.shell.show_status_bar);
    build_viewer_appearance_menu(preferences);
    build_graphics_menu(preferences, state.diagnostics);
    if (ImGui::MenuItem("Reset Dock Layout")) {
        commands.emit(ResetViewerLayoutCommand{});
    }
    ImGui::Separator();
    command_menu_item("Save Settings", nullptr, SaveViewerSettingsCommand{}, commands);
    tooltip("Save current appearance, graphics, visualization, browser options and workspace "
            "layout for "
            "future launches. Changes are otherwise kept only for this session.");
    command_menu_item("Reset Settings", nullptr, ResetViewerSettingsCommand{}, commands);
    tooltip("Restore default appearance, graphics, visualization, browser options and workspace "
            "layout. "
            "Remove this Viewer's saved settings so future launches also start with defaults.");
    if (preferences.requested_save)
        ImGui::TextDisabled("Updating settings...");
    else if (preferences.write_error)
        ImGui::TextWrapped("Settings update failed: %s", preferences.write_error->message());
    else if (preferences.saved_revision != 0)
        ImGui::TextDisabled("Settings updated. Further changes require Save Settings.");
    ImGui::EndMenu();
}

void build_tools_menu(const ToolCoordinator& tools, ViewerCommandDispatcher& commands)
{
    const auto active = tools.active_tool();
    command_menu_item("Select", "Shift+S", ActivateViewerToolCommand{ViewerTool::selection},
                      commands, active == ViewerTool::selection);
    command_menu_item("Measure Distance", "M",
                      ActivateViewerToolCommand{ViewerTool::distance_measurement}, commands,
                      active == ViewerTool::distance_measurement);
}

void build_camera_menu(ViewerFrameContext& state, elf3d::Viewport& viewport,
                       ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("Camera")) {
        return;
    }
    command_menu_item("Fit to Scene", "F", FitViewCommand{}, commands);
    command_menu_item("Frame Selected", "Shift+F", FrameSelectionCommand{}, commands);
    command_menu_item("Reset View", "Home", ResetViewCommand{}, commands);
    ImGui::Separator();
    const bool navigation_enabled = viewport.navigation_enabled();
    if (ImGui::MenuItem("Enable Navigation", nullptr, navigation_enabled)) {
        viewport.set_navigation_enabled(!navigation_enabled);
    }
    if (ImGui::MenuItem("Navigation Settings...")) {
        state.shell.show_navigation_settings = true;
    }
    ImGui::EndMenu();
}

void build_selected_entity_menu(ViewerCommandDispatcher& commands)
{
    command_menu_item("Select All Objects", nullptr, SelectAllEntitiesCommand{}, commands);
    command_menu_item("Clear Selection", nullptr, ClearSelectionCommand{}, commands);
    command_menu_item("Frame Selected", "Shift+F", FrameSelectionCommand{}, commands);
    command_menu_item("Hide Selected", nullptr, SetSelectionVisibilityCommand{false}, commands);
    command_menu_item("Show Selected", nullptr, SetSelectionVisibilityCommand{true}, commands);
    command_menu_item("Isolate Selected", nullptr, IsolateSelectionCommand{}, commands);
}

void build_scene_visibility_menu(ViewerCommandDispatcher& commands)
{
    ImGui::Separator();
    command_menu_item("Show All", nullptr, ShowAllEntitiesCommand{}, commands);
    command_menu_item("Exit Isolation", nullptr, ExitIsolationCommand{}, commands);
}

void build_selection_options_menu(ViewerFrameContext& state, elf3d::Viewport& viewport,
                                  ToolCoordinator& tools)
{
    ImGui::Separator();
    const bool selection_enabled = tools.selection().enabled();
    if (ImGui::MenuItem("Enable Viewport Selection", nullptr, selection_enabled)) {
        tools.selection().set_enabled(!selection_enabled);
        if (selection_enabled) {
            tools.selection().clear(viewport);
        }
    }
    if (ImGui::MenuItem("Selection Settings...")) {
        state.shell.show_selection_panel = true;
        state.shell.expand_selection_settings = true;
    }
}

void build_selection_menu(ViewerFrameContext& state, elf3d::Viewport& viewport,
                          ToolCoordinator& tools, ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("Selection")) {
        return;
    }

    build_selected_entity_menu(commands);
    build_scene_visibility_menu(commands);
    build_selection_options_menu(state, viewport, tools);
    ImGui::EndMenu();
}

void build_measurement_menu(ViewerFrameContext& state, const ViewerCapabilitySnapshot& capabilities,
                            ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("Measurement")) {
        return;
    }
    ImGui::BeginDisabled(!capabilities.measurement_incomplete);
    if (ImGui::MenuItem("Cancel Current", "Escape")) {
        commands.emit(CancelMeasurementCommand{});
    }
    ImGui::EndDisabled();
    ImGui::BeginDisabled(!capabilities.has_measurement);
    if (ImGui::MenuItem("Clear Measurement", "Delete")) {
        commands.emit(ClearMeasurementCommand{});
    }
    ImGui::EndDisabled();
    if (ImGui::MenuItem("Measurement Settings...")) {
        state.shell.show_measurement_panel = true;
    }
    ImGui::EndMenu();
}

void build_help_menu(ViewerFrameContext& state)
{
    if (!ImGui::BeginMenu("Help")) {
        return;
    }
    if (ImGui::MenuItem("Shortcuts"))
        state.shell.help_topic = ViewerHelpTopic::shortcuts;
    if (ImGui::MenuItem("Supported Model Limitations"))
        state.shell.help_topic = ViewerHelpTopic::model_limits;
    if (ImGui::MenuItem("Diagnostics"))
        state.shell.help_topic = ViewerHelpTopic::diagnostics;
    ImGui::Separator();
    if (ImGui::MenuItem("About Elf3D")) {
        state.shell.show_about = true;
    }
    ImGui::EndMenu();
}

void build_render_view_menu(ViewerFrameContext& state, Viewport& viewport,
                            ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("View")) {
        return;
    }
    for (std::size_t index = 0; index < visualization_catalog.size(); ++index) {
        const auto preset = static_cast<VisualizationPreset>(index);
        command_menu_item(visualization_catalog[index].name.data(), nullptr,
                          SetVisualizationPresetCommand{preset}, commands,
                          state.rendering.visualization.active == preset);
    }
    if (ImGui::MenuItem("Rendering Settings...")) {
        state.shell.show_rendering_panel = true;
        state.shell.focus_rendering_panel = true;
    }
    command_menu_item("Backface Culling", nullptr,
                      SetBackfaceCullingCommand{!state.rendering.backface_culling_enabled},
                      commands, state.rendering.backface_culling_enabled);
    build_camera_menu(state, viewport, commands);
    ImGui::EndMenu();
}

void build_main_menu(const ToolbarBuildContext& build)
{
    auto& state = build.state;
    auto& engine_viewport = build.viewport;
    auto& tools = build.tools;
    const auto& capabilities = build.capabilities;
    auto& commands = build.commands;
    if (!ImGui::BeginMainMenuBar()) {
        state.shell.main_menu_height = ImGui::GetFrameHeight();
        return;
    }
    state.shell.main_menu_height = ImGui::GetWindowSize().y;
    build_file_menu(commands);
    build_selection_menu(state, engine_viewport, tools, commands);
    build_render_view_menu(state, engine_viewport, commands);
    if (ImGui::BeginMenu("Tools")) {
        build_tools_menu(tools, commands);
        build_measurement_menu(state, capabilities, commands);
        ImGui::EndMenu();
    }
    build_window_menu(state, commands, build.preferences);
    build_help_menu(state);
    ImGui::EndMainMenuBar();
}

void tooltip(const char* text)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", text);
    }
}

struct DockLayoutNodes {
    ImGuiID center = 0;
    ImGuiID right = 0;
    ImGuiID right_bottom = 0;
};

[[nodiscard]] DockLayoutNodes
initialize_default_dock_layout(ImGuiID dockspace_id, ImVec2 dockspace_size, float right_fraction)
{
    ImGui::DockBuilderRemoveNode(dockspace_id);
    ImGui::DockBuilderAddNode(dockspace_id, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace_id, dockspace_size);

    ImGuiID center = dockspace_id;
    ImGuiID right =
        ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, right_fraction, nullptr, &center);
    const ImGuiID right_bottom =
        ImGui::DockBuilderSplitNode(right, ImGuiDir_Down, 0.32F, nullptr, &right);

    ImGui::DockBuilderDockWindow("3D View", center);
    ImGui::DockBuilderDockWindow("Model Information", center);
    ImGui::DockBuilderDockWindow("Scene Browser", right);
    ImGui::DockBuilderDockWindow("Properties", right_bottom);
    ImGui::DockBuilderDockWindow("Rendering", right_bottom);
    ImGui::DockBuilderDockWindow("Measurement", right_bottom);
    ImGui::DockBuilderDockWindow("Navigation Settings", right_bottom);
    ImGui::DockBuilderFinish(dockspace_id);
    return DockLayoutNodes{center, right, right_bottom};
}

[[nodiscard]] float reset_dock_width_fraction(const ViewerShellState& shell, ImVec2 size)
{
    const auto* right = ImGui::DockBuilderGetNode(shell.dock_right_id);
    if (!right || right->Size.x <= 0 || !shell.dock_layout_initialized)
        return side_dock_width_fraction;
    // Keep the actual column width, including a user-adjusted splitter, rather
    // than widening it to a fresh percentage after maximizing the window.
    const float available = std::max(1.0F, size.x - ImGui::GetStyle().DockingSeparatorSize);
    const float minimum = std::min(0.5F, ImGui::GetStyle().WindowMinSize.x / available);
    return std::clamp(right->Size.x / available, minimum, 1.0F - minimum);
}

void set_default_dock(ImGuiID dock_id, bool force)
{
    if (dock_id != 0) {
        ImGui::SetNextWindowDockID(dock_id, force ? ImGuiCond_Always : ImGuiCond_FirstUseEver);
    }
}

struct CompactTabCloseContext {
    ImGuiTabBar* tab_bar = nullptr;
    ImDrawList* draw_list = nullptr;
    float button_size = 0.0F;
    ImVec2 frame_padding;
};

void draw_compact_tab_close_button(const CompactTabCloseContext& context, const ImGuiTabItem& tab)
{
    if (tab.Window == nullptr || !tab.Window->HasCloseButton || tab.Width <= 0.0F) {
        return;
    }

    const ImRect tab_rect{
        ImVec2{context.tab_bar->BarRect.Min.x + tab.Offset, context.tab_bar->BarRect.Min.y},
        ImVec2{context.tab_bar->BarRect.Min.x + tab.Offset + tab.Width,
               context.tab_bar->BarRect.Max.y}};
    const bool selected = tab.ID == context.tab_bar->SelectedTabId;
    if (!selected) {
        return;
    }

    const ImVec2 button_pos{
        std::max(tab_rect.Min.x, tab_rect.Max.x - context.frame_padding.x - context.button_size),
        tab_rect.Min.y + context.frame_padding.y};
    const ImRect button_rect{
        button_pos, ImVec2{button_pos.x + context.button_size, button_pos.y + context.button_size}};
    const ImU32 background = ImGui::GetColorU32(ImGuiCol_TabActive);
    context.draw_list->AddRectFilled(button_rect.Min, button_rect.Max, background);

    const ImVec2 raw_center = button_rect.GetCenter();
    const ImVec2 center{raw_center.x - 0.5F, raw_center.y - 0.5F};
    const float extent = context.button_size * 0.18F;
    const float thickness = std::max(1.0F, context.button_size * 0.055F);
    const ImU32 color = ImGui::GetColorU32(ImGuiCol_Text);
    context.draw_list->AddLine(ImVec2{center.x + extent, center.y + extent},
                               ImVec2{center.x - extent, center.y - extent}, color, thickness);
    context.draw_list->AddLine(ImVec2{center.x + extent, center.y - extent},
                               ImVec2{center.x - extent, center.y + extent}, color, thickness);
}

void draw_compact_tab_close_buttons(ImGuiDockNode* node)
{
    if (node == nullptr) {
        return;
    }
    draw_compact_tab_close_buttons(node->ChildNodes[0]);
    draw_compact_tab_close_buttons(node->ChildNodes[1]);

    ImGuiTabBar* tab_bar = node->TabBar;
    if (tab_bar == nullptr || node->HostWindow == nullptr) {
        return;
    }

    const CompactTabCloseContext context{tab_bar, node->HostWindow->DrawList, ImGui::GetFontSize(),
                                         tab_bar->FramePadding};
    for (int index = 0; index < tab_bar->Tabs.Size; ++index) {
        draw_compact_tab_close_button(context, tab_bar->Tabs[index]);
    }
}

ImGuiID build_main_dockspace(ViewerFrameContext& state)
{
    if (state.shell.reset_all_layout_settings) {
        reset_viewer_layout_settings();
        state.shell.reset_all_layout_settings = false;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float status_height = state.shell.show_status_bar ? ImGui::GetFrameHeight() : 0.0F;
    const float top = state.shell.main_menu_height + state.shell.toolbar_height;
    const float height = std::max(1.0F, viewport->Size.y - top - status_height);
    ImGui::SetNextWindowPos(ImVec2{viewport->Pos.x, viewport->Pos.y + top});
    ImGui::SetNextWindowSize(ImVec2{viewport->Size.x, height});
    ImGui::SetNextWindowViewport(viewport->ID);
    constexpr ImGuiWindowFlags window_flags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
        ImGuiWindowFlags_NoNavFocus;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{0.0F, 0.0F});
    ImGui::Begin("##Elf3DDockspaceHost", nullptr, window_flags);
    const ImGuiID dockspace_id = ImGui::GetID("Elf3DDockspace");
    adopt_saved_viewer_layout(state.shell, dockspace_id);
    if (state.shell.reset_dock_layout || !state.shell.dock_layout_initialized ||
        ImGui::DockBuilderGetNode(dockspace_id) == nullptr) {
        const ImVec2 dockspace_size = ImGui::GetContentRegionAvail();
        if (dockspace_size.x > 0.0F && dockspace_size.y > 0.0F) {
            const DockLayoutNodes nodes = initialize_default_dock_layout(
                dockspace_id, dockspace_size,
                reset_dock_width_fraction(state.shell, dockspace_size));
            state.shell.dock_center_id = nodes.center;
            state.shell.dock_right_id = nodes.right;
            state.shell.dock_right_bottom_id = nodes.right_bottom;
            state.shell.reset_dock_layout = false;
            state.shell.dock_layout_initialized = true;
            state.shell.apply_dock_layout = true;
        }
    }
    {
        const ScopedFont panel_title_font{state.presentation.panel_title_font};
        ImGui::DockSpace(dockspace_id, ImVec2{0.0F, 0.0F}, ImGuiDockNodeFlags_None);
        draw_compact_tab_close_buttons(ImGui::DockBuilderGetNode(dockspace_id));
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return dockspace_id;
}

} // namespace elf3d::viewer
