#include "device_occlusion.h"

#include "device_display_shaders.hpp"
#include "device_internal.hpp"
#include "device_occlusion_shaders.hpp"
#include "device_shared_preparation.h"
#include "device_shared_resources.h"

#include <array>

namespace elf3d::backend::opengl::device_detail {
namespace {
[[nodiscard]] Extent2D half_extent(Extent2D full) noexcept
{
    return {(full.width + 1U) / 2U, (full.height + 1U) / 2U};
}

void attach_texture(GLuint texture, GLenum attachment, Extent2D extent, GLint format) noexcept
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, format, static_cast<GLsizei>(extent.width),
                 static_cast<GLsizei>(extent.height), 0,
                 (format == GL_RGBA16F || format == GL_RGBA8) ? GL_RGBA : GL_RED, GL_FLOAT,
                 nullptr);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, attachment, GL_TEXTURE_2D, texture, 0);
}

void bind_pass(GLuint framebuffer, Extent2D extent) noexcept
{
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
    glViewport(0, 0, static_cast<GLsizei>(extent.width), static_cast<GLsizei>(extent.height));
}
} // namespace

Result<void> OutlineBuffer::begin(Extent2D extent, GLuint depth_buffer,
                                  const graphics::DrawIndexedDescription& draw) noexcept
{
    if (!framebuffer) {
        glGenFramebuffers(1, &framebuffer);
        glGenTextures(1, &texture);
        if (!framebuffer || !texture) {
            release();
            return Error{ErrorCode::framebuffer_creation_failed, "Cannot allocate outline mask"};
        }
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                                  depth_buffer);
        glActiveTexture(GL_TEXTURE0);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        attach_texture(texture, GL_COLOR_ATTACHMENT0, extent, GL_RGBA8);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glBindTexture(GL_TEXTURE_2D, 0);
        if (glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
            release();
            return Error{ErrorCode::framebuffer_creation_failed, "Incomplete outline target"};
        }
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
    if (width == 0) {
        constexpr std::array<GLfloat, 4> zero{};
        glClearBufferfv(GL_COLOR, 0, zero.data());
    }
    color = draw.outline_color;
    width = draw.outline_width_pixels;
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendEquation(GL_MAX);
    return {};
}

void OutlineBuffer::bind(const DisplayResolveResources& resolve) const noexcept
{
    glUniform4f(resolve.outline, color.x, color.y, color.z, width);
    glUniform1i(resolve.outline_mask, 1);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, width > 0 ? texture : 0);
}

void OutlineBuffer::release() noexcept
{
    glDeleteTextures(1, &texture);
    glDeleteFramebuffers(1, &framebuffer);
    *this = {};
}

graphics::GraphicsPipelineDescription occlusion_program_sources() noexcept
{
    return {display_resolve_vertex_shader_source, occlusion_fragment_shader_source};
}

Result<void> OcclusionBuffers::create(Extent2D extent, GLuint color, GLuint depth_buffer) noexcept
{
    AllocationStateGuard guard;
    glGenFramebuffers(1, &surfaces);
    glGenFramebuffers(1, &estimate);
    glGenTextures(1, &diffuse);
    glGenTextures(1, &depth);
    glGenTextures(1, &obscurance);
    if (!surfaces || !estimate || !diffuse || !depth || !obscurance) {
        release();
        return Error{ErrorCode::framebuffer_creation_failed, "Cannot allocate SSAO buffers"};
    }
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, surfaces);
    glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, color, 0);
    glFramebufferRenderbuffer(GL_DRAW_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER,
                              depth_buffer);
    attach_texture(diffuse, GL_COLOR_ATTACHMENT1, extent, GL_RGBA16F);
    attach_texture(depth, GL_COLOR_ATTACHMENT2, extent, GL_R32F);
    constexpr std::array<GLenum, 3> outputs{GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1,
                                            GL_COLOR_ATTACHMENT2};
    glDrawBuffers(static_cast<GLsizei>(outputs.size()), outputs.data());
    const auto status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, estimate);
    attach_texture(obscurance, GL_COLOR_ATTACHMENT0, half_extent(extent), GL_R8);
    const auto half_status = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER);
    if (glGetError() != GL_NO_ERROR || status != GL_FRAMEBUFFER_COMPLETE ||
        half_status != GL_FRAMEBUFFER_COMPLETE) {
        release();
        return Error{ErrorCode::framebuffer_incomplete, "Incomplete SSAO framebuffer"};
    }
    return {};
}

void OcclusionBuffers::release() noexcept
{
    const std::array buffers{surfaces, estimate};
    const std::array textures{diffuse, depth, obscurance};
    glDeleteFramebuffers(static_cast<GLsizei>(buffers.size()), buffers.data());
    glDeleteTextures(static_cast<GLsizei>(textures.size()), textures.data());
    *this = {};
}

std::uint64_t OcclusionBuffers::bytes(Extent2D extent) const noexcept
{
    if (!surfaces)
        return 0;
    const auto half = half_extent(extent);
    return std::uint64_t{12} * extent.width * extent.height +
           static_cast<std::uint64_t>(half.width) * half.height;
}

void OcclusionBuffers::apply(const OcclusionProgram& shader, Extent2D extent, GLuint framebuffer,
                             Float2 projection, float strength) const noexcept
{
    // The indexed pass owns the state guard, viewport origin and fill mode.
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glUseProgram(shader.program);
    glBindVertexArray(shader.vertex_array);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, depth);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, diffuse);
    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUniform1i(shader.depth, 0);
    glUniform1i(shader.diffuse, 1);
    glUniform1i(shader.obscurance, 2);
    glUniform2f(shader.projection, projection.x, projection.y);
    glUniform1f(shader.strength, strength);
    glUniform1i(shader.composite, GL_FALSE);
    bind_pass(estimate, half_extent(extent));
    glDrawArrays(GL_TRIANGLES, 0, 3);

    // Switch to the original framebuffer before sampling either MRT attachment.
    // Reverse subtraction preserves the HDR destination and its coverage.
    bind_pass(framebuffer, extent);
    glBindTexture(GL_TEXTURE_2D, obscurance);
    glUniform1i(shader.composite, GL_TRUE);
    glEnable(GL_BLEND);
    glBlendEquationSeparate(GL_FUNC_REVERSE_SUBTRACT, GL_FUNC_ADD);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}
} // namespace elf3d::backend::opengl::device_detail
