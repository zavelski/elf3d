#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"
#include "viewer_ui.hpp"
#include <string>

namespace elf3d::viewer {
namespace {
void material_choice(BrowserProjection& projection, const DocumentBrowserState& state,
                     MaterialId id)
{
    const auto& name = state.material_names.find(id)->second;
    const auto identity = std::to_string(id.debug_value());
    ImGui::PushID(identity.c_str());
    if (ImGui::Selectable(name.empty() ? "Unnamed Material" : name.c_str(),
                          projection.material_filter == id)) {
        projection.material_filter = id;
        projection.dirty = true;
    }
    ImGui::PopID();
}
void material_choices(BrowserProjection& projection, const DocumentBrowserState& state)
{
    if (ImGui::Selectable("All Materials", !projection.material_filter)) {
        projection.material_filter.reset();
        projection.dirty = true;
    }
    ImGuiListClipper clipper;
    clipper.Begin(static_cast<int>(state.materials.size()));
    while (clipper.Step())
        for (int index = clipper.DisplayStart; index < clipper.DisplayEnd; ++index)
            material_choice(projection, state, state.materials[static_cast<std::size_t>(index)]);
}
} // namespace
void draw_browser_resource_filters(BrowserPanelContext& context, BrowserProjection& projection)
{
    const auto& state = context.frame.hierarchy.browser;
    const auto found = projection.material_filter
                           ? state.material_names.find(*projection.material_filter)
                           : state.material_names.end();
    const auto preview = found == state.material_names.end() ? "All Materials"
                         : found->second.empty()             ? "Unnamed Material"
                                                             : found->second.c_str();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::BeginCombo("##material", preview)) {
        material_choices(projection, state);
        ImGui::EndCombo();
    }
    tooltip(
        "Material membership includes every runtime material group of the canonical primitive.");
}
} // namespace elf3d::viewer
