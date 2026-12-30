#include "application_frame.h"

#include <elf3d/core/assert.h>
#include <new>
#include <span>
#include <string>
#include <string_view>

namespace elf3d {

ApplicationContext::ApplicationContext(const app::detail::ApplicationFrame& frame,
                                       const app::detail::ApplicationServices& services,
                                       bool window_maximized) noexcept
    : engine_(&services.engine), window_extent_(frame.window.window_extent),
      framebuffer_extent_(frame.window.framebuffer_extent), dpi_scale_(frame.window.dpi_scale),
      interaction_arbiter_(&services.interaction_arbiter),
      graphics_context_(&services.graphics_context), window_maximized_(window_maximized)
{
}

Engine& ApplicationContext::engine() const noexcept
{
    ELF3D_ASSERT(engine_ != nullptr);
    return *engine_;
}

Extent2D ApplicationContext::window_extent() const noexcept
{
    return window_extent_;
}

bool ApplicationContext::window_maximized() const noexcept
{
    return window_maximized_;
}

Extent2D ApplicationContext::framebuffer_extent() const noexcept
{
    return framebuffer_extent_;
}

float ApplicationContext::dpi_scale() const noexcept
{
    return dpi_scale_;
}

InteractionArbiter& ApplicationContext::interaction_arbiter() const noexcept
{
    ELF3D_ASSERT(interaction_arbiter_ != nullptr);
    return *interaction_arbiter_;
}

const GraphicsContextSnapshot& ApplicationContext::graphics_context() const noexcept
{
    ELF3D_ASSERT(graphics_context_ != nullptr);
    return *graphics_context_;
}

ApplicationUpdateContext::ApplicationUpdateContext(
    const app::detail::ApplicationFrame& frame,
    const app::detail::ApplicationServices& services) noexcept
    : engine_(&services.engine), elapsed_seconds_(frame.elapsed_seconds),
      previous_frame_statistics_(frame.previous_frame_statistics),
      window_extent_(frame.window.window_extent),
      framebuffer_extent_(frame.window.framebuffer_extent), dpi_scale_(frame.window.dpi_scale),
      focused_(frame.window.focused), window_requests_(&services.window_requests),
      input_(frame.input), interaction_arbiter_(&services.interaction_arbiter),
      dropped_files_(frame.dropped_files.data()), dropped_file_count_(frame.dropped_files.size())
{
}

Engine& ApplicationUpdateContext::engine() const noexcept
{
    ELF3D_ASSERT(engine_ != nullptr);
    return *engine_;
}

std::optional<ApplicationFrameStatistics>
ApplicationUpdateContext::previous_frame_statistics() const noexcept
{
    return previous_frame_statistics_;
}

double ApplicationUpdateContext::elapsed_seconds() const noexcept
{
    return elapsed_seconds_;
}

Extent2D ApplicationUpdateContext::window_extent() const noexcept
{
    return window_extent_;
}

Extent2D ApplicationUpdateContext::framebuffer_extent() const noexcept
{
    return framebuffer_extent_;
}

float ApplicationUpdateContext::dpi_scale() const noexcept
{
    return dpi_scale_;
}

bool ApplicationUpdateContext::focused() const noexcept
{
    return focused_;
}

const InputSnapshot& ApplicationUpdateContext::input() const noexcept
{
    ELF3D_ASSERT(input_ != nullptr);
    return *input_;
}

InteractionArbiter& ApplicationUpdateContext::interaction_arbiter() const noexcept
{
    ELF3D_ASSERT(interaction_arbiter_ != nullptr);
    return *interaction_arbiter_;
}

std::size_t ApplicationUpdateContext::dropped_file_count() const noexcept
{
    return dropped_file_count_;
}

std::string_view ApplicationUpdateContext::dropped_file(std::size_t index) const noexcept
{
    ELF3D_ASSERT(index < dropped_file_count_);
    return dropped_files_[index];
}

void ApplicationUpdateContext::request_exit() noexcept
{
    exit_requested_ = true;
}

void ApplicationUpdateContext::set_presentation_mode(PresentationMode mode) noexcept
{
    requested_presentation_mode_ = mode;
}

void ApplicationUpdateContext::set_dark_title_bar(bool enabled) noexcept
{
    ELF3D_ASSERT(window_requests_ != nullptr);
    window_requests_->dark_title_bar = enabled;
}

namespace {
template <typename Copy> [[nodiscard]] Result<void> copy_window_request(Copy copy) noexcept
{
    try {
        copy();
        return {};
    } catch (const std::bad_alloc&) {
        fatal_error("Application window request allocation failed");
    } catch (...) {
        fatal_error("Unexpected application window request exception");
    }
}
} // namespace

Result<void> ApplicationUpdateContext::set_window_title(std::string_view title) noexcept
{
    if (title.empty() || title.find('\0') != std::string_view::npos) {
        return Error{ErrorCode::invalid_argument,
                     "Window title must be nonempty without embedded NUL"};
    }
    ELF3D_ASSERT(window_requests_ != nullptr);
    return copy_window_request([&] { window_requests_->title = std::string{title}; });
}

Result<void> app::detail::WindowRequests::set_icon(std::span<const WindowIconImage> images) noexcept
{
    if (images.empty() || images.size() > max_icon_images)
        return Error{ErrorCode::invalid_argument, "Expected 1 to 16 window icon images"};
    for (const auto& image : images) {
        if (image.size == 0 || image.size > 1024 ||
            image.rgba8.size() != image.size * image.size * 4U)
            return Error{ErrorCode::invalid_argument, "Invalid square RGBA8 window icon"};
    }
    return copy_window_request([&] {
        icon.clear();
        icon.reserve(images.size());
        for (const auto& image : images)
            icon.push_back(
                {static_cast<int>(image.size), {image.rgba8.begin(), image.rgba8.end()}});
    });
}

Result<void>
ApplicationUpdateContext::set_window_icon(std::span<const WindowIconImage> images) noexcept
{
    ELF3D_ASSERT(window_requests_ != nullptr);
    return window_requests_->set_icon(images);
}

bool ApplicationUpdateContext::exit_requested() const noexcept
{
    return exit_requested_;
}

std::optional<PresentationMode>
ApplicationUpdateContext::requested_presentation_mode() const noexcept
{
    return requested_presentation_mode_;
}

} // namespace elf3d
