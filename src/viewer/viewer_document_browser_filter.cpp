#include "viewer_document_browser.hpp"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace elf3d::viewer {
namespace {
[[nodiscard]] char folded(char value) noexcept
{
    return value >= 'A' && value <= 'Z' ? static_cast<char>(value + ('a' - 'A')) : value;
}
[[nodiscard]] bool contains(std::string_view value, std::string_view query)
{
    return query.empty() ||
           std::search(value.begin(), value.end(), query.begin(), query.end(),
                       [](char a, char b) { return folded(a) == folded(b); }) != value.end();
}
[[nodiscard]] bool filtered(const BrowserProjection& projection) noexcept
{
    return projection.search.front() != '\0' || projection.filter != BrowserFilter::all ||
           projection.visibility_filter != BrowserVisibilityFilter::all ||
           projection.material_filter.has_value();
}

[[nodiscard]] bool mesh_filter(DocumentHierarchyMesh mesh, BrowserFilter filter)
{
    if (filter == BrowserFilter::shared) {
        return mesh.users.size() > 1;
    }
    return filter == BrowserFilter::unused && mesh.users.empty();
}
[[nodiscard]] bool node_filter(DocumentHierarchyNode node, const DocumentBrowserState& state,
                               BrowserFilter filter)
{
    if (filter == BrowserFilter::mesh_bearing)
        return node.mesh.has_value();
    if (filter == BrowserFilter::cameras) {
        return node.has_camera;
    }
    if (filter == BrowserFilter::lights) {
        return node.has_areal_light;
    }
    return node.mesh && mesh_filter(state.index.mesh(*node.mesh).value(), filter);
}
[[nodiscard]] bool type_filter(const BrowserRow& row, const DocumentBrowserState& state,
                               const Scene& scene, BrowserFilter filter)
{
    if (filter == BrowserFilter::all) {
        return true;
    }
    if (!row.key) {
        return false;
    }
    if (const auto* node = std::get_if<NodeId>(&*row.key)) {
        return node_filter(state.index.node(*node).value(), state, filter);
    }
    if (const auto* mesh = std::get_if<MeshId>(&*row.key)) {
        return mesh_filter(state.index.mesh(*mesh).value(), filter);
    }
    if (const auto* primitive = std::get_if<PrimitiveId>(&*row.key)) {
        const auto source = state.index.primitive(*primitive).value();
        return mesh_filter(state.index.mesh(source.mesh).value(), filter);
    }
    const auto info = scene.entity_info(browser_row_id<EntityId>(row));
    if (info && filter == BrowserFilter::mesh_bearing)
        return info.value().has_model;
    return info && filter == BrowserFilter::cameras && info.value().has_camera;
}

bool matches_visibility(const BrowserProjection& projection, const DocumentBrowserState& state,
                        std::size_t ordinal)
{
    if (projection.visibility_filter == BrowserVisibilityFilter::all)
        return true;
    BrowserVisibility visibility = BrowserVisibility::unavailable;
    if (&projection == &state.meshes || projection.primitive_list) {
        const auto source = projection.rows[ordinal].resource_row.value_or(ordinal);
        if (source < state.resource_visibility.values.size())
            visibility = state.resource_visibility.values[source].effective;
    } else if (ordinal < state.visibility.values.size()) {
        visibility = state.visibility.values[ordinal];
    }
    const auto expected = projection.visibility_filter == BrowserVisibilityFilter::visible
                              ? BrowserVisibility::visible
                              : BrowserVisibility::hidden;
    return visibility == expected || visibility == BrowserVisibility::mixed;
}
bool visibility_ready(const BrowserProjection& projection, const DocumentBrowserState& state)
{
    if (projection.visibility_filter == BrowserVisibilityFilter::all)
        return true;
    if (&projection == &state.meshes || projection.primitive_list)
        return state.resource_visibility.started &&
               state.resource_visibility.phase == BrowserVisibilityCache::Phase::complete;
    return state.visibility.started &&
           state.visibility.phase == BrowserVisibilityCache::Phase::complete;
}

[[nodiscard]] bool node_query(const DocumentBrowserState& state, NodeId id, std::string_view query)
{
    const auto node = state.index.node(id).value();
    if (node.has_camera && contains("camera", query)) {
        return true;
    }
    if (node.has_areal_light && contains("light", query)) {
        return true;
    }
    if (node.mesh) {
        return contains("mesh", query) ||
               contains(state.index.mesh(*node.mesh).value().name, query);
    }
    return false;
}
bool primitive_query(const BrowserRow& row, const DocumentBrowserState& state,
                     std::string_view query)
{
    const auto primitive = state.index.primitive(browser_row_id<PrimitiveId>(row)).value();
    if (contains(state.index.mesh(primitive.mesh).value().name, query))
        return true;
    std::array<char, 64> label{};
    std::snprintf(label.data(), label.size(), "Primitive %zu", row.source_index + 1);
    return contains(label.data(), query);
}
[[nodiscard]] bool row_query(const BrowserRow& row, const DocumentBrowserState& state,
                             const Scene& scene, std::string_view query)
{
    if (contains(browser_row_name(state, row, scene), query) ||
        contains(browser_row_type(row), query)) {
        return true;
    }
    if (!row.key) {
        return false;
    }
    if (row.kind == BrowserRowKind::primitive)
        return primitive_query(row, state, query);
    if (const auto* node = std::get_if<NodeId>(&*row.key)) {
        return node_query(state, *node, query);
    }
    if (const auto* entity = std::get_if<EntityId>(&*row.key)) {
        const auto info = scene.entity_info(*entity);
        return info && info.value().has_camera && contains("camera", query);
    }
    return false;
}

[[nodiscard]] bool material_matches(const BrowserRow& row, const DocumentBrowserState& state,
                                    std::optional<MaterialId> material)
{
    if (!material)
        return true;
    if (row.kind != BrowserRowKind::primitive)
        return false;
    return state.material_bindings.contains({*material, browser_row_id<PrimitiveId>(row)});
}

void match_step(BrowserProjection& projection, const DocumentBrowserState& state,
                const Scene& scene)
{
    if (projection.cursor == projection.rows.size()) {
        projection.phase = BrowserProjection::Phase::ancestors;
        return;
    }
    const auto position = projection.cursor++;
    auto& row = projection.rows[position];
    row.included = type_filter(row, state, scene, projection.filter) &&
                   row_query(row, state, scene, projection.search.data()) &&
                   matches_visibility(projection, state, position) &&
                   material_matches(row, state, projection.material_filter);
    row.direct_match = row.included && projection.search[0] != 0;
}

void ancestor_step(BrowserProjection& projection)
{
    if (projection.cursor == 0) {
        projection.phase = BrowserProjection::Phase::visible;
        return;
    }
    const auto& row = projection.rows[--projection.cursor];
    if (row.included && row.parent) {
        projection.rows[*row.parent].included = true;
    }
}

void finish_projection(BrowserProjection& projection)
{
    projection.matches.swap(projection.pending_matches);
    projection.match_index.reset();
    projection.visible.swap(projection.pending_visible);
    projection.pending_visible.clear();
    projection.visible_ordinals.swap(projection.pending_ordinals);
    projection.pending_ordinals.clear();
    projection.ready = true;
    projection.phase = BrowserProjection::Phase::complete;
}

void visible_step(BrowserProjection& projection)
{
    if (projection.cursor == projection.rows.size()) {
        if (projection.sort == BrowserSort::source) {
            finish_projection(projection);
        } else {
            projection.phase = BrowserProjection::Phase::sort;
            projection.sort_width = 1;
            projection.sort_begin = projection.sort_left = projection.sort_right = 0;
            projection.sort_middle = projection.sort_end = 0;
            projection.sort_output.clear();
        }
        return;
    }
    auto& row = projection.rows[projection.cursor];
    row.shown = row.included;
    if (row.parent) {
        const auto& parent = projection.rows[*row.parent];
        row.shown = row.shown && parent.shown && (parent.expanded || filtered(projection));
    }
    if (row.shown) {
        projection.pending_ordinals.push_back(projection.pending_visible.size());
        projection.pending_visible.push_back(projection.cursor);
        if (row.direct_match && projection.sort == BrowserSort::source)
            projection.pending_matches.push_back(projection.cursor);
    } else {
        projection.pending_ordinals.push_back(std::nullopt);
    }
    ++projection.cursor;
}

void fill_sorted_ordinals(BrowserProjection& projection)
{
    if (projection.cursor < projection.pending_visible.size()) {
        const auto row = projection.pending_visible[projection.cursor];
        if (projection.rows[row].direct_match)
            projection.pending_matches.push_back(row);
        projection.pending_ordinals[row] = projection.cursor;
        ++projection.cursor;
    } else {
        finish_projection(projection);
    }
}

void projection_step(BrowserProjection& projection, const DocumentBrowserState& state,
                     const Scene& scene)
{
    switch (projection.phase) {
    case BrowserProjection::Phase::match:
        match_step(projection, state, scene);
        break;
    case BrowserProjection::Phase::ancestors:
        ancestor_step(projection);
        break;
    case BrowserProjection::Phase::visible:
        visible_step(projection);
        break;
    case BrowserProjection::Phase::sort:
        if (advance_browser_sort(projection, state, scene)) {
            projection.pending_ordinals.clear();
            projection.cursor = 0;
            projection.phase = BrowserProjection::Phase::clear_ordinals;
        }
        break;
    case BrowserProjection::Phase::clear_ordinals:
        if (projection.cursor++ < projection.rows.size()) {
            projection.pending_ordinals.push_back(std::nullopt);
        } else {
            projection.cursor = 0;
            projection.phase = BrowserProjection::Phase::fill_ordinals;
        }
        break;
    case BrowserProjection::Phase::fill_ordinals:
        fill_sorted_ordinals(projection);
        break;
    case BrowserProjection::Phase::complete:
        break;
    }
}
} // namespace

bool clear_obstructing_browser_filters(BrowserProjection& projection,
                                       const DocumentBrowserState& state, const Scene& scene,
                                       std::size_t index)
{
    const auto& row = projection.rows[index];
    bool changed = false;
    if (!type_filter(row, state, scene, projection.filter)) {
        projection.filter = BrowserFilter::all;
        changed = true;
    }
    if (!row_query(row, state, scene, projection.search.data())) {
        projection.search.fill('\0');
        changed = true;
    }
    if (!matches_visibility(projection, state, index)) {
        projection.visibility_filter = BrowserVisibilityFilter::all;
        changed = true;
    }
    if (!material_matches(row, state, projection.material_filter)) {
        projection.material_filter.reset();
        changed = true;
    }
    projection.dirty = true;
    return changed;
}

std::string_view browser_row_name(const DocumentBrowserState& state, const BrowserRow& row,
                                  const Scene& scene)
{
    switch (row.kind) {
    case BrowserRowKind::scene:
        return state.index.scene_at(row.source_index).value().name;
    case BrowserRowKind::node:
        return state.index.node(browser_row_id<NodeId>(row)).value().name;
    case BrowserRowKind::mesh:
        return state.index.mesh(browser_row_id<MeshId>(row)).value().name;
    case BrowserRowKind::outside:
        return "Outside Scenes";
    case BrowserRowKind::runtime_group:
        return "Runtime Objects";
    case BrowserRowKind::runtime: {
        const auto name = scene.entity_name(browser_row_id<EntityId>(row));
        return name ? name.value() : std::string_view{};
    }
    case BrowserRowKind::primitive:
        return {};
    }
    return {};
}

const char* browser_row_type(const BrowserRow& row) noexcept
{
    switch (row.kind) {
    case BrowserRowKind::scene:
        return "Scene";
    case BrowserRowKind::node:
        return "Node";
    case BrowserRowKind::outside:
        return "Outside Scenes";
    case BrowserRowKind::runtime_group:
        return "Runtime Objects";
    case BrowserRowKind::runtime:
        return "Runtime Object";
    case BrowserRowKind::mesh:
        return "Mesh";
    case BrowserRowKind::primitive:
        return "Primitive";
    }
    return "Object";
}

void advance_browser_projection(BrowserProjection& projection, const DocumentBrowserState& state,
                                const Scene& scene, std::size_t units)
{
    if (!visibility_ready(projection, state))
        return;
    if (projection.bulk_expansion) {
        for (std::size_t unit = 0; unit < units && projection.bulk_cursor < projection.rows.size();
             ++unit) {
            projection.rows[projection.bulk_cursor++].expanded = *projection.bulk_expansion;
        }
        if (projection.bulk_cursor == projection.rows.size()) {
            projection.bulk_expansion.reset();
            projection.dirty = true;
        }
        return;
    }
    if (projection.dirty) {
        projection.cursor = 0;
        projection.phase = BrowserProjection::Phase::match;
        projection.pending_visible.clear();
        projection.pending_matches.clear();
        projection.pending_ordinals.clear();
        projection.sort_output.clear();
        projection.dirty = false;
    }
    for (std::size_t unit = 0;
         unit < units && projection.phase != BrowserProjection::Phase::complete; ++unit) {
        projection_step(projection, state, scene);
    }
}

void request_browser_reveal(DocumentBrowserState& state, BrowserSelectionKey key, SceneId source,
                            bool preserve_selection)
{
    if (std::holds_alternative<PrimitiveId>(key))
        state.primitive_list_selected = true;
    else if (std::holds_alternative<MeshId>(key))
        state.primitive_list_selected = false;
    state.reveal = std::move(key);
    state.reveal_scene = source;
    state.reveal_preserves_selection = preserve_selection;
    state.reveal_notice.clear();
    state.reveal_cursor = 0;
    state.reveal_row.reset();
    state.reveal_parent.reset();
}
} // namespace elf3d::viewer
