#include "viewer_components.hpp"
#include "viewer_document_browser_ui.hpp"
#include "viewer_ui.hpp"
#include <algorithm>
#include <array>
#include <span>

namespace elf3d::viewer {
namespace {
struct ResourceColumn {
    const char* name;
    BrowserSort sort;
    float width;
};
constexpr std::array mesh_columns{ResourceColumn{"Primitives", BrowserSort::primitives, 7},
                                  ResourceColumn{"Unique Vertices", BrowserSort::vertices, 9},
                                  ResourceColumn{"Unique Triangles", BrowserSort::triangles, 10},
                                  ResourceColumn{"Active Instances", BrowserSort::instances, 10}};
constexpr std::array primitive_columns{
    ResourceColumn{"Mesh", BrowserSort::mesh, 10},
    ResourceColumn{"Material", BrowserSort::material, 10},
    ResourceColumn{"Unique Vertices", BrowserSort::vertices, 9},
    ResourceColumn{"Unique Triangles", BrowserSort::triangles, 10},
    ResourceColumn{"Active Instances", BrowserSort::instances, 10}};
std::span<const ResourceColumn> columns(const BrowserProjection& projection)
{
    return projection.primitive_list ? std::span<const ResourceColumn>{primitive_columns}
                                     : std::span<const ResourceColumn>{mesh_columns};
}
ImGuiTableColumnFlags sorting_flags(const BrowserProjection& projection, BrowserSort sort)
{
    if (projection.sort != sort)
        return 0;
    return ImGuiTableColumnFlags_DefaultSort |
           (projection.sort_descending ? ImGuiTableColumnFlags_PreferSortDescending : 0);
}
std::uint32_t column_mask(const BrowserProjection& projection, float width)
{
    if (projection.column_visibility)
        return projection.column_visibility;
    return width < 52 * ImGui::GetFontSize() ? 3U : (1U << (columns(projection).size() + 2)) - 1;
}
float inner_width(const BrowserProjection& projection, std::uint32_t mask)
{
    const float em = ImGui::GetFontSize();
    const float padding = 2 * ImGui::GetStyle().CellPadding.x + 1;
    float width = 12 * em + ImGui::GetFrameHeight() + 2 * padding;
    const auto optional = columns(projection);
    for (std::size_t index = 0; index < optional.size(); ++index)
        if (mask & (1U << (index + 2)))
            width += optional[index].width * em + padding;
    return std::max(width, ImGui::GetContentRegionAvail().x);
}
void setup_columns(const BrowserProjection& projection, std::uint32_t mask)
{
    const auto optional = columns(projection);
    for (std::size_t index = 0; index < optional.size(); ++index) {
        const auto& column = optional[index];
        const auto flags = ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize |
                           sorting_flags(projection, column.sort) |
                           ((mask & (1U << (index + 2))) ? 0 : ImGuiTableColumnFlags_DefaultHide);
        ImGui::TableSetupColumn(column.name, flags, column.width * ImGui::GetFontSize(),
                                static_cast<ImGuiID>(column.sort));
    }
}
void restore_columns(BrowserProjection& projection, std::uint32_t mask)
{
    if (projection.columns_applied)
        return;
    projection.columns_applied = true;
    projection.columns_restore_pending = true;
    for (int column = 2; column < ImGui::TableGetColumnCount(); ++column)
        ImGui::TableSetColumnEnabled(column, (mask & (1U << column)) != 0);
}
void read_sort(BrowserProjection& projection)
{
    auto* specs = ImGui::TableGetSortSpecs();
    if (!specs || !specs->SpecsDirty)
        return;
    const auto sort = specs->SpecsCount ? static_cast<BrowserSort>(specs->Specs[0].ColumnUserID)
                                        : BrowserSort::source;
    const bool descending =
        specs->SpecsCount && specs->Specs[0].SortDirection == ImGuiSortDirection_Descending;
    if (projection.sort != sort || projection.sort_descending != descending) {
        projection.sort = sort;
        projection.sort_descending = descending;
        projection.dirty = true;
    }
    specs->SpecsDirty = false;
}
void draw_headers(BrowserPanelContext& context, bool resources)
{
    ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
    ImGui::TableSetColumnIndex(0);
    ImGui::TableHeader("Name");
    if (auto* observation = context.frame.browser_observation) {
        observation->table = true;
        observation->name_header = ImGui::GetItemID();
        observation->name_column_width = ImGui::GetContentRegionAvail().x;
    }
    if (resources)
        tooltip(
            "Click to sort; click again for descending or source order. Right-click for columns.");
    ImGui::TableSetColumnIndex(1);
    ImGui::TableHeader("##visible");
    draw_browser_eye(BrowserVisibility::visible, BrowserVisibility::visible);
    tooltip("Visibility");
    for (int column = 2; column < ImGui::TableGetColumnCount(); ++column)
        if (ImGui::TableSetColumnIndex(column))
            ImGui::TableHeader(ImGui::TableGetColumnName(column));
}
MeshId resource_mesh(const DocumentBrowserState& state, const BrowserRow& row)
{
    return row.kind == BrowserRowKind::mesh
               ? browser_row_id<MeshId>(row)
               : state.index.primitive(browser_row_id<PrimitiveId>(row)).value().mesh;
}
std::string_view material_name(const DocumentBrowserState& state, const BrowserRow& row)
{
    if (row.material_count > 1)
        return "Mixed Materials";
    const auto found =
        row.material ? state.material_names.find(*row.material) : state.material_names.end();
    return found == state.material_names.end() || found->second.empty() ? "Unnamed Material"
                                                                        : found->second;
}
void count_column(int column, std::uint64_t value)
{
    if (ImGui::TableSetColumnIndex(column))
        ImGui::Text("%llu", static_cast<unsigned long long>(value));
}
void setup_table_columns(BrowserProjection& projection, bool resources, std::uint32_t mask)
{
    const auto name_sort =
        resources ? sorting_flags(projection, BrowserSort::name) : ImGuiTableColumnFlags_NoSort;
    ImGui::TableSetupColumn(
        "Name", ImGuiTableColumnFlags_WidthStretch | ImGuiTableColumnFlags_NoHide | name_sort, 1,
        static_cast<ImGuiID>(BrowserSort::name));
    ImGui::TableSetupColumn("##visible",
                            ImGuiTableColumnFlags_WidthFixed | ImGuiTableColumnFlags_NoResize |
                                ImGuiTableColumnFlags_NoHide | ImGuiTableColumnFlags_NoSort,
                            ImGui::GetFrameHeight());
    if (resources) {
        setup_columns(projection, mask);
        restore_columns(projection, mask);
    }
}
} // namespace
bool begin_browser_table(BrowserPanelContext& context, BrowserProjection& projection,
                         bool resources)
{
    auto flags = ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
                 ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_ScrollY |
                 ImGuiTableFlags_SizingStretchProp;
    const auto mask = resources ? column_mask(projection, ImGui::GetContentRegionAvail().x) : 3U;
    if (resources)
        flags |= ImGuiTableFlags_ScrollX | ImGuiTableFlags_Hideable | ImGuiTableFlags_Sortable |
                 ImGuiTableFlags_SortTristate;
    const auto count = resources ? static_cast<int>(columns(projection).size()) + 2 : 2;
    if (!ImGui::BeginTable(resources ? "##resources-v3" : "##browser-table-v2", count, flags,
                           {0, 0}, resources ? inner_width(projection, mask) : 0))
        return false;
    setup_table_columns(projection, resources, mask);
    ImGui::TableSetupScrollFreeze(resources ? 2 : 0, 1);
    draw_headers(context, resources);
    if (resources)
        read_sort(projection);
    return true;
}
void finish_browser_table(BrowserProjection& projection, bool resources)
{
    if (resources && !projection.columns_restore_pending) {
        std::uint32_t mask = 0;
        for (int column = 0; column < ImGui::TableGetColumnCount(); ++column)
            if (ImGui::TableGetColumnFlags(column) & ImGuiTableColumnFlags_IsEnabled)
                mask |= 1U << column;
        projection.column_visibility = mask;
    }
    projection.columns_restore_pending = false;
    ImGui::EndTable();
}
void draw_browser_resource_columns(BrowserPanelContext& context,
                                   const BrowserProjection& projection, const BrowserRow& row)
{
    if (row.kind != BrowserRowKind::mesh && row.kind != BrowserRowKind::primitive)
        return;
    const auto& state = context.frame.hierarchy.browser;
    const auto mesh = resource_mesh(state, row);
    if (projection.primitive_list) {
        if (ImGui::TableSetColumnIndex(2))
            browser_text(state.index.mesh(mesh).value().name);
        if (ImGui::TableSetColumnIndex(3))
            browser_text(material_name(state, row));
    } else {
        count_column(2, row.primitives);
    }
    const int first = projection.primitive_list ? 4 : 3;
    count_column(first, row.vertices);
    count_column(first + 1, row.triangles);
    const auto found = state.active_mesh_users.find(mesh);
    count_column(first + 2, found == state.active_mesh_users.end() ? 0 : found->second);
}
} // namespace elf3d::viewer
