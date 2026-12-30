#ifndef ELF3D_VIEWER_APPEARANCE_H
#define ELF3D_VIEWER_APPEARANCE_H

#include <array>
#include <cstddef>
#include <cstdint>

namespace elf3d::viewer {
enum class ViewerTheme : std::uint8_t { light, dark };
enum class OrientationWidget : std::uint8_t { cube, axes, off };
enum class ViewCorner : std::uint8_t { top_left, top_right, bottom_left, bottom_right, none };
enum class CornerWidget : std::uint8_t { off, cube, axes, fps };
inline constexpr std::array corner_names{"Top left", "Top right", "Bottom left", "Bottom right"};
inline constexpr std::array widget_names{"Off", "View Cube", "XYZ Axes", "FPS"};

struct NavigationTuning {
    bool enabled = true;
    float orbit = .0025F;
    float pan = 1.F;
    float zoom = .12F;
    bool invert = false;
    bool anchor = true;
    bool operator==(const NavigationTuning&) const = default;
};

struct NavigationDisplay {
    OrientationWidget widget = OrientationWidget::off;
    bool show_pivot = false;
    ViewCorner orientation = ViewCorner::top_right;
    ViewCorner fps = ViewCorner::none;
    NavigationTuning tuning;
    bool linked = true;
    bool customized = false;

    [[nodiscard]] constexpr CornerWidget widget_at(ViewCorner corner) const noexcept
    {
        if (corner == ViewCorner::none)
            return CornerWidget::off;
        if (fps == corner)
            return CornerWidget::fps;
        if (orientation != corner || widget == OrientationWidget::off)
            return CornerWidget::off;
        return widget == OrientationWidget::cube ? CornerWidget::cube : CornerWidget::axes;
    }
    constexpr void move_fps(ViewCorner corner) noexcept
    {
        const auto previous = widget_at(corner);
        if (previous == CornerWidget::cube || previous == CornerWidget::axes) {
            if (fps == ViewCorner::none)
                widget = OrientationWidget::off;
            else
                orientation = fps;
        }
        fps = corner;
    }
    constexpr void place(ViewCorner corner, CornerWidget choice) noexcept
    {
        if (corner == ViewCorner::none)
            return;
        if (choice == CornerWidget::off) {
            if (fps == corner)
                fps = ViewCorner::none;
            if (orientation == corner)
                widget = OrientationWidget::off;
        } else if (choice == CornerWidget::fps) {
            move_fps(corner);
        } else {
            if (fps == corner)
                fps = widget == OrientationWidget::off ? ViewCorner::none : orientation;
            orientation = corner;
            widget =
                choice == CornerWidget::cube ? OrientationWidget::cube : OrientationWidget::axes;
        }
    }
    void link(bool use_common, const NavigationTuning& common) noexcept
    {
        if (!use_common && !customized) {
            tuning = common;
            customized = true;
        }
        linked = use_common;
    }
    bool operator==(const NavigationDisplay&) const = default;
};

// Factory corner layout. Used both for missing profile fields and Reset Settings.
struct ToolDisplays {
    NavigationDisplay navigation{OrientationWidget::off, false, ViewCorner::top_right,
                                 ViewCorner::bottom_right};
    NavigationDisplay selection{OrientationWidget::cube};
    NavigationDisplay measurement{OrientationWidget::axes};
    bool operator==(const ToolDisplays&) const = default;
};
struct ToolbarGroups {
    bool file = true, camera = true, tools = true, visualization = true, stages = true;
    bool operator==(const ToolbarGroups&) const = default;
};
struct WorkspaceSettings {
    ToolbarGroups groups;
    bool status_bar = true;
    bool vsync = true;
    int render_scale = 100;
    bool operator==(const WorkspaceSettings&) const = default;
};
struct ViewerAppearance {
    ViewerTheme theme = ViewerTheme::dark;
    std::uint16_t ui_scale_percent = 100;
    std::uint16_t text_scale_percent = 100;
    bool operator==(const ViewerAppearance&) const = default;
};
[[nodiscard]] constexpr bool valid_viewer_appearance(ViewerAppearance value) noexcept
{
    return (value.theme == ViewerTheme::light || value.theme == ViewerTheme::dark) &&
           value.ui_scale_percent >= 100 && value.ui_scale_percent <= 200 &&
           value.text_scale_percent >= 75 && value.text_scale_percent <= 150;
}
struct ViewerAssembly;
struct ViewerPreferencesState;
void apply_viewer_appearance(ViewerAssembly& runtime) noexcept;
void build_viewer_appearance_menu(ViewerPreferencesState& preferences);
} // namespace elf3d::viewer
#endif
