#include "auxiliary_preparation_checks.h"
#include <backend_opengl/device_occlusion.h>
#include <backend_opengl/device_shared_preparation.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>

namespace elf3d::backend::opengl::device_detail {
[[nodiscard]] Result<std::unique_ptr<graphics::RenderTarget>>
create_render_target(std::shared_ptr<OpenGLDeviceState> state, Extent2D extent) noexcept;
}
namespace {
using namespace elf3d;
using namespace elf3d::graphics;
using namespace elf3d::backend::opengl::device_detail;
using Phase = ShaderPreparationPhase;
[[nodiscard]] Error failure(const char* message)
{
    return {ErrorCode::shader_linking_failed, message};
}
class NativeState final {
  public:
    ~NativeState() noexcept
    {
        state_->shut_down();
    }
    [[nodiscard]] const std::shared_ptr<OpenGLDeviceState>& state() const noexcept
    {
        return state_;
    }
    [[nodiscard]] bool exclusive() const noexcept
    {
        return state_.use_count() == 1;
    }

  private:
    std::shared_ptr<OpenGLDeviceState> state_ = std::make_shared<OpenGLDeviceState>(4096);
};
class ForeignVertexState final {
  public:
    ForeignVertexState() noexcept
    {
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &old_array_);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &old_buffer_);
        glGetIntegerv(GL_CURRENT_PROGRAM, &old_program_);
        glGenVertexArrays(1, &array_);
        glGenBuffers(1, &buffer_);
        glBindVertexArray(array_);
        glBindBuffer(GL_ARRAY_BUFFER, buffer_);
    }
    ~ForeignVertexState() noexcept
    {
        glUseProgram(static_cast<GLuint>(old_program_));
        glBindVertexArray(static_cast<GLuint>(old_array_));
        glBindBuffer(GL_ARRAY_BUFFER, static_cast<GLuint>(old_buffer_));
        glDeleteVertexArrays(1, &array_);
        glDeleteBuffers(1, &buffer_);
    }
    ForeignVertexState(const ForeignVertexState&) = delete;
    ForeignVertexState& operator=(const ForeignVertexState&) = delete;
    [[nodiscard]] bool unchanged() const noexcept
    {
        GLint array = 0;
        GLint buffer = 0;
        GLint program = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &array);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &buffer);
        glGetIntegerv(GL_CURRENT_PROGRAM, &program);
        return static_cast<GLuint>(array) == array_ && static_cast<GLuint>(buffer) == buffer_ &&
               program == old_program_;
    }

  private:
    GLint old_array_ = 0;
    GLint old_buffer_ = 0;
    GLint old_program_ = 0;
    GLuint array_ = 0;
    GLuint buffer_ = 0;
};
[[nodiscard]] bool bounded_and_restored(const PipelinePreparationRequest& request,
                                        const PipelinePreparationStep& step,
                                        const ForeignVertexState& foreign)
{
    return step.driver_calls <= request.driver_call_limit && foreign.unchanged();
}
void count_phase(Phase phase, std::array<std::size_t, 3>& counts)
{
    if (phase == Phase::vertex_compile || phase == Phase::fragment_compile)
        ++counts[0];
    if (phase == Phase::link)
        ++counts[1];
    if (phase == Phase::uniforms)
        ++counts[2];
}
[[nodiscard]] Result<void> warm(Device& device, ShaderPipelineKind kind)
{
    std::array<std::size_t, 3> counts{};
    const ForeignVertexState foreign;
    for (unsigned unit = 0; unit < 128; ++unit) {
        const auto request = device.request_auxiliary_graphics(kind);
        if (!request)
            return request.error();
        const auto step = device.advance_auxiliary_graphics(kind);
        if (!step)
            return step.error();
        if (!bounded_and_restored(request.value(), step.value(), foreign))
            return failure(
                "Auxiliary shader exceeded its call allowance or changed foreign bindings");
        count_phase(request.value().phase, counts);
        if (step.value().ready) {
            if (counts != std::array<std::size_t, 3>{2, 1, auxiliary_uniform_count(kind)})
                return failure("Auxiliary shader compilation or bindings were not separate units");
            const auto repeated = device.advance_auxiliary_graphics(kind);
            return repeated && repeated.value().ready && repeated.value().driver_calls == 0
                       ? Result<void>{}
                       : Result<void>{failure("Ready auxiliary cache performed new work")};
        }
    }
    return failure("Auxiliary shader preparation did not finish");
}
[[nodiscard]] Result<void> retire(SharedGraphicsPreparation& preparation)
{
    const auto zero = preparation.advance_retirement({0, 0});
    if (!zero || zero.value().deleted_objects != 0 || zero.value().driver_calls != 0)
        return failure("Zero auxiliary retirement allowance deleted an object");
    for (unsigned unit = 0; unit < 12; ++unit) {
        const auto step = preparation.advance_retirement({1, 3});
        if (!step)
            return step.error();
        if (step.value().deleted_objects > 1 || step.value().driver_calls > 3)
            return failure("Auxiliary retirement exceeded its native object/call bound");
        if (step.value().complete)
            return {};
        if (!step.value().progressed)
            return failure("Auxiliary retirement failed to publish metadata progress");
    }
    return failure("Auxiliary preparation retirement did not finish");
}
[[nodiscard]] Result<void> abandoned(unsigned units, ShaderPipelineKind kind)
{
    NativeState owner;
    {
        SharedGraphicsPreparation preparation{owner.state(), kind};
        for (unsigned unit = 0; unit < units; ++unit) {
            const auto step = preparation.advance();
            if (!step)
                return step.error();
            if (step.value().ready)
                return failure("Abandon fixture unexpectedly committed its cache");
        }
        if (const auto cleaned = retire(preparation); !cleaned)
            return cleaned.error();
        if (preparation.request())
            return failure("Retired auxiliary preparation remained usable");
    }
    return owner.exclusive() && !owner.state()->shared_resources().ready(kind)
               ? Result<void>{}
               : Result<void>{
                     failure("Abandoned auxiliary preparation retained an owner or cache")};
}
[[nodiscard]] Result<void> finish_preparation(SharedGraphicsPreparation& preparation)
{
    for (unsigned unit = 0; unit < 128; ++unit) {
        const auto request = preparation.request();
        if (!request)
            return request.error();
        const auto step = preparation.advance();
        if (!step)
            return step.error();
        if (step.value().driver_calls > request.value().driver_call_limit)
            return failure("Redundant shader cleanup exceeded its call allowance");
        if (step.value().ready)
            return {};
    }
    return failure("Redundant auxiliary candidate did not finish retirement");
}
[[nodiscard]] Result<void> superseded()
{
    NativeState owner;
    {
        SharedGraphicsPreparation preparation{owner.state(), ShaderPipelineKind::display_resolve};
        for (unsigned unit = 0; unit < 2; ++unit) {
            const auto step = preparation.advance();
            if (!step)
                return step.error();
        }
        auto target = create_render_target(owner.state(), {4, 4});
        if (!target)
            return target.error();
        if (const auto cleared = target.value()->clear({0.25F, 0.25F, 0.25F, 1}); !cleared)
            return cleared.error();
        std::array<std::uint8_t, 64> pixels{};
        if (const auto read = target.value()->read_color_pixels(pixels); !read)
            return read.error();
        const auto accepted = owner.state()->shared_resources().display_resolve.program;
        if (const auto finished = finish_preparation(preparation); !finished)
            return finished.error();
        if (owner.state()->shared_resources().display_resolve.program != accepted ||
            glIsProgram(accepted) != GL_TRUE)
            return failure(
                "Interleaved legacy resolve replaced or deleted the accepted shared program");
    }
    return owner.exclusive() ? Result<void>{}
                             : Result<void>{failure("Shared cache owns a teardown-state cycle")};
}
[[nodiscard]] Result<void> read_expected(RenderTarget& target, Color4 linear,
                                         const DisplayTransform& transform)
{
    target.set_display_transform(transform);
    if (const auto cleared = target.clear(linear); !cleared)
        return cleared.error();
    std::array<std::uint8_t, 64> pixels{};
    if (const auto read = target.read_color_pixels(pixels); !read)
        return read.error();
    const auto color = resolve_display_color(linear, transform);
    const std::array expected{color.red, color.green, color.blue, color.alpha};
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        const auto channel = static_cast<int>(std::lround(expected[i % expected.size()] * 255.0F));
        if (std::abs(int{pixels[i]} - channel) > 1)
            return failure(
                "Shared display shader disagrees with the target's CPU display transform");
    }
    return {};
}
[[nodiscard]] Result<void> release_occlusion_target(RenderTarget& target, GLuint framebuffer)
{
    GLint diffuse = 0, depth = 0;
    {
        AllocationStateGuard guard;
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, framebuffer);
        glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT1,
                                              GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &diffuse);
        glGetFramebufferAttachmentParameteriv(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT2,
                                              GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &depth);
    }
    if (diffuse == 0 || depth == 0 || !target.resize({0, 0}) || glIsFramebuffer(framebuffer) ||
        glIsTexture(static_cast<GLuint>(diffuse)) || glIsTexture(static_cast<GLuint>(depth)) ||
        target.ambient_occlusion_bytes() != 0)
        return failure("SSAO native objects survived target release");
    return {};
}

[[nodiscard]] Result<void> occlusion_lifetime(Device& device)
{
    for (const unsigned unit : {2U, 13U, 20U})
        if (const auto cleaned = abandoned(unit, ShaderPipelineKind::ambient_occlusion); !cleaned)
            return cleaned.error();
    auto target = device.create_render_target({17, 15});
    if (!target)
        return target.error();
    const auto surfaces = prepare_occlusion_target(*target.value());
    if (!surfaces)
        return surfaces.error();
    const auto reused = prepare_occlusion_target(*target.value());
    if (!reused || reused.value() != surfaces.value())
        return failure("SSAO target was not reused at the same extent");
    return release_occlusion_target(*target.value(), surfaces.value());
}

[[nodiscard]] Result<void> independent_targets(Device& device)
{
    auto first = device.create_render_target({4, 4});
    auto second = device.create_render_target({4, 4});
    if (!first)
        return first.error();
    if (!second)
        return second.error();
    if (first.value()->color_texture() == second.value()->color_texture())
        return failure("Independent targets share their display texture");
    constexpr Color4 gray{0.125F, 0.125F, 0.125F, 1};
    constexpr DisplayTransform none{0, ToneMappingMode::none};
    if (const auto read = read_expected(*first.value(), gray, none); !read)
        return read.error();
    if (const auto read = read_expected(*second.value(), gray, {1, ToneMappingMode::none}); !read)
        return read.error();
    if (const auto read = read_expected(*first.value(), gray, none); !read)
        return read.error();
    return read_expected(*first.value(), {0.001F, 0.002F, 0.004F, 0.5F}, {});
}

Result<void> fixed_background(RenderTarget& target, ToneMappingMode mode, float exposure)
{
    DisplayTransform transform{exposure, mode, BackgroundDisplayMode::fixed};
    target.set_display_transform(transform);
    if (const auto cleared = target.clear({1, 1, 1, 1}); !cleared)
        return cleared.error();
    std::array<std::uint8_t, 64> image{};
    if (const auto read = target.read_color_pixels(image); !read)
        return read.error();
    for (const auto value : image)
        if (value != 255)
            return failure("Fixed background was exposed or tone mapped instead of staying white");
    // Both display modes must work on the same retained HDR target.
    transform.background_mode = BackgroundDisplayMode::scene;
    target.set_display_transform(transform);
    if (const auto read = target.read_color_pixels(image); !read)
        return read.error();
    const auto expected = std::clamp(
        static_cast<int>(std::lround(resolve_display_color({1, 1, 1, 1}, transform).red * 255)), 0,
        255);
    if (std::abs(int{image[0]} - expected) > 1 || image[3] != 255)
        return failure("Legacy background transfer changed after a fixed-background resolve");
    return {};
}

Result<void> translucent_background(RenderTarget& target)
{
    target.set_display_transform({3, ToneMappingMode::standard, BackgroundDisplayMode::fixed});
    if (const auto cleared = target.clear({.25F, .5F, .75F, .5F}); !cleared)
        return cleared.error();
    std::array<std::uint8_t, 64> image{};
    if (const auto read = target.read_color_pixels(image); !read)
        return read.error();
    constexpr std::array expected{137, 188, 225, 128};
    for (std::size_t channel = 0; channel < expected.size(); ++channel)
        if (std::abs(int{image[channel]} - expected[channel]) > 1)
            return failure("Fixed background changed its selected color or alpha");
    return {};
}

Result<void> background_modes(Device& device)
{
    auto target = device.create_render_target({4, 4});
    if (!target)
        return target.error();
    for (const auto mode :
         {ToneMappingMode::none, ToneMappingMode::standard, ToneMappingMode::pbr_neutral})
        for (const auto exposure : {-4.0F, 2.0F})
            if (const auto checked = fixed_background(*target.value(), mode, exposure); !checked)
                return checked.error();
    return translucent_background(*target.value());
}
} // namespace
elf3d::Result<void> verify_auxiliary_preparation(elf3d::graphics::Device& device)
{
    for (const auto kind :
         {ShaderPipelineKind::picking, ShaderPipelineKind::overlay,
          ShaderPipelineKind::display_resolve, ShaderPipelineKind::ambient_occlusion})
        if (const auto ready = warm(device, kind); !ready)
            return ready.error();
    if (!device.auxiliary_graphics_status().complete())
        return failure("Auxiliary cache is incomplete after warmup");
    for (const unsigned unit : {1U, 2U, 8U, 13U, 16U, 20U})
        if (const auto cleaned = abandoned(unit, ShaderPipelineKind::overlay); !cleaned)
            return cleaned.error();
    if (const auto lifetime = occlusion_lifetime(device); !lifetime)
        return lifetime.error();
    if (const auto interleaved = superseded(); !interleaved)
        return interleaved.error();
    if (const auto independent = independent_targets(device); !independent)
        return independent.error();
    return background_modes(device);
}
