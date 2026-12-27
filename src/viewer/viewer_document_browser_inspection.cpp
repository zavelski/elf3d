#include "viewer_document_browser.hpp"

#include <algorithm>
#include <variant>

namespace elf3d::viewer {
namespace {
void observe_material(BrowserSelectionSummary& summary, MaterialId material)
{
    if (summary.material_set.emplace(material, true).second)
        summary.materials.push_back(material);
    if (!summary.material)
        summary.material = material;
    else if (*summary.material != material)
        summary.mixed_materials = true;
}

[[nodiscard]] unsigned primitive_attributes(const PrimitiveDataView& data)
{
    return (!data.normals.empty() ? 1U : 0U) | (!data.texcoord0.empty() ? 2U : 0U) |
           (!data.texcoord1.empty() ? 4U : 0U) | (!data.colors.empty() ? 8U : 0U) |
           (!data.tangents.empty() ? 16U : 0U);
}

std::uint64_t active_users(const DocumentBrowserState& state, MeshId mesh)
{
    const auto found = state.active_mesh_users.find(mesh);
    return found == state.active_mesh_users.end() ? 0 : found->second;
}
void observe_mesh(BrowserSelectionSummary& summary, const DocumentBrowserState& state, MeshId mesh)
{
    ++summary.meshes;
    if (summary.resources)
        summary.active_instances += active_users(state, mesh);
}
void observe_node_geometry(BrowserSelectionSummary& summary, const DocumentBrowserState& state,
                           MeshId mesh)
{
    const auto found = state.mesh_rows.find(mesh);
    if (found == state.mesh_rows.end())
        return;
    const auto& row = state.meshes.rows[found->second];
    ++summary.active_instances;
    summary.active_primitive_instances += row.primitives;
    summary.instantiated_triangles += row.triangles;
}

void primitive_step(BrowserSelectionSummary& summary, const DocumentBrowserState& state,
                    DocumentView document, BrowserSelectionSummary::Job& job, PrimitiveId id)
{
    const auto primitive = document.primitive(id).value();
    if (!job.entered) {
        job.entered = true;
        ++summary.primitives;
        const auto metadata = state.index.primitive(id).value();
        if (summary.visited.emplace(BrowserSelectionKey{metadata.mesh}, false).second)
            observe_mesh(summary, state, metadata.mesh);
        summary.vertices += metadata.vertices;
        summary.triangles += metadata.triangles;
        const auto& data = primitive.data;
        const unsigned attributes = primitive_attributes(data);
        summary.all_attributes &= attributes;
        summary.any_attributes |= attributes;
        if (summary.resources) {
            const auto count = active_users(state, metadata.mesh);
            summary.active_primitive_instances += count;
            summary.instantiated_triangles += count * metadata.triangles;
        }
    }
    // Revision-owned unique bindings avoid rescanning triangle buffers on each selection.
    const auto bindings = state.primitive_material_ids.find(id);
    if (bindings == state.primitive_material_ids.end()) {
        summary.stack.pop_back();
        return;
    }
    const auto& materials = bindings->second;
    const auto end = std::min(materials.size(), job.link + 64);
    while (job.link < end)
        observe_material(summary, materials[job.link++]);
    if (job.link == materials.size())
        summary.stack.pop_back();
}

void node_step(BrowserSelectionSummary& summary, const DocumentBrowserState& state,
               const Scene& scene, BrowserSelectionSummary::Job& job, NodeId id)
{
    const auto node = state.index.node(id).value();
    if (!job.entered) {
        job.entered = true;
        ++summary.nodes;
        const auto entity = scene.entity_for_document_node(id);
        if (node.mesh && entity && entity.value())
            observe_node_geometry(summary, state, *node.mesh);
    }
    if (job.link == 0) {
        ++job.link;
        if (node.mesh)
            summary.stack.push_back({*node.mesh});
        return;
    }
    if (job.link - 1 < node.children.size()) {
        const auto child = node.children[job.link++ - 1];
        summary.stack.push_back({child});
    } else {
        summary.stack.pop_back();
    }
}

[[nodiscard]] bool enter_inspection_job(BrowserSelectionSummary& summary,
                                        const BrowserSelectionSummary::Job& job,
                                        const DocumentBrowserState& state)
{
    if (job.entered)
        return true;
    auto [record, inserted] = summary.visited.emplace(job.key, true);
    if (inserted) {
        if (const auto* mesh = std::get_if<MeshId>(&job.key))
            observe_mesh(summary, state, *mesh);
        return true;
    }
    if (std::holds_alternative<MeshId>(job.key) && !record->second) {
        record->second = true;
        return true;
    }
    return false;
}

void inspection_step(BrowserSelectionSummary& summary, const DocumentBrowserState& state,
                     const Scene& scene, DocumentView document,
                     std::span<const BrowserSelectionKey> keys)
{
    if (summary.stack.empty()) {
        if (summary.next_key == keys.size())
            summary.ready = true;
        else
            summary.stack.push_back({keys[summary.next_key++]});
        return;
    }
    auto& job = summary.stack.back();
    if (!enter_inspection_job(summary, job, state)) {
        summary.stack.pop_back();
        return;
    }
    if (const auto* node = std::get_if<NodeId>(&job.key)) {
        node_step(summary, state, scene, job, *node);
    } else if (const auto* mesh = std::get_if<MeshId>(&job.key)) {
        job.entered = true;
        const auto resource = state.index.mesh(*mesh).value();
        if (job.link < resource.primitives.size()) {
            const auto primitive = resource.primitives[job.link++];
            summary.stack.push_back({primitive});
        } else {
            summary.stack.pop_back();
        }
    } else if (const auto* primitive = std::get_if<PrimitiveId>(&job.key)) {
        primitive_step(summary, state, document, job, *primitive);
    } else {
        ++summary.nodes;
        summary.runtime_geometry = true;
        summary.stack.pop_back();
    }
}
[[nodiscard]] bool prepare_inspection(BrowserSelectionSummary& summary, const Scene& scene,
                                      const SelectionTool& selection, std::size_t& units)
{
    if (summary.selection_revision == selection.browser_revision() &&
        summary.hierarchy_revision == scene.hierarchy_revision())
        return true;
    summary.ready = false;
    while (units != 0 && !summary.visited.empty()) {
        summary.visited.erase(summary.visited.begin());
        --units;
    }
    if (!summary.visited.empty())
        return false;
    while (units != 0 && !summary.material_set.empty()) {
        summary.material_set.erase(summary.material_set.begin());
        --units;
    }
    if (!summary.material_set.empty())
        return false;
    summary = {};
    summary.selection_revision = selection.browser_revision();
    summary.hierarchy_revision = scene.hierarchy_revision();
    summary.resources = selection.browser_domain() == BrowserSelectionDomain::resources;
    return true;
}
} // namespace

void advance_browser_inspection(DocumentBrowserState& state, const Scene& scene,
                                const SelectionTool& selection, std::size_t units)
{
    const auto document = scene.document();
    if (!document || !state.meshes_built || !state.objects_built || !state.index.ready() ||
        !state.index.matches_document(*document)) {
        state.inspection.ready = false;
        return;
    }
    auto& summary = state.inspection;
    if (!prepare_inspection(summary, scene, selection, units))
        return;
    for (std::size_t unit = 0; unit < units && !summary.ready; ++unit)
        inspection_step(summary, state, scene, *document, selection.browser_selection());
}
} // namespace elf3d::viewer
