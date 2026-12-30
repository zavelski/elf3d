#include "viewer_appearance.h"
#include "viewer_browser.hpp"
#include "viewer_components.hpp"
#include "viewer_runtime_state.hpp"
#include "viewer_ui.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>

namespace elf3d::viewer {
namespace {
[[nodiscard]] bool theme_menu(ViewerAppearance& appearance)
{
    if (!ImGui::BeginMenu("Theme"))
        return false;
    const auto previous = appearance.theme;
    if (ImGui::MenuItem("Light", nullptr, appearance.theme == ViewerTheme::light))
        appearance.theme = ViewerTheme::light;
    if (ImGui::MenuItem("Dark", nullptr, appearance.theme == ViewerTheme::dark))
        appearance.theme = ViewerTheme::dark;
    ImGui::EndMenu();
    return previous != appearance.theme;
}
[[nodiscard]] bool scale_menu(const char* title, std::uint16_t& percent,
                              const std::array<std::uint16_t, 5>& choices,
                              const std::array<const char*, 5>& labels)
{
    const auto position = std::find(choices.begin(), choices.end(), percent);
    int index = position == choices.end() ? -1 : static_cast<int>(position - choices.begin());
    if (!parameter_combo(title, &index, labels.data(), static_cast<int>(labels.size())))
        return false;
    percent = choices[static_cast<std::size_t>(index)];
    return true;
}
} // namespace
void apply_viewer_appearance(ViewerAssembly& runtime) noexcept
{
    auto& presentation = runtime.presentation;
    const auto desired = runtime.preferences.appearance;
    if (!valid_viewer_appearance(desired))
        return;
    if (!presentation.base_style) {
        presentation.base_style = ImGui::GetStyle();
    }
    if (presentation.applied_appearance == desired)
        return;
    auto style = *presentation.base_style;
    if (desired.theme == ViewerTheme::dark) {
        ImGui::StyleColorsDark(&style);
        // ImGui captures the tab colors when each docked window begins.
        style.Colors[ImGuiCol_TabDimmedSelected] = {.10F, .17F, .26F, 1.F};
    }
    style.HoverDelayShort = .27F;
    style.Colors[ImGuiCol_TextDisabled] = desired.theme == ViewerTheme::dark
                                              ? ImVec4{.67F, .70F, .74F, 1.F}
                                              : ImVec4{.29F, .33F, .35F, 1.F};
    const float scale = static_cast<float>(desired.ui_scale_percent) / 100;
    style.ScaleAllSizes(scale);
    style.FontScaleMain *= scale * static_cast<float>(desired.text_scale_percent) / 100;
    // Monitor font scaling remains integration-owned and is not a user preference.
    style.FontScaleDpi = ImGui::GetStyle().FontScaleDpi;
    ImGui::GetStyle() = style;
    presentation.applied_appearance = desired;
}
void build_viewer_appearance_menu(ViewerPreferencesState& preferences)
{
    if (theme_menu(preferences.appearance))
        mark_viewer_preferences_changed(preferences);
}

namespace {
void customize(ViewerFrameContext& state, ViewerPreferencesState& preferences)
{
    auto& appearance = preferences.appearance;
    if (ImGui::BeginTabItem("Interface")) {
        constexpr std::array<std::uint16_t, 5> scales{100, 125, 150, 175, 200};
        constexpr std::array<std::uint16_t, 5> text{75, 90, 100, 125, 150};
        ImGui::Spacing();
        bool changed = scale_menu("UI scale", appearance.ui_scale_percent, scales,
                                  {"100%", "125%", "150%", "175%", "200%"});
        changed |= scale_menu("Text size", appearance.text_scale_percent, text,
                              {"75%", "90%", "100%", "125%", "150%"});
        ImGui::TextDisabled("Font    DroidSans");
        ImGui::Spacing();
        changed |= ImGui::Checkbox("Show status bar", &state.shell.show_status_bar);
        if (changed)
            mark_viewer_preferences_changed(preferences);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Toolbars")) {
        ImGui::Spacing();
        auto& groups = preferences.workspace.groups;
        bool changed = ImGui::Checkbox("File", &groups.file);
        changed |= ImGui::Checkbox("Camera", &groups.camera);
        changed |= ImGui::Checkbox("Interaction Modes", &groups.tools);
        changed |= ImGui::Checkbox("Visualization", &groups.visualization);
        if (changed)
            mark_viewer_preferences_changed(preferences);
        ImGui::TextWrapped("Hidden commands remain available from the > menu.");
        ImGui::EndTabItem();
    }
}

void graphics_options(ViewerFrameContext& state, ViewerPreferencesState& preferences)
{
    ImGui::Spacing();
    auto& rendering = state.rendering;
    bool changed = ImGui::Checkbox("VSync", &rendering.vsync_enabled);
    constexpr std::array scales{"100%", "50%", "25%"};
    int scale = rendering.diagnostic_render_scale_percent == 50
                    ? 1
                    : (rendering.diagnostic_render_scale_percent == 25 ? 2 : 0);
    if (parameter_combo("Render scale", &scale, scales.data(), static_cast<int>(scales.size()))) {
        rendering.diagnostic_render_scale_percent = scale == 1 ? 50 : (scale == 2 ? 25 : 100);
        changed = true;
    }
    ImGui::SeparatorText("Depth buffer");
    changed |= ImGui::Checkbox("Force D24 depth buffer", &preferences.force_d24_depth_buffer);
    ImGui::TextDisabled("Active format    %s",
                        state.diagnostics.viewport_uses_reversed_z ? "Reversed-Z / D32F" : "D24");
    ImGui::TextWrapped("Use Window > Save Settings and restart to apply a depth format change.");
    if (changed)
        mark_viewer_preferences_changed(preferences);
}
void options(ViewerFrameContext& state, ViewerPreferencesState& preferences)
{
    if (ImGui::BeginTabItem("Graphics")) {
        graphics_options(state, preferences);
        ImGui::EndTabItem();
    }
    if (ImGui::BeginTabItem("Settings")) {
        ImGui::SeparatorText("Saved automatically");
        ImGui::TextWrapped(
            "Theme, maximized window state and the last folder used to open a model successfully.");
        ImGui::SeparatorText("Window > Save Settings");
        ImGui::TextWrapped("Save layout, interface scale, toolbars, navigation, widgets, graphics, "
                           "view presets and browser preferences for future launches.");
        ImGui::Spacing();
        if (preferences.requested_save)
            ImGui::TextDisabled("Updating settings...");
        else if (preferences.write_error)
            ImGui::TextWrapped("Settings update failed: %s", preferences.write_error->message());
        else if (preferences.saved_revision != 0)
            ImGui::TextDisabled("Settings updated. Further changes require Save Settings.");
        if (preferences.directory_write_error)
            ImGui::TextWrapped("Could not remember the Open folder: %s",
                               preferences.directory_write_error->message());
        ImGui::EndTabItem();
    }
}
} // namespace

void build_workspace_dialogs(ViewerFrameContext& state, ViewerPreferencesState& preferences)
{
    const auto dialog = [&](const char* title, bool& visible, float rows, auto draw) {
        if (!visible)
            return;
        const auto* viewport = ImGui::GetMainViewport();
        const auto em = ImGui::GetFontSize();
        ImGui::SetNextWindowPos(viewport->GetCenter(), ImGuiCond_Appearing, {.5F, .5F});
        ImGui::SetNextWindowSize(
            {std::min(25 * em, viewport->WorkSize.x), std::min(rows * em, viewport->WorkSize.y)},
            ImGuiCond_Appearing);
        if (ImGui::Begin(title, &visible,
                         ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoSavedSettings)) {
            if (ImGui::BeginTabBar("##workspace")) {
                draw(state, preferences);
                ImGui::EndTabBar();
            }
            const auto& style = ImGui::GetStyle();
            const auto footer = ImGui::GetFrameHeight() + 2 * style.ItemSpacing.y + 1;
            const auto space = ImGui::GetContentRegionAvail();
            if (space.y > footer)
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + space.y - footer);
            ImGui::Separator();
            constexpr auto hint = "Window > Save Settings to keep changes";
            const float close_width = 4 * em;
            if (space.x >= ImGui::CalcTextSize(hint).x + close_width + style.ItemSpacing.x) {
                ImGui::AlignTextToFramePadding();
                ImGui::TextDisabled("%s", hint);
                ImGui::SameLine(ImGui::GetWindowWidth() - style.WindowPadding.x - close_width);
            }
            if (ImGui::Button("Close", {close_width, 0}) ||
                (ImGui::IsWindowFocused() && state.interaction.escape_pressed))
                visible = false;
        }
        ImGui::End();
    };
    dialog("Customize", state.shell.show_customize, 15, customize);
    dialog("Options", state.shell.show_options, 17, options);
}
} // namespace elf3d::viewer
