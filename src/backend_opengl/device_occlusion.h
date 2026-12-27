#pragma once

#include <elf3d/core/result.h>
#include <elf3d/graphics.h>
#include <glad/gl.h>
#include <graphics/graphics.h>

#include <cstdint>

namespace elf3d::backend::opengl::device_detail {
struct OcclusionProgram;

// Owned by one render target. Only the two original attachments are shared.
struct OcclusionBuffers {
    GLuint surfaces = 0;
    GLuint estimate = 0;
    GLuint diffuse = 0;
    GLuint depth = 0;
    GLuint obscurance = 0;

    [[nodiscard]] Result<void> create(Extent2D extent, GLuint color, GLuint depth_buffer) noexcept;
    void release() noexcept;
    [[nodiscard]] std::uint64_t bytes(Extent2D extent) const noexcept;
    void apply(const OcclusionProgram& shader, Extent2D extent, GLuint framebuffer,
               Float2 projection, float strength) const noexcept;
};

[[nodiscard]] Result<GLuint> prepare_occlusion_target(graphics::RenderTarget& target) noexcept;
void apply_occlusion(graphics::RenderTarget& target, Float2 projection, float strength) noexcept;
} // namespace elf3d::backend::opengl::device_detail
