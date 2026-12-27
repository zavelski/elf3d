#include "visualization_benchmark.h"
#include <array>
#include <charconv>
#include <chrono>
#include <cmath>
namespace elf3d::tools {
namespace {
constexpr std::array<std::string_view, 9> names{"pbr",     "textured",         "unlit",
                                                "solid",   "solid_wireframe",  "wireframe",
                                                "normals", "face_orientation", "uv_checker"};
constexpr std::array modes{RenderShadingMode::standard,  RenderShadingMode::textured,
                           RenderShadingMode::unlit,     RenderShadingMode::solid,
                           RenderShadingMode::solid,     RenderShadingMode::wireframe,
                           RenderShadingMode::normals,   RenderShadingMode::face_orientation,
                           RenderShadingMode::uv_checker};
} // namespace
namespace {
bool parse_flags(std::string_view name, std::string_view value,
                 VisualizationBenchmarkOptions& options)
{
    if (value != "true" && value != "false")
        return false;
    const bool enabled = value == "true";
    if (name == "--edges")
        options.edges = enabled;
    else if (name == "--hidden-edges")
        options.hidden = enabled;
    else if (name == "--density-fading")
        options.density = enabled;
    else if (name == "--cycle-modes")
        options.cycle = enabled;
    else if (name == "--prepare-all")
        options.prepare_all = enabled;
    else
        return false;
    return true;
}
} // namespace
bool parse_visualization_option(std::string_view name, std::string_view value,
                                VisualizationBenchmarkOptions& options)
{
    if (name == "--ao") {
        float strength = 0;
        const auto end = value.data() + value.size();
        const auto result = std::from_chars(value.data(), end, strength);
        if (result.ec != std::errc{} || result.ptr != end || !std::isfinite(strength) ||
            strength < 0 || strength > 1)
            return false;
        options.ao_strength = strength;
        return true;
    }
    if (name == "--preset") {
        for (unsigned i = 0; i < names.size(); ++i)
            if (names[i] == value) {
                options.preset = i;
                return true;
            }
        return false;
    }
    return parse_flags(name, value, options);
}
Result<void> apply_benchmark_visualization(Viewport& viewport,
                                           const VisualizationBenchmarkOptions& options,
                                           std::uint64_t frame)
{
    const auto preset =
        options.cycle ? static_cast<unsigned>(frame % names.size()) : options.preset;
    viewport.set_render_shading_mode(modes[preset]);
    RenderStyleOptions style;
    style.wireframe.enabled = options.edges || preset == 4 || preset == 5;
    style.wireframe.show_hidden_edges = options.hidden;
    style.wireframe.density_fading = options.density.value_or(preset == 4);
    BasicLighting lighting;
    if (preset == 1 || preset == 3 || preset == 4) {
        lighting.direction = {-.4F, -.5F, -1};
        lighting.ambient_intensity = .35F;
        lighting.diffuse_intensity = .65F;
    }
    viewport.set_basic_lighting(lighting);
    auto environment = viewport.environment_lighting();
    environment.screen_space_ao_strength = options.ao_strength;
    viewport.set_environment_lighting(environment);
    viewport.set_display_transform(preset == 0 ? DisplayTransform{}
                                               : DisplayTransform{0, ToneMappingMode::none});
    return viewport.set_render_style(style);
}
Result<double> prepare_benchmark_graphics(Engine& engine, const Scene& scene)
{
    const auto begin = std::chrono::steady_clock::now();
    for (unsigned tick = 0; tick < 100000; ++tick) {
        const auto advanced = engine.advance_scene_graphics(scene);
        if (!advanced)
            return advanced.error();
        if (advanced.value().status.state == GraphicsPreparationState::ready)
            return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() -
                                                             begin)
                .count();
    }
    return Error{ErrorCode::invalid_argument, "Benchmark graphics preparation exceeded its bound"};
}
VisualizationBenchmarkFrame benchmark_visualization_frame(const Viewport& viewport)
{
    const auto style = viewport.render_style();
    const auto mode = viewport.render_shading_mode();
    return {static_cast<unsigned>(mode), style.wireframe.enabled,
            mode == RenderShadingMode::wireframe && style.wireframe.show_hidden_edges,
            style.wireframe.density_fading};
}
} // namespace elf3d::tools
