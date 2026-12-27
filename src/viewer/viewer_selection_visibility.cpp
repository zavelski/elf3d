#include "viewer_selection_visibility.h"
#include <algorithm>
#include <cstdint>
#include <elf3d/viewport.h>
#include <optional>
#include <vector>

namespace elf3d::viewer {
namespace {
Result<bool> visible_geometry(const Scene& scene, const Viewport& viewport, EntityId entity)
{
    const auto document = scene.document();
    if (!document)
        return true;
    const auto node = scene.document_node(entity);
    if (!node)
        return node.error();
    if (!node.value())
        return true;
    const auto source = document->node(*node.value());
    if (!source)
        return source.error();
    if (!source.value().mesh)
        return false;
    const auto mesh = document->mesh(*source.value().mesh);
    if (!mesh)
        return mesh.error();
    for (const auto primitive : mesh.value().primitives) {
        const auto local = viewport.primitive_local_visibility(scene, {entity, primitive});
        if (!local)
            return local.error();
        if (local.value())
            return true;
    }
    return false;
}
Result<std::vector<std::uint64_t>> root_values(const Scene& scene, std::span<const EntityId> roots)
{
    std::vector<std::uint64_t> values;
    values.reserve(roots.size());
    for (const auto root : roots) {
        if (const auto valid = scene.entity_info(root); !valid)
            return valid.error();
        values.push_back(root.debug_value()); // validated against one owner
    }
    std::sort(values.begin(), values.end());
    return values;
}
std::optional<std::uint32_t> isolation_depth(const SceneHierarchyItem& item,
                                             std::span<const std::uint64_t> roots,
                                             std::optional<std::uint32_t> selected)
{
    if (selected && item.depth <= *selected)
        selected.reset();
    if (!selected && std::binary_search(roots.begin(), roots.end(), item.entity.debug_value()))
        selected = item.depth;
    return selected;
}
Result<bool> has_visible_object(const Scene& scene, const Viewport& viewport,
                                std::span<const std::uint64_t> roots)
{
    const auto hierarchy = scene.hierarchy_snapshot();
    if (!hierarchy)
        return hierarchy.error();
    std::optional<std::uint32_t> selected_depth;
    for (std::size_t index = 0; index < hierarchy.value().size(); ++index) {
        const auto item = hierarchy.value().item_at(index).value();
        selected_depth = isolation_depth(item, roots, selected_depth);
        if (!selected_depth || !item.renderable || !item.effective_visible)
            continue;
        auto visible = visible_geometry(scene, viewport, item.entity);
        if (!visible || visible.value())
            return visible;
    }
    return false;
}
} // namespace
Result<void> validate_object_isolation(const Scene& scene, const Viewport& viewport,
                                       std::span<const EntityId> roots)
{
    const auto values = root_values(scene, roots);
    if (!values)
        return values.error();
    const auto visible = has_visible_object(scene, viewport, values.value());
    if (!visible)
        return visible.error();
    if (!visible.value())
        return Error{ErrorCode::scene_has_no_bounds,
                     "Selected objects have no locally visible geometry. Use Show before Isolate."};
    return {};
}
Result<void> validate_primitive_isolation(const Scene& scene, const Viewport& viewport,
                                          std::span<const PrimitiveInstance> instances)
{
    for (const auto instance : instances) {
        const auto info = scene.entity_info(instance.entity);
        const auto local = viewport.primitive_local_visibility(scene, instance);
        if (!info)
            return info.error();
        if (!local)
            return local.error();
        if (info.value().effective_visible && local.value())
            return {};
    }
    return Error{ErrorCode::scene_has_no_bounds,
                 "Selected resources have no locally visible instances. Use Show before Isolate."};
}
} // namespace elf3d::viewer
