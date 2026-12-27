#include "viewer_visualization_legacy.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <optional>

namespace elf3d::viewer {
namespace {
// Fixed v1 wire layout: surface 0..9; edges 10..19; diagnostics 20..43;
// light 44..52; environment 53..54; display 55..56; background/flags 57..63.
using LegacyFields = std::array<float, 64>;
bool range(float value, float low, float high)
{
    return std::isfinite(value) && value >= low && value <= high;
}
bool ordinal(float value, unsigned maximum)
{
    return range(value, 0, static_cast<float>(maximum)) && std::floor(value) == value;
}
std::optional<float> number(std::string_view token)
{
    float value = 0;
    const auto parsed = std::from_chars(token.data(), token.data() + token.size(), value);
    if (parsed.ec != std::errc{} || parsed.ptr != token.data() + token.size() ||
        !std::isfinite(value))
        return {};
    return value;
}
void trim_spaces(std::string_view& text)
{
    while (text.starts_with(' '))
        text.remove_prefix(1);
}
std::optional<LegacyFields> decode_fields(std::string_view text)
{
    if (text.size() > 4096)
        return {};
    LegacyFields fields;
    for (auto& value : fields) {
        trim_spaces(text);
        const auto end = text.find(' ');
        const auto parsed = number(text.substr(0, end));
        if (!parsed)
            return {};
        value = *parsed;
        text = end == std::string_view::npos ? std::string_view{} : text.substr(end + 1);
    }
    trim_spaces(text);
    return text.empty() ? std::optional<LegacyFields>{fields} : std::nullopt;
}
bool valid_colors_flags(const LegacyFields& fields)
{
    for (const auto first : {2U, 11U, 23U, 27U, 31U, 35U, 39U, 47U, 57U})
        for (unsigned channel = 0; channel < 4; ++channel)
            if (!range(fields[first + channel], 0, 1))
                return false;
    for (const auto index : {6U, 7U, 8U, 9U, 10U, 17U, 18U, 43U, 61U, 62U, 63U})
        if (!ordinal(fields[index], 1))
            return false;
    return true;
}
bool valid_geometry_fields(const LegacyFields& fields)
{
    return ordinal(fields[0], 4) && ordinal(fields[1], 1) && ordinal(fields[20], 1) &&
           ordinal(fields[21], 2) && range(fields[15], .5F, 4) && range(fields[16], 0, 1) &&
           range(fields[19], 0, 1) && range(fields[22], .01F, 4096);
}
bool valid_light_fields(const LegacyFields& fields)
{
    const float length =
        fields[44] * fields[44] + fields[45] * fields[45] + fields[46] * fields[46];
    return range(length, .000001F, 1e6F) && range(fields[51], 0, 2) && range(fields[52], 0, 10) &&
           range(fields[53], 0, 8) && range(fields[55], -8, 8) && ordinal(fields[56], 2);
}
std::optional<VisualizationPreset> legacy_preset(std::string_view text)
{
    constexpr std::array<std::string_view, 9> names{"pbr",     "textured",         "unlit",
                                                    "solid",   "solid_wireframe",  "wireframe",
                                                    "normals", "face_orientation", "uv_checker"};
    unsigned index = 0;
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), index);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() ||
        index >= names.size())
        return {};
    for (std::size_t slot = 0; slot < visualization_catalog.size(); ++slot)
        if (visualization_catalog[slot].id == names[index])
            return static_cast<VisualizationPreset>(slot);
    return {};
}
Color4 color(const LegacyFields& fields, std::size_t index)
{
    return {fields[index], fields[index + 1], fields[index + 2], fields[index + 3]};
}
void copy_surface(const LegacyFields& fields, VisualizationSettings& settings)
{
    auto& surface = settings.style.surface;
    surface.color_source = static_cast<SurfaceColorSource>(static_cast<unsigned>(fields[0]));
    surface.normals = static_cast<SurfaceNormals>(static_cast<unsigned>(fields[1]));
    surface.color = color(fields, 2);
    settings.style.material = {fields[6] != 0, fields[7] != 0, fields[8] != 0};
    surface.camera_relative_light = fields[9] != 0;
    settings.style.wireframe = {fields[10] != 0, color(fields, 11), 1.25F, fields[16]};
    settings.style.wireframe.density_fading = fields[17] != 0;
    settings.style.wireframe.show_hidden_edges = fields[18] != 0;
    settings.style.wireframe.hidden_opacity = fields[19];
    settings.edge_width_logical = fields[15];
    settings.custom_edge = fields[61] != 0;
}
void copy_lighting(const LegacyFields& fields, VisualizationSettings& settings)
{
    auto& lighting = settings.lighting;
    const float scale =
        std::max({1.F, std::abs(fields[44]), std::abs(fields[45]), std::abs(fields[46])});
    lighting.direction = {fields[44] / scale, fields[45] / scale, fields[46] / scale};
    lighting.color = color(fields, 47);
    lighting.ambient_intensity = fields[51];
    lighting.diffuse_intensity = fields[52];
    settings.environment = {fields[53], std::remainder(fields[54], 6.28318530718F)};
    settings.display = {fields[55],
                        static_cast<ToneMappingMode>(static_cast<unsigned>(fields[56]))};
    for (std::size_t channel = 0; channel < 4; ++channel)
        settings.background[channel] = fields[57 + channel];
    settings.custom_background = fields[62] != 0;
}
void copy_diagnostics(const LegacyFields& fields, VisualizationSettings& settings)
{
    settings.style.normal_space = static_cast<NormalSpace>(static_cast<unsigned>(fields[20]));
    settings.style.orientation = {color(fields, 35), color(fields, 39)};
    settings.show_legend = fields[63] != 0;
    settings.style.checker = {static_cast<CheckerCoordinates>(static_cast<unsigned>(fields[21])),
                              fields[22],
                              color(fields, 23),
                              color(fields, 27),
                              color(fields, 31),
                              fields[43] != 0};
}
void read_record(VisualizationState& state, std::string_view text)
{
    const auto separator = text.find('=');
    if (separator == std::string_view::npos)
        return;
    const auto preset = legacy_preset(text.substr(0, separator));
    const auto fields = decode_fields(text.substr(separator + 1));
    if (!preset || !fields)
        return;
    if (!valid_colors_flags(*fields) || !valid_geometry_fields(*fields) ||
        !valid_light_fields(*fields))
        return;
    const auto index = static_cast<std::size_t>(*preset);
    auto settings = state.presets[index];
    copy_surface(*fields, settings);
    copy_lighting(*fields, settings);
    copy_diagnostics(*fields, settings);
    migrate_legacy_unlit_display(*preset, settings);
    state.presets[index] = settings;
}
} // namespace
void migrate_legacy_unlit_display(VisualizationPreset preset,
                                  VisualizationSettings& settings) noexcept
{
    if (preset == VisualizationPreset::unlit && settings.display == DisplayTransform{})
        settings.display = {0, ToneMappingMode::none};
}
bool read_legacy_visualization_preference(VisualizationState& state, std::string_view line)
{
    if (line.ends_with('\r'))
        line.remove_suffix(1);
    constexpr std::string_view active = "visualization_v1=";
    constexpr std::string_view record = "visualization_preset_v1.";
    if (line.starts_with(active)) {
        if (const auto preset = legacy_preset(line.substr(active.size())))
            state.active = *preset;
        return true;
    }
    if (!line.starts_with(record))
        return false;
    read_record(state, line.substr(record.size()));
    return true;
}
} // namespace elf3d::viewer
