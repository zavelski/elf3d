#include "viewer_viewport.hpp"

namespace elf3d::viewer {

void apply_view_display_transform(ViewerRenderingState& state, Viewport& viewport) noexcept
{
    const auto before = viewport.render_revision();
    auto transform = state.display_transform;
    transform.background_mode = BackgroundDisplayMode::fixed;
    viewport.set_display_transform(transform);
    // A known resolve-only edit can keep an otherwise current HDR surface.
    // Never absorb a prior, unrelated viewport mutation into the retained key.
    if (state.retained_viewport_frame && state.retained_viewport_frame->viewport_revision == before)
        state.retained_viewport_frame->viewport_revision = viewport.render_revision();
}

Result<ViewerViewpoint> capture_viewer_viewpoint(const SceneSession& scene)
{
    const auto matrix = scene.scene->precise_local_matrix(scene.camera);
    if (!matrix)
        return matrix.error();
    const auto projection = scene.scene->perspective_camera_description(scene.camera);
    if (!projection)
        return projection.error();
    return ViewerViewpoint{matrix.value(), projection.value(), scene.camera_needs_reset};
}

Result<void> restore_viewer_viewpoint(SceneSession& scene, Viewport& viewport,
                                      const ViewerViewpoint& viewpoint)
{
    const auto projection =
        scene.scene->set_perspective_camera_description(scene.camera, viewpoint.projection);
    if (!projection)
        return projection.error();
    const auto matrix = scene.scene->set_precise_local_matrix(scene.camera, viewpoint.matrix);
    if (!matrix)
        return matrix.error();
    const auto synchronized = viewport.synchronize_navigation(*scene.scene, scene.camera);
    if (!synchronized)
        return synchronized.error();
    scene.camera_needs_reset = viewpoint.needs_initial_fit;
    return {};
}

RetainedViewportFrameKey viewport_frame_key(const ViewerFrameContext& state,
                                            const SceneSession& scene, const Viewport& viewport,
                                            const ToolCoordinator& tools)
{
    const DistanceMeasurementSnapshot measurement = tools.measurement().snapshot(
        *scene.scene, viewport, tools.active_tool() == ViewerTool::distance_measurement);
    RetainedViewportFrameKey key;
    key.outline = state.interaction.hover.outline;
    key.scene = scene.scene->id();
    key.camera = scene.camera;
    key.target_extent = state.rendering.render_target_dimensions;
    key.scene_revision = scene.scene->revision();
    key.viewport_revision = viewport.render_revision();
    key.diagnostic_render_scale_percent = state.rendering.diagnostic_render_scale_percent;
    key.shading_mode = state.rendering.shading_mode;
    key.style = viewport.render_style();
    key.selection = viewport.selection_snapshot();
    key.selection_settings = tools.selection().settings();
    key.isolated_entity = viewport.isolated_entity();
    key.measurement_state = measurement.state;
    key.first_measurement_point = measurement.first_point;
    key.second_measurement_point = measurement.second_point;
    key.preview_measurement_point = measurement.preview_point;
    key.measurement_settings = tools.measurement().settings();
    key.pin_revision = tools.measurement().pin_revision();
    return key;
}

bool viewport_frame_render_required(const ViewerFrameContext& state,
                                    const RetainedViewportFrameKey& key,
                                    const Viewport& viewport) noexcept
{
    const std::optional<NavigationSnapshot> navigation = viewport.navigation_snapshot();
    const bool navigating = navigation.has_value() && navigation->is_pointer_captured;
    return viewport_frame_render_required(state.rendering.retained_viewport_frame, key,
                                          state.rendering.framebuffer_valid, navigating);
}

bool viewport_frame_render_required(const std::optional<RetainedViewportFrameKey>& previous_frame,
                                    const RetainedViewportFrameKey& key, bool framebuffer_valid,
                                    bool pointer_navigation_captured) noexcept
{
    return !framebuffer_valid || !previous_frame.has_value() || *previous_frame != key ||
           pointer_navigation_captured;
}

} // namespace elf3d::viewer
