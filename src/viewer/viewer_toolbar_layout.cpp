#include "viewer_toolbar.h"
#include "viewer_visualization.hpp"

#include <algorithm>

namespace elf3d::viewer {
namespace {
float group_width(unsigned count, float button, float spacing)
{
    return count == 0 ? 0 : count * button + (count - 1) * spacing;
}
float required_width(const ViewerToolbarLayout& layout, float button, float spacing)
{
    const unsigned file = static_cast<unsigned>(layout.open) + static_cast<unsigned>(layout.save);
    const unsigned camera = layout.camera ? 2 : 0;
    const unsigned view =
        (layout.modes_expanded ? static_cast<unsigned>(visualization_preset_count) : 2U);
    const unsigned groups = static_cast<unsigned>(file != 0) + static_cast<unsigned>(camera != 0) +
                            static_cast<unsigned>(layout.tools != 0) + 1 +
                            static_cast<unsigned>(layout.processing);
    float width = group_width(file, button, spacing) + group_width(camera, button, spacing) +
                  group_width(layout.tools, button, spacing) + group_width(view, button, spacing);
    if (layout.processing) {
        const unsigned icons = layout.stages_expanded ? 8 : 3;
        width += icons * (button + spacing) + layout.progress_width;
    }
    return width + (groups - 1) * layout.gap;
}
} // namespace
ViewerToolbarLayout measure_viewer_toolbar(ViewerToolbarMetrics metrics, bool processing)
{
    const float available = metrics.available, button = metrics.button;
    const float spacing = metrics.spacing, em = metrics.em;
    ViewerToolbarLayout layout;
    layout.gap = button * 0.5F;
    layout.progress_width = 12 * em;
    layout.processing = processing;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.gap = std::max(spacing * 2, button * 0.25F);
    layout.progress_width =
        std::max(6 * em, layout.progress_width -
                             std::max(0.0F, required_width(layout, button, spacing) - available));
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.camera = false;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.modes_expanded = false;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.stages_expanded = false;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.tools = 1;
    layout.save = false;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.tools = 0;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.summary = true;
    return layout;
}
void observe_toolbar_item(ViewerToolbarObservation* observation, ToolbarItem item,
                          float image_extent)
{
    if (!observation || observation->count >= observation->items.size())
        return;
    const auto minimum = ImGui::GetItemRectMin();
    const auto maximum = ImGui::GetItemRectMax();
    const ImVec2 center{(minimum.x + maximum.x) * 0.5F, (minimum.y + maximum.y) * 0.5F};
    const float half = image_extent * 0.5F;
    observation->items[observation->count++] = {item,
                                                minimum,
                                                maximum,
                                                {center.x - half, center.y - half},
                                                {center.x + half, center.y + half}};
}
} // namespace elf3d::viewer
