#pragma once
#include <graphics/draw_commands.h>
#include <graphics/resource_retirement.h>

#include <elf3d/clipping.h>
#include <elf3d/core/result.h>
#include <elf3d/graphics.h>
#include <elf3d/graphics_preparation.h>
#include <elf3d/model_types.h>
#include <elf3d/rendering.h>

#include <array>
#include <clipping/clipping.h>
#include <cstddef>
#include <cstdint>
#include <elf3d/core/diagnostics.h>
#include <math/math.h>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace elf3d::graphics {
enum class NativeGraphicsApi { none, opengl };

struct NativeTextureView {
    NativeGraphicsApi api = NativeGraphicsApi::none;
    std::uintptr_t value = 0;
    Extent2D extent;
};

// CPU reference for the display-resolve contract. Backends must produce the
// same transfer for equivalent linear input and display settings.
[[nodiscard]] Color4 resolve_display_color(Color4 linear_color,
                                           const DisplayTransform& transform) noexcept;
enum class TextureFormat {
    rgba8_unorm,
    rgba8_srgb,
    rgba16_float,
    rgba16_unorm,
};
enum class TextureFilterMode {
    nearest,
    linear,
    nearest_mipmap_nearest,
    linear_mipmap_nearest,
    nearest_mipmap_linear,
    linear_mipmap_linear,
};
class StaticMesh;
class StaticMeshPreparation;
struct MeshStorageDescription;
class Texture2DPreparation;
struct TextureStorageDescription;
class Texture2D;
class TextureCube;
class TextureCubePreparation;
class GraphicsPipelinePreparation;
struct PipelinePreparationRequest;
struct PipelinePreparationStep;
struct AuxiliaryGraphicsStatus;
struct TextureCubeStorageDescription;
struct Texture2DDescription {
    Extent2D extent;
    TextureFormat format = TextureFormat::rgba8_unorm;
    std::span<const std::byte> pixels;
    TextureAddressMode wrap_u = TextureAddressMode::repeat;
    TextureAddressMode wrap_v = TextureAddressMode::repeat;
    TextureFilterMode min_filter = TextureFilterMode::linear;
    TextureFilterMode mag_filter = TextureFilterMode::linear;
};
inline constexpr std::size_t cubemap_face_count = 6;
struct TextureCubeMipDescription {
    std::uint32_t extent = 0;
    std::array<std::span<const std::byte>, cubemap_face_count> faces;
};
struct TextureCubeDescription {
    TextureFormat format = TextureFormat::rgba16_float;
    std::span<const TextureCubeMipDescription> mips;
    TextureFilterMode min_filter = TextureFilterMode::linear_mipmap_linear;
    TextureFilterMode mag_filter = TextureFilterMode::linear;
};
struct StaticMeshDescription {
    std::span<const std::byte> vertex_bytes;
    std::uint32_t vertex_count = 0;
    std::span<const std::uint32_t> indices;
    VertexLayout vertex_layout = VertexLayout::position_normal_float3;
};

class Texture2D {
  public:
    virtual ~Texture2D() noexcept;
    Texture2D(const Texture2D&) = delete;
    Texture2D& operator=(const Texture2D&) = delete;
    Texture2D(Texture2D&&) = delete;
    Texture2D& operator=(Texture2D&&) = delete;
    [[nodiscard]] virtual Extent2D extent() const noexcept = 0;
    [[nodiscard]] virtual std::uintptr_t backend_resource_token() const noexcept = 0;

  protected:
    Texture2D() = default;
};

class TextureCube {
  public:
    virtual ~TextureCube() noexcept;
    TextureCube(const TextureCube&) = delete;
    TextureCube& operator=(const TextureCube&) = delete;
    TextureCube(TextureCube&&) = delete;
    TextureCube& operator=(TextureCube&&) = delete;
    [[nodiscard]] virtual std::uint32_t extent() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t mip_count() const noexcept = 0;
    [[nodiscard]] virtual std::uintptr_t backend_resource_token() const noexcept = 0;

  protected:
    TextureCube() = default;
};

class StaticMesh {
  public:
    virtual ~StaticMesh() noexcept;
    StaticMesh(const StaticMesh&) = delete;
    StaticMesh& operator=(const StaticMesh&) = delete;
    StaticMesh(StaticMesh&&) = delete;
    StaticMesh& operator=(StaticMesh&&) = delete;
    [[nodiscard]] virtual std::uint32_t vertex_count() const noexcept = 0;
    [[nodiscard]] virtual std::uint32_t index_count() const noexcept = 0;
    [[nodiscard]] virtual VertexLayout vertex_layout() const noexcept = 0;
    [[nodiscard]] virtual std::uintptr_t backend_resource_token() const noexcept = 0;

  protected:
    StaticMesh() = default;
};

class GraphicsPipeline {
  public:
    virtual ~GraphicsPipeline() noexcept;
    GraphicsPipeline(const GraphicsPipeline&) = delete;
    GraphicsPipeline& operator=(const GraphicsPipeline&) = delete;
    GraphicsPipeline(GraphicsPipeline&&) = delete;
    GraphicsPipeline& operator=(GraphicsPipeline&&) = delete;
    [[nodiscard]] virtual std::uintptr_t backend_resource_token() const noexcept = 0;

  protected:
    GraphicsPipeline() = default;
};

class RenderTarget {
  public:
    virtual ~RenderTarget() noexcept;
    RenderTarget(const RenderTarget&) = delete;
    RenderTarget& operator=(const RenderTarget&) = delete;
    RenderTarget(RenderTarget&&) = delete;
    RenderTarget& operator=(RenderTarget&&) = delete;
    [[nodiscard]] virtual Extent2D extent() const noexcept = 0;
    [[nodiscard]] virtual Result<void> resize(Extent2D extent) noexcept = 0;
    [[nodiscard]] virtual Result<void> clear(Color4 color) noexcept = 0;
    virtual void set_display_transform(const DisplayTransform& transform) noexcept = 0;
    [[nodiscard]] virtual Result<void> read_color_pixels(std::span<std::uint8_t> pixels) = 0;
    // Viewport-owned linear HDR snapshot; preparation is lazy and copy generates mips once.
    [[nodiscard]] virtual Result<Texture2D*> prepare_transmission_scene() noexcept = 0;
    [[nodiscard]] virtual Result<void> capture_transmission_scene() noexcept = 0;
    [[nodiscard]] virtual std::uint64_t transmission_scene_bytes() const noexcept = 0;
    [[nodiscard]] virtual std::uint64_t ambient_occlusion_bytes() const noexcept = 0;
    [[nodiscard]] virtual TextureHandle color_texture() const noexcept = 0;
    [[nodiscard]] virtual bool is_valid() const noexcept = 0;
    [[nodiscard]] virtual std::uintptr_t backend_resource_token() const noexcept = 0;

  protected:
    RenderTarget() = default;
};

class PickingTarget {
  public:
    virtual ~PickingTarget() noexcept;
    PickingTarget(const PickingTarget&) = delete;
    PickingTarget& operator=(const PickingTarget&) = delete;
    PickingTarget(PickingTarget&&) = delete;
    PickingTarget& operator=(PickingTarget&&) = delete;
    [[nodiscard]] virtual Extent2D extent() const noexcept = 0;
    [[nodiscard]] virtual Result<void> resize(Extent2D extent) noexcept = 0;
    [[nodiscard]] virtual Result<void> clear() noexcept = 0;
    [[nodiscard]] virtual bool is_valid() const noexcept = 0;
    [[nodiscard]] virtual std::uintptr_t backend_resource_token() const noexcept = 0;

  protected:
    PickingTarget() = default;
};

enum class GpuTimingPass : std::uint8_t { main, picking, resolve };

struct GpuTimingSample {
    double milliseconds = 0.0;
    bool available = false;
};

class Device {
  public:
    virtual ~Device() noexcept;

    Device(const Device&) = delete;
    Device& operator=(const Device&) = delete;
    Device(Device&&) = delete;
    Device& operator=(Device&&) = delete;

    // Backend-owned monotonic clock used only for diagnostic phase timing.
    [[nodiscard]] virtual double monotonic_time_milliseconds() const noexcept = 0;
    // Returns only completed query results and never waits for the GPU.
    [[nodiscard]] virtual GpuTimingSample delayed_gpu_timing(GpuTimingPass pass) noexcept = 0;
    [[nodiscard]] virtual GraphicsBackend backend() const noexcept = 0;
    [[nodiscard]] virtual math::DepthConvention depth_convention() const noexcept
    {
        return math::DepthConvention::forward;
    }
    [[nodiscard]] virtual Result<std::unique_ptr<RenderTarget>>
    create_render_target(Extent2D initial_extent) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<PickingTarget>>
    create_picking_target(Extent2D initial_extent) noexcept = 0;
    [[nodiscard]] virtual Result<NativeTextureView>
    native_texture_view(TextureHandle texture) const noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<StaticMesh>>
    create_static_mesh(const StaticMeshDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<StaticMeshPreparation>>
    begin_static_mesh(const MeshStorageDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<Texture2DPreparation>>
    begin_texture_2d(const TextureStorageDescription& description) noexcept = 0;
    // Delete at most one native object, keeping the exclusive owner alive until
    // complete. Empty owners need no native work; insufficient budgets do none.
    [[nodiscard]] virtual Result<ResourceRetirementStep>
    retire_static_mesh(StaticMesh& mesh, const ResourceRetirementBudget& budget) noexcept = 0;
    [[nodiscard]] virtual Result<ResourceRetirementStep>
    retire_texture_2d(Texture2D& texture, const ResourceRetirementBudget& budget) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<Texture2D>>
    create_texture_2d(const Texture2DDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<TextureCube>>
    create_texture_cube(const TextureCubeDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<TextureCubePreparation>>
    begin_texture_cube(const TextureCubeStorageDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<GraphicsPipeline>>
    create_graphics_pipeline(const GraphicsPipelineDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<std::unique_ptr<GraphicsPipelinePreparation>>
    begin_graphics_pipeline(const GraphicsPipelineDescription& description) noexcept = 0;
    [[nodiscard]] virtual AuxiliaryGraphicsStatus auxiliary_graphics_status() const noexcept = 0;
    [[nodiscard]] virtual Result<PipelinePreparationRequest>
    request_auxiliary_graphics(ShaderPipelineKind kind) const noexcept = 0;
    [[nodiscard]] virtual Result<PipelinePreparationStep>
    advance_auxiliary_graphics(ShaderPipelineKind kind) noexcept = 0;
    [[nodiscard]] virtual Result<ResourceRetirementStep>
    retire_auxiliary_graphics(const ResourceRetirementBudget& budget) noexcept = 0;
    [[nodiscard]] virtual Result<void>
    draw_indexed(RenderTarget& target, GraphicsPipeline& pipeline, StaticMesh& mesh,
                 const DrawIndexedDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<void>
    draw_indexed_batch(RenderTarget& target, GraphicsPipeline& pipeline, const IndexedBatch& batch,
                       GraphicsPipeline* optical_pipeline) noexcept = 0;
    [[nodiscard]] virtual Result<void>
    draw_overlay(RenderTarget& target, const DrawOverlayDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<void>
    draw_picking_indexed(PickingTarget& target, StaticMesh& mesh,
                         const PickingDrawDescription& description) noexcept = 0;
    [[nodiscard]] virtual Result<void>
    draw_picking_batch(PickingTarget& target, std::span<StaticMesh* const> meshes,
                       std::span<const PickingDrawDescription> descriptions) noexcept = 0;
    [[nodiscard]] virtual Result<std::optional<PickingPixel>>
    read_picking_pixel(PickingTarget& target, Float2 position_pixels) noexcept = 0;
    [[nodiscard]] virtual Result<std::vector<float>>
    read_picking_depths(PickingTarget& target) noexcept = 0;

  protected:
    Device() = default;
};

} // namespace elf3d::graphics

namespace elf3d::detail {

class TextureHandleAccess final {
  public:
    [[nodiscard]] static constexpr TextureHandle create(std::uint64_t value) noexcept
    {
        return TextureHandle{value};
    }

    [[nodiscard]] static constexpr std::uint64_t value(TextureHandle handle) noexcept
    {
        return handle.value_;
    }
};

} // namespace elf3d::detail
