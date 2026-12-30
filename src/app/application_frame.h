#pragma once

#include <elf3d/app/application.h>

#include "input_collector.h"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace elf3d {
namespace app::detail {

struct WindowIconPixels {
    int size;
    std::vector<std::uint8_t> rgba8;
};

struct WindowRequests final {
    static constexpr std::size_t max_icon_images = 16;
    std::optional<std::string> title;
    std::vector<WindowIconPixels> icon;
    bool dark_title_bar = false;

    [[nodiscard]] Result<void> set_icon(std::span<const WindowIconImage> images) noexcept;
};

struct ApplicationServices final {
    Engine& engine;
    InteractionArbiter& interaction_arbiter;
    const GraphicsContextSnapshot& graphics_context;
    WindowRequests& window_requests;
};

struct ApplicationFrame final {
    WindowSnapshot window;
    double elapsed_seconds = 0.0;
    std::optional<ApplicationFrameStatistics> previous_frame_statistics;
    const InputSnapshot* input = nullptr;
    std::span<const std::string_view> dropped_files;
};

} // namespace app::detail

} // namespace elf3d
