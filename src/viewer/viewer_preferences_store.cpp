#include "viewer_preferences_store.hpp"
#include "viewer_browser.hpp"

#include <fstream>
#include <iomanip>
#include <limits>
#include <system_error>

namespace elf3d::viewer {
namespace {
[[nodiscard]] Result<void> ensure_profile_directory(const std::filesystem::path& path)
{
    std::error_code error;
    if (path.has_parent_path())
        std::filesystem::create_directories(path.parent_path(), error);
    if (error)
        return Error{ErrorCode::source_file_write_failed,
                     "Cannot create the preferences directory"};
    return {};
}

[[nodiscard]] std::filesystem::path window_state_path(const ViewerPreferencesState& preferences)
{
    auto path = preferences.storage_path;
    path += ".window";
    return path;
}

[[nodiscard]] Result<void> remove_settings_file(const std::filesystem::path& path)
{
    std::error_code error;
    const bool exists = std::filesystem::exists(path, error);
    if (!error && !exists)
        return {};
    if (error || !std::filesystem::is_regular_file(path, error) || error)
        return Error{ErrorCode::source_file_write_failed,
                     "Cannot reset settings: not a readable file"};
    std::filesystem::remove(path, error);
    if (error)
        return Error{ErrorCode::source_file_write_failed, "Cannot remove saved settings"};
    return {};
}

[[nodiscard]] Result<void> reset_stored_preferences(const PreferencesWriteRequest& request)
{
    auto layout = request.storage_path;
    layout += ".layout";
    // Reset owns only the manual snapshot and layout. Open history is independent.
    const auto removed = remove_settings_file(layout);
    if (!removed)
        return removed.error();
    return remove_settings_file(request.storage_path);
}

[[nodiscard]] Result<void> store_layout(const PreferencesWriteRequest& request)
{
    if (request.layout.empty())
        return {};
    auto path = request.storage_path;
    path += ".layout";
    std::ofstream output{path, std::ios::binary | std::ios::trunc};
    output << request.layout;
    output.close();
    if (!output)
        return Error{ErrorCode::source_file_write_failed, "Cannot save workspace layout"};
    return {};
}
[[nodiscard]] Result<void> store_open_folder(const PreferencesWriteRequest& request)
{
    std::ofstream output{last_open_path(request.storage_path), std::ios::binary | std::ios::trunc};
    output << path_to_utf8(request.last_model_directory) << '\n';
    output.close();
    if (!output)
        return Error{ErrorCode::source_file_write_failed, "Cannot save the last Open folder"};
    return {};
}

const char* theme_record(ViewerTheme theme)
{
    return theme == ViewerTheme::dark ? "theme=dark" : "theme=light";
}

const char* orientation_name(OrientationWidget widget)
{
    if (widget == OrientationWidget::cube)
        return "cube";
    return widget == OrientationWidget::axes ? "xyz" : "off";
}
} // namespace

ViewerWindowState restore_window_state(ViewerPreferencesState& preferences)
{
    ViewerWindowState state;
    if (preferences.storage_path.empty())
        return state;
    std::ifstream input{window_state_path(preferences)};
    std::string line;
    state.maximized = std::getline(input, line) && line == "maximized";
    if (std::getline(input, line)) {
        if (line == theme_record(ViewerTheme::dark))
            state.theme = ViewerTheme::dark;
        else if (line == theme_record(ViewerTheme::light))
            state.theme = ViewerTheme::light;
    }
    // A missing or unrecognized theme leaves the manual snapshot in effect.
    if (state.theme)
        preferences.appearance.theme = *state.theme;
    return state;
}

Result<void> store_window_state(const ViewerPreferencesState& preferences,
                                const ViewerWindowState& initial, bool maximized)
{
    const auto theme = preferences.appearance.theme;
    if (preferences.storage_path.empty() ||
        (initial.maximized == maximized && initial.theme == theme))
        return {};
    if (const auto ready = ensure_profile_directory(preferences.storage_path); !ready)
        return ready.error();
    std::ofstream output{window_state_path(preferences)};
    output << (maximized ? "maximized" : "normal") << '\n' << theme_record(theme) << '\n';
    output.close();
    if (!output)
        return Error{ErrorCode::source_file_write_failed, "Cannot save Viewer window state"};
    return {};
}

std::filesystem::path last_open_path(std::filesystem::path settings_path)
{
    settings_path += ".last-open";
    return settings_path;
}

Result<void> store_viewer_preferences(const PreferencesWriteRequest& request)
{
    if (!valid_viewer_appearance(request.appearance))
        return Error{ErrorCode::invalid_argument, "Invalid appearance preferences"};
    if (request.storage_path.empty()) {
        return {};
    }
    if (request.action == PreferencesStorageAction::reset)
        return reset_stored_preferences(request);
    if (const auto ready = ensure_profile_directory(request.storage_path); !ready)
        return ready.error();
    if (request.action == PreferencesStorageAction::remember_directory)
        return store_open_folder(request);
    std::ofstream output{request.storage_path, std::ios::binary | std::ios::trunc};
    write_browser_preferences(output, request.browser_presentation);
    write_visualization_preferences(output, request.visualization);
    const auto& workspace = request.workspace;
    const auto& groups = workspace.groups;
    output << "workspace_v1=" << groups.file << ' ' << groups.camera << ' ' << groups.tools << ' '
           << groups.visualization << ' ' << groups.stages << ' ' << workspace.status_bar << ' '
           << workspace.vsync << ' ' << workspace.render_scale << '\n';
    const auto write_display = [&](const char* tool, NavigationDisplay display) {
        const auto& values = display.tuning;
        output << tool << ".corners=" << static_cast<unsigned>(display.orientation) << ' '
               << static_cast<unsigned>(display.fps) << '\n'
               << tool << ".camera=" << display.linked << ' ' << display.customized << ' '
               << values.enabled << ' '
               << std::setprecision(std::numeric_limits<float>::max_digits10) << values.orbit << ' '
               << values.pan << ' ' << values.zoom << ' ' << values.invert << ' ' << values.anchor
               << '\n';
        output << tool << ".orientation_widget=" << orientation_name(display.widget) << '\n'
               << tool << ".show_orbit_center=" << static_cast<int>(display.show_pivot) << '\n';
    };
    write_display("navigation", request.tool_displays.navigation);
    write_display("selection", request.tool_displays.selection);
    write_display("measurement", request.tool_displays.measurement);
    output << theme_record(request.appearance.theme) << '\n'
           << "ui_scale_percent=" << request.appearance.ui_scale_percent << '\n'
           << "text_scale_percent=" << request.appearance.text_scale_percent << '\n'
           << "force_d24_depth_buffer=" << (request.force_d24_depth_buffer ? 1 : 0) << '\n';
    output.close();
    if (!output) {
        return Error{ErrorCode::source_file_write_failed, "Cannot save application preferences"};
    }
    return store_layout(request);
}
} // namespace elf3d::viewer
