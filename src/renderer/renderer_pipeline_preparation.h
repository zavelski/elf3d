#pragma once

#include "renderer_scene_preparation.h"
#include <algorithm>
#include <array>
#include <graphics/draw_commands.h>
#include <graphics/pipeline_preparation.h>

namespace elf3d::renderer {
struct RenderRequest;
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
[[nodiscard]] std::size_t surface_pipeline_slot(const RenderRequest& request,
                                                ShaderPipelineKind kind,
                                                graphics::IndexedBatch& batch) noexcept;
struct PipelineResources {
    std::array<std::unique_ptr<graphics::GraphicsPipeline>, surface_pipeline_kinds.size()> ready;
    std::unique_ptr<graphics::GraphicsPipelinePreparation> pending;
    std::size_t active_slot = 0;
    bool failed = false;
    GraphicsPreparationFailure attempt;
    [[nodiscard]] Result<SceneResourceWork> advance(graphics::Device& device, std::size_t slot,
                                                    const GraphicsPreparationBudget& budget);
    [[nodiscard]] Result<SceneResourceWork>
    advance_auxiliary(graphics::Device& device, const GraphicsPreparationBudget& budget);
    [[nodiscard]] bool complete() const noexcept;
    [[nodiscard]] std::size_t next_slot() const noexcept;
    [[nodiscard]] Result<SceneResourceWork>
    advance_pending(const GraphicsPreparationBudget& budget);
    [[nodiscard]] Result<void> accept_pending();
    [[nodiscard]] bool needs_retirement() const noexcept;
    [[nodiscard]] Result<GraphicsRetirementStep>
    retire_unit(const graphics::ResourceRetirementBudget& budget);
};
} // namespace elf3d::renderer
