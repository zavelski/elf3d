#pragma once

#include <array>
#include <cstddef>
#include <imgui.h>

namespace elf3d::viewer {
// Concrete one-row shell layout. No state survives the current UI frame.
struct ViewerToolbarLayout {
    float gap = 0;
    float progress_width = 0;
    bool open = true;
    bool save = true;
    bool camera = true;
    unsigned tools = 2;
    bool modes_expanded = true;
    bool processing = false;
    bool stages_expanded = true;
    bool summary = false;
};
struct ViewerToolbarMetrics {
    float available = 0, button = 0, spacing = 0, em = 0;
};
[[nodiscard]] ViewerToolbarLayout measure_viewer_toolbar(ViewerToolbarMetrics metrics,
                                                         bool processing);

enum class ToolbarItem {
    open,
    save,
    fit,
    reset_camera,
    select,
    measure,
    pbr,
    textured,
    unlit,
    solid,
    solid_wireframe,
    wireframe,
    normals,
    face_orientation,
    uv_checker,
    modes_overflow,
    run,
    progress,
    stop,
    stages_overflow,
    classify,
    atlases,
    simplify,
    unfold,
    merge,
    summary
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
void observe_toolbar_item(ViewerToolbarObservation* observation, ToolbarItem item,
                          float image_extent = 0);
struct ProcessingToolbarLayout {
    float progress_width = 0;
    bool stages_expanded = true;
    ViewerToolbarObservation* observation = nullptr;
};
} // namespace elf3d::viewer
