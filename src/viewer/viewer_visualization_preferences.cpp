#include "viewer_visualization.hpp"
#include "viewer_visualization_legacy.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <limits>
#include <locale>
#include <sstream>
#include <string>

namespace elf3d::viewer {
namespace {
constexpr std::array<std::string_view, 3> environment_preference_names{"gothic-palace", "studio",
                                                                       "interior"};
bool range(float value, float low, float high)
{
    return std::isfinite(value) && value >= low && value <= high;
}
bool valid_color(Color4 color)
{
    return range(color.red, 0, 1) && range(color.green, 0, 1) && range(color.blue, 0, 1) &&
           range(color.alpha, 0, 1);
}
bool read_color(std::istream& input, Color4& color)
{
    input >> color.red >> color.green >> color.blue >> color.alpha;
    return bool(input) && valid_color(color);
}
void write_color(std::ostream& output, Color4 color)
{
    output << color.red << ' ' << color.green << ' ' << color.blue << ' ' << color.alpha;
}
bool read_surface(std::istream& input, SurfaceStyleOptions& surface)
{
    unsigned color = 0, normals = 0;
    input >> color >> normals;
    if (color > static_cast<unsigned>(SurfaceColorSource::material) ||
        normals > static_cast<unsigned>(SurfaceNormals::face) || !read_color(input, surface.color))
        return false;
    input >> surface.camera_relative_light;
    surface.color_source = static_cast<SurfaceColorSource>(color);
    surface.normals = static_cast<SurfaceNormals>(normals);
    return bool(input);
}
bool read_lighting(std::istream& input, BasicLighting& lighting)
{
    auto& direction = lighting.direction;
    input >> direction.x >> direction.y >> direction.z;
    if (!read_color(input, lighting.color))
        return false;
    input >> lighting.ambient_intensity >> lighting.diffuse_intensity;
    const float length =
        direction.x * direction.x + direction.y * direction.y + direction.z * direction.z;
    return range(direction.x, -1, 1) && range(direction.y, -1, 1) && range(direction.z, -1, 1) &&
           range(length, 1e-8F, 3) && range(lighting.ambient_intensity, 0, 2) &&
           range(lighting.diffuse_intensity, 0, 10);
}
bool read_lightmap(std::istream& input, VisualizationSettings& settings)
{
    std::string mode;
    input >> mode >> settings.environment.lightmap_intensity >> settings.auto_baked_exposure >>
        settings.baked_exposure_ev;
    if (!input || !range(settings.environment.lightmap_intensity, 0, 4) ||
        !range(settings.baked_exposure_ev, -8, 8))
        return false;
    for (std::size_t index = 0; index < lightmap_mode_names.size(); ++index) {
        if (lightmap_mode_names[index] == mode) {
            settings.environment.lightmap_mode = static_cast<LightmapMode>(index);
            return true;
        }
    }
    return false;
}
bool read_environment(std::istream& input, EnvironmentLighting& environment)
{
    input >> environment.intensity >> environment.rotation_radians;
    return range(environment.intensity, 0, 8) &&
           range(environment.rotation_radians, -3.142F, 3.142F);
}
bool parse_environment_preset(const std::string& name, EnvironmentPreset& preset)
{
    // Previous profiles wrote "palace" even when users kept the former default.
    if (name == "palace") {
        preset = default_environment_preset;
        return true;
    }
    for (std::size_t index = 0; index < environment_preference_names.size(); ++index) {
        if (name == environment_preference_names[index]) {
            preset = static_cast<EnvironmentPreset>(index);
            return true;
        }
    }
    return false;
}
bool read_display(std::istream& input, DisplayTransform& display)
{
    unsigned mode = 0;
    input >> display.exposure_ev >> mode;
    if (!range(display.exposure_ev, -8, 8) ||
        mode > static_cast<unsigned>(ToneMappingMode::standard))
        return false;
    display.tone_mapping = static_cast<ToneMappingMode>(mode);
    return true;
}
bool read_background(std::istream& input, VisualizationSettings& settings)
{
    for (auto& channel : settings.background)
        input >> channel;
    input >> settings.custom_background;
    return std::all_of(settings.background.begin(), settings.background.end(),
                       [](float value) { return range(value, 0, 1); });
}
bool read_checker(std::istream& input, CheckerStyleOptions& checker)
{
    unsigned coordinates = 0;
    input >> coordinates >> checker.frequency >> checker.axes;
    if (coordinates > 2 || !range(checker.frequency, .01F, 4096))
        return false;
    checker.coordinates = static_cast<CheckerCoordinates>(coordinates);
    return read_color(input, checker.light) && read_color(input, checker.dark) &&
           read_color(input, checker.missing);
}
void write_checker(std::ostream& output, const CheckerStyleOptions& checker)
{
    output << static_cast<unsigned>(checker.coordinates) << ' ' << checker.frequency << ' '
           << checker.axes << ' ';
    write_color(output, checker.light);
    output << ' ';
    write_color(output, checker.dark);
    output << ' ';
    write_color(output, checker.missing);
    output << '\n';
}
bool read_wire(std::istream& input, VisualizationSettings& settings)
{
    auto& edge = settings.style.wireframe;
    input >> edge.enabled >> settings.edge_width_logical >> edge.opacity >> settings.custom_edge;
    return range(settings.edge_width_logical, .5F, 4.F) && range(edge.opacity, 0, 1) &&
           read_color(input, edge.color);
}
void write_wire(std::ostream& output, const VisualizationSettings& settings)
{
    const auto& edge = settings.style.wireframe;
    output << edge.enabled << ' ' << settings.edge_width_logical << ' ' << edge.opacity << ' '
           << settings.custom_edge << ' ';
    write_color(output, edge.color);
    output << '\n';
}
bool read_light_group(std::istream& input, std::string_view group, VisualizationSettings& settings)
{
    if (group == "lighting")
        return read_lighting(input, settings.lighting);
    if (group == "environment")
        return read_environment(input, settings.environment);
    if (group == "screen_space_ao") {
        input >> settings.environment.screen_space_ao_strength;
        return range(settings.environment.screen_space_ao_strength, 0, 1);
    }
    if (group == "environment_preset") {
        std::string name;
        input >> name;
        return parse_environment_preset(name, settings.environment_preset);
    }
    return false;
}
bool read_view_group(std::istream& input, std::string_view group, VisualizationSettings& settings)
{
    if (group == "density") {
        input >> settings.style.wireframe.density_fading;
        return bool(input);
    }
    if (group == "hidden_edges") {
        auto& edge = settings.style.wireframe;
        input >> edge.show_hidden_edges >> edge.hidden_opacity;
        return range(edge.hidden_opacity, 0, 1);
    }
    if (group == "wire")
        return read_wire(input, settings);
    if (group == "display" || group == "display_v3")
        return read_display(input, settings.display);
    if (group == "background")
        return read_background(input, settings);
    return read_light_group(input, group, settings);
}
bool read_group(std::istream& input, std::string_view group, VisualizationSettings& settings)
{
    if (group == "checker")
        return read_checker(input, settings.style.checker);
    if (group == "surface")
        return read_surface(input, settings.style.surface);
    if (group == "material") {
        auto& material = settings.style.material;
        input >> material.textures >> material.vertex_colors >> material.normal_mapping;
        return bool(input);
    }
    if (group == "orientation")
        return read_color(input, settings.style.orientation.front) &&
               read_color(input, settings.style.orientation.back);
    if (group == "normals") {
        unsigned space = 0;
        input >> space >> settings.show_legend;
        if (space > 1)
            return false;
        settings.style.normal_space = static_cast<NormalSpace>(space);
        return bool(input);
    }
    return read_view_group(input, group, settings);
}

void write_settings(std::ostream& output, std::string_view id,
                    const VisualizationSettings& settings)
{
    const std::string prefix = "visualization_v2." + std::string{id} + ".";
    output << prefix << "wire=";
    write_wire(output, settings);
    output << prefix << "density=" << settings.style.wireframe.density_fading << '\n';
    output << prefix << "hidden_edges=" << settings.style.wireframe.show_hidden_edges << ' '
           << settings.style.wireframe.hidden_opacity << '\n';
    const auto& surface = settings.style.surface;
    output << prefix << "surface=" << static_cast<unsigned>(surface.color_source) << ' '
           << static_cast<unsigned>(surface.normals) << ' ';
    write_color(output, surface.color);
    output << ' ' << surface.camera_relative_light << '\n';
    const auto& material = settings.style.material;
    output << prefix << "material=" << material.textures << ' ' << material.vertex_colors << ' '
           << material.normal_mapping << '\n';
    output << prefix << "normals=" << static_cast<unsigned>(settings.style.normal_space) << ' '
           << settings.show_legend << '\n';
    output << prefix << "orientation=";
    write_color(output, settings.style.orientation.front);
    output << ' ';
    write_color(output, settings.style.orientation.back);
    output << '\n';
    output << prefix << "checker=";
    write_checker(output, settings.style.checker);
    const auto& lighting = settings.lighting;
    output << prefix << "lighting=" << lighting.direction.x << ' ' << lighting.direction.y << ' '
           << lighting.direction.z << ' ';
    write_color(output, lighting.color);
    output << ' ' << lighting.ambient_intensity << ' ' << lighting.diffuse_intensity << '\n';
    output << prefix << "environment=" << settings.environment.intensity << ' '
           << settings.environment.rotation_radians << '\n';
    if (id == "pbr") {
        const auto mode = static_cast<std::size_t>(settings.environment.lightmap_mode);
        output << prefix << "lightmap=" << lightmap_mode_names[mode] << ' '
               << settings.environment.lightmap_intensity << ' ' << settings.auto_baked_exposure
               << ' ' << settings.baked_exposure_ev << '\n';
    }
    output << prefix << "screen_space_ao=" << settings.environment.screen_space_ao_strength << '\n';
    output << prefix << "environment_preset="
           << environment_preference_names[static_cast<std::size_t>(settings.environment_preset)]
           << '\n';
    output << prefix << "display_v3=" << settings.display.exposure_ev << ' '
           << static_cast<unsigned>(settings.display.tone_mapping) << '\n';
    output << prefix << "background=";
    for (const auto channel : settings.background)
        output << channel << ' ';
    output << settings.custom_background << '\n';
}
void read_choice(VisualizationState& state, std::string_view id, bool active)
{
    for (std::size_t index = 0; index < visualization_catalog.size(); ++index)
        if (id == visualization_catalog[index].id) {
            const auto preset = static_cast<VisualizationPreset>(index);
            if (active)
                state.select(preset);
            else if (visualization_slot(preset) != visualization_slot(state.active))
                state.remember(preset);
            return;
        }
}
bool read_preset_group(std::istream& input, VisualizationPreset preset, std::string_view group,
                       VisualizationSettings& candidate)
{
    if (group == "lightmap")
        return preset == VisualizationPreset::pbr && read_lightmap(input, candidate);
    return read_group(input, group, candidate);
}
void read_record(VisualizationState& state, std::string_view line)
{
    const auto dot = line.find('.'), equal = line.find('=');
    if (dot == std::string_view::npos || equal == std::string_view::npos || dot >= equal)
        return;
    for (std::size_t index = 0; index < visualization_catalog.size(); ++index) {
        if (line.substr(0, dot) != visualization_catalog[index].id)
            continue;
        auto candidate = state.presets[index];
        std::istringstream values{std::string{line.substr(equal + 1)}};
        values.imbue(std::locale::classic());
        const auto group = line.substr(dot + 1, equal - dot - 1);
        const auto preset = static_cast<VisualizationPreset>(index);
        const bool valid = read_preset_group(values, preset, group, candidate);
        if (valid && values && (values >> std::ws).eof()) {
            if (group == "display")
                migrate_legacy_unlit_display(preset, candidate);
            state.presets[index] = candidate;
        }
    }
}
} // namespace
void write_visualization_preferences(std::ostream& output, const VisualizationState& state)
{
    // Local stream owns its numeric locale/precision; the enclosing preferences writer is
    // unchanged.
    std::ostringstream records;
    records.imbue(std::locale::classic());
    records << std::setprecision(std::numeric_limits<float>::max_digits10);
    records << "visualization_active_v2="
            << visualization_catalog[static_cast<std::size_t>(state.active)].id << '\n';
    for (const auto preset : state.modes()) {
        if (preset != state.active && state.alternate(preset) != preset)
            records << "visualization_variant="
                    << visualization_catalog[static_cast<std::size_t>(preset)].id << '\n';
    }
    records << "wireframe_solid_fill=" << state.wireframe_solid_fill << '\n';
    for (std::size_t index = 0; index < state.presets.size(); ++index)
        write_settings(records, visualization_catalog[index].id, state.presets[index]);
    output << records.str();
}
bool read_visualization_preference(VisualizationState& state, std::string_view line)
{
    constexpr std::string_view active = "visualization_active_v2=";
    constexpr std::string_view variant = "visualization_variant=";
    if (line.starts_with(variant)) {
        read_choice(state, line.substr(variant.size()), false);
        return true;
    }
    constexpr std::string_view record = "visualization_v2.";
    if (line == "wireframe_solid_fill=1" || line == "wireframe_solid_fill=0") {
        if (!is_wireframe(state.active))
            state.wireframe_solid_fill = line.back() == '1';
        return true;
    }
    if (line.starts_with(active)) {
        read_choice(state, line.substr(active.size()), true);
        return true;
    }
    if (!line.starts_with(record))
        return false;
    read_record(state, line.substr(record.size()));
    return true;
}
} // namespace elf3d::viewer
