#include "viewer_document_browser.hpp"

namespace elf3d::viewer {
namespace {
void observe_matrix(std::optional<Double4x4>& common, bool& mixed, const Double4x4& matrix)
{
    if (!common)
        common = matrix;
    else if (*common != matrix)
        mixed = true;
}
void observe_runtime(BrowserTransformSummary& summary, const Scene& scene, EntityId entity)
{
    const auto matrix = scene.precise_local_matrix(entity);
    const auto info = scene.entity_info(entity);
    if (!matrix || !info)
        return;
    ++summary.active;
    summary.renderable += static_cast<std::size_t>(info.value().renderable);
    summary.cameras += static_cast<std::size_t>(info.value().has_camera);
    summary.local_visible += static_cast<std::size_t>(info.value().local_visible);
    summary.effective_visible += static_cast<std::size_t>(info.value().effective_visible);
    observe_matrix(summary.runtime_local, summary.runtime_mixed, matrix.value());
}
void observe_node(BrowserTransformSummary& summary, const Scene& scene, NodeId id)
{
    ++summary.objects;
    const auto document = scene.document();
    if (!document)
        return;
    const auto node = document->node(id);
    if (!node)
        return;
    ++summary.authored;
    observe_matrix(summary.authored_local, summary.authored_mixed, node.value().local_matrix);
    const auto entity = scene.entity_for_document_node(id);
    if (entity && entity.value())
        observe_runtime(summary, scene, *entity.value());
}
void observe_key(BrowserTransformSummary& summary, const Scene& scene,
                 const BrowserSelectionKey& key)
{
    if (const auto* node = std::get_if<NodeId>(&key))
        observe_node(summary, scene, *node);
    else if (const auto* entity = std::get_if<EntityId>(&key)) {
        ++summary.objects;
        observe_runtime(summary, scene, *entity);
    }
}
void prepare_transform_cycle(BrowserTransformState& state, const Scene& scene,
                             const SelectionTool& selection, const Viewport& viewport)
{
    const auto entity_revision = viewport.selection_snapshot().entity_revision;
    if (state.scene != scene.id() || state.selection_revision != selection.browser_revision() ||
        state.entity_revision != entity_revision) {
        state = {};
        state.scene = scene.id();
        state.selection_revision = selection.browser_revision();
        state.entity_revision = entity_revision;
    }
    if (!state.collecting && (!state.ready || state.source_revision != scene.revision())) {
        state.pending = {};
        state.cursor = 0;
        state.cycle_revision = scene.revision();
        state.collecting = true;
    }
}
} // namespace
void advance_browser_transforms(BrowserTransformState& state, const Scene& scene,
                                const SelectionTool& selection, const Viewport& viewport,
                                std::size_t units)
{
    prepare_transform_cycle(state, scene, selection, viewport);
    if (!state.collecting)
        return;
    const auto keys = selection.browser_selection();
    const auto count = keys.empty() ? viewport.selected_entity_count() : keys.size();
    while (units != 0 && state.cursor < count) {
        if (!keys.empty())
            observe_key(state.pending, scene, keys[state.cursor]);
        else {
            const auto entity = viewport.selected_entity_at(state.cursor);
            if (entity)
                observe_key(state.pending, scene, BrowserSelectionKey{entity.value()});
        }
        ++state.cursor;
        --units;
    }
    if (state.cursor == count) {
        state.current = state.pending;
        state.source_revision = state.cycle_revision;
        state.collecting = false;
        state.ready = true;
    }
}
} // namespace elf3d::viewer
