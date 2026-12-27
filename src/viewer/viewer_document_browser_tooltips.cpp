#include "viewer_document_browser_ui.hpp"
#include <algorithm>
#include <cstdint>
#include <imgui.h>

namespace elf3d::viewer {
namespace {
void mesh_geometry_summary(const DocumentBrowserState& state, MeshId id, std::uint64_t instances)
{
    const auto found = state.mesh_rows.find(id);
    if (found == state.mesh_rows.end())
        return;
    const auto& row = state.meshes.rows[found->second];
    ImGui::Text("Unique triangles: %llu; instantiated: %llu",
                static_cast<unsigned long long>(row.triangles),
                static_cast<unsigned long long>(row.triangles * instances));
}
void mesh_summary(const DocumentBrowserState& state, MeshId id)
{
    const auto mesh = state.index.mesh(id).value();
    ImGui::Text("Primitives: %zu; authored users: %zu", mesh.primitives.size(), mesh.users.size());
    const auto active = state.active_mesh_users.find(id);
    if (!state.objects_built)
        ImGui::TextDisabled("Active instances: indexing...");
    else {
        ImGui::Text("Active instances: %llu",
                    static_cast<unsigned long long>(
                        active == state.active_mesh_users.end() ? 0 : active->second));
        mesh_geometry_summary(state, id,
                              active == state.active_mesh_users.end() ? 0 : active->second);
    }
    if (mesh.users.empty())
        ImGui::TextUnformatted("Unused resource; no active instances.");
    else if (mesh.users.size() > 1)
        ImGui::TextUnformatted("Shared resource. Actions affect All Active Instances.");
}
void instance_summary(const Scene& scene, EntityId entity)
{
    const auto info = scene.entity_info(entity);
    if (!info)
        return;
    ImGui::TextUnformatted(!info.value().local_visible ? "Locally hidden."
                           : info.value().effective_visible
                               ? "Visible in the Scene; isolation and clipping are separate."
                               : "Hidden through an ancestor.");
}
void node_summary(const DocumentBrowserState& state, const BrowserRow& row, const Scene& scene)
{
    const auto node = state.index.node(browser_row_id<NodeId>(row)).value();
    ImGui::Text("%s%s%s | children: %zu; depth: %u", node.mesh ? "Mesh object" : "Group",
                node.has_camera ? " / Camera" : "", node.has_areal_light ? " / Light" : "",
                node.children.size(), row.depth);
    if (node.mesh)
        mesh_summary(state, *node.mesh);
    const auto entity = scene.entity_for_document_node(node.id);
    if (entity && entity.value())
        instance_summary(scene, *entity.value());
    else
        ImGui::TextUnformatted("Inactive in the current runtime scene.");
}
void primitive_attributes(DocumentView document, PrimitiveId id)
{
    const auto source = document.primitive(id);
    if (source) {
        const auto& data = source.value().data;
        ImGui::Text("Attributes:%s%s%s%s%s", data.normals.empty() ? "" : " N",
                    data.texcoord0.empty() ? "" : " UV0", data.texcoord1.empty() ? "" : " UV1",
                    data.colors.empty() ? "" : " Color", data.tangents.empty() ? "" : " Tangent");
    }
}
void primitive_material_summary(const DocumentBrowserState& state, PrimitiveId id)
{
    const auto bindings = state.primitive_material_ids.find(id);
    if (bindings == state.primitive_material_ids.end())
        return;
    const auto& ids = bindings->second;
    ImGui::Text("Materials: %zu%s", ids.size(), ids.size() > 1 ? " (Mixed)" : "");
    for (std::size_t i = 0; i < std::min<std::size_t>(ids.size(), 2); ++i) {
        const auto name = state.material_names.find(ids[i]);
        if (name != state.material_names.end())
            browser_text(name->second.empty() ? "Unnamed Material" : name->second);
    }
}
void primitive_summary(const DocumentBrowserState& state, const BrowserRow& row, const Scene& scene)
{
    const auto primitive = state.index.primitive(browser_row_id<PrimitiveId>(row)).value();
    const auto mesh = state.index.mesh(primitive.mesh).value();
    ImGui::TextUnformatted("Primitive - canonical geometry");
    ImGui::TextUnformatted("Mesh:");
    ImGui::SameLine();
    browser_text(mesh.name.empty() ? "Unnamed Mesh" : mesh.name);
    ImGui::Text("Unique vertices: %llu; triangles: %llu",
                static_cast<unsigned long long>(primitive.vertices),
                static_cast<unsigned long long>(primitive.triangles));
    const auto document = scene.document();
    if (!document)
        return;
    primitive_attributes(*document, primitive.id);
    primitive_material_summary(state, primitive.id);
}
void runtime_summary(const BrowserRow& row, const Scene& scene)
{
    const auto entity = browser_row_id<EntityId>(row);
    const auto info = scene.entity_info(entity);
    if (!info)
        return;
    ImGui::Text("Runtime %s | children: %u; depth: %u",
                info.value().has_camera ? "camera" : "object", row.direct_children, row.depth);
    ImGui::Text("Geometry: %s; parent: %s", info.value().has_model ? "present" : "none",
                info.value().parent ? "yes" : "root");
    instance_summary(scene, entity);
}
} // namespace
void draw_browser_row_summary(const DocumentBrowserState& state, const BrowserRow& row,
                              const Scene& scene)
{
    if (row.kind == BrowserRowKind::node)
        node_summary(state, row, scene);
    else if (row.kind == BrowserRowKind::mesh)
        mesh_summary(state, browser_row_id<MeshId>(row));
    else if (row.kind == BrowserRowKind::primitive)
        primitive_summary(state, row, scene);
    else if (row.kind == BrowserRowKind::runtime)
        runtime_summary(row, scene);
    else if (row.kind == BrowserRowKind::scene)
        ImGui::Text("Authored scene | roots: %zu",
                    state.index.scene_at(row.source_index).value().roots.size());
    else
        ImGui::TextUnformatted(row.kind == BrowserRowKind::outside
                                   ? "Authored objects outside scene roots."
                                   : "Runtime objects without authored node links.");
}
} // namespace elf3d::viewer
