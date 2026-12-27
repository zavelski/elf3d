#include <array>
#include <cstdio>
#include <elf3d/app/application.h>
#include <elf3d/elf3d.h>
#include <memory>

namespace {
using namespace elf3d;
Result<void> create_surface(Scene& scene)
{
    const std::array<VertexPositionNormal, 3> vertices{
        {{{-2, -2, -3}, {0, 0, 1}}, {{2, -2, -3}, {0, 0, 1}}, {{0, 2, -3}, {0, 0, 1}}}};
    const std::array<std::uint32_t, 3> indices{0, 1, 2};
    const auto mesh = scene.create_mesh({vertices, indices});
    const auto material = scene.create_material({});
    if (!mesh || !material)
        return Error{ErrorCode::invalid_argument, "Cannot create queued style fixture"};
    const auto entity = scene.create_model_entity(mesh.value(), material.value());
    return entity ? Result<void>{} : Result<void>{entity.error()};
}
class QueuedStyleApplication final : public Application {
  public:
    Result<void> start(ApplicationContext& context) noexcept override
    {
        auto scene = context.engine().create_scene();
        if (!scene)
            return scene.error();
        scene_ = std::move(scene).value();
        if (const auto created = create_surface(*scene_); !created)
            return created.error();
        const auto camera = scene_->create_perspective_camera_entity({});
        if (!camera)
            return camera.error();
        camera_ = camera.value();
        auto viewport = context.engine().create_viewport({64, 64});
        if (!viewport)
            return viewport.error();
        viewport_ = std::move(viewport).value();
        viewport_->set_display_transform({0, ToneMappingMode::none});
        BasicLighting light;
        light.ambient_intensity = 1;
        light.diffuse_intensity = 0;
        viewport_->set_basic_lighting(light);
        return {};
    }
    Result<void> update(ApplicationUpdateContext& context) noexcept override
    {
        if (!submitted_)
            return {};
        std::array<std::uint8_t, 64 * 64 * 4> image{};
        if (const auto read = viewport_->read_color_pixels(image); !read)
            return read.error();
        constexpr auto center = (32 * 64 + 32) * 4;
        passed_ = image[center] > 220 && image[center + 1] < 70 && image[center + 2] < 70;
        context.request_exit();
        return {};
    }
    Result<void> build_ui(ApplicationUiContext& context) noexcept override
    {
        ViewportRenderOptions options;
        options.shading_mode = RenderShadingMode::solid;
        options.style.surface.color = {0.8F, 0.02F, 0.02F, 1};
        auto result = context.queue_viewport_render(*viewport_, *scene_, camera_, options);
        options.style.surface.color = {0.02F, 0.02F, 0.8F, 1};
        // Both temporary options and subsequent persistent edits must not alter the submission.
        const auto changed = viewport_->set_render_style(options.style);
        if (!changed)
            return changed.error();
        submitted_ = bool(result);
        return result;
    }
    void stop(ApplicationContext&) noexcept override
    {
        viewport_.reset();
        scene_.reset();
    }
    bool passed() const noexcept
    {
        return passed_;
    }

  private:
    std::unique_ptr<Scene> scene_;
    std::unique_ptr<Viewport> viewport_;
    EntityId camera_;
    bool submitted_ = false, passed_ = false;
};
} // namespace
bool verify_queued_style()
{
    QueuedStyleApplication application;
    ApplicationOptions options;
    options.initial_visibility = ApplicationWindowVisibility::hidden;
    options.presentation_mode = PresentationMode::immediate;
    const auto result = run_application(options, application);
    if (!result)
        std::fprintf(stderr, "Queued style: %s\n", result.error().message());
    return result && application.passed();
}
