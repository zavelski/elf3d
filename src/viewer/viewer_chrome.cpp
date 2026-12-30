#include "viewer_chrome.hpp"
#include "viewer_browser.hpp"
#include "viewer_layout.hpp"
#include "viewer_toolbar.h"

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
                       ViewerCommandDispatcher& commands, bool selected)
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

void build_window_menu(ViewerFrameContext& state, ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("Window")) {
        return;
    }
    ImGui::MenuItem("3D View", nullptr, &state.shell.show_3d_view);
    ImGui::MenuItem("Scene Browser", nullptr, &state.shell.show_scene_hierarchy);
    ImGui::MenuItem("Model Information", nullptr, &state.shell.show_model_information);
    ImGui::MenuItem("Properties", nullptr, &state.shell.show_selection_panel);
    ImGui::MenuItem("Measurement", nullptr, &state.shell.show_measurement_panel);
    ImGui::Separator();
    if (ImGui::MenuItem("Reset Dock Layout")) {
        commands.emit(ResetViewerLayoutCommand{});
    }
    command_menu_item("Save Settings", nullptr, SaveViewerSettingsCommand{}, commands);
    tooltip("Save current appearance, graphics, visualization, browser options and workspace "
            "layout for "
            "future launches. Changes are otherwise kept only for this session.");
    command_menu_item("Reset Settings", nullptr, ResetViewerSettingsCommand{}, commands);
    tooltip("Restore default appearance, graphics, visualization, browser options and workspace "
            "layout. "
            "Remove this Viewer's saved settings so future launches also start with defaults.");
    ImGui::EndMenu();
}

void build_tools_menu(const ToolCoordinator& tools, ViewerCommandDispatcher& commands)
{
    const auto active = tools.active_tool();
    command_menu_item("Navigation Mode", "N", ActivateViewerToolCommand{ViewerTool::navigation},
                      commands, active == ViewerTool::navigation);
    command_menu_item("Selection Mode", "Shift+S", ActivateViewerToolCommand{ViewerTool::selection},
                      commands, active == ViewerTool::selection);
    command_menu_item("Measure Mode", "M",
                      ActivateViewerToolCommand{ViewerTool::distance_measurement}, commands,
                      active == ViewerTool::distance_measurement);
}

void build_camera_menu(ViewerFrameContext& state, elf3d::Viewport& viewport, ViewerTool tool,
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
    if (ImGui::BeginMenu("Standard Views")) {
        build_orientation_menu(state, tool, navigation_enabled);
        ImGui::EndMenu();
    }
    if (ImGui::MenuItem("Enable Navigation", nullptr, navigation_enabled)) {
        state.shell.tuning_for(tool).enabled = !navigation_enabled;
        viewport.set_navigation_enabled(!navigation_enabled);
    }
    if (ImGui::MenuItem("Navigation Settings...")) {
        state.shell.request_navigation(tool);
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
        state.shell.toolbar_options.request(ToolbarItem::select);
    }
}

void build_selection_menu(ViewerFrameContext& state, elf3d::Viewport& viewport,
                          ToolCoordinator& tools, ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("Selection")) {
        return;
    }

    build_selected_entity_menu(commands);
    const auto hidden = tools.last_hidden(commands.capabilities().scene);
    if (ImGui::MenuItem("Restore Last Hidden", nullptr, false,
                        hidden.has_value() && !commands.capabilities().model_busy))
        commands.emit(SetEntityVisibilityCommand{*hidden, true, EntityVisibilityScope::local});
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
        state.shell.toolbar_options.request(ToolbarItem::measure);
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
    if (ImGui::MenuItem(state.product.about_title.data())) {
        state.shell.show_about = true;
    }
    ImGui::EndMenu();
}

void build_render_view_menu(ViewerFrameContext& state, Viewport& viewport, ViewerTool tool,
                            ViewerCommandDispatcher& commands)
{
    if (!ImGui::BeginMenu("View")) {
        return;
    }
    for (const auto preset : state.rendering.visualization.menu_modes()) {
        const auto index = static_cast<std::size_t>(preset);
        command_menu_item(visualization_catalog[index].name.data(), nullptr,
                          SetVisualizationPresetCommand{preset}, commands,
                          state.rendering.visualization.active == preset);
    }
    if (ImGui::MenuItem("Rendering Settings...")) {
        const auto slot = visualization_slot(state.rendering.visualization.active);
        state.shell.toolbar_options.request(
            static_cast<ToolbarItem>(static_cast<int>(ToolbarItem::pbr) + static_cast<int>(slot)));
    }
    command_menu_item("Backface Culling", nullptr,
                      SetBackfaceCullingCommand{!state.rendering.backface_culling_enabled},
                      commands, state.rendering.backface_culling_enabled);
    build_camera_menu(state, viewport, tool, commands);
    ImGui::EndMenu();
}

void tools_preferences(ViewerFrameContext& state, ViewerPreferencesState& preferences)
{
    ImGui::Separator();
    build_viewer_appearance_menu(preferences);
    if (ImGui::MenuItem("Customize..."))
        state.shell.show_customize = true;
    if (ImGui::MenuItem("Options..."))
        state.shell.show_options = true;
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
    build_render_view_menu(state, engine_viewport, tools.active_tool(), commands);
    if (ImGui::BeginMenu("Tools")) {
        build_tools_menu(tools, commands);
        build_measurement_menu(state, capabilities, commands);
        tools_preferences(state, build.preferences);
        ImGui::EndMenu();
    }
    build_window_menu(state, commands);
    build_help_menu(state);
    ImGui::EndMainMenuBar();
}

void tooltip(const char* text)
{
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled)) {
        ImGui::SetTooltip("%s", text);
    }
}

bool toolbar_hint_due()
{
    return !ImGui::IsAnyMouseDown() && !ImGui::IsMouseReleased(ImGuiMouseButton_Right) &&
           ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_NoSharedDelay |
                                ImGuiHoveredFlags_AllowWhenDisabled);
}

namespace {
void draw_options_corner()
{
    if (!ImGui::IsAnyMouseDown()) {
        const auto corner = ImGui::GetItemRectMax();
        const float side = ImGui::GetFontSize() * .28F;
        ImGui::GetWindowDrawList()->AddTriangleFilled(
            {corner.x - side - 2, corner.y - 2}, {corner.x - 2, corner.y - side - 2},
            {corner.x - 2, corner.y - 2}, ImGui::GetColorU32(ImGuiCol_Text));
    }
}

// A short diagonal crossing should not replace the controls underneath the pointer.
// Use the actual popup bounds, including the horizontal shift near the right edge.
bool crossing_toward_options(ToolbarOptionsState& state, ToolbarItem hovered,
                             const ImGuiWindow* popup)
{
    const auto& io = ImGui::GetIO();
    if (!popup || io.MouseDelta.y < 0)
        return false;
    const double now = ImGui::GetTime();
    if (state.pending == hovered)
        return now < state.pending_until;
    // Allow small vertical jitter while travelling along the row.
    if (io.MouseDelta.y <= ImAbs(io.MouseDelta.x) * .1F ||
        !ImGui::IsMousePosValid(&io.MousePosPrev))
        return false;
    const float distance = popup->Pos.y - io.MousePos.y;
    const float x = io.MousePos.x + io.MouseDelta.x * distance / io.MouseDelta.y;
    if (distance < 0 || x < popup->Pos.x - 6 || x > popup->Pos.x + popup->Size.x + 6)
        return false;
    state.pending = hovered;
    state.pending_until = now + .18;
    return true;
}
} // namespace

bool toolbar_options_corner_clicked()
{
    if (!ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        return false;
    const auto min = ImGui::GetItemRectMin();
    const auto max = ImGui::GetItemRectMax();
    const float extent = std::min(ImGui::GetFontSize() * .62F, (max.y - min.y) * .46F);
    const auto down = ImGui::GetIO().MouseClickedPos[ImGuiMouseButton_Left];
    return down.x >= max.x - extent && down.y >= max.y - extent && down.x < max.x && down.y < max.y;
}

bool options_menu_item(const char* label, bool selected)
{
    ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
    const bool action =
        ImGui::MenuItem(label, nullptr, selected) && !toolbar_options_corner_clicked();
    ImGui::PopItemFlag();
    if (action)
        ImGui::CloseCurrentPopup();
    return action;
}

void ToolbarOptionsRow::offer(ToolbarItem item)
{
    const float x = ImGui::GetItemRectMin().x;
    if (item == state.requested)
        requested_x = x;
    if (item == state.current) {
        current_visible = true;
        state.owner_x = x;
    }
    // A disabled primary action (e.g. Run with an empty plan) can still have options.
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled |
                              ImGuiHoveredFlags_AllowWhenBlockedByPopup))
        return;
    hovered = item;
    hovered_x = x;
    corner_click =
        toolbar_options_corner_clicked() && !ImGui::IsMouseDragPastThreshold(ImGuiMouseButton_Left);
    if (!state.pinned || state.current == item)
        draw_options_corner();
}

namespace {
ImGuiID options_id(ToolbarItem item)
{
    return ImGui::GetID(static_cast<int>(item));
}

bool switch_by_pointer(ToolbarOptionsRow& row, bool open, bool browsing)
{
    auto& state = row.state;
    const bool ready = row.hovered != ToolbarItem::none &&
                       (!open || row.hovered != state.current) && !ImGui::IsAnyMouseDown() &&
                       !ImGui::IsAnyItemActive();
    if (!ready) {
        state.pending = ToolbarItem::none;
        return false;
    }
    if (ImGui::IsMouseReleased(ImGuiMouseButton_Right) || row.corner_click)
        return true;
    if (!browsing)
        return false;
    return !crossing_toward_options(state, row.hovered,
                                    ImGui::GetCurrentContext()->OpenPopupStack[0].Window);
}

bool choose_options(ToolbarOptionsRow& row, bool open, bool browsing)
{
    auto& state = row.state;
    if (state.requested != ToolbarItem::none) {
        const auto next = state.requested;
        const bool navigation = state.request_navigation;
        state = {};
        state.current = next;
        state.external = true;
        state.select_navigation = navigation;
        state.select_first = !navigation;
        state.owner_x = row.requested_x > 0 ? row.requested_x : ImGui::GetWindowPos().x;
    } else if (switch_by_pointer(row, open, browsing)) {
        state = {};
        state.current = row.hovered;
        state.owner_x = row.hovered_x;
    } else {
        return false;
    }
    ImGui::OpenPopup(options_id(state.current));
    return true;
}

bool keep_stage_draft(ImGuiID id, bool open)
{
    // Keep an edited stage until Apply or Cancel even after an outside click.
    if (open)
        return true;
    if (!ImGui::GetCurrentContext()->OpenPopupStack.empty())
        return false;
    ImGui::OpenPopup(id);
    return true;
}
bool keep_options(ToolbarOptionsRow& row)
{
    auto& state = row.state;
    const auto& popups = ImGui::GetCurrentContext()->OpenPopupStack;
    const auto id = options_id(state.current);
    const bool open = ImGui::IsPopupOpen(id, 0);
    if (state.pinned)
        return keep_stage_draft(id, open);
    const bool browsing = open && popups.Size == 1;
    if (!popups.empty() && !browsing)
        return open;
    if (choose_options(row, open, browsing))
        return true;
    if (open && (row.current_visible || state.external))
        return true;
    if (open)
        ImGui::ClosePopupToLevel(0, true);
    state = {};
    return false;
}
} // namespace

bool ToolbarOptionsRow::begin()
{
    if (!keep_options(*this))
        return false;
    const auto id = options_id(state.current);

    const auto* viewport = ImGui::GetWindowViewport();
    const auto top = ImGui::GetWindowPos().y + ImGui::GetWindowSize().y;
    const float em = ImGui::GetFontSize();
    const float width = std::max(1.F, std::min(viewport->WorkSize.x - em, 26 * em));
    const float left = viewport->WorkPos.x;
    const float right_edge = left + viewport->WorkSize.x;
    const float x = std::clamp(state.owner_x, left, std::max(left, right_edge - width));
    const float height = std::max(1.F, viewport->WorkPos.y + viewport->WorkSize.y - top - 4);
    ImGui::SetNextWindowPos({x, top});
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, height});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {em * .65F, em * .5F});
    constexpr auto flags = ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar |
                           ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove;
    const bool visible = ImGui::BeginPopupEx(id, flags);
    ImGui::PopStyleVar();
    return visible;
}

// Nested menus keep their own popup stack and native placement.
bool begin_toolbar_options(const char* name)
{
    const bool hovered = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled);
    if (hovered)
        draw_options_corner();
    if (hovered &&
        (ImGui::IsMouseReleased(ImGuiMouseButton_Right) || toolbar_options_corner_clicked()))
        ImGui::OpenPopup(name);
    if (!ImGui::IsPopupOpen(name))
        return false;
    const auto work = ImGui::GetWindowViewport()->WorkSize;
    const float em = ImGui::GetFontSize();
    const float width = std::max(1.F, std::min(work.x - em, 26 * em));
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, work.y * .90F});
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {em * .65F, em * .5F});
    const bool open = ImGui::BeginPopup(name);
    ImGui::PopStyleVar();
    return open;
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
    ImGui::DockBuilderDockWindow("Model Information", right_bottom);
    ImGui::DockBuilderDockWindow("Scene Browser", right);
    ImGui::DockBuilderDockWindow("Properties", right_bottom);
    ImGui::DockBuilderDockWindow("Measurement", right_bottom);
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
    bool dark = false;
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
    const bool focused = (context.tab_bar->Flags & ImGuiTabBarFlags_IsFocused) != 0;
    const ImU32 background = ImGui::GetColorU32(
        context.dark && !focused ? ImGuiCol_TabDimmedSelected : ImGuiCol_TabSelected);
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

void draw_compact_tab_close_buttons(ImGuiDockNode* node, bool dark)
{
    if (node == nullptr) {
        return;
    }
    draw_compact_tab_close_buttons(node->ChildNodes[0], dark);
    draw_compact_tab_close_buttons(node->ChildNodes[1], dark);

    ImGuiTabBar* tab_bar = node->TabBar;
    if (tab_bar == nullptr || node->HostWindow == nullptr) {
        return;
    }

    const CompactTabCloseContext context{tab_bar, node->HostWindow->DrawList, ImGui::GetFontSize(),
                                         tab_bar->FramePadding, dark};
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
        const bool dark =
            state.presentation.applied_appearance.value_or(ViewerAppearance{}).theme ==
            ViewerTheme::dark;
        if (dark)
            ImGui::PushStyleColor(ImGuiCol_TitleBgActive,
                                  ImGui::GetStyleColorVec4(ImGuiCol_TitleBg));
        ImGui::DockSpace(dockspace_id, ImVec2{0.0F, 0.0F}, ImGuiDockNodeFlags_None);
        draw_compact_tab_close_buttons(ImGui::DockBuilderGetNode(dockspace_id), dark);
        if (dark)
            ImGui::PopStyleColor();
    }
    ImGui::End();
    ImGui::PopStyleVar();
    return dockspace_id;
}

} // namespace elf3d::viewer
