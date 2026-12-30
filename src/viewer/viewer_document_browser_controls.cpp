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
    projection.previous_filters.reset();
    projection.find_direction = 0;
    projection.search.fill('\0');
    projection.material_filter.reset();
    projection.filter = BrowserFilter::all;
    projection.visibility_filter = BrowserVisibilityFilter::all;
    projection.dirty = true;
}
namespace {
void next_match(BrowserPanelContext& context, BrowserProjection& projection)
{
    const auto count = projection.matches.size();
    if (count && projection.search[0]) {
        const bool back = projection.find_direction < 0;
        const auto index = projection.match_index.value_or(back ? 0 : count - 1);
        projection.match_index = (index + (back ? count - 1 : 1)) % count;
        const auto row = projection.matches[*projection.match_index];
        projection.path_row = row;
        auto& state = context.frame.hierarchy.browser;
        state.scroll_to = projection.rows[row].key;
        state.scroll_row = row;
    }
    projection.find_direction = 0;
}

bool path_is_current(const BrowserPanelContext& context, const BrowserProjection& projection)
{
    const auto primary = context.tools.selection().browser_primary();
    return !(!projection.path_row || *projection.path_row >= projection.rows.size() || !primary ||
             projection.rows[*projection.path_row].key != primary);
}

void browser_path(BrowserPanelContext& context, BrowserProjection& projection)
{
    if (!path_is_current(context, projection))
        return;
    auto& state = context.frame.hierarchy.browser;
    std::array<std::size_t, 4> parents{};
    auto parent = projection.rows[*projection.path_row].parent;
    std::size_t count = 0;
    while (parent && count < parents.size()) {
        parents[count++] = *parent;
        parent = projection.rows[*parent].parent;
    }
    float room = ImGui::GetContentRegionAvail().x - ImGui::GetItemRectSize().x;
    while (count) {
        const auto& row = projection.rows[parents[--count]];
        const auto label = browser_row_name(state, row, *context.scene.scene);
        if (!row.key || label.empty())
            continue;
        const auto extent = ImGui::CalcTextSize(label.data(), label.data() + label.size());
        const float width =
            extent.x + 2 * ImGui::GetStyle().FramePadding.x + ImGui::GetStyle().ItemSpacing.x;
        if (width > room)
            continue;
        room -= width;
        ImGui::SameLine();
        ImGui::PushID(static_cast<int>(count));
        if (ImGui::SmallButton(std::string(label).c_str()))
            request_browser_reveal(state, *row.key, context.scene.scene->id());
        ImGui::PopID();
    }
}

void browser_status(BrowserPanelContext& context, BrowserProjection& projection)
{
    const bool waiting = projection.phase != BrowserProjection::Phase::complete ||
                         projection.dirty || projection.bulk_expansion;
    ImGui::AlignTextToFramePadding();
    if (waiting) {
        ImGui::TextDisabled("Updating...");
        return;
    }
    if (projection.find_direction)
        next_match(context, projection);
    if (projection.previous_filters) {
        if (ImGui::SmallButton("Restore filters")) {
            const auto& previous = *projection.previous_filters;
            projection.search = previous.search;
            projection.filter = previous.filter;
            projection.visibility_filter = previous.visibility;
            projection.material_filter = previous.material;
            projection.restore_scroll = previous.scroll;
            projection.previous_filters.reset();
            projection.dirty = true;
            auto& state = context.frame.hierarchy.browser;
            state.scroll_row.reset();
            state.scroll_to.reset();
            state.reveal_notice.clear();
        }
        tooltip("Reveal cleared filters. Restore the previous search and scroll position.");
        ImGui::SameLine();
        if (ImGui::SmallButton("Dismiss"))
            projection.previous_filters.reset();
    } else if (projection.search[0]) {
        if (projection.match_index)
            ImGui::Text("%zu / %zu", *projection.match_index + 1, projection.matches.size());
        else
            ImGui::Text("%zu matches", projection.matches.size());
    } else {
        ImGui::Text("%zu rows", projection.visible.size());
        browser_path(context, projection);
    }
}
} // namespace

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
    ImGui::SetNextItemWidth(-ImGui::GetFrameHeight() - spacing);
    if (ImGui::InputTextWithHint("##search", "Search", projection.search.data(),
                                 projection.search.size(), ImGuiInputTextFlags_EnterReturnsTrue)) {
        projection.find_direction = ImGui::GetIO().KeyShift ? -1 : 1;
        ImGui::SetKeyboardFocusHere(-1);
    }
    if (ImGui::IsItemEdited()) {
        projection.dirty = true;
        projection.previous_filters.reset();
    }
    observe_filter(context, 2);
    tooltip("Search names or types. Enter for next match, Shift+Enter for previous.");
    ImGui::SameLine();
    ImGui::BeginDisabled(!projection.search[0]);
    if (ImGui::Button("x##search", {ImGui::GetFrameHeight(), 0})) {
        projection.search.fill(0);
        projection.dirty = true;
        projection.previous_filters.reset();
    }
    ImGui::EndDisabled();
    tooltip("Clear search");
    if (!projection.primitive_list)
        expansion_controls(context, projection, right);
    visibility_actions(context, {right, !projection.primitive_list});
    browser_status(context, projection);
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
