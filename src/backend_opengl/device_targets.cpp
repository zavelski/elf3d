#include <backend_opengl/backend_opengl.h>

#include <elf3d/graphics.h>

#include <glad/gl.h>

#include "device_display_shaders.hpp"
#include "device_occlusion.h"
#include "device_shared_preparation.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <graphics/graphics.h>
#include <memory>
#include <new>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

namespace elf3d::backend::opengl::device_detail {
[[nodiscard]] Result<std::unique_ptr<graphics::Texture2D>>
create_texture_2d(std::shared_ptr<OpenGLDeviceState> state,
                  const graphics::Texture2DDescription& description) noexcept;
[[nodiscard]] Result<GLuint> texture_object(const graphics::Texture2D* texture) noexcept;
[[nodiscard]] Result<void> read_display_pixels(GLuint texture, Extent2D extent,
                                               std::span<std::uint8_t> pixels) noexcept;
namespace {

void configure_framebuffer_clear_state(GLuint framebuffer, Extent2D extent) noexcept
{
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, static_cast<GLsizei>(extent.width), static_cast<GLsizei>(extent.height));
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_FRAMEBUFFER_SRGB);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthMask(GL_TRUE);
}

void delete_render_target_objects(GLuint framebuffer, GLuint linear_color_texture,
                                  GLuint display_framebuffer, GLuint display_texture,
                                  GLuint depth_renderbuffer) noexcept
{
    if (depth_renderbuffer != 0) {
        glDeleteRenderbuffers(1, &depth_renderbuffer);
    }
    if (display_texture != 0) {
        glDeleteTextures(1, &display_texture);
    }
    if (linear_color_texture != 0) {
        glDeleteTextures(1, &linear_color_texture);
    }
    if (display_framebuffer != 0) {
        glDeleteFramebuffers(1, &display_framebuffer);
    }
    if (framebuffer != 0) {
        glDeleteFramebuffers(1, &framebuffer);
    }
}

struct RenderTargetObjects {
    GLuint framebuffer = 0;
    GLuint linear_color_texture = 0;
    GLuint display_framebuffer = 0;
    GLuint display_texture = 0;
    GLuint depth_renderbuffer = 0;

    [[nodiscard]] bool valid() const noexcept
    {
        return framebuffer != 0 && linear_color_texture != 0 && display_framebuffer != 0 &&
               display_texture != 0 && depth_renderbuffer != 0;
    }
};

void delete_render_target_objects(const RenderTargetObjects& objects) noexcept
{
    delete_render_target_objects(objects.framebuffer, objects.linear_color_texture,
                                 objects.display_framebuffer, objects.display_texture,
                                 objects.depth_renderbuffer);
}

void configure_render_target_textures(const RenderTargetObjects& objects, Extent2D extent,
                                      GLenum depth_format) noexcept
{
    glBindTexture(GL_TEXTURE_2D, objects.linear_color_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, static_cast<GLsizei>(extent.width),
                 static_cast<GLsizei>(extent.height), 0, GL_RGBA, GL_HALF_FLOAT, nullptr);

    glBindTexture(GL_TEXTURE_2D, objects.display_texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, static_cast<GLsizei>(extent.width),
                 static_cast<GLsizei>(extent.height), 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);

    glBindRenderbuffer(GL_RENDERBUFFER, objects.depth_renderbuffer);
    glRenderbufferStorage(GL_RENDERBUFFER, depth_format, static_cast<GLsizei>(extent.width),
                          static_cast<GLsizei>(extent.height));
}

[[nodiscard]] bool configure_render_framebuffer(const RenderTargetObjects& objects) noexcept
{
    glBindFramebuffer(GL_FRAMEBUFFER, objects.framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           objects.linear_color_texture, 0);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                              objects.depth_renderbuffer);
    constexpr GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &draw_buffer);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

[[nodiscard]] bool configure_display_framebuffer(const RenderTargetObjects& objects) noexcept
{
    glBindFramebuffer(GL_FRAMEBUFFER, objects.display_framebuffer);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                           objects.display_texture, 0);
    constexpr GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
    glDrawBuffers(1, &draw_buffer);
    return glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
}

[[nodiscard]] Result<RenderTargetObjects> create_render_target_objects(Extent2D extent,
                                                                       GLenum depth_format) noexcept
{
    AllocationStateGuard state_guard;
    RenderTargetObjects objects;
    glGenFramebuffers(1, &objects.framebuffer);
    glGenFramebuffers(1, &objects.display_framebuffer);
    std::array<GLuint, 2> color_textures{};
    glGenTextures(static_cast<GLsizei>(color_textures.size()), color_textures.data());
    objects.linear_color_texture = color_textures[0];
    objects.display_texture = color_textures[1];
    glGenRenderbuffers(1, &objects.depth_renderbuffer);
    if (!objects.valid()) {
        delete_render_target_objects(objects);
        return Error{ErrorCode::framebuffer_creation_failed,
                     "OpenGL failed to allocate viewport framebuffer objects"};
    }

    configure_render_target_textures(objects, extent, depth_format);
    if (!configure_render_framebuffer(objects)) {
        delete_render_target_objects(objects);
        return Error{ErrorCode::framebuffer_incomplete,
                     "The OpenGL viewport framebuffer is incomplete"};
    }
    if (!configure_display_framebuffer(objects)) {
        delete_render_target_objects(objects);
        return Error{ErrorCode::framebuffer_incomplete,
                     "The OpenGL viewport display framebuffer is incomplete"};
    }
    return objects;
}

void delete_picking_objects(GLuint framebuffer, GLuint id_texture,
                            GLuint depth_renderbuffer) noexcept
{
    if (depth_renderbuffer != 0) {
        glDeleteRenderbuffers(1, &depth_renderbuffer);
    }
    if (id_texture != 0) {
        glDeleteTextures(1, &id_texture);
    }
    if (framebuffer != 0) {
        glDeleteFramebuffers(1, &framebuffer);
    }
}

class OpenGLRenderTarget final : public graphics::RenderTarget, public ColorTextureResolver {
  public:
    explicit OpenGLRenderTarget(std::shared_ptr<OpenGLDeviceState> state) noexcept
        : state_(std::move(state))
    {
    }

    ~OpenGLRenderTarget() override
    {
        release();
    }

    [[nodiscard]] Extent2D extent() const noexcept override
    {
        return extent_;
    }

    [[nodiscard]] Result<void> resize(Extent2D extent) noexcept override
    {
        const Result<void> validation = state_->validate_operation();
        if (!validation) {
            return validation.error();
        }
        if (extent == extent_) {
            return {};
        }
        if (extent.width == 0 || extent.height == 0) {
            release();

            extent_ = extent;
            return {};
        }
        if (!state_->supports(extent)) {
            return Error{ErrorCode::invalid_viewport_dimensions,
                         "Viewport dimensions exceed the OpenGL texture-size limit"};
        }

        Result<RenderTargetObjects> objects_result =
            create_render_target_objects(extent, state_->depth().format());
        if (!objects_result) {
            return objects_result.error();
        }

        const RenderTargetObjects objects = objects_result.value();
        std::unique_ptr<graphics::Texture2D> replacement_snapshot;
        if (transmission_scene_) {
            auto snapshot = allocate_transmission_scene(extent);
            if (!snapshot) {
                delete_render_target_objects(objects);
                return snapshot.error();
            }
            replacement_snapshot = std::move(snapshot).value();
        }

        Result<TextureHandle> handle_result =
            state_->register_texture(objects.display_texture, extent, this);
        if (!handle_result) {
            delete_render_target_objects(objects);
            return handle_result.error();
        }

        release();
        transmission_scene_ = std::move(replacement_snapshot);
        framebuffer_ = objects.framebuffer;
        linear_color_texture_ = objects.linear_color_texture;
        display_framebuffer_ = objects.display_framebuffer;
        display_texture_ = objects.display_texture;
        depth_renderbuffer_ = objects.depth_renderbuffer;
        color_texture_handle_ = std::move(handle_result).value();
        extent_ = extent;
        display_stale_ = true;
        return {};
    }

    [[nodiscard]] Result<void> clear(Color4 color) noexcept override
    {
        const Result<void> validation = state_->validate_operation();
        if (!validation) {
            return validation.error();
        }
        if (!is_valid()) {
            return {};
        }

        RenderStateGuard state_guard;
        configure_framebuffer_clear_state(framebuffer_, extent_);
        background_color_ = color;
        // Keep geometric coverage in HDR alpha. Resolve restores the requested
        // background alpha; RGB and material blending retain the existing path.
        glClearColor(color.red, color.green, color.blue, 0.0F);
        glClearDepth(state_->depth().clear_value());
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        display_stale_ = true;
        return {};
    }

    void set_display_transform(const DisplayTransform& transform) noexcept override
    {
        if (display_transform_ != transform) {
            display_transform_ = transform;
            display_stale_ = true;
        }
    }

    [[nodiscard]] Result<GLuint> prepare_occlusion() noexcept
    {
        if (occlusion_.surfaces == 0) {
            const auto shader =
                ensure_auxiliary_graphics(state_, ShaderPipelineKind::ambient_occlusion);
            if (!shader)
                return shader.error();
            const auto created =
                occlusion_.create(extent_, linear_color_texture_, depth_renderbuffer_);
            if (!created)
                return created.error();
        }
        return occlusion_.surfaces;
    }

    void composite_occlusion(Float2 projection, float strength) const noexcept
    {
        occlusion_.apply(state_->shared_resources().ambient_occlusion, extent_, framebuffer_,
                         projection, strength);
    }

    [[nodiscard]] std::uint64_t ambient_occlusion_bytes() const noexcept override
    {
        return occlusion_.bytes(extent_);
    }

    [[nodiscard]] Result<graphics::Texture2D*> prepare_transmission_scene() noexcept override
    {
        const auto validation = state_->validate_operation();
        if (!validation)
            return validation.error();
        if (!is_valid())
            return Error{ErrorCode::texture_unavailable, "Transmission requires a valid viewport"};
        if (!transmission_scene_) {
            auto snapshot = allocate_transmission_scene(extent_);
            if (!snapshot)
                return snapshot.error();
            transmission_scene_ = std::move(snapshot).value();
        }
        return transmission_scene_.get();
    }
    [[nodiscard]] Result<void> capture_transmission_scene() noexcept override
    {
        const auto validation = state_->validate_operation();
        if (!validation)
            return validation.error();
        if (!is_valid() || !transmission_scene_)
            return Error{ErrorCode::texture_unavailable, "Transmission snapshot was not prepared"};
        auto texture = texture_object(transmission_scene_.get());
        if (!texture)
            return texture.error();
        RenderStateGuard guard;
        glBindFramebuffer(GL_READ_FRAMEBUFFER, framebuffer_);
        glActiveTexture(GL_TEXTURE15);
        glBindTexture(GL_TEXTURE_2D, texture.value());
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, static_cast<GLsizei>(extent_.width),
                            static_cast<GLsizei>(extent_.height));
        glGenerateMipmap(GL_TEXTURE_2D);
        if (glGetError() != GL_NO_ERROR)
            return Error{ErrorCode::gpu_texture_upload_failed,
                         "OpenGL transmission snapshot copy failed"};
        return {};
    }
    [[nodiscard]] std::uint64_t transmission_scene_bytes() const noexcept override
    {
        if (!transmission_scene_)
            return 0;
        std::uint64_t bytes = 0;
        auto width = extent_.width, height = extent_.height;
        while (true) {
            bytes += static_cast<std::uint64_t>(width) * height * 8U;
            if (width == 1 && height == 1)
                return bytes;
            width = std::max(width / 2U, 1U);
            height = std::max(height / 2U, 1U);
        }
    }
    [[nodiscard]] TextureHandle color_texture() const noexcept override
    {
        return color_texture_handle_;
    }

    [[nodiscard]] bool is_valid() const noexcept override
    {
        return framebuffer_ != 0 && linear_color_texture_ != 0 && display_framebuffer_ != 0 &&
               display_texture_ != 0 && depth_renderbuffer_ != 0 &&
               color_texture_handle_.is_valid() && extent_.width != 0 && extent_.height != 0;
    }

    [[nodiscard]] std::uintptr_t backend_resource_token() const noexcept override
    {
        return opengl_resource_token();
    }

    [[nodiscard]] DepthRasterState depth() const noexcept
    {
        return state_->depth();
    }

    [[nodiscard]] GLuint framebuffer() const noexcept
    {
        return framebuffer_;
    }

    [[nodiscard]] Result<void> read_color_pixels(std::span<std::uint8_t> pixels) override
    {
        const Result<void> validation = state_->validate_operation();
        if (!validation) {
            return validation.error();
        }
        if (!is_valid()) {
            return Error{ErrorCode::texture_unavailable, "Viewport image is unavailable"};
        }
        const Result<void> resolved = resolve_color_texture();
        if (!resolved) {
            return resolved.error();
        }

        return read_display_pixels(display_texture_, extent_, pixels);
    }

    void mark_display_stale() noexcept
    {
        display_stale_ = true;
    }

    [[nodiscard]] Result<void> resolve_color_texture() override
    {
        const Result<void> validation = state_->validate_operation();
        if (!validation) {
            return validation.error();
        }
        if (!is_valid() || !display_stale_) {
            return {};
        }

        const Result<void> resources = ensure_display_resolve_resources();
        if (!resources) {
            return resources.error();
        }

        RenderStateGuard state_guard;
        state_guard.configure_clip_space(state_->depth());
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, display_framebuffer_);
        glViewport(0, 0, static_cast<GLsizei>(extent_.width), static_cast<GLsizei>(extent_.height));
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
        glUseProgram(state_->shared_resources().display_resolve.program);
        glBindVertexArray(state_->shared_resources().display_resolve.vertex_array);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, linear_color_texture_);
        glUniform1i(state_->shared_resources().display_resolve.texture_uniform, 0);
        glUniform1f(state_->shared_resources().display_resolve.exposure_uniform,
                    display_transform_.exposure_ev);
        int tone_mapping = 0;
        if (display_transform_.tone_mapping == ToneMappingMode::pbr_neutral) {
            tone_mapping = 1;
        } else if (display_transform_.tone_mapping == ToneMappingMode::standard) {
            tone_mapping = 2;
        }

        glUniform1i(state_->shared_resources().display_resolve.tone_mapping_uniform, tone_mapping);
        const auto& resolve = state_->shared_resources().display_resolve;
        glUniform4f(resolve.background_color_uniform, background_color_.red,
                    background_color_.green, background_color_.blue, background_color_.alpha);
        glUniform1i(resolve.background_fixed_uniform,
                    display_transform_.background_mode == BackgroundDisplayMode::fixed ? 1 : 0);
        {
            const GpuTimingScope timing{*state_, GpuTimingKind::resolve};
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        if (glGetError() != GL_NO_ERROR) {
            return Error{ErrorCode::draw_submission_failed,
                         "OpenGL reported an error while resolving the viewport display texture"};
        }

        display_stale_ = false;
        return {};
    }

  private:
    [[nodiscard]] Result<std::unique_ptr<graphics::Texture2D>>
    allocate_transmission_scene(Extent2D extent) noexcept
    {
        graphics::Texture2DDescription description;
        description.extent = extent;
        description.format = graphics::TextureFormat::rgba16_float;
        description.wrap_u = description.wrap_v = graphics::TextureAddressMode::clamp_to_edge;
        description.min_filter = graphics::TextureFilterMode::linear_mipmap_linear;
        return create_texture_2d(state_, description);
    }
    [[nodiscard]] Result<void> ensure_display_resolve_resources()
    {
        return ensure_auxiliary_graphics(state_, ShaderPipelineKind::display_resolve);
    }
    void release() noexcept
    {
        if (color_texture_handle_.is_valid()) {
            state_->unregister_texture(color_texture_handle_);
        }
        if (state_->can_destroy_objects()) {
            if (occlusion_.surfaces != 0)
                occlusion_.release();
            delete_render_target_objects(framebuffer_, linear_color_texture_, display_framebuffer_,
                                         display_texture_, depth_renderbuffer_);
        }

        transmission_scene_.reset();
        framebuffer_ = 0;
        linear_color_texture_ = 0;
        display_framebuffer_ = 0;
        display_texture_ = 0;
        depth_renderbuffer_ = 0;
        color_texture_handle_ = {};
        display_stale_ = false;
    }

    std::shared_ptr<OpenGLDeviceState> state_;
    Extent2D extent_;
    GLuint framebuffer_ = 0;
    GLuint linear_color_texture_ = 0;
    GLuint display_framebuffer_ = 0;
    GLuint display_texture_ = 0;
    GLuint depth_renderbuffer_ = 0;
    TextureHandle color_texture_handle_;
    std::unique_ptr<graphics::Texture2D> transmission_scene_;
    OcclusionBuffers occlusion_;
    DisplayTransform display_transform_;
    Color4 background_color_;
    bool display_stale_ = false;
};

class OpenGLPickingTarget final : public graphics::PickingTarget {
  public:
    explicit OpenGLPickingTarget(std::shared_ptr<OpenGLDeviceState> state) noexcept
        : state_(std::move(state))
    {
    }

    ~OpenGLPickingTarget() override
    {
        release();
    }

    [[nodiscard]] Extent2D extent() const noexcept override
    {
        return extent_;
    }

    [[nodiscard]] Result<void> resize(Extent2D extent) noexcept override
    {
        const Result<void> validation = state_->validate_operation();
        if (!validation) {
            return validation.error();
        }
        if (extent == extent_) {
            return {};
        }
        if (extent.width == 0 || extent.height == 0) {
            release();
            extent_ = extent;
            return {};
        }
        if (!state_->supports(extent)) {
            return Error{ErrorCode::invalid_viewport_dimensions,
                         "Picking dimensions exceed the OpenGL texture-size limit"};
        }

        GLuint new_framebuffer = 0;
        GLuint new_id_texture = 0;
        GLuint new_depth_renderbuffer = 0;

        {
            AllocationStateGuard state_guard;

            glGenFramebuffers(1, &new_framebuffer);
            glGenTextures(1, &new_id_texture);
            glGenRenderbuffers(1, &new_depth_renderbuffer);
            if (new_framebuffer == 0 || new_id_texture == 0 || new_depth_renderbuffer == 0) {
                delete_picking_objects(new_framebuffer, new_id_texture, new_depth_renderbuffer);
                return Error{ErrorCode::framebuffer_creation_failed,
                             "OpenGL failed to allocate picking framebuffer objects"};
            }

            glBindTexture(GL_TEXTURE_2D, new_id_texture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32UI, static_cast<GLsizei>(extent.width),
                         static_cast<GLsizei>(extent.height), 0, GL_RGBA_INTEGER, GL_UNSIGNED_INT,
                         nullptr);

            glBindRenderbuffer(GL_RENDERBUFFER, new_depth_renderbuffer);
            glRenderbufferStorage(GL_RENDERBUFFER, state_->depth().format(),
                                  static_cast<GLsizei>(extent.width),
                                  static_cast<GLsizei>(extent.height));

            glBindFramebuffer(GL_FRAMEBUFFER, new_framebuffer);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                   new_id_texture, 0);
            glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                      new_depth_renderbuffer);
            constexpr GLenum draw_buffer = GL_COLOR_ATTACHMENT0;
            glDrawBuffers(1, &draw_buffer);

            const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
            if (status != GL_FRAMEBUFFER_COMPLETE) {
                delete_picking_objects(new_framebuffer, new_id_texture, new_depth_renderbuffer);
                return Error{ErrorCode::framebuffer_incomplete,
                             "The OpenGL picking framebuffer is incomplete"};
            }
        }

        release();
        framebuffer_ = new_framebuffer;
        id_texture_ = new_id_texture;
        depth_renderbuffer_ = new_depth_renderbuffer;
        extent_ = extent;
        return {};
    }

    [[nodiscard]] Result<void> clear() noexcept override
    {
        const Result<void> validation = state_->validate_operation();
        if (!validation) {
            return validation.error();
        }
        if (!is_valid()) {
            return {};
        }

        RenderStateGuard state_guard;
        configure_framebuffer_clear_state(framebuffer_, extent_);
        constexpr std::array<GLuint, 4> clear_ids{};
        glClearBufferuiv(GL_COLOR, 0, clear_ids.data());
        const GLfloat clear_depth = state_->depth().clear_value();
        glClearBufferfv(GL_DEPTH, 0, &clear_depth);
        return {};
    }

    [[nodiscard]] bool is_valid() const noexcept override
    {
        return framebuffer_ != 0 && id_texture_ != 0 && depth_renderbuffer_ != 0 &&
               extent_.width != 0 && extent_.height != 0;
    }

    [[nodiscard]] std::uintptr_t backend_resource_token() const noexcept override
    {
        return opengl_resource_token();
    }

    [[nodiscard]] DepthRasterState depth() const noexcept
    {
        return state_->depth();
    }

    [[nodiscard]] GLuint framebuffer() const noexcept
    {
        return framebuffer_;
    }

  private:
    void release() noexcept
    {
        if (state_->can_destroy_objects()) {
            delete_picking_objects(framebuffer_, id_texture_, depth_renderbuffer_);
        }
        framebuffer_ = 0;
        id_texture_ = 0;
        depth_renderbuffer_ = 0;
    }

    std::shared_ptr<OpenGLDeviceState> state_;
    Extent2D extent_;
    GLuint framebuffer_ = 0;
    GLuint id_texture_ = 0;
    GLuint depth_renderbuffer_ = 0;
};

} // namespace

Result<std::unique_ptr<graphics::RenderTarget>>
create_render_target(std::shared_ptr<OpenGLDeviceState> state, Extent2D initial_extent) noexcept
{
    const Result<void> validation = state->validate_operation();
    if (!validation) {
        return validation.error();
    }

    try {
        auto target = std::make_unique<OpenGLRenderTarget>(std::move(state));
        const Result<void> resize_result = target->resize(initial_extent);
        if (!resize_result) {
            return resize_result.error();
        }
        return std::unique_ptr<graphics::RenderTarget>{std::move(target)};
    } catch (const std::bad_alloc&) {
        fatal_opengl_allocation_failure();
    } catch (...) {
        fatal_unexpected_opengl_boundary_exception();
    }
}

Result<std::unique_ptr<graphics::PickingTarget>>
create_picking_target(std::shared_ptr<OpenGLDeviceState> state, Extent2D initial_extent) noexcept
{
    const Result<void> validation = state->validate_operation();
    if (!validation) {
        return validation.error();
    }

    try {
        auto target = std::make_unique<OpenGLPickingTarget>(std::move(state));
        const Result<void> resize_result = target->resize(initial_extent);
        if (!resize_result) {
            return resize_result.error();
        }
        return std::unique_ptr<graphics::PickingTarget>{std::move(target)};
    } catch (const std::bad_alloc&) {
        fatal_opengl_allocation_failure();
    } catch (...) {
        fatal_unexpected_opengl_boundary_exception();
    }
}

bool supports_reversed_depth() noexcept
{
    AllocationStateGuard guard;
    GLuint framebuffer = 0;
    GLuint color = 0;
    GLuint depth = 0;
    glGenFramebuffers(1, &framebuffer);
    glGenTextures(1, &color);
    glGenRenderbuffers(1, &depth);
    bool supported = framebuffer != 0 && color != 0 && depth != 0;
    if (supported) {
        glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
        glBindRenderbuffer(GL_RENDERBUFFER, depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT32F, 1, 1);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depth);
        glBindTexture(GL_TEXTURE_2D, color);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, 1, 1, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        const bool color_complete =
            glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA32UI, 1, 1, 0, GL_RGBA_INTEGER, GL_UNSIGNED_INT,
                     nullptr);
        supported =
            color_complete && glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    }
    glDeleteRenderbuffers(1, &depth);
    glDeleteTextures(1, &color);
    glDeleteFramebuffers(1, &framebuffer);
    const bool succeeded = glGetError() == GL_NO_ERROR;
    return supported && succeeded;
}

Result<RenderTargetView> render_target_view(graphics::RenderTarget& target) noexcept
{
    if (target.backend_resource_token() != opengl_resource_token()) {
        return Error{ErrorCode::backend_mismatch, "The render target does not belong to OpenGL"};
    }
    auto& opengl_target = static_cast<OpenGLRenderTarget&>(target);
    return RenderTargetView{opengl_target.framebuffer(), opengl_target.extent(),
                            opengl_target.is_valid(), opengl_target.depth()};
}

Result<PickingTargetView> picking_target_view(graphics::PickingTarget& target) noexcept
{
    if (target.backend_resource_token() != opengl_resource_token()) {
        return Error{ErrorCode::backend_mismatch, "The picking target does not belong to OpenGL"};
    }
    auto& opengl_target = static_cast<OpenGLPickingTarget&>(target);
    return PickingTargetView{opengl_target.framebuffer(), opengl_target.extent(),
                             opengl_target.is_valid(), opengl_target.depth()};
}

void mark_render_target_stale(graphics::RenderTarget& target) noexcept
{
    static_cast<OpenGLRenderTarget&>(target).mark_display_stale();
}

Result<GLuint> prepare_occlusion_target(graphics::RenderTarget& target) noexcept
{
    return static_cast<OpenGLRenderTarget&>(target).prepare_occlusion();
}

void apply_occlusion(graphics::RenderTarget& target, Float2 projection, float strength) noexcept
{
    static_cast<OpenGLRenderTarget&>(target).composite_occlusion(projection, strength);
}

graphics::GraphicsPipelineDescription display_program_sources() noexcept
{
    return {display_resolve_vertex_shader_source, display_resolve_fragment_shader_source};
}
} // namespace elf3d::backend::opengl::device_detail
