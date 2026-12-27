#include "foreign_state_checks.h"
#include "engine_access.h"
#include <array>
#include <backend_opengl/device_internal.hpp>
#include <cmath>
#include <cstddef>
#include <elf3d/elf3d.h>
#include <glad/gl.h>
#include <iostream>
#include <optional>
bool verify_transmission_rendering(elf3d::Engine& engine);
bool verify_ambient_occlusion(elf3d::Engine& engine);
namespace {
int fail(int code, const char* message)
{
    std::cerr << message << '\n';
    return code;
}
struct ForeignGlState {
    GLint draw_framebuffer = 0;
    GLint read_framebuffer = 0;
    std::array<GLint, 4> viewport{};
    GLint program = 0;
    GLint vertex_array = 0;
    GLint active_texture = 0;
    std::array<GLint, 16> textures_2d{};
    std::array<GLint, 16> textures_cube{};
    std::array<GLint, 16> samplers{};
    GLboolean blend = GL_FALSE;
    GLboolean depth_test = GL_FALSE;
    GLboolean cull_face = GL_FALSE;
    GLboolean seamless_cube_map = GL_FALSE;
    std::array<GLboolean, 4> color_mask{};
    GLboolean depth_mask = GL_FALSE;
    std::array<GLint, 9> raster{};
    GLint clip_origin = GL_LOWER_LEFT;
    GLint clip_depth_mode = GL_NEGATIVE_ONE_TO_ONE;

    bool operator==(const ForeignGlState&) const = default;
};

bool verify_hidden_timing_sum()
{
    using namespace elf3d::backend::opengl::device_detail;
    struct Probe {
        OpenGLDeviceState state{128};
        ~Probe()
        {
            state.shut_down();
        }
    } probe;
    // The correctness probe alone waits for GPU completion. Normal timing polls
    // remain asynchronous; two consecutive groups also detect stale accumulation.
    for (unsigned group = 0; group < 2; ++group) {
        {
            const GpuTimingScope main{probe.state, GpuTimingKind::main};
            glClear(GL_COLOR_BUFFER_BIT);
        }
        glFinish();
        const auto visible = probe.state.latest_gpu_timing(GpuTimingKind::main);
        {
            const GpuTimingScope edges{probe.state, GpuTimingKind::hidden_edges};
            glClear(GL_COLOR_BUFFER_BIT);
        }
        glFinish();
        const auto hidden = probe.state.latest_gpu_timing(GpuTimingKind::hidden_edges);
        const auto total = probe.state.latest_gpu_timing(GpuTimingKind::main);
        if (!visible.available || !hidden.available || !total.available ||
            std::abs(total.milliseconds - visible.milliseconds - hidden.milliseconds) > 1e-9)
            return false;
    }
    return true;
}

class ForeignGlObjects final {
  public:
    ~ForeignGlObjects()
    {
        glUseProgram(0);
        glBindVertexArray(0);
        for (std::size_t index = 0; index < 16; ++index) {
            glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(index));
            glBindTexture(GL_TEXTURE_2D, 0);
            glBindTexture(GL_TEXTURE_CUBE_MAP, 0);
            glBindSampler(static_cast<GLuint>(index), 0);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteTextures(1, &texture_2d);
        glDeleteTextures(1, &texture_cube);
        glDeleteSamplers(16, samplers.data());
        glDeleteVertexArrays(1, &vertex_array);
        glDeleteFramebuffers(1, &framebuffer);
        glDeleteProgram(program);
    }

    ForeignGlObjects(const ForeignGlObjects&) = delete;
    ForeignGlObjects& operator=(const ForeignGlObjects&) = delete;

    GLuint framebuffer = 0;
    GLuint vertex_array = 0;
    GLuint texture_2d = 0;
    GLuint texture_cube = 0;
    GLuint program = 0;
    std::array<GLuint, 16> samplers{};

    ForeignGlObjects() = default;
};

[[nodiscard]] GLuint compile_foreign_shader(GLenum type, const char* source) noexcept
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = GL_FALSE;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if (compiled != GL_TRUE) {
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

[[nodiscard]] GLuint create_foreign_program() noexcept
{
    constexpr const char* vertex_source =
        "#version 410 core\nvoid main(){gl_Position=vec4(0.0,0.0,0.0,1.0);}";
    constexpr const char* fragment_source =
        "#version 410 core\nout vec4 color;void main(){color=vec4(1.0);}";
    const GLuint vertex = compile_foreign_shader(GL_VERTEX_SHADER, vertex_source);
    const GLuint fragment = compile_foreign_shader(GL_FRAGMENT_SHADER, fragment_source);
    if (vertex == 0 || fragment == 0) {
        glDeleteShader(vertex);
        glDeleteShader(fragment);
        return 0;
    }

    const GLuint program = glCreateProgram();
    glAttachShader(program, vertex);
    glAttachShader(program, fragment);
    glLinkProgram(program);
    glDeleteShader(vertex);
    glDeleteShader(fragment);
    GLint linked = GL_FALSE;
    glGetProgramiv(program, GL_LINK_STATUS, &linked);
    if (linked != GL_TRUE) {
        glDeleteProgram(program);
        return 0;
    }
    return program;
}

[[nodiscard]] ForeignGlState capture_foreign_state() noexcept
{
    ForeignGlState state;
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &state.draw_framebuffer);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &state.read_framebuffer);
    glGetIntegerv(GL_VIEWPORT, state.viewport.data());
    glGetIntegerv(GL_CURRENT_PROGRAM, &state.program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &state.vertex_array);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &state.active_texture);
    for (std::size_t index = 0; index < state.textures_2d.size(); ++index) {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(index));
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &state.textures_2d[index]);
        glGetIntegerv(GL_TEXTURE_BINDING_CUBE_MAP, &state.textures_cube[index]);
        glGetIntegeri_v(GL_SAMPLER_BINDING, static_cast<GLuint>(index), &state.samplers[index]);
    }
    glActiveTexture(static_cast<GLenum>(state.active_texture));
    state.blend = glIsEnabled(GL_BLEND);
    state.depth_test = glIsEnabled(GL_DEPTH_TEST);
    state.cull_face = glIsEnabled(GL_CULL_FACE);
    state.seamless_cube_map = glIsEnabled(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    glGetBooleanv(GL_COLOR_WRITEMASK, state.color_mask.data());
    glGetBooleanv(GL_DEPTH_WRITEMASK, &state.depth_mask);
    constexpr std::array<GLenum, 9> names{
        GL_DEPTH_FUNC,           GL_BLEND_SRC_RGB,   GL_BLEND_DST_RGB,
        GL_BLEND_SRC_ALPHA,      GL_BLEND_DST_ALPHA, GL_BLEND_EQUATION_RGB,
        GL_BLEND_EQUATION_ALPHA, GL_CULL_FACE_MODE,  GL_FRONT_FACE};
    for (std::size_t i = 0; i < names.size(); ++i)
        glGetIntegerv(names[i], &state.raster[i]);
    if (GLAD_GL_ARB_clip_control && glClipControl != nullptr) {
        glGetIntegerv(GL_CLIP_ORIGIN, &state.clip_origin);
        glGetIntegerv(GL_CLIP_DEPTH_MODE, &state.clip_depth_mode);
    }
    return state;
}

[[nodiscard]] bool configure_foreign_state(ForeignGlObjects& objects) noexcept
{
    glGenFramebuffers(1, &objects.framebuffer);
    glGenVertexArrays(1, &objects.vertex_array);
    glGenTextures(1, &objects.texture_2d);
    glGenTextures(1, &objects.texture_cube);
    glGenSamplers(16, objects.samplers.data());
    glSamplerParameteri(objects.samplers.front(), GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    objects.program = create_foreign_program();
    if (objects.framebuffer == 0 || objects.vertex_array == 0 || objects.texture_2d == 0 ||
        objects.texture_cube == 0 || objects.program == 0 || objects.samplers.front() == 0) {
        return false;
    }
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, objects.framebuffer);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, objects.framebuffer);
    glViewport(3, 4, 17, 19);
    glUseProgram(objects.program);
    glBindVertexArray(objects.vertex_array);
    for (std::size_t index = 0; index < 16; ++index) {
        glActiveTexture(GL_TEXTURE0 + static_cast<GLenum>(index));
        glBindTexture(GL_TEXTURE_2D, objects.texture_2d);
        glBindTexture(GL_TEXTURE_CUBE_MAP, objects.texture_cube);
        glBindSampler(static_cast<GLuint>(index), objects.samplers[index]);
    }
    glActiveTexture(GL_TEXTURE2);
    glEnable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glEnable(GL_CULL_FACE);
    glColorMask(GL_FALSE, GL_TRUE, GL_FALSE, GL_TRUE);
    glDepthMask(GL_FALSE);
    glDepthFunc(GL_GEQUAL);
    glBlendFuncSeparate(GL_ONE, GL_ONE, GL_ZERO, GL_ONE);
    glBlendEquationSeparate(GL_FUNC_SUBTRACT, GL_FUNC_ADD);
    glCullFace(GL_FRONT);
    glFrontFace(GL_CW);
    return glGetError() == GL_NO_ERROR;
}

bool verify_hidden_edge_state(const elf3d::Scene& scene, elf3d::Viewport& viewport,
                              elf3d::EntityId camera, const ForeignGlState& expected)
{
    for (auto mode : {elf3d::RenderShadingMode::standard, elf3d::RenderShadingMode::textured,
                      elf3d::RenderShadingMode::wireframe}) {
        elf3d::ViewportRenderOptions options;
        options.shading_mode = mode;
        options.style.wireframe.enabled = true;
        options.style.wireframe.show_hidden_edges = true;
        options.style.wireframe.density_fading = true;
        const auto rendered = viewport.render(scene, camera, options);
        if (!rendered || capture_foreign_state() != expected)
            return false;
    }
    return true;
}

[[nodiscard]] int verify_viewport_state(elf3d::Engine& engine, const elf3d::Scene& scene,
                                        elf3d::Viewport& viewport, elf3d::EntityId camera,
                                        const ForeignGlState& expected)
{
    const elf3d::Result<void> render = viewport.render(scene, camera);
    if (!render || capture_foreign_state() != expected) {
        return fail(25, "Viewport rendering did not preserve foreign OpenGL state");
    }

    const elf3d::Result<std::optional<elf3d::PickHit>> pick =
        viewport.pick(scene, camera, {32.0F, 32.0F});
    if (!pick || capture_foreign_state() != expected) {
        return fail(26, "Viewport picking did not preserve foreign OpenGL state");
    }

    const elf3d::Result<elf3d::detail::NativeTextureView> texture =
        elf3d::detail::EngineAccess::native_texture_view(engine, viewport.color_texture());
    if (!texture || capture_foreign_state() != expected) {
        return fail(27, "Viewport display resolve did not preserve foreign OpenGL state");
    }
    return 0;
}

[[nodiscard]] int verify_foreign_clip_control(elf3d::Engine& engine, const elf3d::Scene& scene,
                                              elf3d::Viewport& viewport, elf3d::EntityId camera)
{
    if (!GLAD_GL_ARB_clip_control || glClipControl == nullptr)
        return 0;
    const auto previous = capture_foreign_state();
    glClipControl(GL_UPPER_LEFT, GL_ZERO_TO_ONE);
    const int result =
        verify_viewport_state(engine, scene, viewport, camera, capture_foreign_state());
    glClipControl(static_cast<GLenum>(previous.clip_origin),
                  static_cast<GLenum>(previous.clip_depth_mode));
    return result;
}

[[nodiscard]] int verify_surface_state(elf3d::Engine& engine, const ForeignGlState& expected)
{
    if (!verify_ambient_occlusion(engine) || capture_foreign_state() != expected)
        return fail(25, "Screen-space AO failed or modified foreign OpenGL state");
    if (!verify_transmission_rendering(engine) || capture_foreign_state() != expected)
        return fail(25, "Transmission did not preserve foreign OpenGL state");
    return 0;
}
} // namespace

[[nodiscard]] int verify_foreign_state_preserved(elf3d::Engine& engine, const elf3d::Scene& scene,
                                                 elf3d::Viewport& viewport, elf3d::EntityId camera)
{
    if (!verify_hidden_timing_sum())
        return fail(25, "GPU timing omitted a surface pass or accumulated an older hidden pass");
    ForeignGlObjects objects;
    if (!configure_foreign_state(objects)) {
        return fail(24, "OpenGL smoke test failed to configure foreign host state");
    }

    if (const int result = verify_foreign_clip_control(engine, scene, viewport, camera))
        return result;
    const ForeignGlState expected = capture_foreign_state();
    if (const auto result = verify_surface_state(engine, expected))
        return result;

    if (!verify_hidden_edge_state(scene, viewport, camera, expected))
        return fail(25, "Hidden edges did not preserve foreign OpenGL state");
    if (const auto result = verify_viewport_state(engine, scene, viewport, camera, expected))
        return result;
    glEnable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    const auto enabled = capture_foreign_state();
    const auto result = verify_viewport_state(engine, scene, viewport, camera, enabled);
    if (expected.seamless_cube_map == GL_FALSE)
        glDisable(GL_TEXTURE_CUBE_MAP_SEAMLESS);
    return result;
}
