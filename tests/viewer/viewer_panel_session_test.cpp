#include "viewer_runtime_state.hpp"
#include "viewer_viewport.hpp"

#include <elf3d/app/application.h>
#include <elf3d/app/input.h>
#include <elf3d/app/interaction.h>
#include <elf3d/elf3d.h>

#include <imgui.h>

#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <new>
#include <string>
#include <utility>

namespace {
using namespace elf3d;
using namespace elf3d::viewer;

[[nodiscard]] Result<void> failure(const char* message)
{
    return Error{ErrorCode::invalid_argument, message};
}

class PanelApplication final : public Application {
  public:
    explicit PanelApplication(std::string prefix) : prefix_{std::move(prefix)}
    {
        runtime_.preferences.storage_path = prefix_ + "-panel-state.ini";
    }

    Result<void> start(ApplicationContext& context) noexcept override
    {
        runtime_.interaction_arbiter = &context.interaction_arbiter();
        const auto owner = context.interaction_arbiter().create_owner();
        if (!owner)
            return owner.error();
        runtime_.viewport_interaction_owner = owner.value();
        return initialize_viewer_engine(runtime_, context.engine());
    }

    Result<void> update(ApplicationUpdateContext& context) noexcept override
    {
        try {
            // Match the product lifecycle. No diagnostic sampler or direct render call
            // may supply the completed-frame state that this regression observes.
            begin_viewer_frame(runtime_);
            if (++frames_ > 240)
                return failure("Viewer 3D panel session did not complete within 240 frames");
            if (runtime_.rendering.graphics_error)
                return *runtime_.rendering.graphics_error;
            if (!runtime_.notifications.viewport_error.empty())
                return Error{ErrorCode::invalid_argument, runtime_.notifications.viewport_error};

            if (const auto advanced = advance(context); !advanced)
                return advanced.error();
            prepare_input(context);
            return {};
        } catch (const std::bad_alloc&) {
            fatal_error("Viewer panel session allocation failed");
        } catch (...) {
            fatal_error("Unexpected Viewer panel session exception");
        }
    }

    Result<void> build_ui(ApplicationUiContext& context) noexcept override
    {
        auto state = frame_context(runtime_);
        ImGui::SetNextWindowPos(ImVec2{0, 0}, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2{320, 240}, ImGuiCond_Always);
        runtime_.session_replacement_allowed = false;
        const ViewPanelContext view{0,
                                    state,
                                    *runtime_.viewport,
                                    runtime_.scene,
                                    runtime_.tools,
                                    context,
                                    runtime_.viewport_interaction_owner,
                                    runtime_.viewport_interaction_region};
        build_3d_view(view);
        if (phase_ == Phase::drag) {
            const auto capture =
                context.interaction_arbiter().snapshot(runtime_.viewport_interaction_owner);
            if (capture.active_owner != runtime_.viewport_interaction_owner ||
                capture.state != InteractionState::navigation)
                return failure("Viewer panel drag did not acquire navigation through its region");
        }
        return {};
    }

    void stop(ApplicationContext& context) noexcept override
    {
        context.interaction_arbiter().destroy_owner(runtime_.viewport_interaction_owner);
        runtime_.viewport.reset();
        runtime_.scene = {};
    }

    [[nodiscard]] bool passed() const noexcept
    {
        return passed_;
    }

  private:
    enum class Phase { open, first_frame, idle, press, drag_start, drag, release, idle_after_drag };

    [[nodiscard]] Result<void> open()
    {
        const auto loaded = execute_viewer_file_request(
            runtime_, {SceneReplacementKind::open_model, prefix_ + "-input.glb"});
        if (loaded.error)
            return *loaded.error;
        if (!loaded.scene_replaced || !runtime_.scene.is_imported())
            return failure("Viewer panel session Open did not accept the fixture");
        phase_ = Phase::first_frame;
        return {};
    }

    [[nodiscard]] bool completed_image_is_live() const
    {
        const auto& rendering = runtime_.rendering;
        return runtime_.viewport->framebuffer_valid() && rendering.framebuffer_valid &&
               rendering.has_presented_image &&
               rendering.presentation == ViewerViewPresentation::live &&
               !rendering.viewport_rendered_this_frame &&
               rendering.retained_viewport_frame.has_value();
    }

    [[nodiscard]] bool render_statistics_are_current() const
    {
        const auto& published = runtime_.rendering.statistics;
        const auto rendered = runtime_.viewport->render_statistics();
        return rendered.draw_calls && rendered.triangles &&
               published.draw_calls == rendered.draw_calls &&
               published.triangles == rendered.triangles;
    }

    [[nodiscard]] Result<void> verify_completed_frame() const
    {
        if (!completed_image_is_live())
            return failure("Viewer frame lifecycle did not observe the completed panel render");
        if (!render_statistics_are_current())
            return failure("Viewer panel render statistics were not published at frame entry");
        if (!viewer_capabilities(runtime_).spatial_available)
            return failure("Viewer presented panel has no spatial interaction capability");
        if (runtime_.performance.captured_frame_count ||
            !runtime_.performance.frame_samples.empty())
            return failure("Viewer panel session unexpectedly used diagnostic frame sampling");
        return {};
    }

    void begin_idle(Phase phase)
    {
        phase_ = phase;
        idle_frames_ = 0;
        rendered_before_idle_ = runtime_.performance.rendered_3d_frame_count;
        reused_before_idle_ = runtime_.performance.reused_3d_frame_count;
    }

    [[nodiscard]] Result<void> first_frame()
    {
        if (!runtime_.viewport->framebuffer_valid())
            return {};
        if (const auto completed = verify_completed_frame(); !completed)
            return completed.error();
        if (!runtime_.performance.rendered_3d_frame_count)
            return failure("Viewer session has not rendered through the 3D panel");

        begin_idle(Phase::idle);
        return {};
    }

    [[nodiscard]] Result<void> idle(ApplicationUpdateContext& context)
    {
        if (const auto completed = verify_completed_frame(); !completed)
            return completed.error();
        ++idle_frames_;
        if (runtime_.performance.rendered_3d_frame_count != rendered_before_idle_ ||
            runtime_.performance.reused_3d_frame_count != reused_before_idle_ + idle_frames_)
            return failure("Viewer stationary 3D panel did not reuse its completed image");
        if (idle_frames_ < 5)
            return {};

        if (phase_ == Phase::idle_after_drag) {
            passed_ = true;
            context.request_exit();
            return {};
        }
        const auto camera = runtime_.scene.scene->local_matrix(runtime_.scene.camera);
        if (!camera)
            return camera.error();
        before_drag_ = camera.value();
        phase_ = Phase::press;
        return {};
    }

    [[nodiscard]] Result<void> finish_drag()
    {
        const auto camera = runtime_.scene.scene->local_matrix(runtime_.scene.camera);
        const auto navigation = runtime_.viewport->navigation_snapshot();
        if (!camera || camera.value() == before_drag_ || !navigation ||
            !navigation->is_pointer_captured ||
            runtime_.performance.rendered_3d_frame_count <= rendered_before_idle_)
            return failure(
                "Viewer routed mouse drag did not move the camera and render a new image");
        if (const auto completed = verify_completed_frame(); !completed)
            return completed.error();
        phase_ = Phase::release;
        return {};
    }

    [[nodiscard]] Result<void> finish_release()
    {
        const auto navigation = runtime_.viewport->navigation_snapshot();
        if (!navigation || navigation->is_pointer_captured)
            return failure("Viewer panel mouse release left navigation captured");
        begin_idle(Phase::idle_after_drag);
        return {};
    }

    [[nodiscard]] Result<void> advance(ApplicationUpdateContext& context)
    {
        switch (phase_) {
        case Phase::open:
            return open();
        case Phase::first_frame:
            return first_frame();
        case Phase::idle:
        case Phase::idle_after_drag:
            return idle(context);
        case Phase::press:
            phase_ = Phase::drag_start;
            return {};
        case Phase::drag_start:
            phase_ = Phase::drag;
            return {};
        case Phase::drag:
            return finish_drag();
        case Phase::release:
            return finish_release();
        }
        return failure("Unknown Viewer panel test phase");
    }

    void prepare_input(ApplicationUpdateContext& context)
    {
        // The panel requires both ImGui item hover and routed host input.
        // Feed the same pointer to each before the UI frame starts.
        InputSnapshot input;
        input.window_focused = true;
        input.pointer_inside_window = true;
        input.pointer_position_window = {160, 120};
        input.buttons[static_cast<std::size_t>(InputButton::left)] = {
            phase_ == Phase::press || phase_ == Phase::drag_start || phase_ == Phase::drag,
            phase_ == Phase::press, phase_ == Phase::release, 1};
        if (phase_ == Phase::drag_start || phase_ == Phase::drag) {
            input.pointer_position_window.x += phase_ == Phase::drag_start ? 20 : 40;
            input.pointer_delta_window.x = 20;
        } else if (phase_ == Phase::release || phase_ == Phase::idle_after_drag) {
            input.pointer_position_window.x += 40;
        }
        runtime_.interaction.frame_delta_seconds = 1.0 / 60.0;
        runtime_.interaction.application_focused = true;
        runtime_.interaction.navigation_active = false;
        auto& io = ImGui::GetIO();
        io.AddMousePosEvent(input.pointer_position_window.x, input.pointer_position_window.y);
        if (phase_ == Phase::press || phase_ == Phase::release)
            io.AddMouseButtonEvent(ImGuiMouseButton_Left, phase_ == Phase::press);
        context.interaction_arbiter().begin_frame(input);
    }

    std::string prefix_;
    ViewerAssembly runtime_;
    Float4x4 before_drag_;
    Phase phase_ = Phase::open;
    unsigned frames_ = 0;
    unsigned idle_frames_ = 0;
    std::uint64_t rendered_before_idle_ = 0;
    std::uint64_t reused_before_idle_ = 0;
    bool passed_ = false;
};
} // namespace

int run_viewer_panel_session_tests(const char* fixture_prefix)
{
    PanelApplication application{fixture_prefix};
    ApplicationOptions options;
    options.title = "Viewer 3D panel lifecycle session";
    options.initial_window_extent = {320, 240};
    options.initial_visibility = ApplicationWindowVisibility::hidden;
    const auto result = run_application(options, application);
    if (!result) {
        std::fprintf(stderr, "Viewer panel session: %s\n", result.error().message());
        const auto code = result.error().code();
        return code == ErrorCode::graphics_initialization_failed ||
                       code == ErrorCode::graphics_context_unavailable ||
                       code == ErrorCode::unsupported_graphics_version
                   ? 77
                   : 1;
    }
    if (!application.passed())
        return 1;
    std::printf(
        "PASS Viewer 3D panel: completed frame/statistics, idle reuse, routed drag/release, "
        "idle reuse after navigation; no diagnostic sampling\n");
    return 0;
}
