#include <elf3d/rendering.h>

#include <cmath>
#include <graphics/graphics.h>
#include <limits>

namespace {

[[nodiscard]] bool nearly_equal(float left, float right, float tolerance = 0.0001F) noexcept
{
    return std::abs(left - right) <= tolerance;
}

[[nodiscard]] bool neutral_invariants() noexcept
{
    const elf3d::DisplayTransform neutral;
    const elf3d::Color4 black =
        elf3d::graphics::resolve_display_color({0.0F, 0.0F, 0.0F, 1.0F}, neutral);
    const elf3d::Color4 gray =
        elf3d::graphics::resolve_display_color({0.5F, 0.5F, 0.5F, 1.0F}, neutral);
    const elf3d::Color4 white =
        elf3d::graphics::resolve_display_color({1.0F, 1.0F, 1.0F, 1.0F}, neutral);
    const elf3d::Color4 hdr =
        elf3d::graphics::resolve_display_color({100.0F, 100.0F, 100.0F, 1.0F}, neutral);
    return black == elf3d::Color4{0.0F, 0.0F, 0.0F, 1.0F} && nearly_equal(gray.red, gray.green) &&
           nearly_equal(gray.green, gray.blue) && gray.red < white.red && white.red < hdr.red &&
           hdr.red < 1.0F && std::isfinite(hdr.red);
}

[[nodiscard]] bool exposure_and_transfer_invariants() noexcept
{
    const elf3d::DisplayTransform neutral;
    const elf3d::Color4 gray =
        elf3d::graphics::resolve_display_color({0.5F, 0.5F, 0.5F, 1.0F}, neutral);
    elf3d::DisplayTransform plus_one = neutral;
    plus_one.exposure_ev = 1.0F;
    const elf3d::Color4 exposed =
        elf3d::graphics::resolve_display_color({0.25F, 0.25F, 0.25F, 1.0F}, plus_one);
    elf3d::DisplayTransform none;
    none.tone_mapping = elf3d::ToneMappingMode::none;
    const elf3d::Color4 encoded_once =
        elf3d::graphics::resolve_display_color({0.5F, 0.5F, 0.5F, 1.0F}, none);
    return nearly_equal(exposed.red, gray.red) && nearly_equal(exposed.green, gray.green) &&
           nearly_equal(encoded_once.red, 0.735357F, 0.0001F);
}

[[nodiscard]] bool standard_preserves_dark_material_detail() noexcept
{
    const elf3d::Color4 dark_linear{0.02F, 0.02F, 0.02F, 1.0F};
    const elf3d::Color4 standard =
        elf3d::graphics::resolve_display_color(dark_linear, elf3d::DisplayTransform{});
    elf3d::DisplayTransform neutral;
    neutral.tone_mapping = elf3d::ToneMappingMode::pbr_neutral;
    const elf3d::Color4 pbr_neutral = elf3d::graphics::resolve_display_color(dark_linear, neutral);
    return standard.red > pbr_neutral.red * 3.0F && standard.red < 0.2F;
}

[[nodiscard]] bool standard_shadow_response() noexcept
{
    using elf3d::graphics::resolve_display_color;
    const auto dark = resolve_display_color({0.001F, 0.002F, 0.004F, 0.375F}, {});
    // A brighter channel must protect even the darkest channel from the shadow lift.
    const auto mixed = resolve_display_color({0.001F, 0.04F, 0.18F, 1.0F}, {});
    constexpr elf3d::Color4 gray{0.003F, 0.003F, 0.003F, 1.0F};
    const auto none = resolve_display_color(gray, {0, elf3d::ToneMappingMode::none});
    const auto neutral = resolve_display_color(gray, {0, elf3d::ToneMappingMode::pbr_neutral});
    return nearly_equal(dark.red, 0.033970F) && nearly_equal(dark.green, 0.063444F) &&
           nearly_equal(dark.blue, 0.103031F) && dark.alpha == 0.375F &&
           nearly_equal(mixed.red, 0.014237F) && nearly_equal(mixed.green, 0.229748F) &&
           nearly_equal(mixed.blue, 0.461356F) && nearly_equal(none.red, 0.03876F) &&
           nearly_equal(neutral.red, 0.000727F);
}

[[nodiscard]] bool standard_shadows_are_monotonic() noexcept
{
    float previous = 0.0F;
    for (int step = 1; step <= 4096; ++step) {
        const float input = static_cast<float>(step) / 65536.0F;
        const auto gray = elf3d::graphics::resolve_display_color({input, input, input, 1.0F}, {});
        if (!(gray.red > previous) || gray.red != gray.green || gray.red != gray.blue) {
            return false;
        }
        previous = gray.red;
    }
    return true;
}

[[nodiscard]] bool sanitization_invariants() noexcept
{
    const elf3d::Color4 invalid = elf3d::graphics::resolve_display_color(
        {std::numeric_limits<float>::quiet_NaN(), std::numeric_limits<float>::infinity(), -1.0F,
         std::numeric_limits<float>::quiet_NaN()},
        elf3d::DisplayTransform{});
    return invalid == elf3d::Color4{0.0F, 0.0F, 0.0F, 0.0F};
}

} // namespace

int elf3d_display_transform_test()
{
    return neutral_invariants() && exposure_and_transfer_invariants() &&
                   standard_preserves_dark_material_detail() && standard_shadow_response() &&
                   standard_shadows_are_monotonic() && sanitization_invariants()
               ? 0
               : 1;
}
