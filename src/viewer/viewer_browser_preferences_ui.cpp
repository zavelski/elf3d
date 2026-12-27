#include "viewer_browser_presentation.h"
#include "viewer_runtime_state.hpp"
#include <imgui.h>

namespace elf3d::viewer {
void synchronize_browser_preferences(ViewerAssembly& runtime)
{
    if (!runtime.hierarchy.browser.presentation_initialized || ImGui::IsAnyItemActive())
        return;
    const auto current = capture_browser_preferences(runtime.hierarchy.browser);
    if (current == runtime.preferences.browser_presentation)
        return;
    runtime.preferences.browser_presentation = current;
    mark_viewer_preferences_changed(runtime.preferences);
}
} // namespace elf3d::viewer
