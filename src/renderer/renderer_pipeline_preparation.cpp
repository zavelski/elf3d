#include "renderer_pipeline_preparation.h"
#include "renderer_detail.h"
#include <renderer/renderer.h>

#include <algorithm>
#include <span>
#include <string>

namespace elf3d::renderer {
namespace {
[[nodiscard]] ShaderPipelineKind occlusion_variant(ShaderPipelineKind kind) noexcept
{
    switch (kind) {
    case ShaderPipelineKind::core:
        return ShaderPipelineKind::core_ao;
    case ShaderPipelineKind::extended:
        return ShaderPipelineKind::extended_ao;
    case ShaderPipelineKind::core_edges:
        return ShaderPipelineKind::core_edges_ao;
    default:
        return ShaderPipelineKind::extended_edges_ao;
    }
}

[[nodiscard]] bool uses_occlusion(const RenderRequest& request,
                                  std::span<const graphics::DrawIndexedDescription> prefix) noexcept
{
    const auto& lighting = request.environment_lighting;
    if (request.options.shading_mode != RenderShadingMode::standard ||
        lighting.screen_space_ao_strength <= 0 ||
        (lighting.intensity <= 0 && request.lighting.ambient_intensity <= 0))
        return false;
    return std::any_of(prefix.begin(), prefix.end(),
                       [](const auto& draw) { return !draw.unlit && !draw.lightmap_intensity; });
}

Error family_error(ShaderPipelineKind kind, const Error& error)
{
    constexpr std::array names{"Core material",
                               "Extended material",
                               "Picking",
                               "Overlay",
                               "Display resolve",
                               "Inspection",
                               "Inspection + edges",
                               "Core material + edges",
                               "Extended material + edges",
                               "Core material + AO",
                               "Extended material + AO",
                               "Core material + edges + AO",
                               "Extended material + edges + AO",
                               "Ambient occlusion"};
    const auto index = static_cast<std::size_t>(kind);
    const auto name = index < names.size() ? names[index] : "Unknown shader";
    return {error.code(), std::string{name} + ": " + error.message()};
}
[[nodiscard]] bool uses_triangle_edges(ShaderPipelineKind kind) noexcept
{
    return kind == ShaderPipelineKind::inspection_edges || kind == ShaderPipelineKind::core_edges ||
           kind == ShaderPipelineKind::extended_edges ||
           kind == ShaderPipelineKind::core_edges_ao ||
           kind == ShaderPipelineKind::extended_edges_ao;
}
[[nodiscard]] bool uses_core_materials(ShaderPipelineKind kind) noexcept
{
    return kind == ShaderPipelineKind::core || kind == ShaderPipelineKind::core_edges ||
           kind == ShaderPipelineKind::core_ao || kind == ShaderPipelineKind::core_edges_ao;
}
[[nodiscard]] bool uses_occlusion_outputs(ShaderPipelineKind kind) noexcept
{
    return kind == ShaderPipelineKind::core_ao || kind == ShaderPipelineKind::extended_ao ||
           kind == ShaderPipelineKind::core_edges_ao ||
           kind == ShaderPipelineKind::extended_edges_ao;
}
[[nodiscard]] Result<std::unique_ptr<graphics::GraphicsPipelinePreparation>>
begin_pipeline(graphics::Device& device, std::size_t slot)
{
    const auto kind = surface_pipeline_kinds[slot];
    const bool edges = uses_triangle_edges(kind);
    std::string core_source;
    std::string_view fragment = main_fragment_shader_source();
    if (kind == ShaderPipelineKind::inspection || kind == ShaderPipelineKind::inspection_edges) {
        core_source = inspection_fragment_shader_source();
        fragment = core_source;
    }
    if (uses_core_materials(kind)) {
        core_source = fragment;
        core_source.insert(core_source.find('\n') + 1, "#define ELF3D_EXTENDED_MATERIALS 0\n");
        fragment = core_source;
    }
    if (uses_occlusion_outputs(kind)) {
        if (core_source.empty())
            core_source = fragment;
        core_source.insert(core_source.find('\n') + 1, "#define ELF3D_SCREEN_SPACE_AO 1\n");
        fragment = core_source;
    }
    if (edges) {
        core_source = triangle_edge_fragment_source(std::string{fragment});
        fragment = core_source;
    }
    return device.begin_graphics_pipeline(
        {main_vertex_shader_source(), fragment,
         graphics::VertexLayout::
             position_normal_float3_texcoord2_float2_color_float4_tangent_float4,
         kind, edges ? triangle_geometry_shader_source() : std::string_view{}});
}
[[nodiscard]] GraphicsPreparationPhase phase_of(graphics::PipelinePreparationPhase phase) noexcept
{
    using Phase = graphics::PipelinePreparationPhase;
    if (phase == Phase::vertex_compile)
        return GraphicsPreparationPhase::shader_vertex_compile;
    if (phase == Phase::geometry_compile)
        return GraphicsPreparationPhase::shader_geometry_compile;
    if (phase == Phase::fragment_compile)
        return GraphicsPreparationPhase::shader_fragment_compile;
    if (phase == Phase::link)
        return GraphicsPreparationPhase::shader_link;
    if (phase == Phase::uniforms || phase == Phase::samplers)
        return GraphicsPreparationPhase::shader_bindings;
    return GraphicsPreparationPhase::shader_setup;
}
} // namespace

std::size_t surface_pipeline_slot(const RenderRequest& request, ShaderPipelineKind kind,
                                  graphics::IndexedBatch& batch) noexcept
{
    const auto draws = batch.descriptions;
    const auto optical = std::find_if(draws.begin(), draws.end(),
                                      [](const auto& draw) { return draw.optical_queue; });
    const auto prefix = draws.first(static_cast<std::size_t>(optical - draws.begin()));
    const bool ao = uses_occlusion(request, prefix);
    if (ao) {
        batch.opaque_count = prefix.size();
        batch.occlusion_strength = request.environment_lighting.screen_space_ao_strength;
    }
    return pipeline_slot(ao ? occlusion_variant(kind) : kind);
}

Result<SceneResourceWork> PipelineResources::advance(graphics::Device& device, std::size_t slot,
                                                     const GraphicsPreparationBudget& budget)
{
    if (slot >= ready.size())
        return Error{ErrorCode::invalid_argument, "Unsupported surface shader slot"};
    const auto kind = surface_pipeline_kinds[slot];
    SceneResourceWork work;
    work.shared_resource = true;
    work.shader_pipeline = kind;
    work.phase = GraphicsPreparationPhase::shader_setup;
    work.shader_step = ShaderPreparationPhase::factory;
    attempt = {};
    attempt.phase = work.phase;
    attempt.shader_pipeline = kind;
    attempt.shader_step = work.shader_step;
    if (ready[slot]) {
        work.progressed = true;
        return work;
    }
    if (failed)
        return Error{ErrorCode::invalid_argument, "Failed shader preparation requires retirement"};
    if (!pending) {
        if (budget.driver_calls < 1)
            return work;
        attempt.driver_call_limit = 1;
        auto created = begin_pipeline(device, slot);
        if (!created)
            return family_error(kind, created.error());
        pending = std::move(created).value();
        active_slot = slot;
        work.driver_calls = static_cast<std::uint32_t>(pending->driver_calls());
        work.progressed = true;
        return work;
    }
    return advance_pending(budget);
}
Result<SceneResourceWork>
PipelineResources::advance_pending(const GraphicsPreparationBudget& budget)
{
    SceneResourceWork work;
    work.shared_resource = true;
    const auto next = pending->request();
    if (!next)
        return next.error();
    work.shader_pipeline = surface_pipeline_kinds[active_slot];
    work.phase = phase_of(next.value().phase);
    work.shader_step = next.value().phase;
    if (next.value().driver_call_limit > budget.driver_calls)
        return work;
    attempt.phase = work.phase;
    attempt.shader_pipeline = work.shader_pipeline;
    attempt.shader_step = work.shader_step;
    attempt.driver_call_limit = next.value().driver_call_limit;
    auto step = pending->advance();
    if (!step) {
        failed = true;
        return family_error(surface_pipeline_kinds[active_slot], step.error());
    }
    work.driver_calls = step.value().driver_calls;
    work.progressed = true;
    if (step.value().ready) {
        const auto accepted = accept_pending();
        if (!accepted)
            return accepted.error();
    }
    return work;
}
Result<void> PipelineResources::accept_pending()
{
    auto pipeline = pending->take_pipeline();
    if (!pipeline) {
        failed = true;
        return pipeline.error();
    }
    ready[active_slot] = std::move(pipeline).value();
    pending.reset();
    return {};
}
Result<SceneResourceWork>
PipelineResources::advance_auxiliary(graphics::Device& device,
                                     const GraphicsPreparationBudget& budget)
{
    const auto status = device.auxiliary_graphics_status();
    SceneResourceWork work;
    work.shared_resource = true;
    work.phase = GraphicsPreparationPhase::shader_setup;
    work.shader_step = ShaderPreparationPhase::factory;
    if (status.complete()) {
        work.progressed = true;
        return work;
    }
    const auto kind = status.preparing                ? *status.preparing
                      : !status.picking_ready         ? ShaderPipelineKind::picking
                      : !status.overlay_ready         ? ShaderPipelineKind::overlay
                      : !status.display_resolve_ready ? ShaderPipelineKind::display_resolve
                                                      : ShaderPipelineKind::ambient_occlusion;
    work.shader_pipeline = kind;
    attempt = {};
    attempt.phase = work.phase;
    attempt.shader_pipeline = kind;
    attempt.shader_step = work.shader_step;
    const auto request = device.request_auxiliary_graphics(kind);
    if (!request)
        return request.error();
    work.phase = phase_of(request.value().phase);
    work.shader_step = request.value().phase;
    if (request.value().driver_call_limit > budget.driver_calls)
        return work;
    attempt.phase = work.phase;
    attempt.shader_step = work.shader_step;
    attempt.driver_call_limit = request.value().driver_call_limit;
    const auto step = device.advance_auxiliary_graphics(kind);
    if (!step)
        return step.error();
    work.driver_calls = step.value().driver_calls;
    work.progressed = true;
    return work;
}
bool PipelineResources::complete() const noexcept
{
    return std::all_of(ready.begin(), ready.end(),
                       [](const auto& pipeline) { return bool(pipeline); });
}
std::size_t PipelineResources::next_slot() const noexcept
{
    for (std::size_t slot = 0; slot < ready.size(); ++slot)
        if (!ready[slot])
            return slot;
    return 0;
}
bool PipelineResources::needs_retirement() const noexcept
{
    return failed && bool(pending);
}
Result<GraphicsRetirementStep>
PipelineResources::retire_unit(const graphics::ResourceRetirementBudget& budget)
{
    GraphicsRetirementStep step;
    step.phase = GraphicsRetirementPhase::shader_object;
    if (!needs_retirement())
        return step;
    const auto retired = pending->advance_retirement(budget);
    if (!retired)
        return retired.error();
    step.driver_calls = retired.value().driver_calls;
    step.deleted_objects = retired.value().deleted_objects;
    step.progressed = retired.value().progressed || retired.value().complete;
    if (retired.value().complete) {
        pending.reset();
        failed = false;
    }
    return step;
}
} // namespace elf3d::renderer
