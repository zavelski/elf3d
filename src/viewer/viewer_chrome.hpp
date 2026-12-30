#pragma once

#include <elf3d/elf3d.h>

#include <imgui.h>

#include "viewer_assets.hpp"
#include "viewer_commands.hpp"
#include "viewer_component_state.hpp"
#include "viewer_tools.hpp"

namespace elf3d::viewer {

struct ViewerAssembly;
struct ViewerPreferencesState;
struct ViewerToolbarObservation;

struct ToolbarBuildContext {
    ViewerFrameContext& state;
    const ToolbarIcons& icons;
    Viewport& viewport;
    ToolCoordinator& tools;
    const ViewerCapabilitySnapshot& capabilities;
    ViewerCommandDispatcher& commands;
    ViewerPreferencesState& preferences;
    ViewerToolbarObservation* observation = nullptr;
};

void command_menu_item(const char* label, const char* shortcut, const ViewerCommand& command,
                       ViewerCommandDispatcher& commands, bool selected = false);
void build_main_menu(const ToolbarBuildContext& build);
void build_toolbar(const ToolbarBuildContext& context);
[[nodiscard]] ImGuiID build_main_dockspace(ViewerFrameContext& state);

} // namespace elf3d::viewer
