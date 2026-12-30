#pragma once

#include "viewer_appearance.h"
#include "viewer_browser_presentation.h"
#include "viewer_visualization.hpp"
#include <elf3d/core/result.h>

#include <cstdint>
#include <filesystem>
#include <string>

namespace elf3d::viewer {
enum class PreferencesStorageAction { save, reset, remember_directory };
struct PreferencesWriteRequest {
    std::filesystem::path storage_path;
    std::filesystem::path last_model_directory;
    std::uint64_t revision = 0;
    ViewerAppearance appearance;
    ToolDisplays tool_displays;
    WorkspaceSettings workspace;
    BrowserPresentationPreferences browser_presentation;
    VisualizationState visualization = default_visualization_state();
    std::string layout;
    PreferencesStorageAction action = PreferencesStorageAction::save;
    bool force_d24_depth_buffer = false;
};

[[nodiscard]] std::filesystem::path last_open_path(std::filesystem::path settings_path);

// The caller exclusively owns this small snapshot for the whole synchronous
// filesystem operation. An application may invoke it on its own CPU lane.
[[nodiscard]] Result<void> store_viewer_preferences(const PreferencesWriteRequest& request);
} // namespace elf3d::viewer
