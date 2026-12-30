#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"
#include "viewer_ui.hpp"
#include "viewer_viewport.hpp"

#include <imgui.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>

namespace elf3d::viewer {
namespace {
[[nodiscard]] bool key_less(const BrowserSelectionKey& a, const BrowserSelectionKey& b)
{
    if (a.index() != b.index()) {
        return a.index() < b.index();
    }
    const auto ordinal = [](auto value) { return value.debug_value(); };
    return std::visit(ordinal, a) < std::visit(ordinal, b);
}

[[nodiscard]] std::optional<std::size_t> visible_position(const BrowserProjection& projection,
                                                          ImGuiSelectionUserData item)
{
    if (item < 0) {
        return std::nullopt;
    }
    const auto index = static_cast<std::size_t>(item); // nonnegative; row count is int-bounded
    return index < projection.visible_ordinals.size() ? projection.visible_ordinals[index]
                                                      : std::nullopt;
}

[[nodiscard]] std::vector<BrowserSelectionKey> range_keys(const BrowserProjection& projection,
                                                          const ImGuiSelectionRequest& request)
{
    const auto first = visible_position(projection, request.RangeFirstItem);
    const auto last = visible_position(projection, request.RangeLastItem);
    std::vector<BrowserSelectionKey> result;
    if (!first || !last) {
        return result;
    }
    const auto begin = std::min(*first, *last);
    const auto end = std::max(*first, *last);
    result.reserve(end - begin + 1);
    for (auto index = begin; index <= end; ++index) {
        const auto& row = projection.rows[projection.visible[index]];
        if (row.key) {
            result.push_back(*row.key);
        }
    }
    return result;
}

void apply_request(std::vector<BrowserSelectionKey>& values, const BrowserProjection& projection,
                   const ImGuiSelectionRequest& request)
{
    if (request.Type == ImGuiSelectionRequestType_SetAll) {
        values.clear();
        if (request.Selected) {
            for (const auto index : projection.visible) {
                if (projection.rows[index].key) {
                    values.push_back(*projection.rows[index].key);
                }
            }
        }
        return;
    }
    if (request.Type != ImGuiSelectionRequestType_SetRange) {
        return;
    }
    auto range = range_keys(projection, request);
    if (request.Selected) {
        values.insert(values.end(), range.begin(), range.end());
    } else {
        std::sort(range.begin(), range.end(), key_less);
        std::erase_if(values, [&](const auto& value) {
            return std::binary_search(range.begin(), range.end(), value, key_less);
        });
    }
}

void apply_requests(BrowserPanelContext& context, const BrowserProjection& projection,
                    const ImGuiMultiSelectIO& io, bool resources)
{
    if (io.Requests.empty()) {
        return;
    }
    auto& selection = context.tools.selection();
    std::vector<BrowserSelectionKey> values;
    const bool selected_resources = selection.browser_domain() == BrowserSelectionDomain::resources;
    if (selected_resources == resources) {
        const auto current = selection.browser_selection();
        values.assign(current.begin(), current.end());
    }
    for (const auto& request : io.Requests) {
        apply_request(values, projection, request);
    }
    if (const auto changed =
            selection.set_browser_selection(*context.scene.scene, context.viewport, values);
        !changed) {
        set_viewport_error(context.frame, changed.error());
    }
}

bool empty_projection(const DocumentBrowserState& state, const BrowserProjection& projection,
                      bool resources)
{
    if (projection.rows.empty())
        return true;
    return !resources && state.retained_document && state.index.node_count() == 0 &&
           state.runtime_object_count == 0;
}
void draw_populated_projection(BrowserPanelContext& context, BrowserProjection& projection,
                               bool resources)
{
    draw_browser_controls(context, projection, resources);
    if (projection.primitive_list)
        draw_browser_resource_filters(context, projection);
    if (projection.visible.empty() && projection.phase == BrowserProjection::Phase::complete &&
        !projection.dirty) {
        draw_browser_empty(context, BrowserContentState::no_matches, resources);
        if (ImGui::SmallButton("Clear Filters"))
            clear_browser_filters(projection);
    } else {
        if (context.frame.browser_observation)
            context.frame.browser_observation->content = BrowserContentState::populated;
        draw_browser_rows(context, projection, resources);
    }
}
void show_projection(BrowserPanelContext& context, BrowserProjection& projection, bool resources,
                     bool built)
{
    ImGui::PushID(resources ? (projection.primitive_list ? "primitives" : "meshes") : "objects");
    if (!built || !projection.ready) {
        draw_browser_empty(context, BrowserContentState::indexing, resources);
    } else if (empty_projection(context.frame.hierarchy.browser, projection, resources)) {
        draw_browser_empty(context, BrowserContentState::loaded_empty, resources);
    } else {
        draw_populated_projection(context, projection, resources);
    }
    ImGui::PopID();
}

[[nodiscard]] bool locate_reveal(DocumentBrowserState& state, BrowserProjection& projection)
{
    for (std::size_t unit = 0; unit < 128 && state.reveal_cursor < projection.rows.size(); ++unit) {
        const auto index = state.reveal_cursor++;
        if (projection.rows[index].key == state.reveal) {
            state.reveal_row = index;
            state.reveal_parent = projection.rows[index].parent;
            return true;
        }
    }
    if (state.reveal_cursor == projection.rows.size()) {
        state.reveal.reset();
    }
    return false;
}

[[nodiscard]] bool open_reveal_parents(DocumentBrowserState& state, BrowserProjection& projection)
{
    for (std::size_t unit = 0; unit < 128 && state.reveal_parent; ++unit) {
        auto& parent = projection.rows[*state.reveal_parent];
        parent.expanded = true;
        state.reveal_parent = parent.parent;
    }
    return !state.reveal_parent;
}

void commit_reveal(BrowserPanelContext& context, BrowserProjection& projection, bool resources)
{
    auto& state = context.frame.hierarchy.browser;
    const std::array<BrowserSelectionKey, 1> values{*state.reveal};
    if (!state.reveal_preserves_selection) {
        if (const auto selected = context.tools.selection().set_browser_selection(
                *context.scene.scene, context.viewport, values);
            !selected)
            set_viewport_error(context.frame, selected.error());
    }
    state.scroll_to = state.reveal;
    state.scroll_row = state.reveal_row;
    state.reveal.reset();
    state.requested_mesh_tab = resources;
    projection.bulk_expansion.reset();
    const BrowserFilterSnapshot previous{projection.search, projection.filter,
                                         projection.visibility_filter, projection.material_filter,
                                         projection.scroll};
    if (clear_obstructing_browser_filters(projection, state, *context.scene.scene,
                                          *state.reveal_row)) {
        projection.previous_filters = previous;
        state.reveal_notice = "Reveal cleared filters that excluded this item.";
    }
    projection.path_row = state.scroll_row;
}

BrowserProjection& selected_projection(DocumentBrowserState& state, bool resources)
{
    if (!resources)
        return state.objects;
    return state.primitive_list_selected ? state.primitives : state.meshes;
}
void advance_reveal(BrowserPanelContext& context)
{
    auto& state = context.frame.hierarchy.browser;
    if (state.reveal_scene != context.scene.scene->id())
        state.reveal.reset();
    if (!state.reveal)
        return;
    const bool resources = std::holds_alternative<MeshId>(*state.reveal) ||
                           std::holds_alternative<PrimitiveId>(*state.reveal);
    if (!(resources ? state.meshes_built : state.objects_built)) {
        return;
    }
    auto& projection = selected_projection(state, resources);
    if (!state.reveal_row && !locate_reveal(state, projection)) {
        return;
    }
    if (open_reveal_parents(state, projection)) {
        commit_reveal(context, projection, resources);
    }
}

void include_anchor(ImGuiListClipper& clipper, ImGuiMultiSelectIO& io,
                    const BrowserProjection& projection)
{
    const auto anchor = visible_position(projection, io.RangeSrcItem);
    if (anchor) {
        clipper.IncludeItemByIndex(static_cast<int>(*anchor));
    } else if (io.RangeSrcItem >= 0) {
        io.RangeSrcReset = true;
    }
}

void include_revealed(BrowserPanelContext& context, const BrowserProjection& projection,
                      bool resources, ImGuiListClipper& clipper)
{
    auto& state = context.frame.hierarchy.browser;
    if (!state.scroll_to) {
        return;
    }
    const bool target_resources = std::holds_alternative<MeshId>(*state.scroll_to) ||
                                  std::holds_alternative<PrimitiveId>(*state.scroll_to);
    if (target_resources != resources) {
        return;
    }
    if (!state.scroll_row || *state.scroll_row >= projection.rows.size()) {
        return;
    }
    if (projection.rows[*state.scroll_row].key != state.scroll_to) {
        request_browser_reveal(state, *state.scroll_to, context.scene.scene->id(), true);
        state.scroll_to.reset();
        state.scroll_row.reset();
        return;
    }
    const auto position =
        visible_position(projection, static_cast<ImGuiSelectionUserData>(*state.scroll_row));
    if (position) {
        clipper.IncludeItemByIndex(static_cast<int>(*position));
    }
}
} // namespace

void apply_browser_selection_requests(BrowserPanelContext& context,
                                      const BrowserProjection& projection,
                                      const ImGuiMultiSelectIO& io, bool resources)
{
    apply_requests(context, projection, io, resources);
}

void restore_position(BrowserProjection& projection, const DocumentBrowserState& state, float step)
{
    if (!projection.dirty && projection.phase == BrowserProjection::Phase::complete) {
        if (projection.restore_scroll) {
            ImGui::SetScrollY(*projection.restore_scroll);
            projection.restore_scroll.reset();
        } else if (projection.top_row && !state.scroll_to && !projection.match_index &&
                   *projection.top_row < projection.visible_ordinals.size()) {
            const auto position = projection.visible_ordinals[*projection.top_row];
            if (position)
                ImGui::SetScrollY(static_cast<float>(*position) * step +
                                  std::fmod(projection.scroll, step));
        }
        projection.top_row.reset();
    }
}
void track_position(BrowserProjection& projection, float step)
{
    projection.scroll = ImGui::GetScrollY();
    if (projection.dirty || projection.bulk_expansion ||
        projection.phase != BrowserProjection::Phase::complete) {
        const auto first = static_cast<std::size_t>(projection.scroll / step);
        if (first < projection.visible.size())
            projection.top_row = projection.visible[first];
    }
}

void draw_browser_rows(BrowserPanelContext& context, BrowserProjection& projection, bool resources)
{
    if (!begin_browser_table(context, projection, resources))
        return;
    const auto& state = context.frame.hierarchy.browser;
    const auto scope =
        std::to_string(state.scene.debug_value()) + "/" + std::to_string(state.generation);
    ImGui::PushID(scope.c_str());
    const auto count = static_cast<int>(projection.visible.size()); // append_row enforces int limit
    constexpr auto flags =
        ImGuiMultiSelectFlags_ClearOnEscape | ImGuiMultiSelectFlags_ClearOnClickVoid;
    auto* io = ImGui::BeginMultiSelect(flags, -1, count);
    apply_browser_selection_requests(context, projection, *io, resources);
    ImGuiListClipper clipper;
    const float height = ImGui::GetFrameHeight();
    const float step = height + 2 * ImGui::GetStyle().CellPadding.y;
    clipper.Begin(count, step);
    restore_position(projection, state, step);
    track_position(projection, step);
    include_anchor(clipper, *io, projection);
    include_revealed(context, projection, resources, clipper);
    context.frame.interaction.hover.nearest.reset();
    while (clipper.Step()) {
        for (int position = clipper.DisplayStart; position < clipper.DisplayEnd; ++position) {
            draw_browser_row(context, projection,
                             projection.visible[static_cast<std::size_t>(position)], height);
        }
    }
    apply_browser_selection_requests(context, projection, *ImGui::EndMultiSelect(), resources);
    ImGui::PopID();
    auto& draw = *ImGui::GetWindowDrawList();
    finish_browser_table(projection, resources);
    draw_hover_row(draw, context.frame.interaction.hover);
}

namespace {
void draw_resource_projection(BrowserPanelContext& context)
{
    auto& state = context.frame.hierarchy.browser;
    const bool compact = ImGui::GetContentRegionAvail().x < 24 * ImGui::GetFontSize();
    if (ImGui::RadioButton(compact ? "Tree" : "Mesh Tree", !state.primitive_list_selected))
        state.primitive_list_selected = false;
    tooltip("Mesh Tree: canonical mesh resources with their primitives.");
    ImGui::SameLine();
    if (ImGui::RadioButton(compact ? "List" : "Primitive List", state.primitive_list_selected))
        state.primitive_list_selected = true;
    tooltip("Primitive List: compare canonical primitives across meshes.");
    auto& projection = state.primitive_list_selected ? state.primitives : state.meshes;
    show_projection(context, projection, true, state.meshes_built && state.objects_built);
}
} // namespace
void draw_browser_tabs(BrowserPanelContext& context)
{
    auto& state = context.frame.hierarchy.browser;
    if (ImGui::BeginTabBar("##projections")) {
        const auto requested = state.requested_mesh_tab;
        if (ImGui::BeginTabItem("Objects", nullptr,
                                requested == false ? ImGuiTabItemFlags_SetSelected : 0)) {
            state.mesh_tab_selected = false;
            show_projection(context, state.objects, false, state.objects_built);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Meshes", nullptr,
                                requested == true ? ImGuiTabItemFlags_SetSelected : 0)) {
            state.mesh_tab_selected = true;
            if (state.retained_document) {
                draw_resource_projection(context);
            } else {
                ImGui::TextWrapped(
                    "Document resources are unavailable for this runtime-only Scene.");
            }
            ImGui::EndTabItem();
        }
        state.requested_mesh_tab.reset();
        ImGui::EndTabBar();
    }
}

namespace {
[[nodiscard]] bool projection_pending(const BrowserProjection& projection)
{
    return projection.dirty || projection.bulk_expansion.has_value() ||
           projection.phase != BrowserProjection::Phase::complete;
}

[[nodiscard]] bool browser_service_ready(const DocumentBrowserState& state)
{
    return state.build == DocumentBrowserState::Build::complete &&
           !projection_pending(state.objects) &&
           (!state.retained_document ||
            (!projection_pending(state.meshes) && !projection_pending(state.primitives))) &&
           state.visibility.phase == BrowserVisibilityCache::Phase::complete &&
           (!state.retained_document ||
            state.resource_visibility.phase == BrowserVisibilityCache::Phase::complete);
}

Result<void> advance_browser_views(DocumentBrowserState& state, Scene& scene,
                                   const Viewport& viewport, EntityId helper)
{
    auto advanced = advance_document_browser(state, scene, 128, helper);
    if (!advanced) {
        return advanced.error();
    }
    if (state.objects_built) {
        advance_browser_visibility(state, scene, 128);
        advance_browser_projection(state.objects, state, scene, 128);
    }
    if (state.meshes_built && state.objects_built) {
        advance_browser_resource_visibility(state, scene, viewport, 128);
        advance_browser_projection(state.meshes, state, scene, 128);
        advance_browser_projection(state.primitives, state, scene, 128);
    }
    return {};
}
bool complete_browser_service(const DocumentBrowserState& state)
{
    return browser_service_ready(state) && (!state.retained_document || state.inspection.ready) &&
           state.transforms.ready && !state.transforms.collecting;
}
} // namespace
Result<bool> service_document_browser(DocumentBrowserState& state, Scene& scene,
                                      const Viewport& viewport, const SelectionTool& selection,
                                      EntityId helper)
{
    if (state.service_frame == ImGui::GetFrameCount() && state.scene == scene.id())
        return browser_service_ready(state);
    const auto started = std::chrono::steady_clock::now();
    // A count cap also bounds a frame if clock resolution is coarse. Time
    // controls presentation scheduling only, never the resulting hierarchy.
    for (std::size_t chunk = 0; chunk < 64; ++chunk) {
        if (const auto advanced = advance_browser_views(state, scene, viewport, helper); !advanced)
            return advanced.error();
        advance_browser_inspection(state, scene, selection, 64);
        advance_browser_transforms(state.transforms, scene, selection, viewport, 32);
        state.service_frame = ImGui::GetFrameCount();
        if (complete_browser_service(state))
            return true;
        if (std::chrono::steady_clock::now() - started >= std::chrono::milliseconds{2}) {
            break;
        }
    }
    return false;
}
namespace {
BrowserContentState empty_content(const BrowserPanelContext& context)
{
    if (context.commands.capabilities().model_busy)
        return BrowserContentState::loading;
    if (!context.frame.hierarchy.browser.objects_built)
        return BrowserContentState::indexing;
    return context.frame.notifications.load_failure ? BrowserContentState::failed
                                                    : BrowserContentState::empty;
}
} // namespace

void build_document_browser(ViewerFrameContext& frame, SceneSession& scene, Viewport& viewport,
                            ToolCoordinator& tools, ViewerCommandDispatcher& commands)
{
    auto& state = frame.hierarchy.browser;
    if (frame.browser_observation)
        *frame.browser_observation = {};
    BrowserPanelContext context{frame, scene, viewport, tools, commands};
    const auto advanced =
        service_document_browser(state, *scene.scene, viewport, tools.selection(), scene.camera);
    if (!advanced) {
        if (frame.browser_observation)
            frame.browser_observation->content = BrowserContentState::failed;
        state.error = advanced.error();
        ImGui::TextWrapped("Document hierarchy unavailable: %s", advanced.error().message());
        return;
    }
    if (state.retained_document && !state.index.ready()) {
        draw_browser_empty(context, BrowserContentState::indexing);
        return;
    }
    if (!state.retained_document && state.runtime_object_count == 0) {
        draw_browser_empty(context, empty_content(context));
        return;
    }
    advance_reveal(context);
    draw_browser_tabs(context);
}
} // namespace elf3d::viewer
