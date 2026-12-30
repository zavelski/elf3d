#include "viewer_toolbar.h"
#include "viewer_browser.hpp"
#include "viewer_chrome.hpp"
#include "viewer_components.hpp"
#include "viewer_rendering_controls.hpp"
#include "viewer_ui.hpp"
#include <algorithm>
#include <array>
#include <imgui.h>
#include <optional>

namespace elf3d::viewer {
void draw_toolbar_icon(const ToolbarTexture& texture, float size, float brightness)
{
    const auto minimum = ImGui::GetItemRectMin();
    const float inset = (size - (size - 6) * 0.8F) * 0.5F;
    if (texture.is_valid())
        ImGui::GetWindowDrawList()->AddImage(
            texture.texture_ref(), {minimum.x + inset, minimum.y + inset},
            {minimum.x + size - inset, minimum.y + size - inset}, {0, 0}, {1, 1},
            ImGui::GetColorU32(ImVec4{brightness, brightness, brightness, 1}));
    else
        ImGui::GetWindowDrawList()->AddText({minimum.x + inset, minimum.y + inset},
                                            ImGui::GetColorU32(ImGuiCol_Text), "?");
}

namespace {
constexpr float toolbar_button_frame_padding = 3.0F;
constexpr float toolbar_button_vertical_margin = 7.0F;
constexpr float toolbar_button_visual_center_offset = -0.5F;

struct ToolbarButtonDescription {
    const char* id = nullptr;
    const char* tooltip = nullptr;
    float icon_size = 0.0F;
    bool active = false;
    bool enabled = true;
    ToolbarItem item{};
};

bool has_command_options(ToolbarItem item)
{
    return item != ToolbarItem::open && item != ToolbarItem::save;
}

void draw_navigation_icon(bool active)
{
    auto* draw = ImGui::GetWindowDrawList();
    const auto a = ImGui::GetItemRectMin();
    const auto b = ImGui::GetItemRectMax();
    const ImVec2 center{(a.x + b.x) * .5F, (a.y + b.y) * .5F};
    const float unit = (b.x - a.x - 2 * toolbar_button_frame_padding) / 40.F;
    const auto paint = [active](ImU32 color, int gray) {
        return ImGui::GetColorU32(active ? color : IM_COL32(gray, gray, gray, 255));
    };
    const auto ink = paint(IM_COL32(19, 57, 69, 255), 141);
    const auto arrow = [&](float side, ImU32 color) {
        const auto point = [&](float x, float y) {
            return ImVec2{center.x + side * x * unit, center.y + side * y * unit};
        };
        const auto start = point(-11, 0), end = point(7, -8);
        const auto left = point(2, -6), tip = point(11, -4), right = point(8, -13);
        draw->AddBezierCubic(start, point(-11, -10), point(-1, -14), end, ink, 4 * unit);
        draw->AddBezierCubic(start, point(-11, -10), point(-1, -14), end, color, 2 * unit);
        draw->AddTriangleFilled(right, tip, left, color);
        draw->AddTriangle(left, tip, right, ink, unit);
    };
    arrow(1, paint(IM_COL32(255, 202, 73, 255), 209));
    arrow(-1, paint(IM_COL32(68, 222, 186, 255), 191));
    draw->AddCircleFilled(center, 6 * unit, paint(IM_COL32(43, 141, 206, 255), 171));
    draw->AddCircleFilled({center.x - unit, center.y - unit}, 4.5F * unit,
                          paint(IM_COL32(102, 221, 241, 255), 205));
    draw->AddCircleFilled({center.x - 2 * unit, center.y - 2 * unit}, 1.6F * unit,
                          paint(IM_COL32_WHITE, 234));
    draw->AddCircle(center, 6 * unit, ink, 0, unit);
}

bool toolbar_button(const ToolbarIcons& icons, std::optional<ToolbarIcon> icon,
                    const ToolbarButtonDescription& description)
{
    const ImVec2 image_size{description.icon_size, description.icon_size};
    const ImVec2 fallback_size{description.icon_size + 6.0F, description.icon_size + 6.0F};
    const ImVec4 transparent{0.0F, 0.0F, 0.0F, 0.0F};

    ImGui::PushID(description.id);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2{toolbar_button_frame_padding, toolbar_button_frame_padding});
    ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, .45F);
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4{});
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetColorU32(ImGuiCol_Text, .09F));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImGui::GetColorU32(ImGuiCol_Text, .16F));
    ImGui::BeginDisabled(!description.enabled);

    bool pressed = false;
    if (icon) {
        const auto& texture = icons.texture(*icon);
        pressed = texture.is_valid()
                      ? ImGui::ImageButton("image", texture.texture_ref(), image_size, ImVec2{0, 0},
                                           ImVec2{1, 1}, transparent)
                      : ImGui::Button("?", fallback_size);
    } else {
        pressed = ImGui::Button("##orbit", fallback_size);
        draw_navigation_icon(description.active);
    }
    ImGui::EndDisabled();
    if (description.enabled && toolbar_hint_due())
        ImGui::SetTooltip("%s%s", description.tooltip,
                          has_command_options(description.item) ? "\nRight-click for options."
                                                                : "");
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return description.enabled && pressed &&
           (!has_command_options(description.item) || !toolbar_options_corner_clicked());
}

struct ToolbarContext {
    ToolbarOptionsRow& options;
    ViewerFrameContext* state = nullptr;
    const ToolbarIcons* icons = nullptr;
    elf3d::Viewport* viewport = nullptr;
    ToolCoordinator* tools = nullptr;
    const ViewerCapabilitySnapshot* capabilities = nullptr;
    ViewerCommandDispatcher* commands = nullptr;
    float icon_size = 0.0F;
    const ViewerToolbarLayout* layout = nullptr;
    ViewerToolbarObservation* observation = nullptr;
};

void camera_options(const ToolbarContext& context, ToolbarItem item)
{
    auto& shell = context.state->shell;
    ImGui::SeparatorText("Camera");
    if (ImGui::Button("Navigation Settings...")) {
        shell.request_navigation(context.tools->active_tool());
        ImGui::CloseCurrentPopup();
    }
    if (item == ToolbarItem::fit) {
        ImGui::BeginDisabled(
            !viewer_command_enabled(FrameSelectionCommand{}, *context.capabilities));
        if (ImGui::Button("Frame selected")) {
            context.commands->emit(FrameSelectionCommand{});
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndDisabled();
    }
}
bool tool_tab(const char* name, bool requested)
{
    return ImGui::BeginTabItem(
        name, nullptr,
        ImGuiTabItemFlags_NoPushId |
            (requested ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None));
}
void tool_options(const ToolbarContext& context, ViewerTool tool)
{
    auto& shell = context.state->shell;
    ImGui::SeparatorText(tool_name(tool));
    auto& options = shell.toolbar_options;
    if (!ImGui::BeginTabBar("##tool-settings"))
        return;
    if (tool == ViewerTool::selection && tool_tab("Selection", options.select_first)) {
        build_selection_settings(*context.state, *context.viewport, context.tools->selection());
        ImGui::TextWrapped("Ctrl+click selects. Ctrl+Shift toggles membership. Shift+click hides.");
        ImGui::EndTabItem();
    }
    if (tool == ViewerTool::distance_measurement && tool_tab("Measurement", options.select_first)) {
        (void)edit_measurement_settings(*context.state, context.tools->measurement());
        ImGui::Checkbox("Show measurement results", &shell.show_measurement_panel);
        ImGui::EndTabItem();
    }
    if (tool_tab("Navigation Settings",
                 options.select_navigation ||
                     (tool == ViewerTool::navigation && options.select_first))) {
        build_navigation_settings(*context.state, *context.viewport, tool,
                                  context.tools->active_tool());
        ImGui::EndTabItem();
    }
    if (tool_tab("Widgets", false)) {
        build_tool_display_settings(*context.state, tool);
        ImGui::EndTabItem();
    }
    ImGui::EndTabBar();
    options.select_first = false;
    options.select_navigation = false;
}
void command_options(const ToolbarContext& context, ToolbarItem item)
{
    if (item == ToolbarItem::fit || item == ToolbarItem::reset_camera) {
        camera_options(context, item);
        return;
    }
    const auto tool = item == ToolbarItem::navigate
                          ? ViewerTool::navigation
                          : (item == ToolbarItem::select ? ViewerTool::selection
                                                         : ViewerTool::distance_measurement);
    tool_options(context, tool);
}

void toolbar_command_button(const ToolbarContext& context, std::optional<ToolbarIcon> icon,
                            ToolbarButtonDescription description, ViewerCommand command)
{
    description.enabled = viewer_command_enabled(command, *context.capabilities);
    if (toolbar_button(*context.icons, icon, description))
        context.commands->emit(command);
    observe_toolbar_item(context.observation, description.item, context.icon_size);
    if (!description.enabled && toolbar_hint_due())
        ImGui::SetTooltip("%s\n%s", description.tooltip,
                          viewer_command_disabled_reason(command, *context.capabilities));
    if (has_command_options(description.item))
        context.options.offer(description.item);
}
void draw_toolbar_file_group(const ToolbarContext& context)
{
    toolbar_command_button(
        context, ToolbarIcon::open,
        {"open", "Open... (Ctrl+O)", context.icon_size, false, true, ToolbarItem::open},
        ShowOpenDialogCommand{});
    if (!context.layout->save)
        return;
    ImGui::SameLine();
    toolbar_command_button(
        context, ToolbarIcon::save_as,
        {"save", "Save As... (Ctrl+S)", context.icon_size, false, true, ToolbarItem::save},
        ShowSaveDialogCommand{});
}

constexpr std::array mode_items{ToolbarItem::pbr, ToolbarItem::textured, ToolbarItem::wireframe,
                                ToolbarItem::normals, ToolbarItem::uv_checker};
static_assert(mode_items.size() == visualization_mode_count);

void mode_hint(const VisualizationState& view, VisualizationPreset preset, bool enabled)
{
    const auto& info = visualization_catalog[static_cast<std::size_t>(preset)];
    ImGui::TextUnformatted(info.name.data());
    ImGui::TextUnformatted(info.description.data());
    const auto alternate = view.alternate(preset);
    if (enabled && alternate != preset) {
        const auto* name = visualization_catalog[static_cast<std::size_t>(alternate)].name.data();
        if (view.active == preset)
            ImGui::Text("Click to switch to %s.", name);
        else
            ImGui::Text("Click to activate. Click again for %s.", name);
    }
}

void view_mode_button(const ToolbarContext& context, ToolbarItem item, VisualizationPreset preset,
                      const ViewerCommand& command, ToolbarIcon icon)
{
    const bool enabled = viewer_command_enabled(command, *context.capabilities);
    const float size = context.icon_size + 2 * toolbar_button_frame_padding;
    const float art = context.icon_size * .8F;
    ImGui::PushID(static_cast<int>(item));
    ImGui::BeginDisabled(!enabled);
    const bool pressed =
        ImGui::InvisibleButton("##view-mode", {size, size}, ImGuiButtonFlags_EnableNav);
    const float tone = ImGui::IsItemActive() ? .72F : ImGui::IsItemHovered() ? .88F : 1.F;
    draw_toolbar_icon(context.icons->texture(icon), size, tone);
    ImGui::EndDisabled();
    observe_toolbar_item(context.observation, item, art);
    context.options.offer(item);
    if (toolbar_hint_due() && ImGui::BeginTooltip()) {
        mode_hint(context.state->rendering.visualization, preset, enabled);
        ImGui::TextUnformatted(
            enabled ? "Right-click for options."
                    : viewer_command_disabled_reason(command, *context.capabilities));
        ImGui::EndTooltip();
    }
    if (pressed && enabled && !toolbar_options_corner_clicked())
        context.commands->emit(command);
    ImGui::PopID();
}

void preset_button(const ToolbarContext& context, VisualizationPreset preset)
{
    constexpr std::array colored{
        ToolbarIcon::view_pbr,     ToolbarIcon::view_textured,    ToolbarIcon::view_unlit,
        ToolbarIcon::view_solid,   ToolbarIcon::view_wireframe,   ToolbarIcon::view_wireframe,
        ToolbarIcon::view_normals, ToolbarIcon::view_orientation, ToolbarIcon::view_checker};
    constexpr std::array neutral{
        ToolbarIcon::view_pbr_gray,       ToolbarIcon::view_textured_gray,
        ToolbarIcon::view_unlit_gray,     ToolbarIcon::view_solid_gray,
        ToolbarIcon::view_wireframe_gray, ToolbarIcon::view_wireframe_gray,
        ToolbarIcon::view_normals_gray,   ToolbarIcon::view_orientation_gray,
        ToolbarIcon::view_checker_gray};
    static_assert(colored.size() == visualization_preset_count && colored.size() == neutral.size());
    const auto& view = context.state->rendering.visualization;
    const auto index = static_cast<std::size_t>(preset);
    const bool active = view.active == preset;
    const auto alternate = view.alternate(preset);
    const auto item = mode_items[static_cast<std::size_t>(visualization_slot(preset))];
    view_mode_button(context, item, preset,
                     SetVisualizationPresetCommand{active ? alternate : preset},
                     active ? colored[index] : neutral[index]);
}

void draw_mode_overflow(const ToolbarContext& context)
{
    ImGui::SameLine();
    const float size = context.icon_size + 2 * toolbar_button_frame_padding;
    if (ImGui::InvisibleButton("##visualization", {size, size}, ImGuiButtonFlags_EnableNav))
        ImGui::OpenPopup("Visualization");
    const auto a = ImGui::GetItemRectMin();
    ImGui::GetWindowDrawList()->AddTriangleFilled(
        {a.x + .32F * size, a.y + .42F * size}, {a.x + .68F * size, a.y + .42F * size},
        {a.x + .5F * size, a.y + .62F * size}, ImGui::GetColorU32(ImGuiCol_Text));
    observe_toolbar_item(context.observation, ToolbarItem::modes_overflow);
    tooltip("Visualization modes. Right-click a mode for settings.");
    if (!ImGui::BeginPopup("Visualization"))
        return;
    for (const auto preset : context.state->rendering.visualization.modes()) {
        const auto index = static_cast<std::size_t>(preset);
        const auto& view = context.state->rendering.visualization;
        const auto slot = visualization_slot(preset);
        if (slot == VisualizationSlot::normals)
            ImGui::SeparatorText("Diagnostics");
        const bool active = view.active == preset;
        ImGui::PushID(static_cast<int>(slot));
        if (options_menu_item(visualization_catalog[index].name.data(), active))
            context.commands->emit(
                SetVisualizationPresetCommand{active ? view.alternate(preset) : preset});
        if (begin_toolbar_options("Mode options")) {
            build_mode_options(*context.state, preset);
            if (ImGui::CollapsingHeader("Viewport settings"))
                build_view_settings(*context.state, *context.commands);
            ImGui::EndPopup();
        }
        ImGui::PopID();
    }
    ImGui::EndPopup();
}
void draw_toolbar_view_group(const ToolbarContext& context)
{
    if (context.layout->modes_expanded) {
        for (const auto preset : context.state->rendering.visualization.modes()) {
            if (preset != VisualizationPreset::pbr)
                ImGui::SameLine();
            preset_button(context, preset);
        }
    } else {
        preset_button(context, context.state->rendering.visualization.active);
        draw_mode_overflow(context);
    }
}
void draw_toolbar_camera_group(const ToolbarContext& context)
{
    toolbar_command_button(
        context, ToolbarIcon::fit_view,
        {"fit-view", "Fit visible content (F)", context.icon_size, false, true, ToolbarItem::fit},
        FitViewCommand{});
    ImGui::SameLine();
    toolbar_command_button(context, ToolbarIcon::reset_camera,
                           {"reset-camera", "Reset camera (Home)", context.icon_size, false, true,
                            ToolbarItem::reset_camera},
                           ResetViewCommand{});
}

void draw_toolbar_tool_group(const ToolbarContext& context)
{
    const auto active = context.tools->active_tool();
    const auto button = [&](ViewerTool tool, ToolbarItem item, std::optional<ToolbarIcon> icon,
                            const char* id, const char* hint) {
        if (context.layout->tools == 1 && active != tool)
            return;
        if (context.layout->tools > 1 && tool != ViewerTool::navigation)
            ImGui::SameLine();
        toolbar_command_button(context, icon,
                               {id, hint, context.icon_size, active == tool, true, item},
                               ActivateViewerToolCommand{tool});
    };
    button(ViewerTool::navigation, ToolbarItem::navigate, std::nullopt, "navigate",
           "Navigation Mode (N)\nDrag to orbit. Middle-drag to pan. Scroll to zoom.");
    button(ViewerTool::selection, ToolbarItem::select,
           active == ViewerTool::selection ? ToolbarIcon::select : ToolbarIcon::select_gray,
           "select", "Selection Mode (Shift+S)");
    button(ViewerTool::distance_measurement, ToolbarItem::measure,
           active == ViewerTool::distance_measurement ? ToolbarIcon::measure
                                                      : ToolbarIcon::measure_gray,
           "measure", "Measure Mode (M)");
}

void more_options(ViewerShellState& shell, ToolbarItem item)
{
    if (ImGui::MenuItem("Options..."))
        shell.toolbar_options.request(item);
}
void more_command(const ToolbarBuildContext& build, const char* name, ToolbarItem item,
                  const ViewerCommand& value, bool selected = false)
{
    if (ImGui::BeginMenu(name)) {
        if (ImGui::MenuItem("Activate", nullptr, selected,
                            viewer_command_enabled(value, build.capabilities)))
            build.commands.emit(value);
        more_options(build.state.shell, item);
        ImGui::EndMenu();
    }
}

void more_tools(const ToolbarBuildContext& build, const ViewerToolbarLayout& layout)
{
    if (layout.summary || !layout.camera) {
        more_command(build, "Fit Visible Content", ToolbarItem::fit, FitViewCommand{});
        more_command(build, "Reset Camera", ToolbarItem::reset_camera, ResetViewCommand{});
    }
    if (layout.summary || layout.tools < 3) {
        for (auto tool :
             {ViewerTool::navigation, ViewerTool::selection, ViewerTool::distance_measurement})
            more_command(build, tool_name(tool),
                         static_cast<ToolbarItem>(static_cast<int>(ToolbarItem::navigate) +
                                                  static_cast<int>(tool)),
                         ActivateViewerToolCommand{tool}, build.tools.active_tool() == tool);
    }
}
void more_views(const ToolbarBuildContext& build, const ViewerToolbarLayout& layout)
{
    if (layout.summary || !layout.visualization || !layout.modes_expanded) {
        const auto& view = build.state.rendering.visualization;
        for (auto preset : view.modes()) {
            const bool active = view.active == preset;
            more_command(build, visualization_catalog[static_cast<std::size_t>(preset)].name.data(),
                         mode_items[static_cast<std::size_t>(visualization_slot(preset))],
                         SetVisualizationPresetCommand{active ? view.alternate(preset) : preset},
                         active);
        }
    }
}

void draw_more_menu(const ToolbarBuildContext& build, const ViewerToolbarLayout& layout,
                    float button)
{
    if (ImGui::Button(">##more-actions", {button, button}))
        ImGui::OpenPopup("More commands");
    observe_toolbar_item(build.observation, ToolbarItem::more);
    tooltip("Hidden commands and toolbar options");
    if (!ImGui::BeginPopup("More commands"))
        return;

    auto& shell = build.state.shell;
    if (layout.summary || !layout.open)
        command_menu_item("Open...", "Ctrl+O", ShowOpenDialogCommand{}, build.commands);
    if (layout.summary || !layout.save)
        command_menu_item("Save As...", "Ctrl+S", ShowSaveDialogCommand{}, build.commands);
    more_tools(build, layout);
    more_views(build, layout);
    ImGui::Separator();
    if (ImGui::MenuItem("Customize..."))
        shell.show_customize = true;
    ImGui::EndPopup();
}
void draw_toolbar_summary(const ToolbarBuildContext& build, float button)
{
    const char* mode =
        visualization_catalog[static_cast<std::size_t>(build.state.rendering.visualization.active)]
            .name.data();
    const char* operation = "";
    bool cancellable = false;
    const float available = ImGui::GetContentRegionAvail().x;
    const float reserve = cancellable ? button + ImGui::GetStyle().ItemSpacing.x : 0;
    const float width = std::max(1.0F, available - reserve);
    ImGui::BeginChild("Toolbar State", {width, button}, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    ImGui::Text("%s  %s", mode, operation);
    tooltip("Use the File, Tools and View menus at this window size.");
    ImGui::EndChild();
    observe_toolbar_item(build.observation, ToolbarItem::summary);
}
// Resolve the hovered owner only once all buttons have been submitted, so both
// directions along the row can switch popups within this frame.
void draw_row_options(const ToolbarBuildContext& build, const ToolbarContext& context)
{
    if (!context.options.begin())
        return;
    const auto item = context.options.state.current;
    const auto slot = std::find(mode_items.begin(), mode_items.end(), item);
    if (slot != mode_items.end()) {
        const auto index = static_cast<std::size_t>(slot - mode_items.begin());
        build_mode_options(build.state, build.state.rendering.visualization.modes()[index]);
        if (ImGui::CollapsingHeader("Viewport settings"))
            build_view_settings(build.state, build.commands);
    } else
        command_options(context, item);
    ImGui::EndPopup();
}

void draw_toolbar_row(const ToolbarBuildContext& build, float icon_size, float button)
{
    const auto layout =
        measure_viewer_toolbar({ImGui::GetContentRegionAvail().x, button,
                                ImGui::GetStyle().ItemSpacing.x, ImGui::GetFontSize()},
                               build.preferences.workspace.groups);
    ImGui::SetCursorPosY((build.state.shell.toolbar_height - button) * 0.5F +
                         toolbar_button_visual_center_offset);
    ToolbarOptionsRow options{build.state.shell.toolbar_options};
    ToolbarContext toolbar{options,      &build.state,        &build.icons,    &build.viewport,
                           &build.tools, &build.capabilities, &build.commands, icon_size,
                           &layout,      build.observation};
    if (layout.summary) {
        const float free = ImGui::GetContentRegionAvail().x;
        if (free >= 2 * button + 10) {
            draw_more_menu(build, layout, button);
            ImGui::SameLine();
        }
        draw_toolbar_summary(build, button);
        draw_row_options(build, toolbar);
        return;
    }
    bool started = false;
    const auto next_group = [&] {
        if (started)
            ImGui::SameLine(0, layout.gap);
        started = true;
    };
    if (layout.open) {
        next_group();
        draw_toolbar_file_group(toolbar);
    }
    if (layout.camera) {
        next_group();
        draw_toolbar_camera_group(toolbar);
    }
    if (layout.tools) {
        next_group();
        draw_toolbar_tool_group(toolbar);
    }
    if (layout.visualization) {
        next_group();
        draw_toolbar_view_group(toolbar);
    }
    if (layout.more) {
        next_group();
        draw_more_menu(build, layout, button);
    }
    draw_row_options(build, toolbar);
}
} // namespace

void build_toolbar(const ToolbarBuildContext& build)
{
    if (build.observation)
        build.observation->count = 0;
    const auto* viewport = ImGui::GetMainViewport();
    const float base_height =
        std::max(ImGui::GetFrameHeight() * 1.5F, build.state.shell.main_menu_height * 1.6F);
    const float icon_size = base_height * 45.0F / 55.0F;
    const float button = icon_size + 2 * toolbar_button_frame_padding;
    build.state.shell.toolbar_height =
        std::max(base_height, button + 2 * toolbar_button_vertical_margin);
    ImGui::SetNextWindowPos(
        {viewport->Pos.x, viewport->Pos.y + build.state.shell.main_menu_height});
    ImGui::SetNextWindowSize({viewport->Size.x, build.state.shell.toolbar_height});
    ImGui::SetNextWindowViewport(viewport->ID);
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoScrollbar;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, {6, 0});
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {3, 0});
    if (ImGui::Begin("##Elf3DToolbar", nullptr, flags))
        draw_toolbar_row(build, icon_size, button);
    ImGui::End();
    ImGui::PopStyleVar(2);
}
} // namespace elf3d::viewer
