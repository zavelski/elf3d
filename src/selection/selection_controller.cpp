#include <selection/selection.h>

#include <algorithm>
#include <clipping/clipping.h>
#include <limits>
#include <optional>
#include <picking/picking.h>
#include <scene/scene.h>
#include <utility>

namespace elf3d::selection {

Result<std::optional<PickHit>> SelectionController::select_at(picking::PickingService& picking,
                                                              const scene::Storage& scene,
                                                              SelectionTarget target)
{
    const Result<scene::VisibilityFilter> visibility =
        scene::make_visibility_filter(scene, std::nullopt);
    if (!visibility) {
        return visibility.error();
    }
    return select_at(picking, scene, target, visibility.value());
}

Result<std::optional<PickHit>>
SelectionController::select_at(picking::PickingService& picking, const scene::Storage& scene,
                               SelectionTarget target, const scene::VisibilityFilter& visibility)
{
    return select_at(picking, scene, target, visibility, clipping::disabled_filter());
}

Result<std::optional<PickHit>>
SelectionController::select_at(picking::PickingService& picking, const scene::Storage& scene,
                               SelectionTarget target, const scene::VisibilityFilter& visibility,
                               const clipping::ClippingFilter& clipping_filter)
{
    const picking::PickRequest request{target.camera, target.extent, target.position_pixels, {}};
    const Result<std::optional<PickHit>> pick_result =
        picking.pick(scene, request, visibility, clipping_filter);
    if (!pick_result) {
        return pick_result.error();
    }

    return select_hit(scene, pick_result.value());
}

Result<std::optional<PickHit>> SelectionController::select_hit(const scene::Storage& scene,
                                                               const std::optional<PickHit>& hit)
{
    if (!hit.has_value()) {
        clear();
        return std::optional<PickHit>{};
    }

    if (const auto selected = set_selected_entities(scene, {&hit->entity, 1}); !selected)
        return selected.error();
    hit_ = *hit;
    return hit_;
}

Result<void> SelectionController::set_selected_entity(const scene::Storage& scene, EntityId entity)
{
    return set_selected_entities(scene, {&entity, 1});
}
bool SelectionController::same_entity_context(const scene::Storage& scene) const noexcept
{
    return selected_scene_ == scene.id() && !hit_ &&
           entity_filter_.hierarchy_revision == scene.hierarchy_revision();
}

Result<void> SelectionController::set_selected_entities(const scene::Storage& scene,
                                                        std::span<const EntityId> roots)
{
    if (roots.empty()) {
        clear();
        return {};
    }
    if (same_entity_context(scene) &&
        std::equal(roots.begin(), roots.end(), entity_filter_.isolated_roots.begin(),
                   entity_filter_.isolated_roots.end()))
        return {};
    auto normalized = scene::make_visibility_filter(scene, roots);
    if (!normalized)
        return normalized.error();
    if (same_entity_context(scene) &&
        normalized.value().isolated_roots == entity_filter_.isolated_roots)
        return {};
    if (entity_revision_ == std::numeric_limits<std::uint64_t>::max())
        fatal_error("Entity selection revision exhausted");
    ++entity_revision_;
    entity_filter_ = std::move(normalized).value();
    selected_scene_ = scene.id();
    primitives_.clear();
    entity_ = entity_filter_.isolated_roots.front();
    hit_.reset();
    return {};
}

std::span<const EntityId> SelectionController::selected_entities() const noexcept
{
    return entity_filter_.isolated_roots;
}

const scene::VisibilityFilter& SelectionController::selected_entity_filter() const noexcept
{
    return entity_filter_;
}

void SelectionController::clear() noexcept
{
    selected_scene_ = {};
    entity_.reset();
    hit_.reset();
    primitives_.clear();
    entity_filter_ = {};
}

void SelectionController::clear_scene(SceneId scene) noexcept
{
    if (selected_scene_ == scene) {
        clear();
    }
}

void SelectionController::validate_against(const scene::Storage& scene)
{
    if (!primitives_.empty()) {
        validate_primitives(scene);
        return;
    }
    if (!entity_.has_value()) {
        return;
    }
    if (selected_scene_ != scene.id()) {
        clear();
        return;
    }

    if (entity_filter_.hierarchy_revision == scene.hierarchy_revision())
        return;
    auto refreshed = scene::make_visibility_filter(scene, entity_filter_.isolated_roots);
    if (!refreshed) {
        clear();
        return;
    }
    entity_filter_ = std::move(refreshed).value();
}

bool SelectionController::has_selection() const noexcept
{
    return entity_.has_value() || !primitives_.empty();
}

void SelectionController::validate_primitives(const scene::Storage& scene) noexcept
{
    if (selected_scene_ != scene.id()) {
        clear();
        return;
    }
    if (validated_hierarchy_revision_ == scene.hierarchy_revision())
        return;
    for (const auto instance : primitives_) {
        if (!scene.validate_primitive_instance(instance)) {
            clear();
            return;
        }
    }
    validated_hierarchy_revision_ = scene.hierarchy_revision();
}

std::optional<EntityId> SelectionController::selected_entity() const noexcept
{
    return entity_;
}

std::optional<PickHit> SelectionController::selection_hit() const noexcept
{
    return hit_;
}

SelectionSnapshot SelectionController::snapshot() const noexcept
{
    SelectionSnapshot result;
    if (!primitives_.empty()) {
        result.primitive_count = primitives_.size();
        result.primitive_revision = primitive_revision_;
    }
    if (!entity_.has_value()) {
        return result;
    }
    result.entity_count = entity_filter_.isolated_roots.size();
    result.entity_revision = entity_revision_;
    result.entity = entity_;
    result.pick_hit = hit_;
    return result;
}

Result<void>
SelectionController::set_selected_primitives(const scene::Storage& scene,
                                             std::span<const PrimitiveInstance> primitives)
{
    auto normalized = scene::normalize_primitive_instances(scene, primitives);
    if (!normalized)
        return normalized.error();
    if (normalized.value().empty()) {
        clear();
        return {};
    }
    if (selected_scene_ == scene.id() && primitives_ == normalized.value())
        return {};
    if (primitive_revision_ == std::numeric_limits<std::uint64_t>::max())
        fatal_error("Primitive selection revision exhausted");
    ++primitive_revision_;
    selected_scene_ = scene.id();
    entity_.reset();
    entity_filter_ = {};
    hit_.reset();
    primitives_ = std::move(normalized).value();
    validated_hierarchy_revision_ = scene.hierarchy_revision();
    return {};
}
std::span<const PrimitiveInstance> SelectionController::selected_primitives() const noexcept
{
    return primitives_;
}

} // namespace elf3d::selection
