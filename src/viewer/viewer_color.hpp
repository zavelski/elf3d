#pragma once
#include <cmath>
#include <elf3d/graphics.h>

namespace elf3d::viewer {
[[nodiscard]] inline float display_channel(float value) noexcept
{
    return value <= 0.0031308F ? value * 12.92F : 1.055F * std::pow(value, 1.0F / 2.4F) - 0.055F;
}
[[nodiscard]] inline float linear_channel(float value) noexcept
{
    return value <= 0.04045F ? value / 12.92F : std::pow((value + 0.055F) / 1.055F, 2.4F);
}
[[nodiscard]] inline Color4 display_color(Color4 color) noexcept
{
    return {display_channel(color.red), display_channel(color.green), display_channel(color.blue),
            color.alpha};
}
[[nodiscard]] inline Color4 linear_color(Color4 color) noexcept
{
    return {linear_channel(color.red), linear_channel(color.green), linear_channel(color.blue),
            color.alpha};
}
} // namespace elf3d::viewer
