#pragma once
#include "viewer_visualization.hpp"

namespace elf3d::viewer {
// Read-only compatibility with the frozen experiment's 64-field v1 records.
[[nodiscard]] bool read_legacy_visualization_preference(VisualizationState& state,
                                                        std::string_view line);
void migrate_legacy_unlit_display(VisualizationPreset preset,
                                  VisualizationSettings& settings) noexcept;
} // namespace elf3d::viewer
