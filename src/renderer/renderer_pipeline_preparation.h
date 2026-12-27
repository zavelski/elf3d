#pragma once

#include "renderer_scene_preparation.h"
#include <algorithm>
#include <array>
#include <graphics/pipeline_preparation.h>

namespace elf3d::renderer {
inline constexpr std::array surface_pipeline_kinds{
    ShaderPipelineKind::core,          ShaderPipelineKind::extended,
    ShaderPipelineKind::inspection,    ShaderPipelineKind::inspection_edges,
    ShaderPipelineKind::core_edges,    ShaderPipelineKind::extended_edges,
    ShaderPipelineKind::core_ao,       ShaderPipelineKind::extended_ao,
    ShaderPipelineKind::core_edges_ao, ShaderPipelineKind::extended_edges_ao};
[[nodiscard]] inline std::size_t pipeline_slot(ShaderPipelineKind kind) noexcept
{
    return static_cast<std::size_t>(
        std::find(surface_pipeline_kinds.begin(), surface_pipeline_kinds.end(), kind) -
        surface_pipeline_kinds.begin());
}
struct PipelineResources {
    std::array<std::unique_ptr<graphics::GraphicsPipeline>, surface_pipeline_kinds.size()> ready;
    std::unique_ptr<graphics::GraphicsPipelinePreparation> pending;
    ShaderPipelineKind active = ShaderPipelineKind::core;
    bool failed = false;
    GraphicsPreparationFailure attempt;
    [[nodiscard]] Result<SceneResourceWork> advance(graphics::Device& device,
                                                    ShaderPipelineKind kind,
                                                    const GraphicsPreparationBudget& budget);
    [[nodiscard]] Result<SceneResourceWork>
    advance_auxiliary(graphics::Device& device, const GraphicsPreparationBudget& budget);
    [[nodiscard]] bool complete() const noexcept;
    [[nodiscard]] ShaderPipelineKind next_kind() const noexcept;
    [[nodiscard]] Result<SceneResourceWork>
    advance_pending(const GraphicsPreparationBudget& budget);
    [[nodiscard]] Result<void> accept_pending();
    [[nodiscard]] bool needs_retirement() const noexcept;
    [[nodiscard]] Result<GraphicsRetirementStep>
    retire_unit(const graphics::ResourceRetirementBudget& budget);
};
} // namespace elf3d::renderer
