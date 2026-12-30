#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"
#include "viewer_ui.hpp"
#include "viewer_viewport.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <array>
#include <cstdio>
#include <string>

namespace elf3d::viewer {
bool browser_tooltip_ready() noexcept
{
    // Skip the hover timer on movement. NoSharedDelay then restarts the full
    // delay even when the pointer stopped farther along the same row.
    const auto delta = ImGui::GetIO().MouseDelta;
    return delta.x == 0 && delta.y == 0 && !ImGui::IsItemActive() &&
           ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled |
                                ImGuiHoveredFlags_DelayNormal | ImGuiHoveredFlags_NoSharedDelay);
}

const char* browser_text_end(std::string_view text) noexcept
{
    // Immediate ImGui pointer-pair boundary; no NUL-termination assumption.
    return text.empty() ? text.data() : text.data() + text.size();
}
void browser_text(std::string_view text)
{
    if (text.empty()) {
        ImGui::TextUnformatted("");
        return;
    }
    ImGui::TextUnformatted(text.data(), browser_text_end(text));
}
namespace {
[[nodiscard]] std::string fallback_name(const BrowserRow& row)
{
    if (row.kind == BrowserRowKind::node) {
        return "Unnamed Node";
    }
    if (row.kind == BrowserRowKind::runtime) {
        return "Runtime Object";
    }
    return std::string{browser_row_type(row)} + " " + std::to_string(row.source_index + 1);
}

void highlight_match(std::string_view label, std::string_view search, ImVec2 origin, float right)
{
    if (search.empty())
        return;
    const auto fold = [](char c) {
        return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : static_cast<int>(c);
    };
    const auto found = std::search(label.begin(), label.end(), search.begin(), search.end(),
                                   [&](char a, char b) { return fold(a) == fold(b); });
    if (found == label.end())
        return;
    const char* first = label.data() + (found - label.begin());
    origin.x += ImGui::CalcTextSize(label.data(), first).x;
    if (origin.x >= right)
        return;
    const float end =
        std::min(right, origin.x + ImGui::CalcTextSize(first, first + search.size()).x);
    ImGui::GetWindowDrawList()->AddRectFilled(origin, {end, origin.y + ImGui::GetFontSize()},
                                              IM_COL32(245, 174, 35, 110), 2);
}

bool name_and_mesh_suffix(const DocumentBrowserState& state, const BrowserRow& row,
                          const Scene& scene, ImRect bounds, std::string_view search)
{
    auto minimum = bounds.Min;
    const auto maximum = bounds.Max;
    const auto name = browser_row_name(state, row, scene);
    const auto fallback = name.empty() ? fallback_name(row) : std::string{};
    const std::string_view label = name.empty() ? std::string_view{fallback} : name;
    const float text_width = ImGui::CalcTextSize(label.data(), browser_text_end(label)).x;
    const bool truncated = text_width > maximum.x - minimum.x;
    minimum.y += (maximum.y - minimum.y - ImGui::GetFontSize()) * 0.5F;
    highlight_match(label, search, minimum, maximum.x);
    ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), minimum, maximum, maximum.x, label.data(),
                              browser_text_end(label), nullptr);
    if (row.kind != BrowserRowKind::node) {
        return truncated;
    }
    const auto node = state.index.node(browser_row_id<NodeId>(row)).value();
    if (!node.mesh) {
        return truncated;
    }
    const auto mesh_name = state.index.mesh(*node.mesh).value().name;
    const float end = minimum.x + text_width + 8;
    if (!mesh_name.empty() && mesh_name != name && maximum.x - end > 70) {
        highlight_match(mesh_name, search, {end, minimum.y}, maximum.x);
        ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetColorU32(ImGuiCol_Text, .74F));
        ImGui::RenderTextEllipsis(ImGui::GetWindowDrawList(), {end, minimum.y}, maximum, maximum.x,
                                  mesh_name.data(), browser_text_end(mesh_name), nullptr);
        ImGui::PopStyleColor();
    }
    return truncated;
}

[[nodiscard]] std::optional<EntityId> row_entity(const BrowserRow& row, const Scene& scene)
{
    if (!row.key) {
        return {};
    }
    if (const auto* entity = std::get_if<EntityId>(&*row.key)) {
        return *entity;
    }
    if (const auto* node = std::get_if<NodeId>(&*row.key)) {
        const auto entity = scene.entity_for_document_node(*node);
        return entity ? entity.value() : std::optional<EntityId>{};
    }
    return {};
}

void visibility_glyph(const EntityInfo& info, bool mixed)
{
    const auto local = info.local_visible ? BrowserVisibility::visible : BrowserVisibility::hidden;
    const auto effective = mixed                    ? BrowserVisibility::mixed
                           : info.effective_visible ? BrowserVisibility::visible
                                                    : BrowserVisibility::hidden;
    draw_browser_eye(local, effective);
}

void visibility_control(BrowserPanelContext& context, const BrowserRow& row, std::size_t row_index)
{
    const auto entity = row_entity(row, *context.scene.scene);
    if (!entity) {
        draw_resource_visibility(context, row, row_index);
        return;
    }
    const auto info = context.scene.scene->entity_info(*entity);
    if (!info) {
        return;
    }
    const bool mixed =
        browser_subtree_visibility(context.frame.hierarchy.browser, *context.scene.scene,
                                   row_index) == BrowserVisibility::mixed;
    if (ImGui::Button("##visibility", {ImGui::GetFrameHeight(), ImGui::GetFrameHeight()})) {
        context.commands.emit(SetEntityVisibilityCommand{*entity, !info.value().local_visible,
                                                         EntityVisibilityScope::local});
    }
    visibility_glyph(info.value(), mixed);
    if (browser_tooltip_ready()) {
        ImGui::SetTooltip(
            "%s\n%s\nChanges local instance visibility; Document data is unchanged.",
            !info.value().local_visible
                ? "Locally Hidden"
                : (info.value().effective_visible ? "Visible" : "Hidden by an Ancestor"),
            mixed ? "Active subtree has mixed visibility."
                  : "Effective Scene visibility; isolation is separate.");
    }
}

[[nodiscard]] std::optional<MeshId> linked_mesh(const DocumentBrowserState& state,
                                                const BrowserRow& row)
{
    if (!row.key) {
        return {};
    }
    if (const auto* node = std::get_if<NodeId>(&*row.key)) {
        return state.index.node(*node).value().mesh;
    }
    if (const auto* primitive = std::get_if<PrimitiveId>(&*row.key)) {
        return state.index.primitive(*primitive).value().mesh;
    }
    if (const auto* mesh = std::get_if<MeshId>(&*row.key)) {
        return *mesh;
    }
    return {};
}

void resource_marker(const DocumentBrowserState& state, const BrowserRow& row, ImVec2 minimum,
                     ImVec2 maximum)
{
    const auto id = linked_mesh(state, row);
    if (!id) {
        return;
    }
    const auto users = state.index.mesh(*id).value().users.size();
    if (users == 1) {
        return;
    }
    auto* draw = ImGui::GetWindowDrawList();
    const float size = ImGui::GetFontSize() * 0.35F;
    const ImVec2 center{maximum.x - size - 2, (minimum.y + maximum.y) / 2};
    const auto color = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    if (users == 0) {
        draw->AddCircle(center, size, color, 8);
    } else {
        draw->AddRect({center.x - size, center.y - size},
                      {center.x + size / 2, center.y + size / 2}, color);
        draw->AddRect({center.x - size / 2, center.y - size / 2},
                      {center.x + size, center.y + size}, color);
    }
}

void row_context_menu(BrowserPanelContext& context, const BrowserRow& row)
{
    if (!row.key || !ImGui::BeginPopupContextItem("##context")) {
        return;
    }
    if (!context.tools.selection().browser_selected(*row.key)) {
        const std::array<BrowserSelectionKey, 1> clicked{*row.key};
        if (const auto selected = context.tools.selection().set_browser_selection(
                *context.scene.scene, context.viewport, clicked);
            !selected)
            set_viewport_error(context.frame, selected.error());
    }
    draw_selection_action_menu({context.frame, context.scene, context.viewport,
                                context.tools.selection(), context.commands});
    ImGui::EndPopup();
}

void row_tooltip(const DocumentBrowserState& state, const BrowserRow& row, const Scene& scene,
                 bool truncated)
{
    if (!browser_tooltip_ready() || !ImGui::BeginTooltip())
        return;

    ImGui::PushTextWrapPos(
        ImGui::GetCursorPosX() +
        std::min(ImGui::GetFontSize() * 32.F, ImGui::GetWindowViewport()->WorkSize.x * .8F));
    if (truncated) {
        const auto name = browser_row_name(state, row, scene);
        const auto fallback = name.empty() ? fallback_name(row) : std::string{};
        browser_text(name.empty() ? std::string_view{fallback} : name);
    }
    draw_browser_row_summary(state, row, scene);
    ImGui::PopTextWrapPos();
    ImGui::EndTooltip();
}
[[nodiscard]] std::array<char, 96> row_scope(const BrowserRow& row,
                                             const DocumentBrowserState& state)
{
    std::uint64_t identity = row.source_index;
    if (row.kind == BrowserRowKind::scene) {
        identity = state.index.scene_at(row.source_index).value().id.debug_value();
    }
    if (row.key) {
        identity = std::visit([](auto value) { return value.debug_value(); }, *row.key);
    }
    std::array<char, 96> id{};
    std::snprintf(id.data(), id.size(), "%u/%llu/%llu", static_cast<unsigned>(row.kind),
                  static_cast<unsigned long long>(identity),
                  static_cast<unsigned long long>(row.occurrence));
    return id;
}

void disclosure_and_glyph(BrowserPanelContext& context, BrowserProjection& projection,
                          BrowserRow& row, float height, BrowserObservedRow* observation)
{
    if (row.expandable) {
        if (ImGui::ArrowButton("##expand", row.expanded ? ImGuiDir_Down : ImGuiDir_Right)) {
            projection.bulk_expansion.reset();
            row.expanded = !row.expanded;
            projection.dirty = true;
        }
    } else {
        ImGui::Dummy({height, height});
    }
    if (observation && row.expandable) {
        observation->disclosure = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
        observation->disclosure_id = ImGui::GetItemID();
    }
    ImGui::SameLine();
    const auto glyph_position = ImGui::GetCursorScreenPos();
    const auto glyph =
        browser_row_glyph(row, context.frame.hierarchy.browser, *context.scene.scene);
    if (observation)
        observation->glyph = glyph;
    draw_browser_glyph(glyph, glyph_position, height);
    ImGui::Dummy({height, height});
    ImGui::SameLine();
}

void focus_revealed(DocumentBrowserState& state, const BrowserRow& row, std::size_t row_index)
{
    if (state.scroll_row == row_index && state.scroll_to == row.key && row.key) {
        ImGui::SetScrollHereY(0.5F);
        if (!ImGui::GetIO().WantTextInput)
            ImGui::SetKeyboardFocusHere(-1);
        state.scroll_to.reset();
        state.scroll_row.reset();
    }
}

void keyboard_expansion(DocumentBrowserState& state, BrowserProjection& projection,
                        std::size_t row_index)
{
    if (!ImGui::IsItemFocused()) {
        return;
    }
    auto& row = projection.rows[row_index];
    if (row.expandable && ImGui::IsKeyPressed(ImGuiKey_RightArrow)) {
        row.expanded = true;
        projection.dirty = true;
    }
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow)) {
        if (row.expandable && row.expanded) {
            row.expanded = false;
            projection.dirty = true;
        } else if (row.parent && projection.rows[*row.parent].key) {
            // Parent already belongs to this projection; preserve search and
            // selection scope while moving keyboard focus within the list.
            state.scroll_to = projection.rows[*row.parent].key;
            state.scroll_row = row.parent;
        }
    }
    if (projection.dirty) {
        projection.bulk_expansion.reset();
    }
}

void highlight_current_match(const BrowserProjection& projection, std::size_t row_index)
{
    if (projection.match_index && *projection.match_index < projection.matches.size() &&
        projection.matches[*projection.match_index] == row_index)
        ImGui::GetWindowDrawList()->AddRect(ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                                            ImGui::GetColorU32(ImGuiCol_CheckMark));
}

void draw_name(BrowserPanelContext& context, BrowserProjection& projection, std::size_t row_index,
               float height, BrowserObservedRow* observation)
{
    const auto& row = projection.rows[row_index];
    auto& state = context.frame.hierarchy.browser;
    if (row.key) {
        ImGui::SetNextItemSelectionUserData(static_cast<ImGuiSelectionUserData>(row_index));
    }
    const bool selected = row.key && context.tools.selection().browser_selected(*row.key);
    const float width = std::max(1.0F, ImGui::GetContentRegionAvail().x);
    ImGui::Selectable("##row", selected,
                      row.key ? ImGuiSelectableFlags_None : ImGuiSelectableFlags_Disabled,
                      {width, height});
    observe_hover_row(context, row);
    if (ImGui::IsItemClicked() ||
        (selected && context.tools.selection().browser_primary() == row.key))
        projection.path_row = row_index;
    highlight_current_match(projection, row_index);
    focus_revealed(state, row, row_index);
    keyboard_expansion(state, projection, row_index);
    const auto minimum = ImGui::GetItemRectMin();
    const auto maximum = ImGui::GetItemRectMax();
    const bool truncated = name_and_mesh_suffix(
        state, row, *context.scene.scene, {minimum, {maximum.x - ImGui::GetFontSize(), maximum.y}},
        projection.search.data());
    if (observation) {
        observation->name = {minimum, maximum};
        observation->name_id = ImGui::GetItemID();
        observation->context_id = ImGui::GetID("##context");
        observation->truncated = truncated;
    }
    resource_marker(state, row, minimum, maximum);
    row_context_menu(context, row);
    row_tooltip(state, row, *context.scene.scene, truncated);
}
} // namespace

void draw_browser_row(BrowserPanelContext& context, BrowserProjection& projection,
                      std::size_t row_index, float height)
{
    auto& row = projection.rows[row_index];
    const auto id = row_scope(row, context.frame.hierarchy.browser);
    ImGui::PushID(id.data());
    BrowserObservedRow* observation = nullptr;
    if (auto* ui = context.frame.browser_observation; ui && ui->row_count < ui->rows.size()) {
        observation = &ui->rows[ui->row_count++];
        observation->row = row_index;
    }
    ImGui::TableNextRow(0, height);
    ImGui::TableSetColumnIndex(0);
    // Deep trees keep usable text/eye targets. Exact depth remains in the tooltip.
    const float maximum_indent = std::max(0.0F, ImGui::GetContentRegionAvail().x - 6 * height);
    const float indent =
        std::min(static_cast<float>(row.depth) * ImGui::GetFontSize() * 0.65F, maximum_indent);
    if (indent > 0)
        ImGui::Indent(indent);
    disclosure_and_glyph(context, projection, row, height, observation);
    draw_name(context, projection, row_index, height, observation);
    if (indent > 0)
        ImGui::Unindent(indent);
    ImGui::TableSetColumnIndex(1);
    const auto cursor = ImGui::GetCursorScreenPos();
    visibility_control(context, row, row.resource_row.value_or(row_index));
    if (observation && (ImGui::GetItemRectMin().x >= cursor.x)) {
        observation->visibility = {ImGui::GetItemRectMin(), ImGui::GetItemRectMax()};
        observation->visibility_id = ImGui::GetItemID();
    }
    draw_browser_resource_columns(context, projection, row);
    ImGui::PopID();
}
} // namespace elf3d::viewer
