#include <backend_opengl/backend_opengl.h>

#include <elf3d/core/assert.h>
#include <elf3d/graphics.h>

#include <glad/gl.h>

#include "device_internal.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <graphics/graphics.h>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace elf3d::backend::opengl::device_detail {
namespace {

constinit const int opengl_resource_token_anchor = 0;

} // namespace

[[noreturn]] void fatal_opengl_allocation_failure() noexcept
{
    fatal_error("Elf3D OpenGL backend memory allocation failed");
}

[[noreturn]] void fatal_unexpected_opengl_boundary_exception() noexcept
{
    fatal_error("Elf3D OpenGL backend encountered an unexpected exception");
}

std::uintptr_t opengl_resource_token() noexcept
{
    return reinterpret_cast<std::uintptr_t>(&opengl_resource_token_anchor);
}

bool is_opengl_texture(const graphics::Texture2D* texture) noexcept
{
    return texture == nullptr || texture->backend_resource_token() == opengl_resource_token();
}

[[nodiscard]] GpuTimerQueryRing& gpu_timing_ring(std::array<GpuTimerQueryRing, 4>& rings,
                                                 GpuTimingKind kind) noexcept
{
    auto ring = rings.begin();
    switch (kind) {
    case GpuTimingKind::main:
        return *ring;
    case GpuTimingKind::picking:
        return *std::next(ring);
    case GpuTimingKind::resolve:
        return *std::next(ring, 2);
    case GpuTimingKind::hidden_edges:
        return *std::next(ring, 3);
    }
    return *ring;
}

bool GpuTimerQueryRing::begin() noexcept
{
    poll();
    GLint current_query = 0;
    glGetQueryiv(GL_TIME_ELAPSED, GL_CURRENT_QUERY, &current_query);
    if (current_query != 0 || active_slot_.has_value()) {
        return false;
    }
    for (std::size_t offset = 0; offset < slot_count; ++offset) {
        const std::size_t slot = (next_slot_ + offset) % slot_count;
        if (pending_[slot]) {
            continue;
        }
        if (queries_[slot] == 0) {
            glGenQueries(1, &queries_[slot]);
        }
        if (queries_[slot] == 0) {
            return false;
        }

        glBeginQuery(GL_TIME_ELAPSED, queries_[slot]);
        pending_[slot] = true;
        submission_ids_[slot] = next_submission_id_++;
        active_slot_ = slot;
        next_slot_ = (slot + 1U) % slot_count;
        return true;
    }
    return false;
}

void GpuTimerQueryRing::end() noexcept
{
    if (!active_slot_.has_value()) {
        return;
    }

    glEndQuery(GL_TIME_ELAPSED);
    active_slot_.reset();
}

GpuTimingResult GpuTimerQueryRing::latest() noexcept
{
    poll();
    return latest_;
}

void GpuTimerQueryRing::release() noexcept
{
    if (active_slot_.has_value()) {
        glEndQuery(GL_TIME_ELAPSED);
        active_slot_.reset();
    }

    glDeleteQueries(static_cast<GLsizei>(queries_.size()), queries_.data());
    queries_ = {};
    pending_ = {};
    submission_ids_ = {};
    next_slot_ = 0;
    next_submission_id_ = 1;
    latest_submission_id_ = 0;
    latest_ = {};
}

void GpuTimerQueryRing::poll() noexcept
{
    for (std::size_t slot = 0; slot < slot_count; ++slot) {
        if (!pending_[slot] || active_slot_ == slot) {
            continue;
        }
        GLint available = GL_FALSE;
        glGetQueryObjectiv(queries_[slot], GL_QUERY_RESULT_AVAILABLE, &available);
        if (available == GL_FALSE) {
            continue;
        }
        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(queries_[slot], GL_QUERY_RESULT, &nanoseconds);
        if (submission_ids_[slot] > latest_submission_id_) {
            latest_.milliseconds = static_cast<double>(nanoseconds) / 1'000'000.0;
            latest_.available = true;
            latest_submission_id_ = submission_ids_[slot];
        }
        pending_[slot] = false;
    }
}

OpenGLDeviceState::OpenGLDeviceState(GLint maximum_texture_size, DepthRasterState depth) noexcept
    : owner_thread_(std::this_thread::get_id()), maximum_texture_size_(maximum_texture_size),
      depth_(depth)
{
}

Result<void> OpenGLDeviceState::validate_operation() const noexcept
{
    if (const auto thread = validate_thread(); !thread)
        return thread.error();
    if (glGetString(GL_VERSION) == nullptr)
        return Error{ErrorCode::graphics_context_unavailable, context_failure_message};
    return {};
}

Result<void> OpenGLDeviceState::validate_thread() const noexcept
{
    if (!operational_) {
        return Error{ErrorCode::graphics_shutdown, "The OpenGL backend has shut down"};
    }
    if (std::this_thread::get_id() != owner_thread_) {
        return Error{ErrorCode::graphics_thread_violation, thread_failure_message};
    }
    return {};
}

bool OpenGLDeviceState::can_destroy_objects() const noexcept
{
    return operational_ && std::this_thread::get_id() == owner_thread_ &&
           glGetString(GL_VERSION) != nullptr;
}

bool OpenGLDeviceState::supports(Extent2D extent) const noexcept
{
    const auto maximum = static_cast<std::uint32_t>(maximum_texture_size_);
    return extent.width <= maximum && extent.height <= maximum &&
           extent.width <= static_cast<std::uint32_t>(std::numeric_limits<GLsizei>::max()) &&
           extent.height <= static_cast<std::uint32_t>(std::numeric_limits<GLsizei>::max());
}

Result<TextureHandle> OpenGLDeviceState::register_texture(GLuint texture, Extent2D extent,
                                                          ColorTextureResolver* resolver)
{
    try {
        std::uint64_t candidate = next_texture_handle_++;
        if (candidate == 0) {
            candidate = next_texture_handle_++;
        }

        texture_records_.emplace(candidate, TextureRecord{texture, extent, resolver});
        return detail::TextureHandleAccess::create(candidate);
    } catch (const std::bad_alloc&) {
        fatal_opengl_allocation_failure();
    } catch (...) {
        fatal_unexpected_opengl_boundary_exception();
    }
}

void OpenGLDeviceState::unregister_texture(TextureHandle handle) noexcept
{
    texture_records_.erase(detail::TextureHandleAccess::value(handle));
}

Result<OpenGLTextureView> OpenGLDeviceState::native_texture_view(TextureHandle handle) const
{
    const Result<void> validation = validate_operation();
    if (!validation) {
        return validation.error();
    }
    if (!handle.is_valid()) {
        return Error{ErrorCode::texture_unavailable, "The texture handle is invalid"};
    }

    const auto record = texture_records_.find(detail::TextureHandleAccess::value(handle));
    if (record == texture_records_.end()) {
        return Error{ErrorCode::texture_unavailable,
                     "The texture handle is stale or does not belong to this device"};
    }
    if (record->second.resolver != nullptr) {
        const Result<void> resolve_result = record->second.resolver->resolve_color_texture();
        if (!resolve_result) {
            return resolve_result.error();
        }
    }

    return OpenGLTextureView{static_cast<std::uintptr_t>(record->second.texture),
                             record->second.extent};
}

bool OpenGLDeviceState::begin_gpu_timing(GpuTimingKind kind) noexcept
{
    if (kind == GpuTimingKind::main)
        main_timing_has_hidden_edges_ = false;
    else if (kind == GpuTimingKind::hidden_edges)
        main_timing_has_hidden_edges_ = true;
    return gpu_timing_ring(gpu_timing_rings_, kind).begin();
}

void OpenGLDeviceState::end_gpu_timing(GpuTimingKind kind) noexcept
{
    gpu_timing_ring(gpu_timing_rings_, kind).end();
}

GpuTimingResult OpenGLDeviceState::latest_gpu_timing(GpuTimingKind kind) noexcept
{
    const auto visible = gpu_timing_ring(gpu_timing_rings_, kind).latest();
    if (kind != GpuTimingKind::main || !main_timing_has_hidden_edges_)
        return visible;
    const auto hidden = gpu_timing_ring(gpu_timing_rings_, GpuTimingKind::hidden_edges).latest();
    return {visible.milliseconds + hidden.milliseconds, visible.available && hidden.available};
}

void OpenGLDeviceState::shut_down() noexcept
{
    if (can_destroy_objects()) {
        release_shared_shader_resources(shared_resources_);
        for (GpuTimerQueryRing& ring : gpu_timing_rings_) {
            ring.release();
        }
    }
    operational_ = false;
}

GpuTimingScope::GpuTimingScope(OpenGLDeviceState& state, GpuTimingKind kind) noexcept
    : state_(state), kind_(kind), active_(state.begin_gpu_timing(kind))
{
}

GpuTimingScope::~GpuTimingScope()
{
    if (active_) {
        state_.end_gpu_timing(kind_);
    }
}

AllocationStateGuard::AllocationStateGuard() noexcept
{
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_framebuffer_);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_framebuffer_);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer_);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active_texture_);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture_2d_);
    glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &texture_cube_);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &pixel_unpack_buffer_);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack_alignment_);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertex_array_);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_buffer_);
}

AllocationStateGuard::~AllocationStateGuard()
{
    glActiveTexture(static_cast<GLenum>(active_texture_));
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_2d_));
    glBindTexture(GL_TEXTURE_CUBE_MAP, static_cast<GLuint>(texture_cube_));
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, static_cast<GLuint>(pixel_unpack_buffer_));
    glPixelStorei(GL_UNPACK_ALIGNMENT, unpack_alignment_);
    glBindVertexArray(static_cast<GLuint>(vertex_array_));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_buffer_));
    glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(renderbuffer_));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_framebuffer_));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_framebuffer_));
}

RenderStateGuard::RenderStateGuard() noexcept
{
    constexpr std::array<GLenum, 14> texture_2d_units{
        GL_TEXTURE0,  GL_TEXTURE1,  GL_TEXTURE2,  GL_TEXTURE3,  GL_TEXTURE4,
        GL_TEXTURE7,  GL_TEXTURE8,  GL_TEXTURE9,  GL_TEXTURE10, GL_TEXTURE11,
        GL_TEXTURE12, GL_TEXTURE13, GL_TEXTURE14, GL_TEXTURE15};
    constexpr std::array<GLenum, 2> texture_cube_units{GL_TEXTURE5, GL_TEXTURE6};
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_framebuffer_);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_framebuffer_);
    glGetIntegerv(GL_VIEWPORT, viewport_.data());
    glGetFloatv(GL_COLOR_CLEAR_VALUE, clear_color_.data());
    glGetDoublev(GL_DEPTH_CLEAR_VALUE, &depth_clear_value_);
    glGetBooleanv(GL_COLOR_WRITEMASK, color_mask_.data());
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_mask_);
    scissor_enabled_ = glIsEnabled(GL_SCISSOR_TEST);
    framebuffer_srgb_enabled_ = glIsEnabled(GL_FRAMEBUFFER_SRGB);
    depth_test_enabled_ = glIsEnabled(GL_DEPTH_TEST);
    cull_face_enabled_ = glIsEnabled(GL_CULL_FACE);
    blend_enabled_ = glIsEnabled(GL_BLEND);
    stencil_test_enabled_ = glIsEnabled(GL_STENCIL_TEST);
    depth_clamp_enabled_ = glIsEnabled(GL_DEPTH_CLAMP);
    polygon_offset_fill_enabled_ = glIsEnabled(GL_POLYGON_OFFSET_FILL);
    primitive_restart_enabled_ = glIsEnabled(GL_PRIMITIVE_RESTART);
    rasterizer_discard_enabled_ = glIsEnabled(GL_RASTERIZER_DISCARD);
    glGetIntegerv(GL_CURRENT_PROGRAM, &program_);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vertex_array_);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &array_buffer_);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &active_texture_);
    for (std::size_t index = 0; index < texture_2d_units_.size(); ++index) {
        glActiveTexture(texture_2d_units[index]);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &texture_2d_units_[index]);
        capture_sampler_binding(texture_2d_units[index] - GL_TEXTURE0);
    }
    for (std::size_t index = 0; index < texture_cube_units_.size(); ++index) {
        glActiveTexture(texture_cube_units[index]);
        glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &texture_cube_units_[index]);
        capture_sampler_binding(texture_cube_units[index] - GL_TEXTURE0);
    }
    glActiveTexture(static_cast<GLenum>(active_texture_));
    glGetIntegerv(GL_DEPTH_FUNC, &depth_function_);
    glGetIntegerv(GL_BLEND_SRC_RGB, &blend_source_rgb_);
    glGetIntegerv(GL_BLEND_DST_RGB, &blend_destination_rgb_);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend_source_alpha_);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &blend_destination_alpha_);
    glGetIntegerv(GL_BLEND_EQUATION_RGB, &blend_equation_rgb_);
    glGetIntegerv(GL_BLEND_EQUATION_ALPHA, &blend_equation_alpha_);
    glGetIntegerv(GL_CULL_FACE_MODE, &cull_face_mode_);
    glGetIntegerv(GL_FRONT_FACE, &front_face_);
    glGetIntegerv(GL_POLYGON_MODE, polygon_mode_.data());
    glGetDoublev(GL_DEPTH_RANGE, depth_range_.data());
}

void RenderStateGuard::capture_sampler_binding(std::size_t unit) noexcept
{
    // Query the already active unit together with its texture binding.
    glGetIntegerv(GL_SAMPLER_BINDING, &samplers_[unit]);
    if (samplers_[unit] != 0)
        glBindSampler(static_cast<GLuint>(unit), 0);
}

void RenderStateGuard::enable_seamless_cube_map() noexcept
{
    if (glIsEnabled(GL_TEXTURE_CUBE_MAP_SEAMLESS) == GL_FALSE) {
        glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
        restore_seamless_cube_map_ = true;
    }
}

void RenderStateGuard::configure_clip_space(DepthRasterState depth) noexcept
{
    if (depth.clip_control == nullptr) {
        return;
    }
    glGetIntegerv(GL_CLIP_ORIGIN, &clip_origin_);
    glGetIntegerv(GL_CLIP_DEPTH_MODE, &clip_depth_mode_);
    const GLenum mode = depth.reversed() ? GL_ZERO_TO_ONE : GL_NEGATIVE_ONE_TO_ONE;
    if (clip_origin_ != GL_LOWER_LEFT || clip_depth_mode_ != static_cast<GLint>(mode)) {
        restore_clip_control_ = depth.clip_control;
        depth.clip_control(GL_LOWER_LEFT, mode);
    }
}

RenderStateGuard::~RenderStateGuard()
{
    if (restore_clip_control_ != nullptr) {
        restore_clip_control_(static_cast<GLenum>(clip_origin_),
                              static_cast<GLenum>(clip_depth_mode_));
    }
    constexpr std::array<GLenum, 14> texture_2d_units{
        GL_TEXTURE0,  GL_TEXTURE1,  GL_TEXTURE2,  GL_TEXTURE3,  GL_TEXTURE4,
        GL_TEXTURE7,  GL_TEXTURE8,  GL_TEXTURE9,  GL_TEXTURE10, GL_TEXTURE11,
        GL_TEXTURE12, GL_TEXTURE13, GL_TEXTURE14, GL_TEXTURE15};
    constexpr std::array<GLenum, 2> texture_cube_units{GL_TEXTURE5, GL_TEXTURE6};
    set_enabled(GL_SCISSOR_TEST, scissor_enabled_);
    set_enabled(GL_FRAMEBUFFER_SRGB, framebuffer_srgb_enabled_);
    set_enabled(GL_DEPTH_TEST, depth_test_enabled_);
    set_enabled(GL_CULL_FACE, cull_face_enabled_);
    set_enabled(GL_BLEND, blend_enabled_);
    set_enabled(GL_STENCIL_TEST, stencil_test_enabled_);
    set_enabled(GL_DEPTH_CLAMP, depth_clamp_enabled_);
    set_enabled(GL_POLYGON_OFFSET_FILL, polygon_offset_fill_enabled_);
    set_enabled(GL_PRIMITIVE_RESTART, primitive_restart_enabled_);
    set_enabled(GL_RASTERIZER_DISCARD, rasterizer_discard_enabled_);
    if (restore_seamless_cube_map_)
        glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glColorMask(color_mask_[0], color_mask_[1], color_mask_[2], color_mask_[3]);
    glDepthMask(depth_mask_);
    glDepthFunc(static_cast<GLenum>(depth_function_));
    glBlendFuncSeparate(
        static_cast<GLenum>(blend_source_rgb_), static_cast<GLenum>(blend_destination_rgb_),
        static_cast<GLenum>(blend_source_alpha_), static_cast<GLenum>(blend_destination_alpha_));
    glBlendEquationSeparate(static_cast<GLenum>(blend_equation_rgb_),
                            static_cast<GLenum>(blend_equation_alpha_));
    glCullFace(static_cast<GLenum>(cull_face_mode_));
    glFrontFace(static_cast<GLenum>(front_face_));
    glPolygonMode(GL_FRONT, static_cast<GLenum>(polygon_mode_[0]));
    glPolygonMode(GL_BACK, static_cast<GLenum>(polygon_mode_[1]));
    glDepthRange(depth_range_[0], depth_range_[1]);
    glClearColor(clear_color_[0], clear_color_[1], clear_color_[2], clear_color_[3]);
    glClearDepth(depth_clear_value_);
    glViewport(viewport_[0], viewport_[1], viewport_[2], viewport_[3]);
    glUseProgram(static_cast<GLuint>(program_));
    glBindVertexArray(static_cast<GLuint>(vertex_array_));
    glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(array_buffer_));
    for (std::size_t index = 0; index < texture_2d_units_.size(); ++index) {
        glActiveTexture(texture_2d_units[index]);
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture_2d_units_[index]));
    }
    for (std::size_t index = 0; index < texture_cube_units_.size(); ++index) {
        glActiveTexture(texture_cube_units[index]);
        glBindTexture(GL_TEXTURE_CUBE_MAP, static_cast<GLuint>(texture_cube_units_[index]));
    }
    for (std::size_t index = 0; index < samplers_.size(); ++index) {
        if (samplers_[index] != 0)
            glBindSampler(static_cast<GLuint>(index), static_cast<GLuint>(samplers_[index]));
    }
    glActiveTexture(static_cast<GLenum>(active_texture_));
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, static_cast<GLuint>(draw_framebuffer_));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(read_framebuffer_));
}

void RenderStateGuard::set_enabled(GLenum capability, GLboolean enabled) noexcept
{
    if (enabled == GL_TRUE) {
        glEnable(capability);
    } else {
        glDisable(capability);
    }
}

void configure_indexed_pass_state(RenderTargetView target, GLuint program) noexcept
{
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target.framebuffer);
    glViewport(0, 0, static_cast<GLsizei>(target.extent.width),
               static_cast<GLsizei>(target.extent.height));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glBlendEquationSeparate(GL_FUNC_ADD, GL_FUNC_ADD);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_CLAMP);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_PRIMITIVE_RESTART);
    glDisable(GL_RASTERIZER_DISCARD);
    glEnable(GL_DEPTH_TEST);
    glDepthRange(0.0, 1.0);
    glCullFace(GL_BACK);
    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glUseProgram(program);
}

void configure_display_pass(GLuint framebuffer, Extent2D extent,
                            const DisplayResolveResources& resolve) noexcept
{
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, static_cast<GLsizei>(extent.width), static_cast<GLsizei>(extent.height));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_DEPTH_CLAMP);
    glDisable(GL_POLYGON_OFFSET_FILL);
    glDisable(GL_PRIMITIVE_RESTART);
    glDisable(GL_RASTERIZER_DISCARD);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glUseProgram(resolve.program);
    glBindVertexArray(resolve.vertex_array);
}
} // namespace elf3d::backend::opengl::device_detail
