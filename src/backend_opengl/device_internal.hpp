#pragma once

#include "device_shared_resources.h"
#include <elf3d/core/result.h>
#include <elf3d/graphics.h>

#include <glad/gl.h>
#include <graphics/graphics.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <vector>

namespace elf3d::backend::opengl::device_detail {

inline constexpr char missing_loader_message[] =
    "OpenGL initialization requires a graphics procedure loader";
inline constexpr char glad_failure_message[] = "GLAD failed to load the OpenGL procedure table";
inline constexpr char version_failure_message[] =
    "Elf3D requires an OpenGL 4.1 core-compatible context";
inline constexpr char context_failure_message[] =
    "A compatible OpenGL context must be current on the graphics thread";
inline constexpr char thread_failure_message[] =
    "The graphics operation must run on the engine owning graphics thread";

[[noreturn]] void fatal_opengl_allocation_failure() noexcept;
[[noreturn]] void fatal_unexpected_opengl_boundary_exception() noexcept;
[[nodiscard]] std::uintptr_t opengl_resource_token() noexcept;

class ColorTextureResolver {
  public:
    virtual ~ColorTextureResolver() = default;
    [[nodiscard]] virtual Result<void> resolve_color_texture() = 0;
};

struct TextureRecord {
    GLuint texture = 0;
    Extent2D extent;
    ColorTextureResolver* resolver = nullptr;
};

struct OpenGLTextureView {
    std::uintptr_t value = 0;
    Extent2D extent;
};

enum class GpuTimingKind : std::uint8_t {
    main,
    picking,
    resolve,
    hidden_edges,
};

struct GpuTimingResult {
    double milliseconds = 0.0;
    bool available = false;
};

class GpuTimerQueryRing final {
  public:
    [[nodiscard]] bool begin() noexcept;
    void end() noexcept;
    [[nodiscard]] GpuTimingResult latest() noexcept;
    void release() noexcept;

  private:
    void poll() noexcept;

    static constexpr std::size_t slot_count = 4;
    std::array<GLuint, slot_count> queries_{};
    std::array<bool, slot_count> pending_{};
    std::array<std::uint64_t, slot_count> submission_ids_{};
    std::size_t next_slot_ = 0;
    std::optional<std::size_t> active_slot_;
    std::uint64_t next_submission_id_ = 1;
    std::uint64_t latest_submission_id_ = 0;
    GpuTimingResult latest_;
};

struct DepthRasterState {
    math::DepthConvention convention = math::DepthConvention::forward;
    PFNGLCLIPCONTROLPROC clip_control = nullptr;

    [[nodiscard]] bool reversed() const noexcept
    {
        return convention == math::DepthConvention::reversed;
    }

    [[nodiscard]] GLenum format() const noexcept
    {
        return reversed() ? GL_DEPTH_COMPONENT32F : GL_DEPTH_COMPONENT24;
    }

    [[nodiscard]] GLfloat clear_value() const noexcept
    {
        return reversed() ? 0.0F : 1.0F;
    }
};

[[nodiscard]] bool supports_reversed_depth() noexcept;

class OpenGLDeviceState final {
  public:
    explicit OpenGLDeviceState(GLint maximum_texture_size, DepthRasterState depth = {}) noexcept;

    [[nodiscard]] DepthRasterState depth() const noexcept
    {
        return depth_;
    }

    [[nodiscard]] Result<void> validate_operation() const noexcept;
    [[nodiscard]] Result<void> validate_thread() const noexcept;
    [[nodiscard]] bool can_destroy_objects() const noexcept;
    [[nodiscard]] bool supports(Extent2D extent) const noexcept;
    [[nodiscard]] Result<TextureHandle> register_texture(GLuint texture, Extent2D extent,
                                                         ColorTextureResolver* resolver = nullptr);
    void unregister_texture(TextureHandle handle) noexcept;
    [[nodiscard]] Result<OpenGLTextureView> native_texture_view(TextureHandle handle) const;
    [[nodiscard]] bool begin_gpu_timing(GpuTimingKind kind) noexcept;
    void end_gpu_timing(GpuTimingKind kind) noexcept;
    [[nodiscard]] GpuTimingResult latest_gpu_timing(GpuTimingKind kind) noexcept;
    void shut_down() noexcept;
    [[nodiscard]] SharedShaderResources& shared_resources() noexcept
    {
        return shared_resources_;
    }
    [[nodiscard]] const SharedShaderResources& shared_resources() const noexcept
    {
        return shared_resources_;
    }

  private:
    std::thread::id owner_thread_;
    GLint maximum_texture_size_ = 0;
    DepthRasterState depth_;
    bool operational_ = true;
    std::uint64_t next_texture_handle_ = 1;
    std::unordered_map<std::uint64_t, TextureRecord> texture_records_;
    std::array<GpuTimerQueryRing, 4> gpu_timing_rings_;
    bool main_timing_has_hidden_edges_ = false;
    SharedShaderResources shared_resources_;
};

class GpuTimingScope final {
  public:
    GpuTimingScope(OpenGLDeviceState& state, GpuTimingKind kind) noexcept;
    ~GpuTimingScope();
    GpuTimingScope(const GpuTimingScope&) = delete;
    GpuTimingScope& operator=(const GpuTimingScope&) = delete;

  private:
    OpenGLDeviceState& state_;
    GpuTimingKind kind_;
    bool active_ = false;
};

class AllocationStateGuard final {
  public:
    AllocationStateGuard() noexcept;
    ~AllocationStateGuard();
    AllocationStateGuard(const AllocationStateGuard&) = delete;
    AllocationStateGuard& operator=(const AllocationStateGuard&) = delete;

  private:
    GLint draw_framebuffer_ = 0;
    GLint read_framebuffer_ = 0;
    GLint renderbuffer_ = 0;
    GLint active_texture_ = GL_TEXTURE0;
    GLint texture_2d_ = 0;
    GLint texture_cube_ = 0;
    GLint pixel_unpack_buffer_ = 0;
    GLint unpack_alignment_ = 4;
    GLint vertex_array_ = 0;
    GLint array_buffer_ = 0;
};

class RenderStateGuard final {
  public:
    RenderStateGuard() noexcept;
    ~RenderStateGuard();
    RenderStateGuard(const RenderStateGuard&) = delete;
    RenderStateGuard& operator=(const RenderStateGuard&) = delete;

    void enable_seamless_cube_map() noexcept;
    void configure_clip_space(DepthRasterState depth) noexcept;

  private:
    static void set_enabled(GLenum capability, GLboolean enabled) noexcept;

    void capture_sampler_binding(std::size_t unit) noexcept;
    GLint draw_framebuffer_ = 0;
    GLint read_framebuffer_ = 0;
    std::array<GLint, 4> viewport_{};
    std::array<GLfloat, 4> clear_color_{};
    GLdouble depth_clear_value_ = 1.0;
    std::array<GLboolean, 4> color_mask_{};
    GLboolean depth_mask_ = GL_TRUE;
    GLboolean scissor_enabled_ = GL_FALSE;
    GLboolean framebuffer_srgb_enabled_ = GL_FALSE;
    GLboolean depth_test_enabled_ = GL_FALSE;
    GLboolean cull_face_enabled_ = GL_FALSE;
    GLboolean blend_enabled_ = GL_FALSE;
    GLboolean stencil_test_enabled_ = GL_FALSE;
    GLboolean depth_clamp_enabled_ = GL_FALSE;
    GLboolean polygon_offset_fill_enabled_ = GL_FALSE;
    GLboolean primitive_restart_enabled_ = GL_FALSE;
    GLboolean rasterizer_discard_enabled_ = GL_FALSE;
    bool restore_seamless_cube_map_ = false;
    PFNGLCLIPCONTROLPROC restore_clip_control_ = nullptr;
    GLint clip_origin_ = GL_LOWER_LEFT;
    GLint clip_depth_mode_ = GL_NEGATIVE_ONE_TO_ONE;
    GLint program_ = 0;
    GLint vertex_array_ = 0;
    GLint array_buffer_ = 0;
    GLint active_texture_ = GL_TEXTURE0;
    std::array<GLint, 14> texture_2d_units_{};
    std::array<GLint, 16> samplers_{};
    std::array<GLint, 2> texture_cube_units_{};
    GLint depth_function_ = GL_LESS;
    GLint blend_source_rgb_ = GL_ONE;
    GLint blend_destination_rgb_ = GL_ZERO;
    GLint blend_source_alpha_ = GL_ONE;
    GLint blend_destination_alpha_ = GL_ZERO;
    GLint blend_equation_rgb_ = GL_FUNC_ADD;
    GLint blend_equation_alpha_ = GL_FUNC_ADD;
    GLint cull_face_mode_ = GL_BACK;
    GLint front_face_ = GL_CCW;
    std::array<GLint, 2> polygon_mode_{GL_FILL, GL_FILL};
    std::array<GLdouble, 2> depth_range_{0.0, 1.0};
};

struct UniformLocations {
    GLint inspection_color = -1;
    GLint face_normals = -1;
    GLint inspection_mode = -1;
    GLint normal_view_space = -1;
    GLint front_face_color = -1;
    GLint back_face_color = -1;
    GLint checker_options = -1;
    GLint checker_light = -1;
    GLint checker_dark = -1;
    GLint checker_missing = -1;
    GLint texcoord_mask = -1;
    GLint wire_color = -1;
    GLint wire_options = -1;
    GLint wire_policy = -1;
    GLint inspection_material = -1;
    GLint model = -1;
    GLint view = -1;
    GLint projection = -1;
    GLint normal = -1;
    GLint vertex_layout = -1;
    GLint orientation_sign = -1;
    GLint base_color = -1;
    GLint camera_world_position = -1;
    GLint light_direction = -1;
    GLint light_color = -1;
    GLint ambient_intensity = -1;
    GLint diffuse_intensity = -1;
    GLint environment_intensity = -1;
    GLint environment_rotation = -1;
    GLint metallic_factor = -1;
    GLint roughness_factor = -1;
    GLint emissive_factor = -1;
    GLint occlusion_strength = -1;
    GLint lightmap_mode = -1;
    GLint lightmap_intensity = -1;
    GLint normal_scale = -1;
    GLint ior = -1;
    GLint specular_factor = -1;
    GLint specular_color_factor = -1;
    GLint highlight_color = -1;
    GLint highlight_strength = -1;
    GLint has_base_color_texture = -1;
    GLint has_metallic_roughness_texture = -1;
    GLint has_normal_texture = -1;
    GLint has_occlusion_texture = -1;
    GLint has_emissive_texture = -1;
    GLint base_color_texture = -1;
    GLint metallic_roughness_texture = -1;
    GLint normal_texture = -1;
    GLint occlusion_texture = -1;
    GLint emissive_texture = -1;
    GLint diffuse_environment = -1;
    GLint specular_environment = -1;
    GLint environment_brdf_lut = -1;
    GLint texture_texcoord_sets = -1;
    GLint texture_offsets = -1;
    GLint texture_scales = -1;
    GLint texture_rotations = -1;
    GLint alpha_mode = -1;
    GLint alpha_cutoff = -1;
    GLint unlit = -1;
    GLint clipping_section_plane_enabled = -1;
    GLint clipping_section_plane_normal = -1;
    GLint clipping_section_plane_offset = -1;
    GLint clipping_retain_positive_half_space = -1;
    GLint clipping_box_count = -1;
    GLint clipping_box_minimums = -1;
    GLint clipping_box_maximums = -1;
    GLint transmission_factor = -1;
    GLint camera_near_plane = -1;
    GLint thickness_factor = -1;
    GLint attenuation_distance = -1;
    GLint attenuation_color = -1;
    GLint clearcoat_factor = -1;
    GLint clearcoat_roughness_factor = -1;
    GLint clearcoat_normal_scale = -1;
    GLint clearcoat_uses_tangent_basis = -1;
    GLint has_extension_textures = -1;
    GLint specular_texture = -1;
    GLint specular_color_texture = -1;
    GLint transmission_texture = -1;
    GLint thickness_texture = -1;
    GLint clearcoat_texture = -1;
    GLint clearcoat_roughness_texture = -1;
    GLint clearcoat_normal_texture = -1;
    GLint transmission_scene = -1;
    GLint has_transmission_scene = -1;

    [[nodiscard]] bool valid(bool opaque_extensions = false) const noexcept;
};

struct RenderTargetView {
    GLuint framebuffer = 0;
    Extent2D extent;
    bool valid = false;
    DepthRasterState depth;
};

void configure_indexed_pass_state(RenderTargetView target, GLuint program) noexcept;
void configure_display_pass(GLuint framebuffer, Extent2D extent,
                            const DisplayResolveResources& resolve) noexcept;

struct PickingTargetView {
    GLuint framebuffer = 0;
    Extent2D extent;
    bool valid = false;
    DepthRasterState depth;
};

struct MeshView {
    GLuint vertex_array = 0;
    std::uint32_t index_count = 0;
    std::uint8_t vertex_layout = 0;
};

struct PipelineView {
    GLuint program = 0;
    UniformLocations uniforms;
    std::optional<float>* environment_intensity = nullptr;
    std::optional<float>* environment_rotation = nullptr;
};

struct PickingReadback {
    std::uint32_t object_id = 0;
    std::uint32_t primitive_index = 0;
    std::uint32_t instance_index = 0;
    float depth = 1.0F;
};

void release_picking_resources(PickingResources& resources) noexcept;

} // namespace elf3d::backend::opengl::device_detail
