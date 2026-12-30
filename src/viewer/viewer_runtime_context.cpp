#include "viewer_runtime_state.hpp"
#include "viewer_viewport.hpp"
#include <optional>
#include <string>
#include <utility>
namespace elf3d::viewer {
void capture_context_diagnostics(const GraphicsContextSnapshot& graphics,
                                 ViewerGraphicsDiagnosticsState& diagnostics)
{
    diagnostics.gl_vendor = graphics.vendor_name;
    diagnostics.gl_renderer = graphics.device_name;
    diagnostics.gl_version = graphics.api_version;
    diagnostics.glsl_version_report = graphics.shading_language_version;
    diagnostics.default_red_bits = graphics.red_bits;
    diagnostics.default_green_bits = graphics.green_bits;
    diagnostics.default_blue_bits = graphics.blue_bits;
    diagnostics.default_alpha_bits = graphics.alpha_bits;
    diagnostics.default_depth_bits = graphics.depth_bits;
    diagnostics.default_stencil_bits = graphics.stencil_bits;
    diagnostics.default_samples = graphics.samples;
    diagnostics.default_srgb_capable = graphics.default_framebuffer_srgb ? 1 : 0;
    diagnostics.maximum_texture_size = graphics.maximum_texture_extent;
    diagnostics.viewport_uses_reversed_z = graphics.viewport_uses_reversed_z;
}

ViewerProductInfo viewer_product([[maybe_unused]] const ViewerAssembly& runtime) noexcept
{
    // Each generator replaces the master name and supplies its own ELF3D_VERSION.
    ViewerProductInfo product{"Elf3D Viewer", "About Elf3D Viewer", ELF3D_VERSION};
    return product;
}

std::string viewer_window_title(const ViewerAssembly& runtime)
{
    std::string title{viewer_product(runtime).name};
    if (runtime.scene.is_imported()) {
        title += " - " + path_to_utf8(runtime.scene.source_path.filename());
        if (runtime.scene.has_unsaved_changes()) {
            title += " *";
        }
    }
    return title;
}

[[nodiscard]] Result<void> synchronize_window_title(ViewerAssembly& runtime,
                                                    ApplicationUpdateContext& context)
{
    context.set_dark_title_bar(runtime.preferences.appearance.theme == ViewerTheme::dark);
    auto title = viewer_window_title(runtime);
    if (title == runtime.shell.window_title) {
        return {};
    }
    // Interface switches clear the cached title. Opening or editing a file does not.
    if (runtime.shell.window_title.empty()) {
        if (const auto icon = context.set_window_icon(viewer_window_icon(frame_context(runtime)));
            !icon)
            return icon.error();
    }
    if (const auto queued = context.set_window_title(title); !queued) {
        return queued.error();
    }
    runtime.shell.window_title = std::move(title);
    return {};
}

[[nodiscard]] ViewerFrameContext frame_context(ViewerAssembly& runtime) noexcept
{
    ViewerFrameContext result{runtime.shell,          runtime.rendering,     runtime.performance,
                              runtime.diagnostics,    runtime.notifications, runtime.interaction,
                              runtime.hierarchy,      runtime.presentation,  runtime.pending_files,
                              viewer_product(runtime)};
    result.lightmapped_primitives = runtime.scene.source_statistics.lightmapped_primitives;
    return result;
}

[[nodiscard]] ViewerWorkflowContext workflow_context(ViewerAssembly& runtime) noexcept
{
    ViewerWorkflowContext result{*runtime.engine,
                                 runtime.viewport,
                                 runtime.rendering,
                                 runtime.notifications,
                                 runtime.hierarchy,
                                 runtime.preferences,
                                 runtime.scene,
                                 runtime.tools,
                                 runtime.scene_workflow,
                                 runtime.save_workflow,
                                 runtime.last_write_report,
                                 runtime.performance,
                                 runtime.browser,
                                 *runtime.interaction_arbiter,
                                 runtime.viewport_interaction_owner,
                                 runtime.viewport_interaction_region,
                                 runtime.session_replacement_allowed};
    return result;
}

[[nodiscard]] bool semantic_selection_available(const SelectionTool& selection,
                                                const std::optional<EntityId>& primary) noexcept
{
    return !selection.browser_selection().empty() || primary.has_value();
}

[[nodiscard]] bool file_dialog_active(const FileBrowserState& browser) noexcept
{
    return browser.request_open_modal || browser.request_save_modal || browser.open_modal_active ||
           browser.save_modal_active;
}

[[nodiscard]] ViewerCapabilitySnapshot viewer_capabilities(const ViewerAssembly& runtime) noexcept
{
    ViewerCapabilitySnapshot result;
    result.scene = runtime.scene.scene->id();
    result.selected_entity = runtime.viewport->selected_entity();
    result.has_selection =
        semantic_selection_available(runtime.tools.selection(), result.selected_entity);
    result.has_spatial_selection = runtime.viewport->has_selection();
    result.scene_imported = runtime.scene.is_imported();
    result.file_dialog_active = file_dialog_active(runtime.browser);
    result.view_available =
        runtime.shell.show_3d_view && has_nonzero_extent(runtime.rendering.view_dimensions);
    result.spatial_available = result.spatial_available &&
                               viewer_scene_graphics_ready(runtime.rendering, runtime.scene) &&
                               (!runtime.rendering.has_presented_image ||
                                runtime.rendering.presentation == ViewerViewPresentation::live);
    const Result<std::optional<Bounds3>> visible =
        runtime.viewport->visible_bounds(*runtime.scene.scene);
    result.visible_content = visible && visible.value().has_value();
    result.isolating = runtime.viewport->is_isolating();
    const DistanceMeasurementSnapshot measurement = runtime.tools.measurement().snapshot(
        *runtime.scene.scene, *runtime.viewport,
        runtime.tools.active_tool() == ViewerTool::distance_measurement);
    result.measurement_incomplete =
        measurement.state == DistanceMeasurementState::awaiting_second_point;
    result.has_measurement = measurement.first_point.has_value() ||
                             measurement.second_point.has_value() ||
                             measurement.preview_point.has_value();
    return result;
}

[[nodiscard]] Result<void> apply_viewer_workspace(ViewerAssembly& runtime)
{
    runtime.rendering.visualization = runtime.preferences.visualization;
    runtime.shell.tool_displays = runtime.preferences.tool_displays;
    runtime.shell.show_status_bar = runtime.preferences.workspace.status_bar;
    runtime.rendering.vsync_enabled = runtime.preferences.workspace.vsync;
    runtime.rendering.diagnostic_render_scale_percent = runtime.preferences.workspace.render_scale;
    if (auto applied =
            apply_tool_navigation(runtime.shell, *runtime.viewport, runtime.tools.active_tool());
        !applied)
        return applied.error();
    restore_visualization_settings(runtime.rendering);
    resolve_visualization_theme(runtime.rendering, runtime.preferences.appearance.theme);
    return {};
}

Result<void> initialize_viewer_engine(ViewerAssembly& runtime, Engine& engine)
{
    runtime.engine = &engine;
    elf3d::Result<std::unique_ptr<elf3d::Viewport>> viewport = runtime.engine->create_viewport({});
    if (!viewport) {
        return viewport.error();
    }
    runtime.viewport = std::move(viewport).value();
    elf3d::Result<SceneSession> scene = create_empty_scene(*runtime.engine);
    if (!scene) {
        return scene.error();
    }
    runtime.scene = std::move(scene).value();
    return {};
}

} // namespace elf3d::viewer
