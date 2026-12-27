#include "viewer_browser_presentation.h"
#include "viewer_document_browser.hpp"

#include <algorithm>
#include <charconv>
#include <optional>
#include <ostream>
#include <string>

namespace elf3d::viewer {
namespace {
template <class State> auto& projection_at(State& state, std::size_t index)
{
    return index == 0 ? state.objects : index == 1 ? state.meshes : state.primitives;
}
[[nodiscard]] std::string encode_search(std::string_view value)
{
    constexpr std::string_view hex = "0123456789ABCDEF";
    std::string result;
    for (const char character : value) {
        const auto byte = static_cast<unsigned char>(character);
        if (byte <= 32 || byte == '%' || byte == '=' || byte == 127) {
            result += '%';
            result += hex[byte >> 4];
            result += hex[byte & 15];
        } else
            result += character;
    }
    return result;
}
[[nodiscard]] int hex_value(char value)
{
    if (value >= '0' && value <= '9')
        return value - '0';
    if (value >= 'A' && value <= 'F')
        return value - 'A' + 10;
    if (value >= 'a' && value <= 'f')
        return value - 'a' + 10;
    return -1;
}
[[nodiscard]] bool decode_search(std::string_view value, std::array<char, 256>& output)
{
    output = {};
    std::size_t length = 0;
    while (!value.empty()) {
        unsigned byte = static_cast<unsigned char>(value.front());
        value.remove_prefix(1);
        if (byte == '%') {
            if (value.size() < 2)
                return false;
            const int high = hex_value(value[0]), low = hex_value(value[1]);
            if (high < 0 || low < 0)
                return false;
            byte = static_cast<unsigned>(high * 16 + low);
            value.remove_prefix(2);
        }
        if (byte < 32 || byte == 127 || length + 1 >= output.size())
            return false;
        output[length++] = static_cast<char>(byte);
    }
    return true;
}
[[nodiscard]] std::optional<unsigned> unsigned_value(std::string_view value)
{
    unsigned parsed = 0;
    const auto result = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (result.ec != std::errc{} || result.ptr != value.data() + value.size())
        return {};
    return parsed;
}
[[nodiscard]] bool valid_sort(unsigned value, unsigned index)
{
    if (index == 0)
        return value == 0;
    if (index == 1)
        return value <= 4 || value == static_cast<unsigned>(BrowserSort::primitives);
    return value <= 5 || value == static_cast<unsigned>(BrowserSort::mesh);
}
[[nodiscard]] bool valid_fields(const std::array<unsigned, 5>& fields, unsigned index)
{
    constexpr std::array maximum_columns{3U, 63U, 127U};
    if (fields[1] > 2 || !valid_sort(fields[2], index) || fields[3] > 1 ||
        fields[4] > maximum_columns[index])
        return false;
    if (fields[4] != 0 && (fields[4] & 3U) != 3U)
        return false;
    if (index == 0)
        return fields[0] == 0 || (fields[0] >= 3 && fields[0] <= 5);
    return fields[0] <= 2;
}
void read_projection(BrowserPresentationPreferences& preferences, std::string_view line)
{
    const auto separator = line.find('=');
    if (separator == std::string_view::npos)
        return;
    const auto index = unsigned_value(line.substr(0, separator));
    if (!index || *index >= preferences.projections.size())
        return;
    line.remove_prefix(separator + 1);
    std::array<unsigned, 5> fields{};
    for (auto& field : fields) {
        const auto space = line.find(' ');
        if (space == std::string_view::npos)
            return;
        const auto value = unsigned_value(line.substr(0, space));
        if (!value)
            return;
        field = *value;
        line.remove_prefix(space + 1);
    }
    if (!valid_fields(fields, *index))
        return;
    BrowserProjectionPreferences candidate;
    if (!decode_search(line, candidate.search))
        return;
    candidate.filter = static_cast<BrowserFilter>(fields[0]);
    candidate.visibility = static_cast<BrowserVisibilityFilter>(fields[1]);
    candidate.sort = *index == 0 ? BrowserSort::source : static_cast<BrowserSort>(fields[2]);
    candidate.descending = fields[3] != 0;
    candidate.columns = fields[4];
    preferences.projections[*index] = candidate;
}
} // namespace
BrowserPresentationPreferences capture_browser_preferences(const DocumentBrowserState& state)
{
    BrowserPresentationPreferences result;
    result.active = state.mesh_tab_selected ? (state.primitive_list_selected ? 2 : 1) : 0;
    for (std::size_t index = 0; index < result.projections.size(); ++index) {
        const auto& projection = projection_at(state, index);
        result.projections[index] = {
            projection.search, projection.filter,          projection.visibility_filter,
            projection.sort,   projection.sort_descending, projection.column_visibility};
    }
    return result;
}
void apply_browser_preferences(DocumentBrowserState& state,
                               const BrowserPresentationPreferences& preferences)
{
    state.mesh_tab_selected = preferences.active != 0;
    state.primitive_list_selected = preferences.active == 2;
    state.requested_mesh_tab = state.mesh_tab_selected;
    state.presentation_initialized = true;
    for (std::size_t index = 0; index < preferences.projections.size(); ++index) {
        auto& projection = projection_at(state, index);
        const auto& saved = preferences.projections[index];
        projection.search = saved.search;
        projection.filter = saved.filter;
        projection.visibility_filter = saved.visibility;
        projection.sort = saved.sort;
        projection.sort_descending = saved.descending;
        projection.column_visibility = saved.columns;
        projection.columns_applied = false;
        projection.dirty = true;
    }
}
void write_browser_preferences(std::ostream& output,
                               const BrowserPresentationPreferences& preferences)
{
    output << "browser_projection_v1=" << static_cast<unsigned>(preferences.active) << '\n';
    for (std::size_t index = 0; index < preferences.projections.size(); ++index) {
        const auto& value = preferences.projections[index];
        output << "browser_view_v1." << index << '=' << static_cast<unsigned>(value.filter) << ' '
               << static_cast<unsigned>(value.visibility) << ' '
               << static_cast<unsigned>(value.sort) << ' ' << value.descending << ' '
               << value.columns << ' ' << encode_search(value.search.data()) << '\n';
    }
}
bool read_browser_preference(BrowserPresentationPreferences& preferences, std::string_view line)
{
    constexpr std::string_view active = "browser_projection_v1=", view = "browser_view_v1.";
    if (line.starts_with(active)) {
        const auto value = unsigned_value(line.substr(active.size()));
        if (value && *value < 3)
            preferences.active = static_cast<std::uint8_t>(*value);
        return true;
    }
    if (!line.starts_with(view))
        return false;
    read_projection(preferences, line.substr(view.size()));
    return true;
}
} // namespace elf3d::viewer
