#include "viewer_toolbar.h"
#include "viewer_chrome.hpp"
#include "viewer_rendering_controls.hpp"
#include "viewer_ui.hpp"
#include <algorithm>
#include <imgui.h>
#include <utility>

namespace elf3d::viewer {
namespace {
constexpr float toolbar_button_frame_padding = 3.0F;
constexpr float toolbar_button_vertical_margin = 7.0F;
constexpr float toolbar_button_visual_center_offset = -0.5F;

struct ToolbarButtonPalette {
    ImVec4 button;
    ImVec4 hovered;
    ImVec4 active;
};

struct ToolbarButtonDescription {
    const char* id = nullptr;
    const char* tooltip = nullptr;
    float icon_size = 0.0F;
    bool active = false;
    bool enabled = true;
    ToolbarItem item{};
};

[[nodiscard]] ToolbarButtonPalette toolbar_button_palette(bool enabled, bool selected) noexcept
{
    if (!enabled) {
        return ToolbarButtonPalette{
            ImVec4{0.70F, 0.76F, 0.76F, 0.30F},
            ImVec4{0.70F, 0.76F, 0.76F, 0.30F},
            ImVec4{0.70F, 0.76F, 0.76F, 0.30F},
        };
    }

    if (selected) {
        return ToolbarButtonPalette{
            ImVec4{0.75F, 1.00F, 1.00F, 0.95F},
            ImVec4{0.84F, 0.96F, 0.96F, 1.00F},
            ImVec4{0.66F, 0.90F, 0.94F, 1.00F},
        };
    }

    return ToolbarButtonPalette{
        ImVec4{0.76F, 0.84F, 0.84F, 0.48F},
        ImVec4{0.84F, 0.94F, 0.94F, 0.90F},
        ImVec4{0.70F, 0.90F, 0.93F, 1.00F},
    };
}

bool toolbar_button(const ToolbarIcons& icons, ToolbarIcon icon,
                    const ToolbarButtonDescription& description)
{
    const ToolbarTexture& texture = icons.texture(icon);
    const ImVec2 image_size{description.icon_size, description.icon_size};
    const ImVec2 fallback_size{description.icon_size + 6.0F, description.icon_size + 6.0F};
    const ImVec4 transparent{0.0F, 0.0F, 0.0F, 0.0F};
    const ToolbarButtonPalette palette =
        toolbar_button_palette(description.enabled, description.active);

    ImGui::PushID(description.id);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding,
                        ImVec2{toolbar_button_frame_padding, toolbar_button_frame_padding});
    ImGui::PushStyleVar(ImGuiStyleVar_DisabledAlpha, 1.0F);
    ImGui::PushStyleColor(ImGuiCol_Button, palette.button);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.hovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.active);
    if (!description.enabled) {
        ImGui::BeginDisabled();
    }

    const bool pressed =
        texture.is_valid() ? ImGui::ImageButton("image", texture.texture_ref(), image_size,
                                                ImVec2{0.0F, 0.0F}, ImVec2{1.0F, 1.0F}, transparent)
                           : ImGui::Button("?", fallback_size);
    if (!description.enabled) {
        ImGui::EndDisabled();
    }
    tooltip(description.tooltip);
    ImGui::PopStyleColor(3);
    ImGui::PopStyleVar(2);
    ImGui::PopID();
    return description.enabled && pressed;
}

struct ToolbarContext {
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

void toolbar_command_button(const ToolbarContext& context, ToolbarIcon icon,
                            ToolbarButtonDescription description, ViewerCommand command)
{
    description.enabled = viewer_command_enabled(command, *context.capabilities);
    if (toolbar_button(*context.icons, icon, description))
        context.commands->emit(command);
    observe_toolbar_item(context.observation, description.item, context.icon_size);
    if (!description.enabled &&
        ImGui::IsItemHovered(ImGuiHoveredFlags_ForTooltip | ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s\n%s", description.tooltip,
                          viewer_command_disabled_reason(command, *context.capabilities));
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

enum class ViewModeGlyph {
    lit,
    textured,
    unlit,
    solid,
    solid_wireframe,
    wireframe,
    normals,
    orientation,
    checker,
    house
};
void draw_view_glyph(ViewModeGlyph glyph, ImVec2 minimum, float size)
{
    auto* draw = ImGui::GetWindowDrawList();
    const auto color = ImGui::GetColorU32(ImGuiCol_Text);
    const float x = minimum.x + size * 0.23F, y = minimum.y + size * 0.23F;
    const float edge = size * 0.54F;
    if (glyph == ViewModeGlyph::lit) {
        draw->AddCircle({x + edge / 2, y + edge / 2}, edge / 2, color, 16, 1.5F);
        draw->AddLine({x, y + edge / 2}, {x + edge, y + edge / 2}, color);
        draw->AddLine({x + edge / 2, y}, {x + edge / 2, y + edge}, color);
    } else if (glyph == ViewModeGlyph::textured) {
        draw->AddRect({x, y}, {x + edge, y + edge}, color, 1);
        draw->AddRectFilled({x, y}, {x + edge / 2, y + edge / 2}, color);
        draw->AddRectFilled({x + edge / 2, y + edge / 2}, {x + edge, y + edge}, color);
    } else if (glyph == ViewModeGlyph::unlit) {
        draw->AddRectFilled({x, y}, {x + edge, y + edge}, color, 2);
    } else if (glyph == ViewModeGlyph::checker) {
        draw->AddRect({x, y}, {x + edge, y + edge}, color);
        draw->AddLine({x + edge * .33F, y}, {x + edge * .33F, y + edge}, color);
        draw->AddLine({x + edge * .66F, y}, {x + edge * .66F, y + edge}, color);
        draw->AddLine({x, y + edge * .33F}, {x + edge, y + edge * .33F}, color);
        draw->AddLine({x, y + edge * .66F}, {x + edge, y + edge * .66F}, color);
        draw->AddRectFilled({x, y + edge * .66F}, {x + edge * .33F, y + edge},
                            IM_COL32(65, 145, 245, 255));
    } else if (glyph == ViewModeGlyph::orientation) {
        draw->AddTriangleFilled({x, y + edge}, {x + edge * .5F, y}, {x + edge * .5F, y + edge},
                                IM_COL32(65, 145, 245, 255));
        draw->AddTriangleFilled({x + edge * .5F, y}, {x + edge, y + edge},
                                {x + edge * .5F, y + edge}, IM_COL32(245, 125, 105, 255));
    } else if (glyph == ViewModeGlyph::normals) {
        const ImVec2 center{x + edge * .5F, y + edge * .6F};
        draw->AddLine(center, {x + edge, y + edge * .8F}, IM_COL32(230, 80, 80, 255), 2);
        draw->AddLine(center, {x, y + edge * .8F}, IM_COL32(70, 160, 95, 255), 2);
        draw->AddLine(center, {x + edge * .5F, y}, IM_COL32(65, 140, 235, 255), 2);
        draw->AddCircle(center, edge * .32F, color, 12);
    } else if (glyph == ViewModeGlyph::wireframe) {
        draw->AddRect({x, y}, {x + edge, y + edge}, color);
        draw->AddLine({x, y}, {x + edge, y + edge}, color);
        draw->AddLine({x + edge, y}, {x, y + edge}, color);
    } else if (glyph == ViewModeGlyph::solid_wireframe) {
        draw->AddRectFilled({x, y}, {x + edge, y + edge}, IM_COL32(155, 170, 185, 255));
        draw->AddRect({x, y}, {x + edge, y + edge}, color);
        draw->AddLine({x, y}, {x + edge, y + edge}, color);
        draw->AddLine({x + edge, y}, {x, y + edge}, color);
    } else if (glyph == ViewModeGlyph::solid) {
        const ImVec2 top{x + edge / 2, y}, left{x, y + edge * .3F}, right{x + edge, y + edge * .3F};
        const ImVec2 center{x + edge / 2, y + edge * .6F}, bottom{x + edge / 2, y + edge};
        draw->AddQuadFilled(top, right, center, left, ImGui::GetColorU32(ImGuiCol_Text, .8F));
        draw->AddQuadFilled(left, center, bottom, {x, y + edge * .7F},
                            ImGui::GetColorU32(ImGuiCol_Text, .4F));
        draw->AddQuadFilled(center, right, {x + edge, y + edge * .7F}, bottom,
                            ImGui::GetColorU32(ImGuiCol_Text, .6F));
    } else {
        draw->AddTriangle({x, y + edge / 2}, {x + edge / 2, y}, {x + edge, y + edge / 2}, color);
        draw->AddRect({x + edge * 0.15F, y + edge / 2}, {x + edge * 0.85F, y + edge}, color);
    }
}
void view_mode_button(const ToolbarContext& context, const ToolbarButtonDescription& description,
                      ViewerCommand command, ViewModeGlyph glyph)
{
    const bool enabled = viewer_command_enabled(command, *context.capabilities);
    const auto palette = toolbar_button_palette(enabled, description.active);
    ImGui::PushID(description.id);
    ImGui::PushStyleColor(ImGuiCol_Button, palette.button);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, palette.hovered);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, palette.active);
    ImGui::BeginDisabled(!enabled);
    const float size = context.icon_size + 2 * toolbar_button_frame_padding;
    const bool pressed = ImGui::Button("##view-mode", {size, size});
    const auto minimum = ImGui::GetItemRectMin();
    observe_toolbar_item(context.observation, description.item);
    draw_view_glyph(glyph, minimum, size);
    if (description.active)
        ImGui::GetWindowDrawList()->AddRect(minimum, ImGui::GetItemRectMax(),
                                            ImGui::GetColorU32(ImGuiCol_CheckMark), 2.0F, 2.0F);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s%s%s", description.tooltip, enabled ? "" : "\n",
                          enabled ? ""
                                  : viewer_command_disabled_reason(command, *context.capabilities));
    if (pressed && enabled)
        context.commands->emit(std::move(command));
    if (const auto* shading = std::get_if<SetVisualizationPresetCommand>(&command)) {
        if (ImGui::BeginPopupContextItem("Mode Options")) {
            build_mode_options(*context.state, shading->preset);
            ImGui::EndPopup();
        }
    }
    ImGui::PopStyleColor(3);
    ImGui::PopID();
}
void preset_button(const ToolbarContext& context, VisualizationPreset preset)
{
    const auto index = static_cast<std::size_t>(preset);
    constexpr std::array items{
        ToolbarItem::pbr,     ToolbarItem::textured,         ToolbarItem::unlit,
        ToolbarItem::solid,   ToolbarItem::solid_wireframe,  ToolbarItem::wireframe,
        ToolbarItem::normals, ToolbarItem::face_orientation, ToolbarItem::uv_checker};
    constexpr std::array glyphs{
        ViewModeGlyph::lit,     ViewModeGlyph::textured,        ViewModeGlyph::unlit,
        ViewModeGlyph::solid,   ViewModeGlyph::solid_wireframe, ViewModeGlyph::wireframe,
        ViewModeGlyph::normals, ViewModeGlyph::orientation,     ViewModeGlyph::checker};
    const auto& info = visualization_catalog[index];
    const std::string caption = std::string{info.name} + "\n" + std::string{info.description} +
                                "\nRight-click for this mode's settings.";
    view_mode_button(context,
                     {info.id.data(), caption.c_str(), context.icon_size,
                      context.state->rendering.visualization.active == preset, true, items[index]},
                     SetVisualizationPresetCommand{preset}, glyphs[index]);
}
void draw_mode_overflow(const ToolbarContext& context)
{
    ImGui::SameLine();
    const float size = context.icon_size + 2 * toolbar_button_frame_padding;
    if (ImGui::Button("v##visualization", {size, size}))
        ImGui::OpenPopup("Visualization");
    observe_toolbar_item(context.observation, ToolbarItem::modes_overflow);
    tooltip("Visualization modes; right-click a mode icon for settings.");
    if (!ImGui::BeginPopup("Visualization"))
        return;
    for (std::size_t index = 0; index < visualization_catalog.size(); ++index) {
        const auto preset = static_cast<VisualizationPreset>(index);
        if (preset == VisualizationPreset::normals)
            ImGui::SeparatorText("Diagnostics");
        if (ImGui::MenuItem(visualization_catalog[index].name.data(), nullptr,
                            context.state->rendering.visualization.active == preset))
            context.commands->emit(SetVisualizationPresetCommand{preset});
    }
    ImGui::EndPopup();
}
void draw_toolbar_view_group(const ToolbarContext& context)
{
    if (context.layout->modes_expanded) {
        for (std::size_t index = 0; index < visualization_catalog.size(); ++index) {
            if (index)
                ImGui::SameLine();
            preset_button(context, static_cast<VisualizationPreset>(index));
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
    if (context.layout->tools == 1 && active == ViewerTool::distance_measurement) {
        toolbar_command_button(context, ToolbarIcon::measure,
                               {"measure", "Distance measurement tool (M)", context.icon_size, true,
                                true, ToolbarItem::measure},
                               ActivateViewerToolCommand{ViewerTool::distance_measurement});
        return;
    }
    toolbar_command_button(context, ToolbarIcon::select,
                           {"select", "Selection tool (Shift+S)", context.icon_size,
                            active == ViewerTool::selection, true, ToolbarItem::select},
                           ActivateViewerToolCommand{ViewerTool::selection});
    if (context.layout->tools == 1)
        return;
    ImGui::SameLine();
    toolbar_command_button(context, ToolbarIcon::measure,
                           {"measure", "Distance measurement tool", context.icon_size,
                            active == ViewerTool::distance_measurement, true, ToolbarItem::measure},
                           ActivateViewerToolCommand{ViewerTool::distance_measurement});
}

void draw_toolbar_groups(const ToolbarContext& context)
{
    const auto& layout = *context.layout;
    if (layout.open) {
        draw_toolbar_file_group(context);
        ImGui::SameLine(0, layout.gap);
    }
    if (layout.camera) {
        draw_toolbar_camera_group(context);
        ImGui::SameLine(0, layout.gap);
    }
    if (layout.tools) {
        draw_toolbar_tool_group(context);
        ImGui::SameLine(0, layout.gap);
    }
    draw_toolbar_view_group(context);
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
    tooltip("Use the File, Tools, View and Processing menus at this window size.");
    ImGui::EndChild();
    observe_toolbar_item(build.observation, ToolbarItem::summary);
}
void draw_toolbar_row(const ToolbarBuildContext& build, float icon_size, float button)
{
    bool processing = false;
    const auto layout =
        measure_viewer_toolbar({ImGui::GetContentRegionAvail().x, button,
                                ImGui::GetStyle().ItemSpacing.x, ImGui::GetFontSize()},
                               processing);
    ImGui::SetCursorPosY((build.state.shell.toolbar_height - button) * 0.5F +
                         toolbar_button_visual_center_offset);
    if (layout.summary) {
        draw_toolbar_summary(build, button);
        return;
    }
    const ToolbarContext toolbar{
        &build.state,    &build.icons, &build.viewport, &build.tools,     &build.capabilities,
        &build.commands, icon_size,    &layout,         build.observation};
    draw_toolbar_groups(toolbar);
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
