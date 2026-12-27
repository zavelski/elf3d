#include "renderer_cache.hpp"
#include "renderer_environment_preparation.h"
#include "renderer_pipeline_preparation.h"

#include <utility>

namespace elf3d::renderer {
namespace {
[[nodiscard]] bool failed_cleanup_complete(const std::unique_ptr<EnvironmentPreparation>& state)
{
    return state && state->failed && !state->needs_retirement();
}
void advance_shared_phase(SceneResourcePreparation& state, bool ready) noexcept
{
    if (!ready)
        return;
    if (state.phase == SceneResourcePhase::environment)
        state.phase = SceneResourcePhase::pipelines;
    else if (state.phase == SceneResourcePhase::pipelines)
        state.phase = SceneResourcePhase::auxiliary;
    else {
        state.phase = SceneResourcePhase::ready;
        state.status.state = GraphicsPreparationState::ready;
    }
}
} // namespace
std::size_t Renderer::environment_slot(EnvironmentPreset preset) noexcept
{
    return static_cast<std::size_t>(preset);
}
std::uint64_t Renderer::resident_environment_bytes() const noexcept
{
    std::uint64_t bytes = 0;
    for (const auto& slot : environments_) {
        if (slot.resources)
            bytes += slot.resources->resident_bytes;
    }
    return bytes;
}
Result<SceneResourceWork>
Renderer::advance_environment_resources(EnvironmentPreset preset,
                                        const GraphicsPreparationBudget& budget)
{
    auto& slot = environments_[environment_slot(preset)];
    SceneResourceWork ready;
    ready.phase = GraphicsPreparationPhase::environment_ready;
    ready.shared_resource = true;
    ready.progressed = true;
    if (slot.resources)
        return ready;
    if (!environment_source_)
        return Error{ErrorCode::graphics_shutdown,
                     "Renderer studio environment source is unavailable"};
    if (failed_cleanup_complete(slot.preparation))
        slot.preparation.reset();
    if (!slot.preparation)
        slot.preparation = std::make_unique<EnvironmentPreparation>();
    auto resource = environment_source_->bytes(preset);
    if (!resource) {
        slot.preparation->failed = true;
        return resource.error();
    }
    auto step = slot.preparation->advance(*device_, resource.value(), budget);
    if (!step) {
        cache_->preparation_attempt = slot.preparation->attempt;
        return step.error();
    }
    if (slot.preparation->phase != EnvironmentPreparation::Phase::ready)
        return step;
    slot.resources = slot.preparation->take_resources();
    slot.preparation.reset(); // every native owner has been moved
    return step;
}
Result<SceneResourceWork>
Renderer::advance_scene_environment(SceneResourcePreparation& state,
                                    const GraphicsPreparationBudget& budget)
{
    if (state.phase == SceneResourcePhase::environment) {
        auto& slot = environments_[environment_slot(default_environment_preset)];
        auto step = advance_environment_resources(default_environment_preset, budget);
        if (step)
            advance_shared_phase(state, bool(slot.resources));
        return step;
    }
    if (!pipelines_)
        pipelines_ = std::make_unique<PipelineResources>();
    if (state.phase == SceneResourcePhase::pipelines) {
        const auto kind = pipelines_->next_kind();
        auto step = pipelines_->advance(*device_, kind, budget);
        if (!step)
            cache_->preparation_attempt = pipelines_->attempt;
        if (step)
            advance_shared_phase(state, pipelines_->complete());
        return step;
    }
    auto step = pipelines_->advance_auxiliary(*device_, budget);
    if (!step)
        cache_->preparation_attempt = pipelines_->attempt;
    if (step)
        advance_shared_phase(state, device_->auxiliary_graphics_status().complete());
    return step;
}

Result<bool> Renderer::ensure_environment_resources(EnvironmentPreset preset)
{
    const auto& slot = environments_[environment_slot(preset)];
    if (slot.resources)
        return false;
    if (slot.preparation && slot.preparation->failed) {
        const auto cleaned = complete_retirement();
        if (!cleaned)
            return cleaned.error();
    }
    for (;;) {
        auto step = advance_environment_resources(preset, {});
        if (!step) {
            const auto error = step.error();
            const auto cleaned = complete_retirement();
            return cleaned ? Result<bool>{error} : Result<bool>{cleaned.error()};
        }
        if (slot.resources)
            return true;
        if (!step.value().progressed)
            return Error{ErrorCode::invalid_argument,
                         "Synchronous environment preparation did not advance"};
    }
}
} // namespace elf3d::renderer
