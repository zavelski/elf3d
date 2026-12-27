#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"

#include <imgui.h>

namespace elf3d::viewer {
void browser_matrix_properties(const char* label, const Double4x4& matrix)
{
    ImGui::TextDisabled("%s", label);
    ImGui::PushID(label);
    if (ImGui::BeginTable("matrix", 4, ImGuiTableFlags_SizingStretchSame)) {
        for (std::size_t row = 0; row < 4; ++row) {
            ImGui::TableNextRow();
            for (std::size_t column = 0; column < 4; ++column) {
                ImGui::TableSetColumnIndex(static_cast<int>(column));
                ImGui::Text("%.17g", matrix.elements[column * 4 + row]);
            }
        }
        ImGui::EndTable();
    }
    ImGui::PopID();
}
void browser_bounds_properties(const char* label, const Bounds3& bounds)
{
    ImGui::TextDisabled("%s", label);
    ImGui::Text("Min: %.5g, %.5g, %.5g", bounds.minimum.x, bounds.minimum.y, bounds.minimum.z);
    ImGui::Text("Max: %.5g, %.5g, %.5g", bounds.maximum.x, bounds.maximum.y, bounds.maximum.z);
}
void draw_browser_transform_summary(const BrowserTransformState& state)
{
    if (!state.ready) {
        ImGui::TextDisabled("Calculating selected-root transforms...");
        return;
    }
    const auto& values = state.current;
    if (values.objects == 0) {
        ImGui::TextWrapped(
            "Transforms belong to object instances; resources have no single transform.");
        return;
    }
    ImGui::Text("Selected roots: %zu; active: %zu", values.objects, values.active);
    if (values.authored_local) {
        ImGui::Text("Authored local: %zu / %zu roots", values.authored, values.objects);
        if (values.authored_mixed)
            ImGui::TextUnformatted("Mixed authored local matrices");
        else
            browser_matrix_properties("Common authored local matrix", *values.authored_local);
    }
    if (values.runtime_local) {
        ImGui::Text("Runtime local: %zu / %zu roots", values.active, values.objects);
        if (values.runtime_mixed)
            ImGui::TextUnformatted("Mixed runtime local matrices");
        else
            browser_matrix_properties("Common runtime local matrix", *values.runtime_local);
    }
    if (values.active < values.objects)
        ImGui::TextWrapped("Inactive or unavailable objects have no runtime transform.");
    if (state.collecting)
        ImGui::TextDisabled("Updating runtime values...");
}
namespace {
void reveal_entity(ViewerFrameContext& frame, const Scene& scene, EntityId entity,
                   const char* label)
{
    if (ImGui::SmallButton(label)) {
        frame.shell.show_scene_hierarchy = true;
        request_browser_reveal(frame.hierarchy.browser, BrowserSelectionKey{entity}, scene.id());
    }
}
void runtime_relationships(ViewerFrameContext& frame, const Scene& scene, EntityId entity)
{
    const auto info = scene.entity_info(entity);
    if (!info)
        return;
    const auto name = scene.entity_name(entity);
    if (name && !name.value().empty())
        browser_text(name.value());
    ImGui::Text("Entity %llu", static_cast<unsigned long long>(entity.debug_value()));
    reveal_entity(frame, scene, entity, "Reveal Object in Browser");
    if (info.value().parent) {
        ImGui::Text("Parent %llu",
                    static_cast<unsigned long long>(info.value().parent->debug_value()));
        reveal_entity(frame, scene, *info.value().parent, "Reveal Parent");
    } else
        ImGui::TextUnformatted("Parent: Scene root");
    if (info.value().has_camera) {
        const auto camera = scene.perspective_camera_description(entity);
        if (camera) {
            ImGui::Text("Vertical FOV: %.4g degrees",
                        camera.value().vertical_field_of_view_radians * 57.2957795131F);
            ImGui::Text("Near / Far: %.5g / %.5g", camera.value().near_plane,
                        camera.value().far_plane);
        }
    }
}
void runtime_picked_bounds(const Scene& scene, const Viewport& viewport, bool single)
{
    if (!single)
        return;
    const auto hit = viewport.selection_hit();
    if (!hit)
        return;
    const auto bounds = scene.mesh_bounds(hit->mesh);
    if (bounds && ImGui::CollapsingHeader("Picked Geometry Bounds"))
        browser_bounds_properties("Picked mesh local bounds", bounds.value());
}
void runtime_scope(const BrowserTransformState& state)
{
    if (!state.ready) {
        ImGui::TextDisabled("Calculating selected roots...");
        return;
    }
    const auto& values = state.current;
    ImGui::Text("Active roots: %zu / %zu", values.active, values.objects);
    ImGui::Text("Renderable roots: %zu; cameras: %zu", values.renderable, values.cameras);
    ImGui::Text("Locally visible roots: %zu / %zu", values.local_visible, values.active);
    ImGui::Text("Scene-visible roots: %zu / %zu", values.effective_visible, values.active);
    ImGui::TextWrapped(
        "Root counts exclude descendants. View isolation and clipping are separate.");
    ImGui::TextWrapped("Geometry and material totals describe Document resource selections; "
                       "runtime roots are inspected separately.");
}
} // namespace
bool draw_runtime_browser_properties(ViewerFrameContext& frame, const SceneSession& session,
                                     Viewport& viewport, SelectionTool& selection)
{
    const auto count = selection.browser_selection().empty() ? viewport.selected_entity_count()
                                                             : selection.browser_selection().size();
    if (count == 0)
        return false;
    auto& state = frame.hierarchy.browser.transforms;
    advance_browser_transforms(state, *session.scene, selection, viewport, 0);
    ImGui::Text("%zu selected runtime objects", count);
    ImGui::TextDisabled("Read-only inspection");
    if (ImGui::CollapsingHeader("Instances and Scene Visibility", ImGuiTreeNodeFlags_DefaultOpen))
        runtime_scope(state);
    if (count == 1 && viewport.selected_entity() &&
        ImGui::CollapsingHeader("Relationships", ImGuiTreeNodeFlags_DefaultOpen))
        runtime_relationships(frame, *session.scene, *viewport.selected_entity());
    if (ImGui::CollapsingHeader("Transform", ImGuiTreeNodeFlags_DefaultOpen))
        draw_browser_transform_summary(state);
    runtime_picked_bounds(*session.scene, viewport, count == 1);
    return true;
}
} // namespace elf3d::viewer
