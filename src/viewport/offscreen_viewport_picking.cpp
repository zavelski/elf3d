#include <viewport/viewport.h>

#include <algorithm>
#include <clipping/clipping.h>
#include <cmath>
#include <cstdint>
#include <graphics/graphics.h>
#include <memory>
#include <optional>
#include <picking/picking.h>
#include <renderer/renderer.h>
#include <scene/scene.h>
#include <utility>

namespace elf3d::viewport {
namespace {

constexpr std::uint32_t picking_target_downsample = 2U;
constexpr std::uint32_t focus_depth_max_side = 256U;

[[nodiscard]] std::uint32_t picking_dimension(std::uint32_t dimension) noexcept
{
    if (dimension == 0U) {
        return 0U;
    }
    return dimension / picking_target_downsample +
           (dimension % picking_target_downsample == 0U ? 0U : 1U);
}

[[nodiscard]] Extent2D picking_target_extent(Extent2D viewport_extent) noexcept
{
    return {picking_dimension(viewport_extent.width), picking_dimension(viewport_extent.height)};
}

[[nodiscard]] Extent2D focus_depth_target_extent(Extent2D viewport_extent) noexcept
{
    if (viewport_extent.width == 0U || viewport_extent.height == 0U) {
        return {};
    }
    if (viewport_extent.width <= focus_depth_max_side &&
        viewport_extent.height <= focus_depth_max_side) {
        return viewport_extent;
    }

    if (viewport_extent.width >= viewport_extent.height) {
        const std::uint32_t height = static_cast<std::uint32_t>(std::max<std::uint64_t>(
            1U, (static_cast<std::uint64_t>(focus_depth_max_side) * viewport_extent.height +
                 viewport_extent.width / 2U) /
                    viewport_extent.width));
        return {focus_depth_max_side, height};
    }

    const std::uint32_t width = static_cast<std::uint32_t>(std::max<std::uint64_t>(
        1U, (static_cast<std::uint64_t>(focus_depth_max_side) * viewport_extent.width +
             viewport_extent.height / 2U) /
                viewport_extent.height));
    return {width, focus_depth_max_side};
}

[[nodiscard]] bool contains_viewport_position(Extent2D extent, Float2 position_pixels) noexcept
{
    return std::isfinite(position_pixels.x) && std::isfinite(position_pixels.y) &&
           position_pixels.x >= 0.0F && position_pixels.y >= 0.0F &&
           position_pixels.x < static_cast<float>(extent.width) &&
           position_pixels.y < static_cast<float>(extent.height);
}

[[nodiscard]] float scale_pixel_coordinate(float position, std::uint32_t source_dimension,
                                           std::uint32_t target_dimension) noexcept
{
    if (source_dimension == 0U || target_dimension == 0U || source_dimension == target_dimension) {
        return position;
    }

    const double source = static_cast<double>(source_dimension);
    const double target = static_cast<double>(target_dimension);
    const double scaled = (static_cast<double>(position) + 0.5) * target / source - 0.5;
    const float maximum = std::nextafter(static_cast<float>(target_dimension), 0.0F);
    return std::clamp(static_cast<float>(scaled), 0.0F, maximum);
}

[[nodiscard]] Float2 scale_viewport_position_to_picking_target(Float2 position_pixels,
                                                               Extent2D viewport_extent,
                                                               Extent2D target_extent) noexcept
{
    return {
        scale_pixel_coordinate(position_pixels.x, viewport_extent.width, target_extent.width),
        scale_pixel_coordinate(position_pixels.y, viewport_extent.height, target_extent.height)};
}

void reset_latest_gpu_picking_statistics(PickingStatistics& statistics) noexcept
{
    statistics.latest_gpu_requests = 0;
    statistics.latest_gpu_hits = 0;
    statistics.latest_gpu_misses = 0;
    statistics.latest_gpu_draw_calls = 0;
    statistics.latest_gpu_pixels_read = 0;
    statistics.latest_cpu_refinements = 0;
    statistics.latest_cpu_fallbacks = 0;
    statistics.latest_target_allocations = 0;
    statistics.latest_pass_milliseconds = 0.0;
    statistics.latest_readback_milliseconds = 0.0;
    statistics.latest_allocation_milliseconds = 0.0;
    statistics.latest_cpu_milliseconds = 0.0;
    statistics.latest_gpu_milliseconds = 0.0;
    statistics.latest_gpu_timing_available = false;
}

void record_target_allocation(PickingStatistics& statistics, double milliseconds) noexcept
{
    ++statistics.latest_target_allocations;
    ++statistics.lifetime_target_allocations;
    statistics.latest_allocation_milliseconds += milliseconds;
}

void record_delayed_gpu_picking_timing(graphics::Device& device,
                                       PickingStatistics& statistics) noexcept
{
    const graphics::GpuTimingSample timing =
        device.delayed_gpu_timing(graphics::GpuTimingPass::picking);
    statistics.latest_gpu_milliseconds = timing.milliseconds;
    statistics.latest_gpu_timing_available = timing.available;
}

[[nodiscard]] Result<bool> resize_target_if_needed(graphics::PickingTarget* target, Extent2D extent)
{
    if (target == nullptr || target->extent() == extent) {
        return false;
    }

    const Result<void> resized = target->resize(extent);
    return resized ? Result<bool>{true} : Result<bool>{resized.error()};
}

enum class GpuPickAction : std::uint8_t {
    render,
    empty,
    cpu_fallback,
};

struct GpuPickPreparation final {
    GpuPickAction action{GpuPickAction::empty};
    Float2 target_position{};
};

[[nodiscard]] GpuPickPreparation prepare_gpu_pick_target(graphics::PickingTarget* target,
                                                         Extent2D viewport_extent,
                                                         Float2 position_pixels,
                                                         graphics::Device& device,
                                                         PickingStatistics& statistics)
{
    if (target == nullptr) {
        return {GpuPickAction::cpu_fallback, {}};
    }
    if (viewport_extent.width == 0U || viewport_extent.height == 0U) {
        return {};
    }
    if (!contains_viewport_position(viewport_extent, position_pixels)) {
        return {GpuPickAction::cpu_fallback, {}};
    }

    const double allocation_begin = device.monotonic_time_milliseconds();
    const Result<bool> resized =
        resize_target_if_needed(target, picking_target_extent(viewport_extent));
    const double allocation_end = device.monotonic_time_milliseconds();
    if (!resized) {
        return {GpuPickAction::cpu_fallback, {}};
    }
    if (resized.value()) {
        record_target_allocation(statistics, allocation_end - allocation_begin);
    }

    const Extent2D target_extent = target->extent();
    if (target_extent.width == 0U || target_extent.height == 0U) {
        return {};
    }
    return {GpuPickAction::render, scale_viewport_position_to_picking_target(
                                       position_pixels, viewport_extent, target_extent)};
}

} // namespace

Result<std::unique_ptr<OffscreenViewport>> OffscreenViewport::create(graphics::Device& device,
                                                                     Extent2D initial_extent)
{
    Result<std::unique_ptr<graphics::RenderTarget>> target_result =
        device.create_render_target(initial_extent);
    if (!target_result) {
        return target_result.error();
    }

    Result<std::unique_ptr<graphics::PickingTarget>> picking_target_result =
        device.create_picking_target(picking_target_extent(initial_extent));
    if (!picking_target_result) {
        return picking_target_result.error();
    }

    Result<std::unique_ptr<graphics::PickingTarget>> focus_depth_target_result =
        device.create_picking_target(focus_depth_target_extent(initial_extent));
    if (!focus_depth_target_result) {
        return focus_depth_target_result.error();
    }

    Resources resources{std::move(target_result).value(), std::move(picking_target_result).value(),
                        std::move(focus_depth_target_result).value()};
    return std::make_unique<OffscreenViewport>(ConstructionKey{}, std::move(resources));
}

Extent2D OffscreenViewport::extent() const noexcept
{
    return render_target_ != nullptr ? render_target_->extent() : Extent2D{};
}

Result<void> OffscreenViewport::resize(Extent2D extent)
{
    if (render_target_ == nullptr) {
        return Error{ErrorCode::graphics_shutdown, "Viewport graphics resources are unavailable"};
    }
    if (extent != render_target_->extent()) {
        const Result<void> render_resize = render_target_->resize(extent);
        if (!render_resize) {
            return render_resize.error();
        }
        has_rendered_image_ = false;
        ++render_revision_;
    }

    const auto resize_and_record = [&](graphics::PickingTarget* target,
                                       Extent2D desired) -> Result<void> {
        const Result<bool> resized = resize_target_if_needed(target, desired);
        if (!resized) {
            return resized.error();
        }
        if (resized.value()) {
            record_target_allocation(gpu_picking_statistics_, 0.0);
        }
        return {};
    };
    gpu_picking_statistics_.latest_target_allocations = 0;
    gpu_picking_statistics_.latest_allocation_milliseconds = 0.0;
    const Result<void> picking_resize =
        resize_and_record(picking_target_.get(), picking_target_extent(extent));
    if (!picking_resize) {
        return picking_resize.error();
    }
    return resize_and_record(focus_depth_target_.get(), focus_depth_target_extent(extent));
}

Result<std::optional<PickHit>> OffscreenViewport::pick_gpu_first(
    renderer::Renderer& renderer, picking::PickingService& picking, const scene::Storage& scene,
    const scene::VisibilityFilter& visibility, const PickOperation& operation)
{
    const Extent2D viewport_extent = extent();
    reset_latest_gpu_picking_statistics(gpu_picking_statistics_);
    const double cpu_begin = renderer.device().monotonic_time_milliseconds();
    const picking::PickRequest pick_request{operation.camera, viewport_extent,
                                            operation.position_pixels, operation.options};

    const auto cpu_fallback = [&]() -> Result<std::optional<PickHit>> {
        ++gpu_picking_statistics_.latest_cpu_fallbacks;
        ++gpu_picking_statistics_.lifetime_cpu_fallbacks;
        return picking.pick(scene, pick_request, visibility, operation.clipping_filter);
    };

    const GpuPickPreparation preparation =
        prepare_gpu_pick_target(picking_target_.get(), viewport_extent, operation.position_pixels,
                                renderer.device(), gpu_picking_statistics_);
    if (preparation.action == GpuPickAction::cpu_fallback) {
        Result<std::optional<PickHit>> result = cpu_fallback();
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return result;
    }
    if (preparation.action == GpuPickAction::empty) {
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return std::optional<PickHit>{};
    }

    ++gpu_picking_statistics_.latest_gpu_requests;
    ++gpu_picking_statistics_.lifetime_gpu_requests;
    const renderer::GpuPickRequest request{operation.camera,
                                           preparation.target_position,
                                           viewport_extent,
                                           operation.position_pixels,
                                           {operation.options.respect_material_sidedness}};
    Result<renderer::GpuPickResult> gpu_result =
        renderer.gpu_pick(scene, *picking_target_, visibility, operation.clipping_filter, request);
    if (!gpu_result) {
        Result<std::optional<PickHit>> result = cpu_fallback();
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return result;
    }

    gpu_picking_statistics_.latest_gpu_draw_calls = gpu_result.value().draw_calls;
    gpu_picking_statistics_.latest_gpu_pixels_read = gpu_result.value().pixels_read;
    gpu_picking_statistics_.latest_pass_milliseconds = gpu_result.value().pass_milliseconds;
    gpu_picking_statistics_.latest_readback_milliseconds = gpu_result.value().readback_milliseconds;
    record_delayed_gpu_picking_timing(renderer.device(), gpu_picking_statistics_);
    if (!gpu_result.value().hit.has_value()) {
        ++gpu_picking_statistics_.latest_gpu_misses;
        ++gpu_picking_statistics_.lifetime_gpu_misses;
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return std::optional<PickHit>{};
    }

    ++gpu_picking_statistics_.latest_gpu_hits;
    ++gpu_picking_statistics_.lifetime_gpu_hits;
    const renderer::GpuPickHit& gpu_hit = *gpu_result.value().hit;
    const picking::PickCandidate candidate{gpu_hit.entity, gpu_hit.mesh, gpu_hit.primitive_index,
                                           gpu_hit.triangle_index};
    Result<std::optional<PickHit>> refined = picking.refine_candidate(
        scene, pick_request, visibility, operation.clipping_filter, candidate);
    if (!refined) {
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return refined.error();
    }
    ++gpu_picking_statistics_.latest_cpu_refinements;
    ++gpu_picking_statistics_.lifetime_cpu_refinements;
    const std::optional<PickHit>& refined_hit = refined.value();
    if (!refined_hit.has_value()) {
        Result<std::optional<PickHit>> result = cpu_fallback();
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return result;
    }
    gpu_picking_statistics_.latest_cpu_milliseconds =
        renderer.device().monotonic_time_milliseconds() - cpu_begin;
    return refined;
}

Result<std::optional<Float3>>
OffscreenViewport::focus_depth_anchor(renderer::Renderer& renderer, const scene::Storage& scene,
                                      EntityId camera, const scene::VisibilityFilter& visibility,
                                      const clipping::ClippingFilter& clipping_filter)
{
    reset_latest_gpu_picking_statistics(gpu_picking_statistics_);
    const double cpu_begin = renderer.device().monotonic_time_milliseconds();

    if (focus_depth_target_ == nullptr) {
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return std::optional<Float3>{};
    }

    const Extent2D viewport_extent = extent();
    if (viewport_extent.width == 0U || viewport_extent.height == 0U) {
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return std::optional<Float3>{};
    }

    const double allocation_begin = renderer.device().monotonic_time_milliseconds();
    const Result<bool> resized = resize_target_if_needed(
        focus_depth_target_.get(), focus_depth_target_extent(viewport_extent));
    const double allocation_end = renderer.device().monotonic_time_milliseconds();
    if (!resized) {
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return resized.error();
    }
    if (resized.value()) {
        record_target_allocation(gpu_picking_statistics_, allocation_end - allocation_begin);
    }
    if (focus_depth_target_->extent().width == 0U || focus_depth_target_->extent().height == 0U) {
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return std::optional<Float3>{};
    }

    ++gpu_picking_statistics_.latest_gpu_requests;
    ++gpu_picking_statistics_.lifetime_gpu_requests;
    const renderer::GpuFocusDepthRequest request{
        camera, viewport_extent, {effective_backface_culling(shading_mode_)}};
    Result<renderer::GpuFocusDepthAnchorResult> anchor_result = renderer.gpu_focus_depth_anchor(
        scene, *focus_depth_target_, visibility, clipping_filter, request);
    if (!anchor_result) {
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return anchor_result.error();
    }
    gpu_picking_statistics_.latest_gpu_draw_calls = anchor_result.value().draw_calls;
    gpu_picking_statistics_.latest_gpu_pixels_read = anchor_result.value().pixels_read;
    gpu_picking_statistics_.latest_pass_milliseconds = anchor_result.value().pass_milliseconds;
    gpu_picking_statistics_.latest_readback_milliseconds =
        anchor_result.value().readback_milliseconds;
    record_delayed_gpu_picking_timing(renderer.device(), gpu_picking_statistics_);
    if (!anchor_result.value().world_position.has_value()) {
        ++gpu_picking_statistics_.latest_gpu_misses;
        ++gpu_picking_statistics_.lifetime_gpu_misses;
        gpu_picking_statistics_.latest_cpu_milliseconds =
            renderer.device().monotonic_time_milliseconds() - cpu_begin;
        return std::optional<Float3>{};
    }

    ++gpu_picking_statistics_.latest_gpu_hits;
    ++gpu_picking_statistics_.lifetime_gpu_hits;
    gpu_picking_statistics_.latest_cpu_milliseconds =
        renderer.device().monotonic_time_milliseconds() - cpu_begin;
    return anchor_result.value().world_position;
}

PickingStatistics
OffscreenViewport::picking_statistics(const picking::PickingService& picking) const noexcept
{
    PickingStatistics result = picking.statistics();
    result.latest_gpu_requests = gpu_picking_statistics_.latest_gpu_requests;
    result.latest_gpu_hits = gpu_picking_statistics_.latest_gpu_hits;
    result.latest_gpu_misses = gpu_picking_statistics_.latest_gpu_misses;
    result.latest_gpu_draw_calls = gpu_picking_statistics_.latest_gpu_draw_calls;
    result.latest_gpu_pixels_read = gpu_picking_statistics_.latest_gpu_pixels_read;
    result.latest_cpu_refinements = gpu_picking_statistics_.latest_cpu_refinements;
    result.latest_cpu_fallbacks = gpu_picking_statistics_.latest_cpu_fallbacks;
    result.latest_target_allocations = gpu_picking_statistics_.latest_target_allocations;
    result.latest_pass_milliseconds = gpu_picking_statistics_.latest_pass_milliseconds;
    result.latest_readback_milliseconds = gpu_picking_statistics_.latest_readback_milliseconds;
    result.latest_allocation_milliseconds = gpu_picking_statistics_.latest_allocation_milliseconds;
    result.latest_cpu_milliseconds = gpu_picking_statistics_.latest_cpu_milliseconds;
    result.latest_gpu_milliseconds = gpu_picking_statistics_.latest_gpu_milliseconds;
    result.latest_gpu_timing_available = gpu_picking_statistics_.latest_gpu_timing_available;
    if (result.latest_gpu_requests != 0 && result.latest_cpu_refinements == 0 &&
        result.latest_cpu_fallbacks == 0) {
        result.latest_instance_bounds_tests = 0;
        result.latest_mesh_bounds_tests = 0;
        result.latest_bvh_node_tests = 0;
        result.latest_triangle_tests = 0;
        result.latest_bvh_builds = 0;
        result.latest_clipping_bounds_rejected = 0;
        result.latest_clipping_hits_rejected = 0;
        result.latest_clipping_hits_accepted = 0;
    }
    result.lifetime_gpu_requests = gpu_picking_statistics_.lifetime_gpu_requests;
    result.lifetime_gpu_hits = gpu_picking_statistics_.lifetime_gpu_hits;
    result.lifetime_gpu_misses = gpu_picking_statistics_.lifetime_gpu_misses;
    result.lifetime_cpu_refinements = gpu_picking_statistics_.lifetime_cpu_refinements;
    result.lifetime_cpu_fallbacks = gpu_picking_statistics_.lifetime_cpu_fallbacks;
    result.lifetime_target_allocations = gpu_picking_statistics_.lifetime_target_allocations;
    return result;
}

} // namespace elf3d::viewport
