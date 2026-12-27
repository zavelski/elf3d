#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"
#include "viewer_viewport.hpp"

#include <imgui.h>

namespace elf3d::viewer {
namespace {
[[nodiscard]] bool is_resource(const BrowserRow& row)
{
    return row.kind == BrowserRowKind::mesh || row.kind == BrowserRowKind::primitive;
}
[[nodiscard]] bool has_instances(const DocumentBrowserState& state, const BrowserRow& row)
{
    const auto mesh = row.kind == BrowserRowKind::mesh
                          ? browser_row_id<MeshId>(row)
                          : state.index.primitive(browser_row_id<PrimitiveId>(row)).value().mesh;
    const auto found = state.active_mesh_users.find(mesh);
    return found != state.active_mesh_users.end() && found->second != 0;
}
void run_action(BrowserPanelContext& context, const BrowserRow& row, BrowserResourceAction action)
{
    context.commands.emit(ResourceActionCommand{*row.key, action});
}
void visibility_mark(BrowserResourceVisibility state)
{
    draw_browser_eye(state.local, state.effective);
}
} // namespace
void draw_resource_visibility(BrowserPanelContext& context, const BrowserRow& row,
                              std::size_t row_index)
{
    if (!is_resource(row))
        return;
    const auto state = browser_resource_visibility(
        context.frame.hierarchy.browser, *context.scene.scene, context.viewport, row_index);
    const bool available =
        state.local != BrowserVisibility::unavailable &&
        viewer_command_enabled(ResourceActionCommand{*row.key, BrowserResourceAction::hide},
                               context.commands.capabilities());
    ImGui::BeginDisabled(!available);
    if (ImGui::Button("##visibility", {ImGui::GetFrameHeight(), ImGui::GetFrameHeight()}))
        run_action(context, row,
                   state.local == BrowserVisibility::visible ? BrowserResourceAction::hide
                                                             : BrowserResourceAction::show);
    visibility_mark(state);
    ImGui::EndDisabled();
    if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip(
            "All Active Instances of this resource, in the current view.\n"
            "Half pupil: mixed. Hollow pupil: excluded by object visibility or isolation.\n"
            "Unused and inactive resources have no spatial instance.");
}
} // namespace elf3d::viewer
