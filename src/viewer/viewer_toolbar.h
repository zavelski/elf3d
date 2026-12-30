#pragma once

#include "viewer_appearance.h"
#include <array>
#include <cstddef>
#include <imgui.h>

namespace elf3d::viewer {
// Concrete one-row shell layout. No state survives the current UI frame.
struct ViewerToolbarLayout {
    float gap = 0;
    bool open = true;
    bool save = true;
    bool camera = true;
    unsigned tools = 3;
    bool modes_expanded = true;
    bool visualization = true;
    bool more = false;
    bool summary = false;
};
struct ViewerToolbarMetrics {
    float available = 0, button = 0, spacing = 0, em = 0;
};
[[nodiscard]] ViewerToolbarLayout measure_viewer_toolbar(ViewerToolbarMetrics metrics,
                                                         ToolbarGroups groups = {});

enum class ToolbarItem {
    open,
    save,
    fit,
    reset_camera,
    navigate,
    select,
    measure,
    pbr,
    textured,
    wireframe,
    normals,
    uv_checker,
    modes_overflow,
    summary,
    more,
    none
};
// The current popup is addressed by slot, independent of the displayed variant.
struct ToolbarOptionsState {
    ToolbarItem current = ToolbarItem::none;
    ToolbarItem pending = ToolbarItem::none;
    ToolbarItem requested = ToolbarItem::none;
    bool request_navigation = false;
    bool external = false;
    bool select_navigation = false;
    bool select_first = false;
    void request(ToolbarItem item, bool navigation = false) noexcept
    {
        if (!pinned) {
            requested = item;
            request_navigation = navigation;
        }
    }
    double pending_until = 0;
    float owner_x = 0;
    bool pinned = false;
};

// Only the visible owner and the hovered candidate are needed for this frame.
struct ToolbarOptionsRow {
    ToolbarOptionsState& state;
    ToolbarItem hovered = ToolbarItem::none;
    float hovered_x = 0;
    bool current_visible = false;
    bool corner_click = false;
    float requested_x = 0;
    void offer(ToolbarItem item);
    [[nodiscard]] bool begin();
};

struct ToolbarItemRect {
    ToolbarItem item{};
    ImVec2 minimum{}, maximum{};
    ImVec2 art_minimum{}, art_maximum{};
};
// Optional bounded observation of actual widgets for hidden host verification.
// Ordinary frames pass nullptr and do not retain UI geometry or test state.
struct ViewerToolbarObservation {
    std::array<ToolbarItemRect, 32> items{};
    std::size_t count = 0;
};
class ToolbarTexture;
void draw_toolbar_icon(const ToolbarTexture& texture, float size, float brightness);
void observe_toolbar_item(ViewerToolbarObservation* observation, ToolbarItem item,
                          float image_extent = 0);
} // namespace elf3d::viewer
