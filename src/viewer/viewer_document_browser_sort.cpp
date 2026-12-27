#include "viewer_document_browser.hpp"

#include <algorithm>
#include <string_view>
#include <utility>

namespace elf3d::viewer {
namespace {
[[nodiscard]] MeshId row_mesh(const DocumentBrowserState& state, const BrowserRow& row)
{
    return row.kind == BrowserRowKind::mesh
               ? browser_row_id<MeshId>(row)
               : state.index.primitive(browser_row_id<PrimitiveId>(row)).value().mesh;
}
[[nodiscard]] std::uint64_t active_instances(const DocumentBrowserState& state,
                                             const BrowserRow& row)
{
    const auto found = state.active_mesh_users.find(row_mesh(state, row));
    return found == state.active_mesh_users.end() ? 0 : found->second;
}

[[nodiscard]] std::string_view material_name(const DocumentBrowserState& state,
                                             const BrowserRow& row)
{
    if (row.material_count > 1)
        return "Mixed Materials";
    if (!row.material)
        return {};
    const auto found = state.material_names.find(*row.material);
    return found == state.material_names.end() ? std::string_view{} : found->second;
}

[[nodiscard]] std::uint64_t numeric_value(BrowserSort sort, const DocumentBrowserState& state,
                                          const BrowserRow& row)
{
    switch (sort) {
    case BrowserSort::triangles:
        return row.triangles;
    case BrowserSort::vertices:
        return row.vertices;
    case BrowserSort::instances:
        return active_instances(state, row);
    case BrowserSort::primitives:
        return row.primitives;
    default:
        return 0;
    }
}
[[nodiscard]] int compare(const BrowserProjection& projection, const DocumentBrowserState& state,
                          const Scene& scene, const BrowserRow& a, const BrowserRow& b)
{
    if (projection.sort == BrowserSort::name)
        return browser_row_name(state, a, scene).compare(browser_row_name(state, b, scene));
    if (projection.sort == BrowserSort::material)
        return material_name(state, a).compare(material_name(state, b));
    if (projection.sort == BrowserSort::mesh)
        return state.index.mesh(row_mesh(state, a))
            .value()
            .name.compare(state.index.mesh(row_mesh(state, b)).value().name);
    const auto first = numeric_value(projection.sort, state, a);
    const auto second = numeric_value(projection.sort, state, b);
    return first < second ? -1 : first > second ? 1 : 0;
}

[[nodiscard]] bool row_less(const BrowserProjection& projection, const DocumentBrowserState& state,
                            const Scene& scene, std::size_t first, std::size_t second)
{
    auto a = first;
    auto b = second;
    if (!projection.primitive_list) {
        a = projection.rows[first].parent.value_or(first);
        b = projection.rows[second].parent.value_or(second);
        if (a == b) {
            if (first == a || second == b)
                return first == a && second != b;
            a = first;
            b = second;
        }
    }
    const auto order = compare(projection, state, scene, projection.rows[a], projection.rows[b]);
    if (order != 0)
        return projection.sort_descending ? order > 0 : order < 0;
    return a < b;
}
} // namespace

// Bottom-up stable merge: one output row per work unit, no frame-sized sort.
bool advance_browser_sort(BrowserProjection& projection, const DocumentBrowserState& state,
                          const Scene& scene)
{
    const auto count = projection.pending_visible.size();
    if (projection.sort_width >= count)
        return true;
    if (projection.sort_left == projection.sort_middle &&
        projection.sort_right == projection.sort_end) {
        projection.sort_begin = projection.sort_end;
        if (projection.sort_begin == count) {
            projection.pending_visible.swap(projection.sort_output);
            projection.sort_output.clear();
            projection.sort_width *= 2;
            projection.sort_begin = 0;
            if (projection.sort_width >= count)
                return true;
        }
        projection.sort_left = projection.sort_begin;
        projection.sort_middle = std::min(count, projection.sort_begin + projection.sort_width);
        projection.sort_right = projection.sort_middle;
        projection.sort_end = std::min(count, projection.sort_middle + projection.sort_width);
    }
    const bool take_left =
        projection.sort_right == projection.sort_end ||
        (projection.sort_left < projection.sort_middle &&
         !row_less(projection, state, scene, projection.pending_visible[projection.sort_right],
                   projection.pending_visible[projection.sort_left]));
    const auto position = take_left ? projection.sort_left++ : projection.sort_right++;
    projection.sort_output.push_back(projection.pending_visible[position]);
    return false;
}
} // namespace elf3d::viewer
