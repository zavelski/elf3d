#pragma once
#include <elf3d/elf3d.h>
#include <optional>
#include <string_view>
namespace elf3d::tools {
struct VisualizationBenchmarkOptions {
    unsigned preset = 0;
    float ao_strength = EnvironmentLighting{}.screen_space_ao_strength;
    bool edges = false, hidden = false, cycle = false, prepare_all = false;
    std::optional<bool> density;
};
struct VisualizationBenchmarkFrame {
    unsigned mode = 0;
    bool edges = false, hidden = false, density = false;
};
[[nodiscard]] bool parse_visualization_option(std::string_view name, std::string_view value,
                                              VisualizationBenchmarkOptions& options);
[[nodiscard]] Result<void>
apply_benchmark_visualization(Viewport& viewport, const VisualizationBenchmarkOptions& options,
                              std::uint64_t frame);
[[nodiscard]] Result<double> prepare_benchmark_graphics(Engine& engine, const Scene& scene);
[[nodiscard]] VisualizationBenchmarkFrame benchmark_visualization_frame(const Viewport& viewport);
} // namespace elf3d::tools
