#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"
#include "viewer_ui.hpp"

#include <algorithm>
#include <array>
#include <imgui.h>

namespace elf3d::viewer {
namespace {
void observe_filter(BrowserPanelContext& context, std::size_t index)
{
    if (auto* observation = context.frame.browser_observation)
        observation->filters[index] = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
}
void draw_type_filter(BrowserProjection& projection, std::span<const BrowserFilter> values,
                      std::span<const char* const> names, bool compact)
{
    std::size_t selected = 0;
    for (std::size_t index = 0; index < values.size(); ++index)
        if (values[index] == projection.filter)
            selected = index;
    const char* preview = compact ? (selected == 0 ? "Type" : names[selected]) : names[selected];
    if (ImGui::BeginCombo("##type", preview, compact ? ImGuiComboFlags_NoArrowButton : 0)) {
        for (std::size_t index = 0; index < values.size(); ++index)
            if (ImGui::Selectable(names[index], selected == index)) {
                projection.filter = values[index];
                projection.dirty = true;
            }
        ImGui::EndCombo();
    }
    tooltip(names[selected]);
}
void type_filter(BrowserProjection& projection, bool resources, bool compact)
{
    constexpr std::array object_values{BrowserFilter::all, BrowserFilter::mesh_bearing,
                                       BrowserFilter::cameras, BrowserFilter::lights};
    constexpr std::array object_names{"All Objects", "Mesh-bearing", "Cameras", "Lights"};
    constexpr std::array resource_values{BrowserFilter::all, BrowserFilter::shared,
                                         BrowserFilter::unused};
    constexpr std::array resource_names{"All Resources", "Shared", "Unused"};
    const std::span<const BrowserFilter> values =
        resources ? std::span<const BrowserFilter>{resource_values}
                  : std::span<const BrowserFilter>{object_values};
    const std::span<const char* const> names = resources
                                                   ? std::span<const char* const>{resource_names}
                                                   : std::span<const char* const>{object_names};
    draw_type_filter(projection, values, names, compact);
}
void visibility_filter(BrowserProjection& projection, bool compact)
{
    constexpr std::array names{"All Visibility", "Visible", "Hidden"};
    const auto selected = static_cast<std::size_t>(projection.visibility_filter);
    const char* preview = compact && selected == 0 ? "Vis" : names[selected];
    if (ImGui::BeginCombo("##visibility-filter", preview,
                          compact ? ImGuiComboFlags_NoArrowButton : 0)) {
        for (std::size_t index = 0; index < names.size(); ++index)
            if (ImGui::Selectable(names[index], selected == index)) {
                projection.visibility_filter = static_cast<BrowserVisibilityFilter>(index);
                projection.dirty = true;
            }
        ImGui::EndCombo();
    }
    tooltip("Visibility filter. Mixed branches remain as context; clipping is separate.");
}
void observe_action(BrowserPanelContext& context, std::size_t index)
{
    if (auto* observation = context.frame.browser_observation) {
        observation->actions[index] = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
        observation->action_ids[index] = ImGui::GetItemID();
    }
}
void expansion_controls(BrowserPanelContext& context, BrowserProjection& projection, float right)
{
    const auto& style = ImGui::GetStyle();
    const float full_width = ImGui::CalcTextSize("Expand All").x +
                             ImGui::CalcTextSize("Collapse All").x + 4 * style.FramePadding.x +
                             style.ItemSpacing.x;
    const bool compact = right - ImGui::GetCursorScreenPos().x < full_width;
    if (ImGui::SmallButton(compact ? "+ All" : "Expand All")) {
        projection.bulk_expansion = true;
        projection.bulk_cursor = 0;
    }
    observe_action(context, 0);
    tooltip("Expand all branches in this projection.");
    const char* collapse = compact ? "- All" : "Collapse All";
    const float next_width = ImGui::CalcTextSize(collapse).x + 2 * style.FramePadding.x;
    if (ImGui::GetItemRectMax().x + style.ItemSpacing.x + next_width <= right)
        ImGui::SameLine();
    if (ImGui::SmallButton(collapse)) {
        projection.bulk_expansion = false;
        projection.bulk_cursor = 0;
    }
    observe_action(context, 1);
    tooltip("Collapse all branches in this projection.");
}
struct ActionLayout {
    float right;
    bool follow;
};
void visibility_action(BrowserPanelContext& context, const char* label, ViewerCommand command,
                       std::size_t index, ActionLayout& layout)
{
    const float width = ImGui::CalcTextSize(label).x + 2 * ImGui::GetStyle().FramePadding.x;
    if (layout.follow &&
        ImGui::GetItemRectMax().x + ImGui::GetStyle().ItemSpacing.x + width <= layout.right)
        ImGui::SameLine();
    layout.follow = true;
    const bool enabled = viewer_command_enabled(command, context.commands.capabilities());
    ImGui::BeginDisabled(!enabled);
    if (ImGui::SmallButton(label))
        context.commands.emit(command);
    observe_action(context, index);
    ImGui::EndDisabled();
    if (!enabled)
        tooltip(viewer_command_disabled_reason(command, context.commands.capabilities()));
    else if (index == 4)
        tooltip(
            "Show all objects and primitive instances; clear isolation. Clipping is unchanged.");
    else
        tooltip(context.tools.selection().browser_domain() == BrowserSelectionDomain::resources
                    ? "All Active Instances of the selected resources, in this view. Object "
                      "visibility and clipping remain independent."
                    : "Selected object roots and their subtrees. Show also reveals hidden "
                      "ancestors; it preserves individually hidden descendants.");
}
void visibility_actions(BrowserPanelContext& context, ActionLayout layout)
{
    visibility_action(context, "Hide", SetSelectionVisibilityCommand{false}, 2, layout);
    visibility_action(context, "Show", SetSelectionVisibilityCommand{true}, 3, layout);
    visibility_action(context, "Show All", ShowAllEntitiesCommand{}, 4, layout);
    if (context.viewport.is_isolating()) {
        if (ImGui::SmallButton("Isolation active  x"))
            context.commands.emit(ExitIsolationCommand{});
        tooltip("Clear isolation and restore the existing visibility context. Manually hidden "
                "objects stay hidden.");
    }
}
void open_empty_scene(BrowserPanelContext& context)
{
    const auto command = ShowOpenDialogCommand{};
    const bool enabled = viewer_command_enabled(command, context.commands.capabilities());
    ImGui::BeginDisabled(!enabled);
    if (ImGui::Button("Open... (Ctrl+O)"))
        context.commands.emit(command);
    ImGui::EndDisabled();
    if (!enabled)
        tooltip(viewer_command_disabled_reason(command, context.commands.capabilities()));
}
} // namespace
void clear_browser_filters(BrowserProjection& projection)
{
    projection.search.fill('\0');
    projection.material_filter.reset();
    projection.filter = BrowserFilter::all;
    projection.visibility_filter = BrowserVisibilityFilter::all;
    projection.dirty = true;
}
void draw_browser_controls(BrowserPanelContext& context, BrowserProjection& projection,
                           bool resources)
{
    const float width = ImGui::GetContentRegionAvail().x;
    const float right = ImGui::GetCursorScreenPos().x + width;
    const float em = ImGui::GetFontSize();
    const float spacing = ImGui::GetStyle().ItemSpacing.x;
    const bool compact = width < 30 * em;
    const float filters = std::min(10 * em, std::max(1.0F, (width - 2 * spacing) * 0.27F));
    ImGui::SetNextItemWidth(filters);
    type_filter(projection, resources, compact);
    observe_filter(context, 0);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(filters);
    visibility_filter(projection, compact);
    observe_filter(context, 1);
    ImGui::SameLine();
    ImGui::SetNextItemWidth(-1);
    if (ImGui::InputTextWithHint("##search", "Search", projection.search.data(),
                                 projection.search.size()))
        projection.dirty = true;
    observe_filter(context, 2);
    tooltip("Search names or object types. Press Escape while editing to cancel input.");
    if (!projection.primitive_list)
        expansion_controls(context, projection, right);
    visibility_actions(context, {right, !projection.primitive_list});
}
void draw_browser_empty(BrowserPanelContext& context, BrowserContentState content, bool resources)
{
    if (context.frame.browser_observation)
        context.frame.browser_observation->content = content;
    switch (content) {
    case BrowserContentState::loading:
        ImGui::TextWrapped("Preparing scene. The hierarchy will appear when its owner is ready.");
        break;
    case BrowserContentState::indexing:
        ImGui::TextDisabled("Indexing scene...");
        break;
    case BrowserContentState::loaded_empty:
        ImGui::TextWrapped(resources ? "This document has no mesh resources."
                                     : "This document has no objects.");
        break;
    case BrowserContentState::no_matches:
        ImGui::TextUnformatted("No matching items.");
        break;
    case BrowserContentState::failed:
        ImGui::TextWrapped("The model could not be opened. Open another model or try again.");
        open_empty_scene(context);
        break;
    default:
        ImGui::TextWrapped("Open a model to inspect its scene.");
        open_empty_scene(context);
        break;
    }
}
} // namespace elf3d::viewer
