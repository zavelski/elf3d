#include "viewer_browser.hpp"

#include "viewer_browser_directory.hpp"
#include "viewer_preferences_store.hpp"
#include "viewer_scene_session.hpp"
#include "viewer_visualization_legacy.h"

#include <algorithm>
#include <charconv>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <limits>
#include <optional>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace elf3d::viewer {
[[nodiscard]] std::optional<std::string> environment_value(const char* name);

void set_file_browser_directory_utf8(FileBrowserState& browser, std::string_view value)
{
    Result<std::filesystem::path> path = path_from_utf8(value);
    if (path) {
        set_file_browser_directory(browser, path.value());
    } else {
        browser.error = path.error().message();
    }
}

void copy_text_to_buffer(std::string_view value, std::span<char> buffer)
{
    if (buffer.empty()) {
        return;
    }

    std::fill(buffer.begin(), buffer.end(), '\0');
    const std::size_t copy_count = std::min(value.size(), buffer.size() - 1U);
    std::copy_n(value.data(), copy_count, buffer.data());
}

void push_unique_directory(std::vector<std::filesystem::path>& directories,
                           const std::filesystem::path& directory, std::size_t maximum_count,
                           bool verify_available)
{
    std::error_code error;
    const std::filesystem::path resolved = absolute_path_no_throw(directory);
    if (verify_available && (!std::filesystem::is_directory(resolved, error) || error)) {
        return;
    }

    directories.erase(std::remove_if(directories.begin(), directories.end(),
                                     [&resolved](const std::filesystem::path& existing) {
                                         return same_path_key(existing, resolved);
                                     }),
                      directories.end());
    directories.insert(directories.begin(), resolved);
    if (directories.size() > maximum_count) {
        directories.resize(maximum_count);
    }
}

[[nodiscard]] std::optional<std::filesystem::path> viewer_preferences_path()
{
#if defined(_WIN32)
    const std::optional<std::string> base = environment_value("LOCALAPPDATA");
    if (base.has_value()) {
        Result<std::filesystem::path> converted = path_from_utf8(*base);
        if (converted) {
            return converted.value() / "Elf3D" / "viewer-settings.ini";
        }
    }
#elif defined(__APPLE__)
    const std::optional<std::string> home = environment_value("HOME");
    if (home.has_value()) {
        Result<std::filesystem::path> converted = path_from_utf8(*home);
        if (converted) {
            return converted.value() / "Library" / "Application Support" / "Elf3D" /
                   "viewer-settings.ini";
        }
    }
#else
    const std::optional<std::string> config_home = environment_value("XDG_CONFIG_HOME");
    if (config_home.has_value()) {
        Result<std::filesystem::path> converted = path_from_utf8(*config_home);
        if (converted) {
            return converted.value() / "Elf3D" / "viewer-settings.ini";
        }
    }

    const std::optional<std::string> home = environment_value("HOME");
    if (home.has_value()) {
        Result<std::filesystem::path> converted = path_from_utf8(*home);
        if (converted) {
            return converted.value() / ".config" / "Elf3D" / "viewer-settings.ini";
        }
    }
#endif
    return std::nullopt;
}

namespace {
void read_model_directory_preference(ViewerPreferencesState& preferences, std::string_view value)
{
    const auto converted = path_from_utf8(value);
    if (!converted)
        return;
    std::error_code error;
    if (std::filesystem::is_directory(converted.value(), error) && !error)
        preferences.last_model_directory = absolute_path_no_throw(converted.value());
}
[[nodiscard]] std::uint16_t preference_percent(std::string_view text, std::uint16_t previous)
{
    std::uint16_t value = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), value);
    return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() ? value : previous;
}
void read_appearance_preference(ViewerAppearance& value, std::string_view line)
{
    constexpr std::string_view ui_scale = "ui_scale_percent=";
    constexpr std::string_view text_scale = "text_scale_percent=";
    auto appearance = value;
    if (line == "theme=light")
        appearance.theme = ViewerTheme::light;
    else if (line == "theme=dark")
        appearance.theme = ViewerTheme::dark;
    else if (line.starts_with(ui_scale))
        appearance.ui_scale_percent =
            preference_percent(line.substr(ui_scale.size()), appearance.ui_scale_percent);
    else if (line.starts_with(text_scale))
        appearance.text_scale_percent =
            preference_percent(line.substr(text_scale.size()), appearance.text_scale_percent);
    if (valid_viewer_appearance(appearance))
        value = appearance;
}

template <typename Number> bool read_setting_number(std::string_view& text, Number& value)
{
    const auto end = text.find(' ');
    const auto token = text.substr(0, end);
    if (token.empty())
        return false;
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size())
        return false;
    text.remove_prefix(end == std::string_view::npos ? text.size() : end + 1);
    return true;
}

bool read_switch(std::string_view& text, bool& value)
{
    unsigned next = 0;
    if (!read_setting_number(text, next) || next > 1)
        return false;
    value = next != 0;
    return true;
}

void resolve_corner_conflicts(ToolDisplays& displays)
{
    for (auto* display : {&displays.navigation, &displays.selection, &displays.measurement})
        if (display->widget != OrientationWidget::off && display->fps == display->orientation)
            display->fps = ViewCorner::none;
}
bool read_groups(std::string_view& text, ToolbarGroups& groups)
{
    return read_switch(text, groups.file) && read_switch(text, groups.camera) &&
           read_switch(text, groups.tools) && read_switch(text, groups.visualization) &&
           read_switch(text, groups.stages);
}
void read_workspace(WorkspaceSettings& stored, std::string_view text)
{
    WorkspaceSettings value;
    if (read_groups(text, value.groups) && read_switch(text, value.status_bar) &&
        read_switch(text, value.vsync) && read_setting_number(text, value.render_scale) &&
        (value.render_scale == 100 || value.render_scale == 50 || value.render_scale == 25) &&
        text.empty())
        stored = value;
}
void read_corners(NavigationDisplay& display, std::string_view text)
{
    unsigned orientation = 0, fps = 0;
    if (read_setting_number(text, orientation) && read_setting_number(text, fps) && text.empty() &&
        orientation < 4 && fps <= 4) {
        display.orientation = static_cast<ViewCorner>(orientation);
        display.fps = static_cast<ViewCorner>(fps);
    }
}

bool valid_tuning(const NavigationTuning& values, std::string_view remaining)
{
    return remaining.empty() && values.orbit >= 0 && values.orbit <= .05F && values.pan >= 0 &&
           values.pan <= 10 && values.zoom >= 0 && values.zoom <= 1;
}
void read_tuning(NavigationDisplay& display, std::string_view text)
{
    auto copy = display;
    auto& values = copy.tuning;
    if (read_switch(text, copy.linked) && read_switch(text, copy.customized) &&
        read_switch(text, values.enabled) && read_setting_number(text, values.orbit) &&
        read_setting_number(text, values.pan) && read_setting_number(text, values.zoom) &&
        read_switch(text, values.invert) && read_switch(text, values.anchor) &&
        valid_tuning(values, text))
        display = copy;
}

void read_tool_display(NavigationDisplay& display, std::string_view line)
{
    constexpr std::string_view layout = "corners=", tuning = "camera=";
    if (line.starts_with(layout))
        read_corners(display, line.substr(layout.size()));
    else if (line.starts_with(tuning))
        read_tuning(display, line.substr(tuning.size()));
    else if (line == "orientation_widget=cube")
        display.widget = OrientationWidget::cube;
    else if (line == "orientation_widget=xyz")
        display.widget = OrientationWidget::axes;
    else if (line == "orientation_widget=off")
        display.widget = OrientationWidget::off;
    else if (line == "show_orbit_center=1" || line == "show_orbit_center=0")
        display.show_pivot = line.back() == '1';
}

void read_display_preference(ViewerPreferencesState& preferences, std::string_view line)
{
    auto& displays = preferences.tool_displays;
    constexpr std::string_view navigation = "navigation.", selection = "selection.",
                               measurement = "measurement.";
    if (line.starts_with(navigation))
        read_tool_display(displays.navigation, line.substr(navigation.size()));
    else if (line.starts_with(measurement))
        read_tool_display(displays.measurement, line.substr(measurement.size()));
    else if (line.starts_with(selection))
        read_tool_display(displays.selection, line.substr(selection.size()));
    else
        read_appearance_preference(preferences.appearance, line);
}

void read_preference_line(ViewerPreferencesState& preferences, std::string_view line)
{
    if (line.ends_with('\r'))
        line.remove_suffix(1);
    constexpr std::string_view workspace = "workspace_v1=";
    if (line.starts_with(workspace))
        return read_workspace(preferences.workspace, line.substr(workspace.size()));
    constexpr std::string_view force_d24 = "force_d24_depth_buffer=";
    if (line.starts_with(force_d24)) {
        preferences.force_d24_depth_buffer = line.substr(force_d24.size()) == "1";
        return;
    }
    if (read_browser_preference(preferences.browser_presentation, line))
        return;
    if (read_visualization_preference(preferences.visualization, line))
        return;
    constexpr std::string_view directory = "last_model_directory=";
    if (line.starts_with(directory)) {
        // Older manual snapshots are a fallback until the first successful load.
        if (preferences.last_model_directory.empty())
            read_model_directory_preference(preferences, line.substr(directory.size()));
        return;
    }
    read_display_preference(preferences, line);
}
} // namespace
void load_viewer_preferences(ViewerPreferencesState& preferences)
{
    std::optional<std::filesystem::path> path = viewer_preferences_path();
    if (!preferences.storage_path.empty()) {
        path = preferences.storage_path;
    }
    if (!path.has_value()) {
        return;
    }
    preferences.storage_path = *path;
    std::string line;
    std::ifstream input{last_open_path(*path), std::ios::binary};
    if (std::getline(input, line) && !input.eof())
        read_model_directory_preference(preferences, line);
    input.close();
    input.open(*path, std::ios::binary);
    // Old records form a base; current named records always win, regardless of file order.
    while (std::getline(input, line)) {
        if (line.ends_with('\r'))
            line.pop_back();
        // Unqualified widget and marker options belonged to the old default Select tool.
        read_tool_display(preferences.tool_displays.selection, line);
        (void)read_legacy_visualization_preference(preferences.visualization, line);
    }
    input.clear();
    input.seekg(0);
    while (std::getline(input, line))
        read_preference_line(preferences, line);
    resolve_corner_conflicts(preferences.tool_displays);
}

PreferencesWriteRequest directory_write_request(const ViewerPreferencesState& preferences)
{
    PreferencesWriteRequest request;
    request.action = PreferencesStorageAction::remember_directory;
    request.storage_path = preferences.storage_path;
    request.last_model_directory = preferences.last_model_directory;
    return request;
}

void remember_model_directory(ViewerPreferencesState& preferences,
                              const std::filesystem::path& model_path)
{
    if (model_path.empty())
        return;
    preferences.last_model_directory = absolute_path_no_throw(model_path).parent_path();
    if (preferences.storage_path.empty() || preferences.last_model_directory.empty())
        return;

    preferences.directory_write_error.reset();
    if (preferences.asynchronous_writes) {
        preferences.directory_write_pending = true;
        return;
    }
    const auto stored = store_viewer_preferences(directory_write_request(preferences));
    if (!stored)
        preferences.directory_write_error = stored.error();
}

void mark_viewer_preferences_changed(ViewerPreferencesState& preferences)
{
    if (preferences.storage_path.empty()) {
        return;
    }

    if (preferences.write_revision == std::numeric_limits<std::uint64_t>::max()) {
        fatal_error("Viewer preference revisions exhausted");
    }
    ++preferences.write_revision;
}

namespace {
Result<void> submit_preferences_request(ViewerPreferencesState& preferences,
                                        PreferencesWriteRequest request)
{
    if (preferences.storage_path.empty())
        return Error{ErrorCode::source_file_write_failed, "Settings storage is unavailable"};
    preferences.write_error.reset();
    mark_viewer_preferences_changed(preferences);
    request.storage_path = preferences.storage_path;
    request.revision = preferences.write_revision;
    if (preferences.asynchronous_writes) {
        preferences.requested_save = std::move(request);
        return {};
    }
    auto stored = store_viewer_preferences(request);
    preferences.attempted_revision = request.revision;
    if (!stored) {
        preferences.write_error = stored.error();
    } else
        preferences.saved_revision = request.revision;
    return stored;
}
} // namespace

Result<void> request_viewer_preferences_save(ViewerPreferencesState& preferences,
                                             std::string layout)
{
    PreferencesWriteRequest request;
    request.appearance = preferences.appearance;
    request.tool_displays = preferences.tool_displays;
    request.workspace = preferences.workspace;
    request.browser_presentation = preferences.browser_presentation;
    request.visualization = preferences.visualization;
    request.force_d24_depth_buffer = preferences.force_d24_depth_buffer;
    request.layout = std::move(layout);
    return submit_preferences_request(preferences, std::move(request));
}

Result<void> request_viewer_preferences_reset(ViewerPreferencesState& preferences)
{
    PreferencesWriteRequest request;
    request.action = PreferencesStorageAction::reset;
    auto submitted = submit_preferences_request(preferences, std::move(request));
    if (!submitted)
        return submitted;
    preferences.appearance = {};
    preferences.tool_displays = {};
    preferences.workspace = {};
    preferences.browser_presentation = {};
    preferences.visualization = default_visualization_state();
    preferences.force_d24_depth_buffer = false;
    return {};
}

void initialize_bookmarks(FileBrowserState& browser)
{
    if (!browser.bookmarks.empty()) {
        return;
    }
    if (browser.asynchronous_directory) {
        push_unique_directory(browser.bookmarks, browser.directory, 12, false);
        return;
    }

    const std::optional<std::filesystem::path> user_profile = environment_directory("USERPROFILE");
    std::vector<std::filesystem::path> defaults;
    if (user_profile.has_value()) {
        const std::filesystem::path& profile_path = *user_profile;
        defaults.push_back(profile_path);
    }

    defaults.push_back(fallback_open_directory());

    for (const std::filesystem::path& path : defaults) {
        push_unique_directory(browser.bookmarks, path, 12);
    }
}

void select_file_browser_file(FileBrowserState& browser, const std::filesystem::path& path)
{
    browser.selected_path = path;
    copy_text_to_buffer(path_to_utf8(path), browser.file_path);
}

void clear_file_browser_selection(FileBrowserState& browser)
{
    browser.selected_path.clear();
    copy_text_to_buffer("", browser.file_path);
}

[[nodiscard]] std::string format_file_size(std::uintmax_t bytes)
{
    constexpr std::array<const char*, 5> units{"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    std::size_t unit_index = 0;
    while (value >= 1024.0 && unit_index + 1U < units.size()) {
        value /= 1024.0;
        ++unit_index;
    }

    std::ostringstream stream;
    if (unit_index == 0U) {
        stream << bytes << ' ' << units[unit_index];
    } else {
        stream << std::fixed << std::setprecision(value < 10.0 ? 1 : 0) << value << ' '
               << units[unit_index];
    }
    return stream.str();
}

void set_file_browser_directory(FileBrowserState& browser, const std::filesystem::path& directory,
                                bool record_history)
{
    std::filesystem::path resolved = absolute_path_no_throw(directory);
    std::error_code error;
    if (!browser.asynchronous_directory &&
        (!std::filesystem::is_directory(resolved, error) || error)) {
        browser.error = "Folder is not available: " + path_to_utf8(directory);
        return;
    }

    browser.directory = resolved;
    clear_file_browser_selection(browser);
    browser.error.clear();
    browser.needs_refresh = true;
    ++browser.directory_sequence;
    copy_text_to_buffer(path_to_utf8(resolved), browser.folder_path);
    push_unique_directory(browser.recents, resolved, 10, !browser.asynchronous_directory);

    if (record_history) {
        if (browser.history.empty() ||
            !same_path_key(browser.history[browser.history_index], resolved)) {
            if (browser.history_index + 1U < browser.history.size()) {
                browser.history.erase(browser.history.begin() +
                                          static_cast<std::ptrdiff_t>(browser.history_index + 1U),
                                      browser.history.end());
            }

            browser.history.push_back(resolved);
            browser.history_index = browser.history.size() - 1U;
        }
    }
}

void navigate_file_browser_history(FileBrowserState& browser, int offset)
{
    if (browser.history.empty()) {
        return;
    }

    const int current = static_cast<int>(browser.history_index);
    const int maximum = static_cast<int>(browser.history.size() - 1U);
    const int next = std::clamp(current + offset, 0, maximum);
    if (next == current) {
        return;
    }

    browser.history_index = static_cast<std::size_t>(next);
    set_file_browser_directory(browser, browser.history[browser.history_index], false);
}

void refresh_file_browser_entries(FileBrowserState& browser)
{
    if (!browser.needs_refresh || browser.asynchronous_directory) {
        return;
    }
    browser.needs_refresh = false;
    browser.entries.clear();
    ++browser.entries_revision;
    auto reader = FileBrowserDirectoryRead::begin(browser.directory, browser.open_action);
    if (!reader) {
        browser.error = reader.error().message();
        return;
    }
    while (!reader.value().ready()) {
        if (const auto advanced = reader.value().advance(256); !advanced) {
            browser.error = advanced.error().message();
            return;
        }
    }
    auto listing = reader.value().take();
    browser.entries = std::move(listing.entries);
    browser.error.clear();
}

namespace {
void initialize_file_browser(FileBrowserState& browser, const ViewerPreferencesState& preferences,
                             const SceneSession& scene, FileDialogAction action)
{
    if (!browser.asynchronous_directory) {
        browser.external_editors = find_external_editors();
    }
    browser.properties.reset();
    browser.request_properties = false;
    browser.history.clear();
    browser.history_index = 0;
    copy_text_to_buffer("", browser.search);

    const auto source =
        scene.is_imported() ? absolute_path_no_throw(scene.source_path) : std::filesystem::path{};
    auto directory = preferences.last_model_directory;
    if (source.has_parent_path() && (directory.empty() || action != FileDialogAction::open))
        directory = source.parent_path();
    if (directory.empty())
        directory = fallback_open_directory();

    browser.initialized = true;
    set_file_browser_directory(browser, directory);
    initialize_bookmarks(browser);
    if (action == FileDialogAction::open && source.has_parent_path() &&
        same_path_key(source.parent_path(), browser.directory))
        select_file_browser_file(browser, scene.source_path);
}
} // namespace

void initialize_open_browser(FileBrowserState& browser, const ViewerPreferencesState& preferences,
                             const SceneSession& scene)
{
    initialize_file_browser(browser, preferences, scene, browser.open_action);
}

void initialize_save_browser(FileBrowserState& browser, const ViewerPreferencesState& preferences,
                             const SceneSession& scene)
{
    initialize_file_browser(browser, preferences, scene, FileDialogAction::save);
    browser.pending_save_path.reset();
    if (scene.is_imported()) {
        auto name = scene.save_target.value_or(scene.source_path).filename();
        copy_text_to_buffer(path_to_utf8(name), browser.file_path);
    }
}

} // namespace elf3d::viewer
