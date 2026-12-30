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
        !layout.visualization
            ? 0U
            : (layout.modes_expanded ? static_cast<unsigned>(visualization_mode_count) : 2U);
    const unsigned groups = static_cast<unsigned>(file != 0) + static_cast<unsigned>(camera != 0) +
                            static_cast<unsigned>(layout.tools != 0) +
                            static_cast<unsigned>(view != 0) + static_cast<unsigned>(layout.more);
    float width = group_width(file, button, spacing) + group_width(camera, button, spacing) +
                  group_width(layout.tools, button, spacing) + group_width(view, button, spacing);
    if (layout.more)
        width += button;
    return width + (groups > 1 ? groups - 1 : 0) * layout.gap;
}
ViewerToolbarLayout preferred_layout(ViewerToolbarMetrics metrics, ToolbarGroups groups)
{
    const auto button = metrics.button;
    ViewerToolbarLayout layout;
    layout.gap = button * 0.5F;
    layout.open = layout.save = groups.file;
    layout.camera = groups.camera;
    layout.tools = groups.tools ? 3U : 0U;
    layout.visualization = groups.visualization;
    layout.more = !groups.file || !groups.camera || !groups.tools || !groups.visualization;
    return layout;
}
} // namespace
ViewerToolbarLayout measure_viewer_toolbar(ViewerToolbarMetrics metrics, ToolbarGroups groups)
{
    const float available = metrics.available, button = metrics.button;
    const float spacing = metrics.spacing;
    auto layout = preferred_layout(metrics, groups);
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.gap = std::max(spacing * 2, button * 0.25F);
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.more = true;
    layout.camera = false;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.modes_expanded = false;
    if (required_width(layout, button, spacing) <= available)
        return layout;
    layout.tools = groups.tools ? 1U : 0U;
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
