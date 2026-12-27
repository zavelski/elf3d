#include "viewer_preferences_store.hpp"
#include "viewer_browser.hpp"

#include <fstream>
#include <iomanip>
#include <limits>
#include <system_error>

namespace elf3d::viewer {
namespace {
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
    // Only these two files belong to the current Viewer profile. Legacy and
    // experimental profiles are never discovered or removed here.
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
} // namespace
Result<void> store_viewer_preferences(const PreferencesWriteRequest& request)
{
    if (!valid_viewer_appearance(request.appearance))
        return Error{ErrorCode::invalid_argument, "Invalid appearance preferences"};
    if (request.storage_path.empty()) {
        return {};
    }
    if (request.action == PreferencesStorageAction::reset)
        return reset_stored_preferences(request);
    std::error_code error;
    if (request.storage_path.has_parent_path()) {
        std::filesystem::create_directories(request.storage_path.parent_path(), error);
    }
    if (error) {
        return Error{ErrorCode::source_file_write_failed,
                     "Cannot create the preferences directory"};
    }
    std::ofstream output{request.storage_path, std::ios::binary | std::ios::trunc};
    output << "last_model_directory=" << path_to_utf8(request.last_model_directory) << '\n';
    write_browser_preferences(output, request.browser_presentation);
    write_visualization_preferences(output, request.visualization);
    output << "theme=" << (request.appearance.theme == ViewerTheme::dark ? "dark" : "light") << '\n'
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
