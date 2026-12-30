#pragma once

#include <elf3d/elf3d.h>

#include <imgui.h>

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "viewer_appearance.h"
#include "viewer_document_browser.hpp"
#include "viewer_toolbar.h"
#include "viewer_tools.hpp"
#include "viewer_visualization.hpp"

namespace elf3d::viewer {
struct BrowserUiObservation;

struct LoadFailure {
    std::string source_path;
    Error error;
};

struct RetainedViewportFrameKey {
    RenderStyleOptions style;
    std::optional<ViewportOutline> outline;
    SceneId scene;
    EntityId camera;
    Extent2D target_extent;
    std::uint64_t scene_revision = 0;
    std::uint64_t viewport_revision = 0;
    int diagnostic_render_scale_percent = 100;
    RenderShadingMode shading_mode = RenderShadingMode::standard;
    SelectionSnapshot selection;
    SelectionToolSettings selection_settings;
    std::optional<EntityId> isolated_entity;
    DistanceMeasurementState measurement_state = DistanceMeasurementState::empty;
    std::optional<MeasurementPoint> first_measurement_point;
    std::optional<MeasurementPoint> second_measurement_point;
    std::optional<MeasurementPoint> preview_measurement_point;
    DistanceMeasurementSettings measurement_settings;
    std::uint64_t pin_revision = 0;
    bool operator==(const RetainedViewportFrameKey&) const = default;
};

enum class ViewerHelpTopic : std::uint8_t { shortcuts, model_limits, diagnostics };

struct ViewerShellState {
    std::string window_title;
    bool show_3d_view = true;
    bool show_scene_hierarchy = true;
    bool show_model_information = true;
    bool show_selection_panel = false;
    bool show_measurement_panel = false;
    bool show_customize = false;
    bool show_options = false;
    ToolDisplays tool_displays;
    ToolbarOptionsState toolbar_options;
    [[nodiscard]] NavigationDisplay& display_for(ViewerTool tool) noexcept
    {
        if (tool == ViewerTool::selection)
            return tool_displays.selection;
        if (tool == ViewerTool::distance_measurement)
            return tool_displays.measurement;
        return tool_displays.navigation;
    }

    void request_navigation(ViewerTool tool) noexcept
    {
        const auto item =
            tool == ViewerTool::navigation
                ? ToolbarItem::navigate
                : (tool == ViewerTool::selection ? ToolbarItem::select : ToolbarItem::measure);
        toolbar_options.request(item, true);
    }
    [[nodiscard]] NavigationTuning& tuning_for(ViewerTool tool) noexcept
    {
        auto& display = display_for(tool);
        return display.linked ? tool_displays.navigation.tuning : display.tuning;
    }

    bool show_status_bar = true;
    bool show_about = false;
    std::optional<ViewerHelpTopic> help_topic;
    bool reset_dock_layout = false;
    bool reset_all_layout_settings = false;
    bool layout_read_only = false;
    bool dock_layout_initialized = false;
    bool migrate_legacy_inspector_layout = false;
    bool migrate_information_layout = false;
    bool apply_dock_layout = false;
    ImGuiID dock_center_id = 0;
    ImGuiID dock_right_id = 0;
    ImGuiID dock_right_bottom_id = 0;
    float main_menu_height = 0.0F;
    float toolbar_height = 0.0F;
};

[[nodiscard]] inline Result<void> apply_tool_navigation(ViewerShellState& shell, Viewport& viewport,
                                                        ViewerTool active) noexcept
{
    const auto& values = shell.tuning_for(active);
    auto settings = viewport.navigation_settings();
    settings.orbit_sensitivity = values.orbit;
    settings.pan_sensitivity = values.pan;
    settings.zoom_sensitivity = values.zoom;
    settings.invert_vertical_orbit = values.invert;
    settings.focus_depth_anchor_enabled = values.anchor;
    viewport.set_navigation_enabled(values.enabled);
    return viewport.set_navigation_settings(settings);
}

enum class ViewerViewPresentation { live, holding, first_frame };

struct ViewerRenderingState {
    VisualizationState visualization = default_visualization_state();
    ViewerViewPresentation presentation = ViewerViewPresentation::live;
    bool has_presented_image = false;
    std::string previous_view_notice;
    SceneId graphics_scene;
    GraphicsPreparationBudget graphics_budget;
    SceneGraphicsPreparationReport graphics_report;
    std::optional<Error> graphics_error;
    std::int64_t service_microseconds = 2000;
    Extent2D view_dimensions;
    Extent2D render_target_dimensions;
    bool framebuffer_valid = false;
    std::array<float, 4> clear_color{1.0F, 1.0F, 1.0F, 1.0F};
    BasicLighting lighting;
    EnvironmentLighting environment_lighting;
    EnvironmentPreset environment_preset = default_environment_preset;
    DisplayTransform display_transform;
    RenderStatistics statistics;
    RenderShadingMode shading_mode = RenderShadingMode::standard;
    bool backface_culling_enabled = true;
    int diagnostic_render_scale_percent = 100;
    bool vsync_enabled = true;
    bool vsync_applied = true;
    std::optional<RetainedViewportFrameKey> retained_viewport_frame;
    bool viewport_rendered_this_frame = false;
};

struct ViewerFrameSample {
    double frame_milliseconds = 0.0;
    double event_input_milliseconds = 0.0;
    double navigation_scene_milliseconds = 0.0;
    double render_milliseconds = 0.0;
    double ui_composition_milliseconds = 0.0;
    double swap_wait_milliseconds = 0.0;
    double input_to_present_proxy_milliseconds = 0.0;
    RenderStatistics render;
    PickingStatistics picking;
    Extent2D window_dimensions;
    Extent2D framebuffer_dimensions;
    Extent2D view_dimensions;
    Extent2D target_dimensions;
    int render_scale_percent = 100;
    bool vsync_enabled = true;
    bool standard_shading = true;
    bool rendered_3d = false;
};

struct FrameRateDisplay {
    double elapsed = 0;
    unsigned frames = 0;
    double fps = 0;
    void sample(double seconds) noexcept
    {
        if (!(seconds > 0 && seconds < 1)) {
            *this = {};
            return;
        }
        elapsed += seconds;
        ++frames;
        if (elapsed >= 1.0 / 3) {
            fps = frames / elapsed;
            elapsed = 0;
            frames = 0;
        }
    }
};

struct ViewerPerformanceState {
    FrameRateDisplay rate;
    std::vector<ViewerFrameSample> frame_samples;
    std::uint64_t captured_frame_count = 0;
    std::uint64_t rendered_3d_frame_count = 0;
    std::uint64_t reused_3d_frame_count = 0;
    std::uint64_t sampled_picking_gpu_requests = 0;
    std::uint64_t sampled_picking_cpu_fallbacks = 0;
};

struct ViewerGraphicsDiagnosticsState {
    std::string gl_vendor;
    std::string gl_renderer;
    std::string gl_version;
    std::string glsl_version_report;
    int gl_context_flags = 0;
    int gl_context_profile_mask = 0;
    int default_red_bits = 0;
    int default_green_bits = 0;
    int default_blue_bits = 0;
    int default_alpha_bits = 0;
    int default_depth_bits = 0;
    int default_stencil_bits = 0;
    int default_samples = 0;
    int default_srgb_capable = 0;
    int maximum_texture_size = 0;
    bool viewport_uses_reversed_z = false;
};

struct ViewerNotificationState {
    bool request_error_modal = false;
    bool request_save_error_modal = false;
    std::string viewport_error;
    std::optional<LoadFailure> load_failure;
    std::optional<LoadFailure> save_failure;
};

struct OrientationInteraction {
    ViewCorner corner = ViewCorner::top_right;
    ViewCorner hovered_corner = ViewCorner::none;
    double hover_start = 0;
    SceneId scene;
    std::optional<OrbitOrientation> requested;
    OrbitOrientation start, destination, free_pose;
    Float3 pressed, snapped;
    ImVec2 origin, previous;
    double start_time = 0;
    bool animating = false, tracking = false, dragging = false, hot = false;
    bool context_click = false, wait_release = false;
};

struct HoverSample {
    SceneId scene;
    EntityId camera;
    Extent2D extent;
    Float2 pixel;
    std::uint64_t revision = 0, viewport_revision = 0;
    bool indexed = false;
    bool operator==(const HoverSample&) const = default;
};

struct LinkedHover {
    std::optional<HoverSample> sample;
    std::string label;
    struct PathEntry {
        BrowserSelectionKey key;
        std::size_t distance = 0;
    };
    std::vector<PathEntry> path;
    std::optional<ViewportOutline> outline, row;
    SceneId row_scene;
    ImVec2 row_min, row_max, cursor;
    double since = 0;
    int submitted = -2, sampled = -2;
    std::optional<std::size_t> nearest;
    ImVec2 line_min, line_max;
};

struct ViewerInteractionFrameState {
    LinkedHover hover;
    OrientationInteraction orientation;
    bool navigation_active = false;
    bool scene_hovered = false;
    bool control = false;
    bool shift = false;
    bool waiting_measure_release = false;
    double pivot_time = -1;
    std::uint64_t pivot_revision = 0;
    bool application_focused = true;
    bool s_shortcut_held = false;
    double frame_delta_seconds = 0.0;
    bool escape_pressed = false;
    bool primary_double_clicked = false;
    bool confirmation_down = false;
};

struct SceneHierarchyComponentState {
    DocumentBrowserState browser;
};

struct ViewerPresentationResources {
    std::optional<ImGuiStyle> base_style;
    std::optional<ViewerAppearance> applied_appearance;
    ImFont* main_font = nullptr;
    ImFont* panel_title_font = nullptr;
    ImFont* panel_content_font = nullptr;
};

struct PendingFileInputState {
    std::optional<std::string> dropped_path;
    bool drop_copy_failed = false;
};

// All labels are complete, null-terminated literals with static storage.
struct ViewerProductInfo {
    std::string_view name;
    std::string_view about_title;
    std::string_view version;
};

struct ViewerFrameContext {
    ViewerShellState& shell;
    ViewerRenderingState& rendering;
    ViewerPerformanceState& performance;
    ViewerGraphicsDiagnosticsState& diagnostics;
    ViewerNotificationState& notifications;
    ViewerInteractionFrameState& interaction;
    SceneHierarchyComponentState& hierarchy;
    ViewerPresentationResources& presentation;
    PendingFileInputState& pending_files;
    ViewerProductInfo product;
    std::uint64_t lightmapped_primitives = 0;
    BrowserUiObservation* browser_observation = nullptr; // immediate frame-only borrow
};

} // namespace elf3d::viewer
