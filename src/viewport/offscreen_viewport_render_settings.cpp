#include <viewport/viewport.h>

#include <elf3d/viewport.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <math/math.h>
#include <renderer/renderer.h>

namespace elf3d::viewport {

void OffscreenViewport::set_clear_color(Color4 color) noexcept
{
    const Color4 clamped = math::clamp_color(color);
    if (clamped != clear_color_) {
        clear_color_ = clamped;
        ++render_revision_;
    }
}

Color4 OffscreenViewport::clear_color() const noexcept
{
    return clear_color_;
}

void OffscreenViewport::set_basic_lighting(const BasicLighting& lighting) noexcept
{
    const BasicLighting previous = lighting_;
    const float direction_length_squared = lighting.direction.x * lighting.direction.x +
                                           lighting.direction.y * lighting.direction.y +
                                           lighting.direction.z * lighting.direction.z;
    const Float3 direction = math::is_finite(lighting.direction) &&
                                     std::isfinite(direction_length_squared) &&
                                     direction_length_squared > 0.000001F
                                 ? lighting.direction
                                 : Float3{-0.5F, -1.0F, -0.3F};
    const float length = std::sqrt(direction.x * direction.x + direction.y * direction.y +
                                   direction.z * direction.z);
    lighting_.direction = {direction.x / length, direction.y / length, direction.z / length};
    lighting_.color = math::clamp_color(lighting.color);
    lighting_.ambient_intensity = std::isfinite(lighting.ambient_intensity)
                                      ? std::clamp(lighting.ambient_intensity, 0.0F, 2.0F)
                                      : 0.0F;
    lighting_.diffuse_intensity = std::isfinite(lighting.diffuse_intensity)
                                      ? std::clamp(lighting.diffuse_intensity, 0.0F, 10.0F)
                                      : BasicLighting{}.diffuse_intensity;
    if (previous.direction != lighting_.direction || previous.color != lighting_.color ||
        previous.ambient_intensity != lighting_.ambient_intensity ||
        previous.diffuse_intensity != lighting_.diffuse_intensity) {
        ++render_revision_;
    }
}

BasicLighting OffscreenViewport::basic_lighting() const noexcept
{
    return lighting_;
}

void OffscreenViewport::set_environment_lighting(const EnvironmentLighting& lighting) noexcept
{
    EnvironmentLighting sanitized;
    if (std::isfinite(lighting.intensity)) {
        sanitized.intensity = std::clamp(lighting.intensity, 0.0F, 8.0F);
    }
    if (std::isfinite(lighting.screen_space_ao_strength)) {
        sanitized.screen_space_ao_strength =
            std::clamp(lighting.screen_space_ao_strength, 0.0F, 1.0F);
    }
    if (std::isfinite(lighting.rotation_radians)) {
        constexpr float revolution = 6.28318530718F;
        sanitized.rotation_radians = std::remainder(lighting.rotation_radians, revolution);
    }
    if (lighting.lightmap_mode <= LightmapMode::baked_pbr)
        sanitized.lightmap_mode = lighting.lightmap_mode;
    if (std::isfinite(lighting.lightmap_intensity))
        sanitized.lightmap_intensity = std::clamp(lighting.lightmap_intensity, 0.0F, 4.0F);
    if (std::isfinite(lighting.lightmap_exposure_ev))
        sanitized.lightmap_exposure_ev = std::clamp(lighting.lightmap_exposure_ev, -16.0F, 16.0F);
    if (sanitized != environment_lighting_) {
        environment_lighting_ = sanitized;
        ++render_revision_;
    }
}

EnvironmentLighting OffscreenViewport::environment_lighting() const noexcept
{
    return environment_lighting_;
}

void OffscreenViewport::set_environment_preset(EnvironmentPreset preset) noexcept
{
    if ((preset == EnvironmentPreset::palace || preset == EnvironmentPreset::studio ||
         preset == EnvironmentPreset::interior) &&
        preset != environment_preset_) {
        environment_preset_ = preset;
        ++render_revision_;
    }
}

EnvironmentPreset OffscreenViewport::environment_preset() const noexcept
{
    return environment_preset_;
}

void OffscreenViewport::set_display_transform(const DisplayTransform& transform) noexcept
{
    DisplayTransform sanitized;
    sanitized.exposure_ev = std::isfinite(transform.exposure_ev)
                                ? std::clamp(transform.exposure_ev, -8.0F, 8.0F)
                                : 0.0F;
    sanitized.tone_mapping = transform.tone_mapping == ToneMappingMode::none ||
                                     transform.tone_mapping == ToneMappingMode::pbr_neutral ||
                                     transform.tone_mapping == ToneMappingMode::standard
                                 ? transform.tone_mapping
                                 : ToneMappingMode::standard;
    sanitized.background_mode = transform.background_mode == BackgroundDisplayMode::fixed
                                    ? BackgroundDisplayMode::fixed
                                    : BackgroundDisplayMode::scene;
    if (sanitized != display_transform_) {
        display_transform_ = sanitized;
        if (render_target_ != nullptr) {
            render_target_->set_display_transform(display_transform_);
        }
        ++render_revision_;
    }
}

DisplayTransform OffscreenViewport::display_transform() const noexcept
{
    return display_transform_;
}

void OffscreenViewport::set_render_shading_mode(RenderShadingMode mode) noexcept
{
    if (!renderer::valid_shading_mode(mode)) {
        mode = RenderShadingMode::standard;
    }
    if (shading_mode_ != mode) {
        shading_mode_ = mode;
        ++render_revision_;
    }
}

RenderShadingMode OffscreenViewport::render_shading_mode() const noexcept
{
    return shading_mode_;
}

Result<void> OffscreenViewport::set_render_style(const RenderStyleOptions& style) noexcept
{
    if (!renderer::valid_render_style(style))
        return Error{ErrorCode::invalid_argument, "Invalid render style"};
    if (render_style_ != style) {
        render_style_ = style;
        ++render_revision_;
    }
    return {};
}
RenderStyleOptions OffscreenViewport::render_style() const noexcept
{
    return render_style_;
}

bool OffscreenViewport::effective_backface_culling(RenderShadingMode mode) const noexcept
{
    return backface_culling_enabled_ && mode != RenderShadingMode::face_orientation;
}
void OffscreenViewport::set_backface_culling_enabled(bool enabled) noexcept
{
    if (backface_culling_enabled_ != enabled) {
        backface_culling_enabled_ = enabled;
        ++render_revision_;
    }
}

bool OffscreenViewport::backface_culling_enabled() const noexcept
{
    return backface_culling_enabled_;
}

std::uint64_t OffscreenViewport::render_revision() const noexcept
{
    return render_revision_;
}

} // namespace elf3d::viewport
