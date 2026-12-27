#include "viewer_selection_actions.hpp"

#include "viewer_components.hpp"
#include "viewer_document_browser.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <optional>
#include <vector>

namespace elf3d::viewer {
namespace {
void action(const SelectionActionContext& context, const char* label, ViewerCommand command,
            bool menu)
{
    const bool enabled = viewer_command_enabled(command, context.commands.capabilities());
    ImGui::BeginDisabled(!enabled);
    const bool pressed = menu ? ImGui::MenuItem(label) : ImGui::SmallButton(label);
    ImGui::EndDisabled();
    if (!enabled && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("%s",
                          viewer_command_disabled_reason(command, context.commands.capabilities()));
    if (enabled && pressed)
        context.commands.emit(command);
}

[[nodiscard]] std::optional<MeshId> selected_mesh(const SelectionActionContext& context)
{
    const auto primary = context.selection.browser_primary();
    const auto source = context.scene.scene->document();
    if (!primary || !source)
        return {};
    if (const auto* mesh = std::get_if<MeshId>(&*primary))
        return *mesh;
    if (const auto* primitive = std::get_if<PrimitiveId>(&*primary)) {
        const auto value = source->primitive(*primitive);
        return value ? std::optional{value.value().mesh} : std::nullopt;
    }
    if (const auto* node = std::get_if<NodeId>(&*primary)) {
        const auto value = source->node(*node);
        return value ? value.value().mesh : std::nullopt;
    }
    return {};
}

void inspect_material_action(const SelectionActionContext& context)
{
    auto& browser = context.frame.hierarchy.browser;
    const auto& summary = browser.inspection;
    if (!summary.ready || summary.selection_revision != context.selection.browser_revision() ||
        summary.hierarchy_revision != context.scene.scene->hierarchy_revision() ||
        !summary.material)
        return;
    if (!ImGui::MenuItem(browser.inspection.mixed_materials ? "Inspect Materials in Properties"
                                                            : "Inspect Material"))
        return;
    context.frame.shell.show_selection_panel = true;
    if (!browser.inspection.mixed_materials) {
        browser.inspected_material = browser.inspection.material;
        browser.inspected_selection_revision = context.selection.browser_revision();
    }
}
void authored_users_action(const SelectionActionContext& context, MeshId mesh)
{
    const auto& index = context.frame.hierarchy.browser.index;
    const auto resource = index.mesh(mesh);
    const bool available = resource && !resource.value().users.empty();
    ImGui::BeginDisabled(!available);
    const bool selected = ImGui::MenuItem("Select Authored Users");
    ImGui::EndDisabled();
    if (!available && ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        ImGui::SetTooltip("Unused resource has no authored users.");
    if (available && selected)
        if (const auto result = select_authored_users(context, mesh); !result)
            context.frame.notifications.viewport_error = result.error().message();
}
void relationship_actions(const SelectionActionContext& context)
{
    auto& browser = context.frame.hierarchy.browser;
    const auto primary = context.selection.browser_primary();
    if (primary && ImGui::MenuItem("Reveal in Scene Browser")) {
        context.frame.shell.show_scene_hierarchy = true;
        request_browser_reveal(browser, *primary, context.scene.scene->id(), true);
    }
    const auto mesh = selected_mesh(context);
    if (mesh && ImGui::MenuItem("Reveal Mesh Resource")) {
        context.frame.shell.show_scene_hierarchy = true;
        request_browser_reveal(browser, *mesh, context.scene.scene->id());
    }
    if (mesh && browser.index.ready())
        authored_users_action(context, *mesh);
    inspect_material_action(context);
    if (ImGui::MenuItem("Properties"))
        context.frame.shell.show_selection_panel = true;
}
} // namespace

Result<void> select_authored_users(const SelectionActionContext& context, MeshId mesh)
{
    const auto document = context.scene.scene->document();
    const auto& index = context.frame.hierarchy.browser.index;
    if (!document || !index.ready() || !index.matches_document(*document))
        return Error{ErrorCode::invalid_argument,
                     "Object relationships are stale or still loading"};
    const auto resource = index.mesh(mesh);
    if (!resource)
        return resource.error();
    if (resource.value().users.empty())
        return Error{ErrorCode::scene_has_no_bounds, "Unused resource has no authored users"};
    std::vector<BrowserSelectionKey> users;
    for (const auto user : resource.value().users)
        users.emplace_back(user);
    const auto selected =
        context.selection.set_browser_selection(*context.scene.scene, context.viewport, users);
    if (!selected)
        return selected.error();
    if (selected && !users.empty()) {
        context.frame.shell.show_scene_hierarchy = true;
        request_browser_reveal(context.frame.hierarchy.browser, users.front(),
                               context.scene.scene->id(), true);
    }
    context.frame.shell.show_selection_panel = true;
    return {};
}

void draw_selection_action_menu(const SelectionActionContext& context)
{
    const bool resources = context.selection.browser_domain() == BrowserSelectionDomain::resources;
    ImGui::TextDisabled(resources ? "All Active Instances of Selected Resources"
                                  : "Selected Object Subtrees");
    action(context, resources ? "Frame Selected Instances" : "Frame Selected",
           FrameSelectionCommand{}, true);
    action(context, "Hide Selected", SetSelectionVisibilityCommand{false}, true);
    action(context, "Show Selected", SetSelectionVisibilityCommand{true}, true);
    action(context, "Isolate Selected", IsolateSelectionCommand{}, true);
    action(context, "Clear Isolation", ExitIsolationCommand{}, true);
    ImGui::Separator();
    action(context, "Measure Distance", ActivateViewerToolCommand{ViewerTool::distance_measurement},
           true);
    relationship_actions(context);
    ImGui::Separator();
    action(context, "Clear Selection", ClearSelectionCommand{}, true);
}

namespace {
void flowing_action(const SelectionActionContext& context, const char* label, ViewerCommand command,
                    float right, bool follow)
{
    const auto& style = ImGui::GetStyle();
    const float width = ImGui::CalcTextSize(label).x + 2 * style.FramePadding.x;
    if (follow && ImGui::GetItemRectMax().x + style.ItemSpacing.x + width <= right)
        ImGui::SameLine();
    action(context, label, command, false);
}
} // namespace
void draw_selection_action_buttons(const SelectionActionContext& context)
{
    const auto count = std::max(context.selection.browser_selection().size(),
                                context.viewport.selected_entity_count());
    if (count == 0 && !context.viewport.has_selection())
        return;
    const bool resources = context.selection.browser_domain() == BrowserSelectionDomain::resources;
    ImGui::TextWrapped(resources ? "All Active Instances of Selected Resources"
                                 : "Selected Object Subtrees");
    if (!context.commands.capabilities().has_spatial_selection)
        ImGui::TextDisabled("No active runtime instance; relationships remain available.");
    ImGui::PushID("selection-actions");
    const float right = ImGui::GetCursorScreenPos().x + ImGui::GetContentRegionAvail().x;
    flowing_action(context, "Frame", FrameSelectionCommand{}, right, false);
    flowing_action(context, "Hide", SetSelectionVisibilityCommand{false}, right, true);
    flowing_action(context, "Show", SetSelectionVisibilityCommand{true}, right, true);
    flowing_action(context, "Isolate", IsolateSelectionCommand{}, right, true);
    const float more_width =
        ImGui::CalcTextSize("Actions").x + 2 * ImGui::GetStyle().FramePadding.x;
    if (ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + more_width <= right)
        ImGui::SameLine();
    if (ImGui::SmallButton("Actions"))
        ImGui::OpenPopup("Selection Actions");
    if (ImGui::BeginPopup("Selection Actions")) {
        draw_selection_action_menu(context);
        ImGui::EndPopup();
    }
    ImGui::PopID();
}
} // namespace elf3d::viewer
