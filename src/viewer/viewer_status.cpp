#include "viewer_components.hpp"

#include "viewer_browser.hpp"
#include "viewer_ui.hpp"
#include "viewer_viewport.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace elf3d::viewer {

void build_error_modal(ViewerFrameContext& state)
{
    if (state.notifications.request_error_modal) {
        ImGui::OpenPopup("Model Load Error");
        state.notifications.request_error_modal = false;
    }

    push_professional_dialog_style();
    ImGui::SetNextWindowSize(ImVec2{600.0F, 0.0F}, ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Model Load Error", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextColored(ImVec4{1.00F, 0.470F, 0.390F, 1.00F}, "MODEL COULD NOT BE OPENED");
        ImGui::Separator();
        if (state.notifications.load_failure.has_value()) {
            ImGui::TextDisabled("SOURCE");
            ImGui::TextWrapped("%s", state.notifications.load_failure->source_path.c_str());
            ImGui::Spacing();
            ImGui::TextDisabled("CATEGORY");
            ImGui::TextUnformatted(error_category(state.notifications.load_failure->error.code()));
            ImGui::Separator();
            ImGui::TextWrapped("%s", state.notifications.load_failure->error.message());
        }
        ImGui::Spacing();
        const float close_width = 118.0F;
        ImGui::SetCursorPosX(
            std::max(ImGui::GetCursorPosX(),
                     ImGui::GetWindowWidth() - close_width - ImGui::GetStyle().WindowPadding.x));
        if (ImGui::Button("Close", ImVec2{close_width, 0.0F}) || state.interaction.escape_pressed) {
            state.notifications.load_failure.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    pop_professional_dialog_style();
}

void build_save_error_modal(ViewerFrameContext& state)
{
    if (state.notifications.request_save_error_modal) {
        ImGui::OpenPopup("Model Save Error");
        state.notifications.request_save_error_modal = false;
    }

    push_professional_dialog_style();
    ImGui::SetNextWindowSize(ImVec2{600.0F, 0.0F}, ImGuiCond_Appearing);
    if (ImGui::BeginPopupModal("Model Save Error", nullptr,
                               ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoSavedSettings)) {
        ImGui::TextColored(ImVec4{1.00F, 0.470F, 0.390F, 1.00F}, "MODEL COULD NOT BE SAVED");
        ImGui::Separator();
        if (state.notifications.save_failure.has_value()) {
            ImGui::TextDisabled("TARGET");
            ImGui::TextWrapped("%s", state.notifications.save_failure->source_path.c_str());
            ImGui::Separator();
            ImGui::TextWrapped("%s", state.notifications.save_failure->error.message());
        }
        if (ImGui::Button("Close", ImVec2{118.0F, 0.0F}) || state.interaction.escape_pressed) {
            state.notifications.save_failure.reset();
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    pop_professional_dialog_style();
}

namespace {
struct Status {
    std::string action;
    const char* hint;
};

void measure_status(Status& status, const ToolCoordinator& tools, const SceneSession& scene,
                    const Viewport& engine_viewport)
{
    auto& [action, hint] = status;
    if (tools.active_tool() == ViewerTool::distance_measurement) {
        const auto m = tools.measurement().snapshot(*scene.scene, engine_viewport, true);
        hint = !m.first_point                 ? "Pick point A"
               : !m.second_point              ? "Pick point B    Esc cancel"
               : tools.measurement().moving() ? "Release to set point    Esc cancel"
                                              : "Drag A or B    Click to start again";
        if (m.first_point && (m.second_point || m.preview_point))
            action += "   " + format_distance(m.second_point ? m.distance_meters
                                                             : m.preview_distance_meters,
                                              tools.measurement().settings().display_unit);
    }
}
const char* scene_hint(const ViewerInteractionFrameState& input)
{
    const char* hint = "Click pivot    Drag orbit    Ctrl select    Shift hide";
    if (input.scene_hovered && input.control)
        hint = input.shift ? "Click to toggle selection" : "Click to select";
    else if (input.scene_hovered && input.shift)
        hint = "Click to hide";
    else if (input.hover.sample && !input.hover.label.empty())
        hint = input.hover.label.c_str();
    return hint;
}

Status scene_status(const ViewerFrameContext& state, const ToolCoordinator& tools,
                    const SceneSession& scene, const Viewport& engine_viewport)
{
    const auto& input = state.interaction;
    if (input.orientation.tracking || input.orientation.hot)
        return {"Orientation",
                "Click view    Drag orbit    Alt snap    Right-click views    Esc cancel"};
    std::string action = tool_name(tools.active_tool());
    const auto* hint = tools.active_tool() == ViewerTool::navigation
                           ? "Click pivot    Drag orbit    Middle drag pan    Wheel zoom"
                           : scene_hint(input);
    Status status{std::move(action), hint};
    measure_status(status, tools, scene, engine_viewport);

    return status;
}
void selection_status(std::string& action, const ToolCoordinator& tools,
                      const Viewport& engine_viewport)
{
    if (engine_viewport.is_isolating())
        action += "   /   Isolated";
    const auto count = tools.selection().browser_selection().size();
    if (count)
        action +=
            "   /   " + std::to_string(count) +
            (tools.selection().browser_domain() == BrowserSelectionDomain::resources ? " resources"
                                                                                     : " selected");
}
void draw_status(const Status& status)
{
    const auto& [action, hint] = status;
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted(action.c_str());
    const auto fits = [](const char* text) {
        return ImGui::GetContentRegionAvail().x >
               ImGui::CalcTextSize(text).x + ImGui::GetFontSize();
    };
    ImGui::SameLine();
    if (fits(hint)) {
        ImGui::TextUnformatted(hint);
    }
}
} // namespace
void build_status_bar(const ViewerFrameContext& state, const elf3d::Engine&,
                      const SceneSession& scene, const elf3d::Viewport& engine_viewport,
                      const ToolCoordinator& tools)
{
    if (!state.shell.show_status_bar) {
        return;
    }

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float status_height = ImGui::GetFrameHeight();
    ImGui::SetNextWindowPos(
        ImVec2{viewport->Pos.x, viewport->Pos.y + viewport->Size.y - status_height});
    ImGui::SetNextWindowSize(ImVec2{viewport->Size.x, status_height});
    ImGui::SetNextWindowViewport(viewport->ID);
    constexpr ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoDocking |
                                       ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                                       ImGuiWindowFlags_NoScrollbar;
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2{8.0F, 2.0F});
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImGui::GetStyleColorVec4(ImGuiCol_MenuBarBg));
    if (ImGui::Begin("##Elf3DStatusBar", nullptr, flags)) {
        const ScopedFont font{state.presentation.panel_content_font};
        auto status = scene_status(state, tools, scene, engine_viewport);
        selection_status(status.action, tools, engine_viewport);
        draw_status(status);
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

namespace {

constexpr ImU32 badge_blue = IM_COL32(27, 105, 164, 255);
constexpr ImU32 badge_ink = IM_COL32(244, 249, 252, 255);

// Coordinates are in the 64-unit badge. Both glyphs are symmetric about y = 32.
bool inside_letter_e(float x, float y)
{
    if (x < 8 || x >= 28 || y >= 20)
        return false;
    return x < 15 || y >= 13 || (y < 3.5F && x < 26);
}

bool inside_digit_three(float x, float y)
{
    if (x < 45)
        return (x >= 35 && y >= 13 && y < 20) || (x >= 38 && y < 3.5F);
    const float dx = x - 45;
    const float dy = y - 8.25F;
    const float radius2 = dx * dx + dy * dy;
    return radius2 >= 4.75F * 4.75F && radius2 <= 11.75F * 11.75F;
}

ImU32 sample_monogram(float x, float y)
{
    // Thicker E3 strokes stay legible in a 16 px caption, before fonts load.
    const float distance = std::abs(y - 32);
    const float dx = std::max(std::abs(x - 32) - 24, 0.0F);
    const float dy = std::max(distance - 24, 0.0F);
    if (dx * dx + dy * dy > 64)
        return 0;
    return inside_letter_e(x, distance) || inside_digit_three(x, distance) ? badge_ink : badge_blue;
}

// Windows picks the closest small and large images for the system DPI.
constexpr std::array icon_sizes{16U, 20U, 24U, 28U, 32U, 40U, 48U, 56U, 64U};
using IconPixels = std::array<std::vector<std::uint8_t>, icon_sizes.size()>;

template <typename Sample>
void append_icon_pixel(std::vector<std::uint8_t>& out, float x, float y, float scale, Sample sample)
{
    // Average only covered samples. The window host takes straight RGBA.
    unsigned red = 0, green = 0, blue = 0, covered = 0;
    for (int sy = 0; sy < 4; ++sy) {
        for (int sx = 0; sx < 4; ++sx) {
            const auto color = sample((x + (sx + .5F) / 4) * scale, (y + (sy + .5F) / 4) * scale);
            if (!color)
                continue;
            red += (color >> IM_COL32_R_SHIFT) & 255U;
            green += (color >> IM_COL32_G_SHIFT) & 255U;
            blue += (color >> IM_COL32_B_SHIFT) & 255U;
            ++covered;
        }
    }
    const auto weight = std::max(covered, 1U);
    out.push_back(static_cast<std::uint8_t>(red / weight));
    out.push_back(static_cast<std::uint8_t>(green / weight));
    out.push_back(static_cast<std::uint8_t>(blue / weight));
    out.push_back(static_cast<std::uint8_t>((covered * 255 + 8) / 16));
}

template <typename Sample> IconPixels render_icons(Sample sample)
{
    IconPixels pixels;
    for (std::size_t i = 0; i < icon_sizes.size(); ++i) {
        const auto size = icon_sizes[i];
        const float scale = 64.0F / static_cast<float>(size);
        pixels[i].reserve(size * size * 4);
        for (unsigned y = 0; y < size; ++y)
            for (unsigned x = 0; x < size; ++x)
                append_icon_pixel(pixels[i], static_cast<float>(x), static_cast<float>(y), scale,
                                  sample);
    }
    return pixels;
}

auto icon_views(const IconPixels& pixels)
{
    std::array<WindowIconImage, icon_sizes.size()> views;
    for (std::size_t i = 0; i < views.size(); ++i)
        views[i] = {icon_sizes[i], pixels[i]};
    return views;
}
} // namespace

std::span<const WindowIconImage>
viewer_window_icon([[maybe_unused]] const ViewerFrameContext& state)
{
    // Each immutable pixel set outlives its views and is built only on first use.
    static const auto pixels = render_icons(sample_monogram);
    static const auto views = icon_views(pixels);
    return views;
}

namespace {

void build_about_header(const ViewerFrameContext& state, const char* subtitle)
{
    const float em = ImGui::GetFontSize();
    const float size = em * 3.6F;
    const auto origin = ImGui::GetCursorScreenPos();
    ImDrawList& draw = *ImGui::GetWindowDrawList();
    const ImVec2 end{origin.x + size, origin.y + size};
    draw.AddRectFilled(origin, end, badge_blue, em * .4F);
    const auto text = ImGui::CalcTextSize("E3");
    draw.AddText({origin.x + (size - text.x) * .5F, origin.y + (size - text.y) * .5F}, badge_ink,
                 "E3");
    ImGui::Dummy({size, size});
    if (ImGui::GetContentRegionAvail().x > em * 20)
        ImGui::SameLine(0, em);
    ImGui::BeginGroup();
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * 1.3F);
    ImGui::TextUnformatted(state.product.name.data());
    ImGui::PopFont();
    ImGui::Text("Version %s", state.product.version.data());
    ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s", subtitle);
    ImGui::PopStyleColor();
    ImGui::EndGroup();
    ImGui::Spacing();
}

void build_about_intro(const ViewerFrameContext& state)
{
    build_about_header(state, "glTF visualization and inspection");
    ImGui::TextWrapped("Explore glTF and GLB scenes, inspect materials and geometry, "
                       "measure distances and save models.");
}

void build_about_property_row(const char* label, const char* value)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextDisabled("%s", label);
    ImGui::TableNextColumn();
    ImGui::TextUnformatted(value);
}

void build_about_properties(const ViewerProductInfo& product)
{
    constexpr ImGuiTableFlags table_flags =
        ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_BordersInnerV;
    if (ImGui::BeginTable("##AboutProperties", 2, table_flags)) {
        ImGui::TableSetupColumn("Property", ImGuiTableColumnFlags_WidthFixed,
                                ImGui::GetFontSize() * 8);
        ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
        build_about_property_row("PRODUCT", product.name.data());
        build_about_property_row("MODEL FORMAT", "glTF 2.0 / GLB");
        build_about_property_row("GRAPHICS", "OpenGL 4.1 core");
#if defined(_WIN32)
        build_about_property_row("PLATFORM", "Windows");
#elif defined(__APPLE__)
        build_about_property_row("PLATFORM", "macOS");
#else
        build_about_property_row("PLATFORM", "Linux / Unix");
#endif
        build_about_property_row("LICENSE", "MIT");
        ImGui::EndTable();
    }
}
} // namespace

void build_about_window(ViewerFrameContext& state)
{
    const char* title = state.product.about_title.data();
    if (state.shell.show_about) {
        ImGui::OpenPopup(title);
        state.shell.show_about = false;
    }
    if (!ImGui::IsPopupOpen(title))
        return;

    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const float width = std::min(ImGui::GetFontSize() * 30, viewport->WorkSize.x * .94F);
    ImGui::SetNextWindowPos(viewport->GetWorkCenter(), ImGuiCond_Appearing, {.5F, .5F});
    ImGui::SetNextWindowViewport(viewport->ID);
    ImGui::SetNextWindowSize({width, 0});
    ImGui::SetNextWindowSizeConstraints({width, 0}, {width, viewport->WorkSize.y * .94F});
    push_professional_dialog_style();
    constexpr ImGuiWindowFlags flags =
        ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_AlwaysAutoResize;
    if (ImGui::BeginPopupModal(title, nullptr, flags)) {
        build_about_intro(state);
        ImGui::Separator();
        build_about_properties(state.product);
        ImGui::Spacing();
        if (ImGui::CollapsingHeader("Build details")) {
            ImGui::Text("Dear ImGui %s (%s)", ImGui::GetVersion(), ELF3D_IMGUI_BRANCH);
            ImGui::TextWrapped("Dear ImGui revision: %s", ELF3D_IMGUI_COMMIT_SHA);
        }
        ImGui::Separator();
        const float close_width = ImGui::GetFontSize() * 5.5F;
        ImGui::SetCursorPosX(
            std::max(ImGui::GetCursorPosX(),
                     ImGui::GetWindowWidth() - close_width - ImGui::GetStyle().WindowPadding.x));
        if (ImGui::Button("Close", ImVec2{close_width, 0.0F}) || state.interaction.escape_pressed)
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
    pop_professional_dialog_style();
}

namespace {
void help_shortcut(const char* input, const char* action)
{
    ImGui::TableNextRow();
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", input);
    ImGui::TableNextColumn();
    ImGui::TextWrapped("%s", action);
}
void draw_help_shortcuts()
{
    ImGui::TextWrapped("Navigation uses the pointer over 3D View. Text input and modal dialogs "
                       "take precedence over application shortcuts.");
    if (!ImGui::BeginTable("Shortcuts", 2,
                           ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp))
        return;
    ImGui::TableSetupColumn("Input", ImGuiTableColumnFlags_WidthStretch, 1);
    ImGui::TableSetupColumn("Action", ImGuiTableColumnFlags_WidthStretch, 2);
    ImGui::TableHeadersRow();
    help_shortcut("Right-click a tool or view", "Tool or view options");
    help_shortcut("Click in Navigate or Select", "Set the orbit center");
    help_shortcut("Left drag", "Orbit");
    help_shortcut("Space or a movement key + left drag", "Turn at the current camera position");
    help_shortcut("X + left drag / middle drag", "Pan (right drag pans more slowly)");
    help_shortcut("Z + left drag / mouse wheel", "Dolly");
    help_shortcut("W/S, A/D, Q/E", "Move forward/back, sideways, or along world Y");
    help_shortcut("F / Shift+F / Home", "Fit visible content / Frame Selected / Reset camera");
    help_shortcut("N / Shift+S / M", "Navigation / Selection / Measure Mode");
    help_shortcut("Ctrl+click in Select", "Replace selection; Ctrl+Shift+click toggles membership");
    help_shortcut("Shift+click in Select", "Hide the visible geometry under the pointer");
    help_shortcut("Click / Ctrl+click / Shift+click in browser",
                  "Replace / toggle / range selection");
    help_shortcut("Arrow keys, Home/End in browser", "Navigate rows; Shift extends the range");
    help_shortcut("Escape / Delete",
                  "Cancel incomplete measurement or clear selection / Clear measurement");
    help_shortcut("Ctrl+O", "Open Model");
    help_shortcut("Ctrl+S / Ctrl+Shift+S", "Save As");
    ImGui::EndTable();
}
void draw_model_limitations()
{
    ImGui::TextWrapped(
        "Open supports glTF 2.0 (.gltf) and GLB 2.0 triangle geometry. Triangle "
        "strips and fans are converted. Points and lines are omitted with diagnostics.");
    ImGui::Spacing();
    ImGui::TextWrapped("Static/base geometry is supported. Animation playback, skin deformation "
                       "and morph deformation are unavailable. Perspective cameras are supported; "
                       "orthographic cameras remain transform-only with diagnostics.");
    ImGui::Spacing();
    ImGui::TextWrapped("PNG, JPEG and supported RGB TIFF images are decoded. Compressed geometry "
                       "and KTX2/BasisU/WebP decoding are unavailable. Unsupported required "
                       "extensions reject import; optional unsupported features may be omitted.");
    ImGui::Spacing();
    ImGui::TextWrapped(
        "Objects and Meshes show supported data retained in the current Document. "
        "Inactive-scene objects and unused resources have no invented active instance. "
        "Inspect the load report in Model Information for omissions and warnings.");
    ImGui::Spacing();
    ImGui::TextWrapped(
        "Save As writes the whole current Document, including hidden and "
        "unselected geometry. It does not export only the browser selection. "
        "Supported-structure preservation does not mean byte-identical source files.");
}
void draw_help_diagnostics(const ViewerFrameContext& state)
{
    ImGui::TextWrapped("Vendor: %s", state.diagnostics.gl_vendor.c_str());
    ImGui::TextWrapped("Renderer: %s", state.diagnostics.gl_renderer.c_str());
    ImGui::TextWrapped("OpenGL: %s", state.diagnostics.gl_version.c_str());
    ImGui::TextWrapped("GLSL: %s", state.diagnostics.glsl_version_report.c_str());
    ImGui::Text("Maximum texture size: %d", state.diagnostics.maximum_texture_size);
    ImGui::Text("View / target: %u x %u / %u x %u", state.rendering.view_dimensions.width,
                state.rendering.view_dimensions.height,
                state.rendering.render_target_dimensions.width,
                state.rendering.render_target_dimensions.height);
    ImGui::Separator();
    const auto& stats = state.rendering.statistics;
    ImGui::Text("Last 3D render: %llu draws, %llu triangles",
                static_cast<unsigned long long>(stats.draw_calls),
                static_cast<unsigned long long>(stats.triangles));
    ImGui::Text("Resident geometry / textures: %llu / %llu bytes",
                static_cast<unsigned long long>(stats.estimated_resident_geometry_bytes),
                static_cast<unsigned long long>(stats.estimated_resident_texture_bytes));
    ImGui::TextWrapped("Resource sizes are renderer-owned estimates from the last 3D render, "
                       "not physical VRAM usage. A retained view may reuse that frame.");
    if (state.rendering.graphics_error)
        ImGui::TextWrapped("Graphics preparation error: %s",
                           state.rendering.graphics_error->message());
    if (!state.notifications.viewport_error.empty())
        ImGui::TextWrapped("Viewport error: %s", state.notifications.viewport_error.c_str());
}
} // namespace

void build_help_window(ViewerFrameContext& state, const SceneSession& scene,
                       const Viewport& viewport)
{
    if (!state.shell.help_topic)
        return;
    ImGui::SetNextWindowSize(ImVec2{620, 460}, ImGuiCond_FirstUseEver);
    bool open = true;
    if (ImGui::Begin("Help", &open)) {
        const ScopedFont panel_font{state.presentation.panel_content_font};
        switch (*state.shell.help_topic) {
        case ViewerHelpTopic::shortcuts:
            ImGui::SeparatorText("Shortcuts");
            draw_help_shortcuts();
            break;
        case ViewerHelpTopic::model_limits:
            ImGui::SeparatorText("Supported Model Limitations");
            draw_model_limitations();
            break;
        case ViewerHelpTopic::diagnostics:
            ImGui::SeparatorText("Diagnostics");
            build_additional_diagnostics(state, scene, viewport);
            draw_help_diagnostics(state);
            break;
        }
    }
    ImGui::End();
    if (!open)
        state.shell.help_topic.reset();
}

} // namespace elf3d::viewer
