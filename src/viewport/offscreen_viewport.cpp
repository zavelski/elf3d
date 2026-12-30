#include <viewport/viewport.h>

#include <elf3d/clipping.h>
#include <elf3d/viewport.h>

#include <algorithm>
#include <clipping_runtime/clipping_runtime.h>
#include <cstdint>
#include <limits>
#include <math/math.h>
#include <memory>
#include <navigation/navigation.h>
#include <optional>
#include <renderer/renderer.h>
#include <selection/selection.h>
#include <span>
#include <utility>
#include <variant>
#include <visibility/visibility.h>

namespace elf3d::viewport {
class OffscreenViewport::State::SelectionState final {
  public:
    selection::SelectionController controller;
};

class OffscreenViewport::State::VisibilityState final {
  public:
    visibility::VisibilityController controller;
};

OffscreenViewport::State::State()
    : selection(std::make_unique<SelectionState>()), visibility(std::make_unique<VisibilityState>())
{
}

OffscreenViewport::State::~State() noexcept = default;

Result<std::optional<Bounds3>>
OffscreenViewport::State::visible_bounds(const scene::Storage& scene,
                                         const scene::VisibilityFilter& visibility_filter,
                                         const clipping::ClippingFilter& clipping_filter)
{
    const bool matches =
        visible_bounds_valid && visible_bounds_scene == scene.id() &&
        visible_bounds_spatial_revision == scene.model_spatial_revision() &&
        visible_bounds_hierarchy_revision == visibility_filter.hierarchy_revision &&
        visible_bounds_visibility_revision == visibility_filter.visibility_revision &&
        visible_bounds_isolated_roots == visibility_filter.isolated_roots &&
        visible_bounds_hidden_primitives == visibility_filter.hidden_primitives &&
        visible_bounds_isolated_primitives == visibility_filter.isolated_primitives &&
        visible_bounds_clipping_revision == clipping_filter.revision;
    if (!matches) {
        cached_visible_bounds =
            clipping_runtime::visible_bounds(scene, visibility_filter, clipping_filter);
        visible_bounds_scene = scene.id();
        visible_bounds_spatial_revision = scene.model_spatial_revision();
        visible_bounds_hierarchy_revision = visibility_filter.hierarchy_revision;
        visible_bounds_visibility_revision = visibility_filter.visibility_revision;
        visible_bounds_isolated_roots = visibility_filter.isolated_roots;
        visible_bounds_hidden_primitives = visibility_filter.hidden_primitives;
        visible_bounds_isolated_primitives = visibility_filter.isolated_primitives;
        visible_bounds_clipping_revision = clipping_filter.revision;
        visible_bounds_valid = true;
    }
    return cached_visible_bounds;
}

void OffscreenViewport::State::validate_visibility(const scene::Storage& scene) noexcept
{
    visibility->controller.validate_against(scene);
}

Result<scene::VisibilityFilter>
OffscreenViewport::State::visibility_filter(const scene::Storage& scene)
{
    return visibility->controller.filter_for(scene);
}

Result<void> OffscreenViewport::State::isolate_entities(const scene::Storage& scene,
                                                        std::span<const EntityId> entities)
{
    return visibility->controller.isolate_entities(scene, entities);
}

void OffscreenViewport::State::clear_isolation() noexcept
{
    visibility->controller.clear_isolation();
}

void OffscreenViewport::State::clear_scene_isolation(SceneId scene) noexcept
{
    visibility->controller.clear_scene(scene);
}

bool OffscreenViewport::State::is_isolating() const noexcept
{
    return visibility->controller.is_isolating();
}

std::optional<EntityId> OffscreenViewport::State::isolated_entity() const noexcept
{
    return visibility->controller.isolated_entity();
}
std::size_t OffscreenViewport::State::isolated_entity_count() const noexcept
{
    return visibility->controller.isolated_entity_count();
}

OffscreenViewport::OffscreenViewport(ConstructionKey, Resources resources) noexcept
    : render_target_(std::move(resources.render_target)),
      picking_target_(std::move(resources.picking_target)),
      focus_depth_target_(std::move(resources.focus_depth_target)),
      state_(std::make_unique<State>())
{
    set_basic_lighting(BasicLighting{});
}

OffscreenViewport::~OffscreenViewport() noexcept = default;

Result<void>
OffscreenViewport::update_orbit_screen_anchor(renderer::Renderer& renderer, scene::Storage& scene,
                                              const InteractionFrame& frame,
                                              std::optional<Float2> orbit_start_position)
{
    if (!state_->navigation.settings().focus_depth_anchor_enabled ||
        !orbit_start_position.has_value() || state_->navigation.has_screen_anchor()) {
        return {};
    }

    Result<std::optional<Float3>> anchor =
        focus_depth_anchor(renderer, scene, frame.camera, frame.visibility, frame.clipping_filter);
    if (!anchor || !anchor.value().has_value()) {
        return {};
    }
    return state_->navigation.set_screen_anchor(scene, frame.camera, *anchor.value());
}

Result<void> OffscreenViewport::set_examine_pivot(scene::Storage& scene, EntityId camera,
                                                  Float3 world_position)
{
    return state_->navigation.set_screen_anchor(scene, camera, world_position);
}

Result<void> OffscreenViewport::fit_to_scene(scene::Storage& scene, EntityId camera)
{
    const Result<std::optional<Bounds3>> bounds = visible_bounds(scene);
    if (!bounds) {
        return bounds.error();
    }
    if (!bounds.value().has_value()) {
        return Error{ErrorCode::scene_has_no_bounds,
                     "Camera fitting requires visible content after clipping"};
    }
    return state_->navigation.fit_to_bounds(scene, camera, extent(), *bounds.value());
}

Result<void> OffscreenViewport::reset_view(scene::Storage& scene, EntityId camera)
{
    const Result<std::optional<Bounds3>> bounds = visible_bounds(scene);
    if (!bounds) {
        return bounds.error();
    }
    if (!bounds.value().has_value()) {
        return Error{ErrorCode::scene_has_no_bounds,
                     "Camera reset requires visible content after clipping"};
    }
    return state_->navigation.reset_to_bounds(scene, camera, extent(), *bounds.value());
}

Result<void> OffscreenViewport::synchronize_navigation(const scene::Storage& scene, EntityId camera)
{
    return state_->navigation.synchronize(scene, camera);
}

Result<void> OffscreenViewport::fit_to_primitives(scene::Storage& scene, EntityId camera,
                                                  std::span<const PrimitiveInstance> primitives)
{
    auto requested = scene::normalize_primitive_instances(scene, primitives);
    if (!requested)
        return requested.error();
    auto visibility = state_->visibility_filter(scene);
    if (!visibility)
        return visibility.error();
    auto& included = requested.value();
    std::erase_if(included, [&](PrimitiveInstance instance) {
        return !scene::primitive_visible_in_filter(scene, visibility.value(), instance);
    });
    if (included.empty())
        return Error{ErrorCode::scene_has_no_bounds, "No visible resource instances to frame"};
    visibility.value().isolated_primitives = std::move(included);
    const auto clipping = state_->clipping.filter();
    if (!clipping)
        return clipping.error();
    const auto bounds =
        clipping_runtime::visible_bounds(scene, visibility.value(), clipping.value());
    if (!bounds)
        return Error{ErrorCode::scene_has_no_bounds, "Resource instances are outside clipping"};
    return state_->navigation.fit_to_bounds(scene, camera, extent(), *bounds);
}

Result<void> OffscreenViewport::fit_to_entities(scene::Storage& scene, EntityId camera,
                                                std::span<const EntityId> roots)
{
    if (roots.empty())
        return Error{ErrorCode::scene_has_no_bounds, "No object branches to frame"};
    auto selected = scene::make_visibility_filter(scene, roots);
    if (!selected)
        return selected.error();
    auto current = state_->visibility_filter(scene);
    if (!current)
        return current.error();
    if (!current.value().isolated_roots.empty()) {
        const auto& visible = current.value().isolated_entity_values;
        std::erase_if(selected.value().isolated_entity_values, [&](std::uint64_t value) {
            return !std::binary_search(visible.begin(), visible.end(), value);
        });
    }
    selected.value().hidden_primitives = std::move(current.value().hidden_primitives);
    selected.value().isolated_primitives = std::move(current.value().isolated_primitives);
    const auto clipping = state_->clipping.filter();
    if (!clipping)
        return clipping.error();
    const auto bounds = clipping_runtime::visible_bounds(scene, selected.value(), clipping.value());
    if (!bounds)
        return Error{ErrorCode::scene_has_no_bounds, "Selected objects have no visible bounds"};
    return state_->navigation.fit_to_bounds(scene, camera, extent(), *bounds);
}

void OffscreenViewport::cancel_interaction() noexcept
{
    state_->navigation.cancel_interaction();
}

void OffscreenViewport::set_navigation_enabled(bool enabled) noexcept
{
    state_->navigation.set_enabled(enabled);
}

bool OffscreenViewport::navigation_enabled() const noexcept
{
    return state_->navigation.enabled();
}

Result<void> OffscreenViewport::set_navigation_settings(const OrbitNavigationSettings& settings)
{
    return state_->navigation.set_settings(settings);
}

OrbitNavigationSettings OffscreenViewport::navigation_settings() const noexcept
{
    return state_->navigation.settings();
}

std::optional<NavigationSnapshot> OffscreenViewport::navigation_snapshot() const noexcept
{
    return state_->navigation.has_state() ? std::optional{state_->navigation.snapshot()}
                                          : std::nullopt;
}

Result<Ray3> OffscreenViewport::make_picking_ray(picking::PickingService& picking,
                                                 const scene::Storage& scene, EntityId camera,
                                                 Float2 position_pixels) const
{
    return picking.make_picking_ray(scene, camera, extent(), position_pixels);
}

Result<std::optional<PickHit>> OffscreenViewport::pick(renderer::Renderer& renderer,
                                                       picking::PickingService& picking,
                                                       const scene::Storage& scene,
                                                       const ViewportPickRequest& request)
{
    if (const auto ready = renderer.validate_scene_resources(scene); !ready)
        return ready.error();
    Result<scene::VisibilityFilter> visibility = state_->visibility_filter(scene);
    if (!visibility) {
        return visibility.error();
    }

    Result<clipping::ClippingFilter> clipping_filter = state_->clipping.filter();
    if (!clipping_filter) {
        return clipping_filter.error();
    }

    PickOptions options = request.options;
    options.respect_material_sidedness =
        options.respect_material_sidedness && effective_backface_culling(shading_mode_);
    const PickOperation operation{request.camera, request.position_pixels, options,
                                  clipping_filter.value()};
    return pick_gpu_first(renderer, picking, scene, visibility.value(), operation);
}

Result<std::optional<PickHit>> OffscreenViewport::select_at(renderer::Renderer& renderer,
                                                            picking::PickingService& picking,
                                                            const scene::Storage& scene,
                                                            EntityId camera, Float2 position_pixels)
{
    const ViewportPickRequest request{camera, position_pixels, PickOptions{}};
    Result<std::optional<PickHit>> hit_result = pick(renderer, picking, scene, request);
    if (!hit_result) {
        return hit_result.error();
    }
    return state_->selection->controller.select_hit(scene, hit_result.value());
}

Result<void> OffscreenViewport::set_selected_entity(const scene::Storage& scene, EntityId entity)
{
    return state_->selection->controller.set_selected_entity(scene, entity);
}

Result<void> OffscreenViewport::set_selected_entities(const scene::Storage& scene,
                                                      std::span<const EntityId> roots)
{
    return state_->selection->controller.set_selected_entities(scene, roots);
}
std::size_t OffscreenViewport::selected_entity_count() const noexcept
{
    return state_->selection->controller.selected_entities().size();
}
Result<EntityId> OffscreenViewport::selected_entity_at(std::size_t index) const noexcept
{
    const auto roots = state_->selection->controller.selected_entities();
    if (index >= roots.size())
        return Error{ErrorCode::invalid_argument, "Entity selection index is out of range"};
    return roots[index];
}

void OffscreenViewport::clear_selection() noexcept
{
    state_->selection->controller.clear();
}

void OffscreenViewport::clear_scene_selection(SceneId scene) noexcept
{
    state_->selection->controller.clear_scene(scene);
}

bool OffscreenViewport::has_selection() const noexcept
{
    return state_->selection->controller.has_selection();
}

std::optional<EntityId> OffscreenViewport::selected_entity() const noexcept
{
    return state_->selection->controller.selected_entity();
}

std::optional<PickHit> OffscreenViewport::selection_hit() const noexcept
{
    return state_->selection->controller.selection_hit();
}

SelectionSnapshot OffscreenViewport::selection_snapshot() const noexcept
{
    return state_->selection->controller.snapshot();
}

Result<void>
OffscreenViewport::set_selected_primitives(const scene::Storage& scene,
                                           std::span<const PrimitiveInstance> primitives)
{
    return state_->selection->controller.set_selected_primitives(scene, primitives);
}
std::size_t OffscreenViewport::selected_primitive_count() const noexcept
{
    return state_->selection->controller.selected_primitives().size();
}
Result<PrimitiveInstance> OffscreenViewport::selected_primitive_at(std::size_t index) const noexcept
{
    const auto selected = state_->selection->controller.selected_primitives();
    if (index >= selected.size())
        return Error{ErrorCode::invalid_argument, "Primitive selection index is out of range"};
    return selected[index];
}

Result<void> OffscreenViewport::isolate_entity(const scene::Storage& scene, EntityId entity)
{
    return isolate_entities(scene, {&entity, 1});
}

Result<void> OffscreenViewport::isolate_entities(const scene::Storage& scene,
                                                 std::span<const EntityId> entities)
{
    const auto isolated = state_->isolate_entities(scene, entities);
    if (!isolated) {
        return isolated.error();
    }
    ++render_revision_;
    return {};
}

void OffscreenViewport::clear_isolation() noexcept
{
    if (state_->is_isolating()) {
        ++render_revision_;
    }
    state_->clear_isolation();
}

void OffscreenViewport::clear_scene_isolation(SceneId scene) noexcept
{
    state_->clear_scene_isolation(scene);
}

bool OffscreenViewport::is_isolating() const noexcept
{
    return state_->is_isolating();
}

std::optional<EntityId> OffscreenViewport::isolated_entity() const noexcept
{
    return state_->isolated_entity();
}
std::size_t OffscreenViewport::isolated_entity_count() const noexcept
{
    return state_->isolated_entity_count();
}

Result<void> OffscreenViewport::set_primitive_local_visibility(
    const scene::Storage& scene, std::span<const PrimitiveInstance> primitives, bool visible)
{
    const auto changed =
        state_->visibility->controller.set_primitive_visibility(scene, primitives, visible);
    if (!changed)
        return changed.error();
    if (changed.value())
        ++render_revision_;
    return {};
}
Result<bool> OffscreenViewport::primitive_local_visibility(const scene::Storage& scene,
                                                           PrimitiveInstance primitive) const
{
    return state_->visibility->controller.primitive_local_visibility(scene, primitive);
}
Result<bool> OffscreenViewport::primitive_effective_visibility(const scene::Storage& scene,
                                                               PrimitiveInstance primitive)
{
    return state_->visibility->controller.primitive_effective_visibility(scene, primitive);
}
void OffscreenViewport::clear_primitive_visibility() noexcept
{
    if (state_->visibility->controller.clear_primitive_visibility())
        ++render_revision_;
}
Result<void> OffscreenViewport::isolate_primitives(const scene::Storage& scene,
                                                   std::span<const PrimitiveInstance> primitives)
{
    const auto result = state_->visibility->controller.isolate_primitives(scene, primitives);
    if (!result)
        return result.error();
    ++render_revision_;
    return {};
}
std::size_t OffscreenViewport::isolated_primitive_count() const noexcept
{
    return state_->visibility->controller.isolated_primitive_count();
}

Result<std::optional<Bounds3>> OffscreenViewport::visible_bounds(const scene::Storage& scene)
{
    Result<scene::VisibilityFilter> visibility = state_->visibility_filter(scene);
    if (!visibility) {
        return visibility.error();
    }

    const Result<clipping::ClippingFilter> clipping_filter = state_->clipping.filter();
    if (!clipping_filter) {
        return clipping_filter.error();
    }
    return state_->visible_bounds(scene, visibility.value(), clipping_filter.value());
}

Result<std::optional<Bounds3>>
OffscreenViewport::unclipped_visible_bounds(const scene::Storage& scene)
{
    Result<scene::VisibilityFilter> visibility = state_->visibility_filter(scene);
    if (!visibility) {
        return visibility.error();
    }
    return scene.visible_world_bounds(visibility.value());
}

Result<bool> OffscreenViewport::surface_anchor_visible(const scene::Storage& scene,
                                                       const ResolvedSurfaceAnchor& anchor)
{
    const Result<ResolvedSurfaceAnchor> current = scene.resolve_surface_anchor(anchor.anchor);
    if (!current) {
        return current.error();
    }

    const Result<scene::VisibilityFilter> visibility = state_->visibility_filter(scene);
    if (!visibility) {
        return visibility.error();
    }

    const Result<clipping::ClippingFilter> clipping_filter = state_->clipping.filter();
    if (!clipping_filter) {
        return clipping_filter.error();
    }
    return scene::primitive_visible_in_filter(scene, visibility.value(), anchor.anchor.entity,
                                              anchor.anchor.primitive_index) &&
           clipping::contains_point(clipping_filter.value(), current.value().world_position);
}

Result<void> OffscreenViewport::set_section_plane(const SectionPlane& plane)
{
    return state_->clipping.set_section_plane(plane);
}

void OffscreenViewport::clear_section_plane() noexcept
{
    state_->clipping.clear_section_plane();
}

Result<std::uint32_t> OffscreenViewport::add_clipping_box(const ClippingBox& box)
{
    return state_->clipping.add_box(box);
}

Result<void> OffscreenViewport::set_clipping_box(std::uint32_t index, const ClippingBox& box)
{
    return state_->clipping.set_box(index, box);
}

Result<void> OffscreenViewport::remove_clipping_box(std::uint32_t index)
{
    return state_->clipping.remove_box(index);
}

void OffscreenViewport::clear_clipping_boxes() noexcept
{
    state_->clipping.clear_boxes();
}

void OffscreenViewport::clear_clipping() noexcept
{
    state_->clipping.clear();
}

ClippingSnapshot OffscreenViewport::clipping_snapshot() const noexcept
{
    return state_->clipping.snapshot();
}

static Result<void> validate_outline_target(const scene::Storage& scene,
                                            const std::optional<ViewportOutline>& outline)
{
    if (!outline)
        return {};
    if (const auto* entity = std::get_if<EntityId>(&outline->target)) {
        if (const auto found = scene.entity(*entity); !found)
            return found.error();
        return {};
    }
    if (!scene.has_document())
        return Error{ErrorCode::invalid_argument, "Resource outlines require a retained document"};
    if (const auto* mesh = std::get_if<MeshId>(&outline->target)) {
        if (const auto found = scene.document().mesh(*mesh); !found)
            return found.error();
    } else if (const auto* primitive = std::get_if<PrimitiveId>(&outline->target)) {
        if (const auto found = scene.document().primitive(*primitive); !found)
            return found.error();
    }
    return {};
}

Result<void> OffscreenViewport::render(renderer::Renderer& renderer, const scene::Storage& scene,
                                       EntityId camera)
{
    ViewportRenderOptions options;
    options.shading_mode = shading_mode_;
    options.style = render_style_;
    return render(renderer, scene, camera, options);
}

Result<void> OffscreenViewport::render(renderer::Renderer& renderer, const scene::Storage& scene,
                                       EntityId camera,
                                       const ViewportRenderOptions& requested_options)
{
    statistics_ = {};
    if (!renderer::valid_render_options(requested_options))
        return Error{ErrorCode::invalid_argument, "Invalid viewport render style, mode or outline"};
    if (const auto valid = validate_outline_target(scene, requested_options.outline); !valid)
        return valid.error();
    if (render_target_ == nullptr) {
        return Error{ErrorCode::graphics_shutdown, "Viewport graphics resources are unavailable"};
    }
    if (render_target_->extent().width == 0 || render_target_->extent().height == 0) {
        return {};
    }
    state_->selection->controller.validate_against(scene);
    state_->validate_visibility(scene);
    Result<scene::VisibilityFilter> visibility = state_->visibility_filter(scene);
    if (!visibility) {
        return visibility.error();
    }

    Result<clipping::ClippingFilter> clipping_filter = state_->clipping.filter();
    if (!clipping_filter) {
        return clipping_filter.error();
    }
    render_target_->set_display_transform(display_transform_);
    const renderer::RenderRequest request{
        camera,
        clear_color_,
        lighting_,
        environment_lighting_,
        requested_options,
        state_->selection->controller.selected_primitives(),
        effective_backface_culling(requested_options.shading_mode),
        {&state_->selection->controller.selected_entity_filter(), 1},
        environment_preset_};
    Result<RenderStatistics> render_result = renderer.render(
        scene, *render_target_, request, visibility.value(), clipping_filter.value());
    if (!render_result) {
        return render_result.error();
    }
    statistics_ = render_result.value();
    has_rendered_image_ = true;
    return {};
}

Result<void> OffscreenViewport::read_color_pixels(std::span<std::uint8_t> pixels)
{
    const Extent2D size = extent();
    if (!has_rendered_image_ || !framebuffer_valid()) {
        return Error{ErrorCode::texture_unavailable, "No rendered viewport image is available"};
    }
    constexpr std::size_t channels = 4;
    if (size.width > std::numeric_limits<std::size_t>::max() / channels / size.height) {
        return Error{ErrorCode::size_overflow, "Viewport image byte count overflows"};
    }
    const std::size_t required = static_cast<std::size_t>(size.width) * size.height * channels;
    if (pixels.size() != required) {
        return Error{ErrorCode::invalid_argument, "RGBA8 storage must match the viewport extent"};
    }
    return render_target_->read_color_pixels(pixels);
}

RenderStatistics OffscreenViewport::statistics() const noexcept
{
    return statistics_;
}

TextureHandle OffscreenViewport::color_texture() const noexcept
{
    return render_target_ != nullptr ? render_target_->color_texture() : TextureHandle{};
}

bool OffscreenViewport::framebuffer_valid() const noexcept
{
    return render_target_ != nullptr && render_target_->is_valid();
}

} // namespace elf3d::viewport
