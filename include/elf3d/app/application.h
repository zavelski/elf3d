#ifndef ELF3D_APP_APPLICATION_H
#define ELF3D_APP_APPLICATION_H

#include <elf3d/app/input.h>
#include <elf3d/app/interaction.h>
#include <elf3d/core/result.h>
#include <elf3d/math/value_types.h>
#include <elf3d/rendering.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace elf3d {

class Engine;
class Scene;
class Viewport;

namespace app::detail {
class ApplicationRunner;
struct ApplicationFrame;
struct ApplicationServices;
struct WindowRequests;
} // namespace app::detail

enum class PresentationMode : std::uint8_t {
    synchronized,
    immediate,
};

enum class ApplicationWindowVisibility : std::uint8_t {
    visible,
    hidden,
};

// One square rendition of a window icon, packed top to bottom with straight alpha.
struct WindowIconImage {
    std::uint32_t size = 0;
    std::span<const std::uint8_t> rgba8;
};

struct ApplicationOptions {
    // Borrowed strings must remain valid for the complete run_application call.
    std::string_view title = "Elf3D Application";
    Extent2D initial_window_extent{1600, 900};
    PresentationMode presentation_mode = PresentationMode::synchronized;
    ApplicationWindowVisibility initial_visibility = ApplicationWindowVisibility::visible;
    bool force_d24_depth_buffer = false;
    // Visible windows can start maximized and restore to initial_window_extent.
    bool initially_maximized = false;
    // Optional. The images and pixels are borrowed through run_application.
    std::span<const WindowIconImage> window_icon;
    // Request a dark native caption where supported. False uses desktop defaults.
    bool dark_title_bar = false;
};

struct GraphicsContextSnapshot {
    // All strings are borrowed for the complete run_application call.
    std::string_view backend_name;
    std::string_view vendor_name;
    std::string_view device_name;
    std::string_view api_version;
    std::string_view shading_language_version;
    std::int32_t red_bits = 0;
    std::int32_t green_bits = 0;
    std::int32_t blue_bits = 0;
    std::int32_t alpha_bits = 0;
    std::int32_t depth_bits = 0;
    std::int32_t stencil_bits = 0;
    std::int32_t samples = 0;
    std::int32_t maximum_texture_extent = 0;
    bool default_framebuffer_srgb = false;
    bool viewport_uses_reversed_z = false;
};

class ApplicationContext final {
  public:
    [[nodiscard]] Engine& engine() const noexcept;
    [[nodiscard]] Extent2D window_extent() const noexcept;
    [[nodiscard]] Extent2D framebuffer_extent() const noexcept;
    [[nodiscard]] float dpi_scale() const noexcept;
    [[nodiscard]] InteractionArbiter& interaction_arbiter() const noexcept;
    [[nodiscard]] const GraphicsContextSnapshot& graphics_context() const noexcept;
    // Minimized windows retain the last normal or maximized state.
    [[nodiscard]] bool window_maximized() const noexcept;

  private:
    friend class app::detail::ApplicationRunner;

    ApplicationContext(const app::detail::ApplicationFrame& frame,
                       const app::detail::ApplicationServices& services,
                       bool window_maximized) noexcept;

    Engine* engine_ = nullptr;
    Extent2D window_extent_;
    Extent2D framebuffer_extent_;
    float dpi_scale_ = 1.0F;
    InteractionArbiter* interaction_arbiter_ = nullptr;
    const GraphicsContextSnapshot* graphics_context_ = nullptr;
    bool window_maximized_ = false;
};

struct ApplicationFrameStatistics {
    // Zero-based index of successfully completed frames in this application run.
    std::uint64_t frame_index = 0;
    // Wall time from event collection through the completed presentation swap.
    double wall_milliseconds = 0.0;
    // Seconds since steady_clock epoch, captured after the completed presentation.
    double presentation_completed_seconds = 0.0;
};

class ApplicationUpdateContext final {
  public:
    [[nodiscard]] Engine& engine() const noexcept;
    [[nodiscard]] double elapsed_seconds() const noexcept;
    // Absent in the first update. Failed or exit-only frames are not published.
    [[nodiscard]] std::optional<ApplicationFrameStatistics>
    previous_frame_statistics() const noexcept;
    [[nodiscard]] Extent2D window_extent() const noexcept;
    [[nodiscard]] Extent2D framebuffer_extent() const noexcept;
    [[nodiscard]] float dpi_scale() const noexcept;
    [[nodiscard]] bool focused() const noexcept;
    [[nodiscard]] const InputSnapshot& input() const noexcept;
    [[nodiscard]] InteractionArbiter& interaction_arbiter() const noexcept;
    [[nodiscard]] std::size_t dropped_file_count() const noexcept;
    [[nodiscard]] std::string_view dropped_file(std::size_t index) const noexcept;

    void request_exit() noexcept;
    void set_presentation_mode(PresentationMode mode) noexcept;
    // Applied after a successful update, independently of the title text.
    void set_dark_title_bar(bool enabled) noexcept;
    // Copies a nonempty UTF-8 title without embedded NUL. The host applies it
    // after this update succeeds; the caller's string need not survive the call.
    [[nodiscard]] Result<void> set_window_title(std::string_view title) noexcept;
    // Copies 1..16 sizes (1..1024 pixels each) before returning. The desktop
    // selects the appropriate sizes after a successful update, where supported.
    [[nodiscard]] Result<void> set_window_icon(std::span<const WindowIconImage> images) noexcept;

  private:
    friend class app::detail::ApplicationRunner;

    ApplicationUpdateContext(const app::detail::ApplicationFrame& frame,
                             const app::detail::ApplicationServices& services) noexcept;

    [[nodiscard]] bool exit_requested() const noexcept;
    [[nodiscard]] std::optional<PresentationMode> requested_presentation_mode() const noexcept;

    Engine* engine_ = nullptr;
    double elapsed_seconds_ = 0.0;
    std::optional<ApplicationFrameStatistics> previous_frame_statistics_;
    Extent2D window_extent_;
    Extent2D framebuffer_extent_;
    float dpi_scale_ = 1.0F;
    bool focused_ = false;
    bool exit_requested_ = false;
    std::optional<PresentationMode> requested_presentation_mode_;
    // Host-owned, borrowed only for this update callback.
    app::detail::WindowRequests* window_requests_ = nullptr;
    const InputSnapshot* input_ = nullptr;
    InteractionArbiter* interaction_arbiter_ = nullptr;
    const std::string_view* dropped_files_ = nullptr;
    std::size_t dropped_file_count_ = 0;
};

class ApplicationUiContext final {
  public:
    [[nodiscard]] Engine& engine() const noexcept;
    [[nodiscard]] Extent2D window_extent() const noexcept;
    [[nodiscard]] Extent2D framebuffer_extent() const noexcept;
    [[nodiscard]] float dpi_scale() const noexcept;
    [[nodiscard]] const InputSnapshot& input() const noexcept;
    [[nodiscard]] InteractionArbiter& interaction_arbiter() const noexcept;
    [[nodiscard]] std::size_t dropped_file_count() const noexcept;
    [[nodiscard]] std::string_view dropped_file(std::size_t index) const noexcept;

    // The render request is operation-scoped. Overlay spans are copied before
    // this call returns and are never retained from application memory.
    [[nodiscard]] Result<void>
    queue_viewport_render(Viewport& viewport, const Scene& scene, EntityId camera,
                          const ViewportRenderOptions& options = {}) noexcept;

    // Queues the viewport texture in the current Dear ImGui draw list without
    // exposing a native graphics handle to application source.
    [[nodiscard]] Result<void> draw_viewport_image(const Viewport& viewport,
                                                   Float2 top_left_screen_position,
                                                   Float2 display_size) noexcept;

  private:
    friend class app::detail::ApplicationRunner;

    class Impl;
    ApplicationUiContext(const app::detail::ApplicationFrame& frame,
                         const app::detail::ApplicationServices& services, Impl& impl) noexcept;

    Engine* engine_ = nullptr;
    Extent2D window_extent_;
    Extent2D framebuffer_extent_;
    float dpi_scale_ = 1.0F;
    const InputSnapshot* input_ = nullptr;
    InteractionArbiter* interaction_arbiter_ = nullptr;
    const std::string_view* dropped_files_ = nullptr;
    std::size_t dropped_file_count_ = 0;
    Impl* impl_ = nullptr;
};

class Application {
  public:
    virtual ~Application() noexcept = default;

    [[nodiscard]] virtual Result<void> start(ApplicationContext& context) noexcept = 0;
    [[nodiscard]] virtual Result<void> update(ApplicationUpdateContext& context) noexcept = 0;
    [[nodiscard]] virtual Result<void> build_ui(ApplicationUiContext& context) noexcept = 0;
    // Called once for each platform close request, before update on the
    // framework thread. Return false to keep running (for example, while an
    // application asks about unsaved work). Return true to stop normally.
    // The default preserves immediate close. request_exit() remains an
    // application-approved exit and does not call this hook.
    [[nodiscard]] virtual Result<bool> close_requested(ApplicationUpdateContext&) noexcept
    {
        return true;
    }
    virtual void stop(ApplicationContext& context) noexcept = 0;
};

// Canonical standard lifecycle entry point. It owns the desktop platform,
// window, graphics context, UI integration, Engine, frame order, presentation,
// shutdown, and teardown for the duration of this call.
[[nodiscard]] Result<int> run_application(const ApplicationOptions& options,
                                          Application& application) noexcept;

} // namespace elf3d

#endif
