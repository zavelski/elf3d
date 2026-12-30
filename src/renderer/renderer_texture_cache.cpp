#include "renderer_cache.hpp"
#include "renderer_detail.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <graphics/texture_preparation.h>
#include <image/image.h>
#include <iterator>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <utility>
#include <vector>

namespace elf3d::renderer {
namespace {

// A bounded sample of the decoded, linear map. Meter once per uploaded variant,
// before the temporary RGB16 source is released. Ignore empty black texels.
template <typename Channel>
[[nodiscard]] float sample_luminance(const graphics::Texture2DDescription& image,
                                     std::size_t index) noexcept
{
    std::array<Channel, 4> color{};
    std::memcpy(color.data(), image.pixels.subspan(index * sizeof(color), sizeof(color)).data(),
                sizeof(color));
    return (0.2126F * color[0] + 0.7152F * color[1] + 0.0722F * color[2]) /
           std::numeric_limits<Channel>::max();
}

[[nodiscard]] float lightmap_percentile(const graphics::Texture2DDescription& image)
{
    constexpr std::size_t grid = 64;
    const auto width = image.extent.width;
    const auto height = image.extent.height;
    const auto columns = std::min<std::size_t>(width, grid);
    const auto rows = std::min<std::size_t>(height, grid);
    const auto read = image.format == graphics::TextureFormat::rgba16_unorm
                          ? sample_luminance<std::uint16_t>
                          : sample_luminance<std::uint8_t>;
    std::array<float, grid * grid> samples{};
    std::size_t count = 0;
    for (std::size_t row = 0; row < rows; ++row) {
        const auto y = (2 * row + 1) * height / (2 * rows);
        for (std::size_t column = 0; column < columns; ++column) {
            const auto x = (2 * column + 1) * width / (2 * columns);
            const float luminance = read(image, y * width + x);
            if (luminance > 0)
                samples[count++] = luminance;
        }
    }
    if (count == 0)
        return 0;
    const auto rank = count - 1 - count / 20;
    auto values = std::span{samples}.first(count);
    const auto position = std::next(values.begin(), static_cast<std::ptrdiff_t>(rank));
    std::nth_element(values.begin(), position, values.end());
    return samples[rank];
}

[[nodiscard]] bool has_zero_component(Extent2D extent) noexcept
{
    return extent.width == 0 || extent.height == 0;
}

[[nodiscard]] bool uses_mipmaps(graphics::TextureFilterMode filter) noexcept
{
    return filter != graphics::TextureFilterMode::nearest &&
           filter != graphics::TextureFilterMode::linear;
}

[[nodiscard]] Result<std::uint64_t>
estimated_texture_resident_bytes(Extent2D extent, graphics::TextureFilterMode min_filter,
                                 std::uint64_t pixel_bytes)
{
    if (has_zero_component(extent)) {
        return std::uint64_t{0};
    }

    std::uint32_t width = extent.width;
    std::uint32_t height = extent.height;
    std::uint64_t bytes = 0;
    while (true) {
        const std::uint64_t pixels =
            static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
        if (pixels > std::numeric_limits<std::uint64_t>::max() / pixel_bytes) {
            return Error{ErrorCode::size_overflow,
                         "Texture mip residency exceeds the statistics range"};
        }

        const std::uint64_t level_bytes = pixels * pixel_bytes;
        if (bytes > std::numeric_limits<std::uint64_t>::max() - level_bytes) {
            return Error{ErrorCode::size_overflow,
                         "Texture mip residency exceeds the statistics range"};
        }
        bytes += level_bytes;
        if (!uses_mipmaps(min_filter) || (width == 1U && height == 1U)) {
            return bytes;
        }
        width = std::max(width / 2U, 1U);
        height = std::max(height / 2U, 1U);
    }
}

[[nodiscard]] graphics::Texture2DDescription
texture_description(const scene::RuntimeTextureView& texture, bool srgb)
{
    graphics::Texture2DDescription description;
    description.extent = Extent2D{texture.width, texture.height};
    description.format =
        srgb ? graphics::TextureFormat::rgba8_srgb : graphics::TextureFormat::rgba8_unorm;
    if (texture.lightmap && image::is_rgb16_png(texture.deferred_source))
        description.format = graphics::TextureFormat::rgba16_unorm;
    description.pixels = texture.pixels;
    description.wrap_u = runtime_address_mode(texture.sampler.wrap_u);
    description.wrap_v = runtime_address_mode(texture.sampler.wrap_v);
    description.min_filter = runtime_filter_mode(texture.sampler.min_filter);
    description.mag_filter = runtime_filter_mode(texture.sampler.mag_filter);
    if (texture.lightmap && uses_mipmaps(description.min_filter)) {
        // Ordinary mipmaps average unrelated lightmap islands.
        description.min_filter = graphics::TextureFilterMode::linear;
    }
    return description;
}

[[nodiscard]] Result<void> restore_texture_pixels(graphics::Texture2DDescription& description,
                                                  std::span<const std::byte> source,
                                                  TextureImagePreparation& preparation)
{
    if (source.empty())
        return {};
    const bool linear16 = description.format == graphics::TextureFormat::rgba16_unorm;
    if (!linear16 && !description.pixels.empty())
        return {};

    auto& pixels = preparation.restored_pixels;
    if (pixels.empty()) {
        const auto format =
            linear16 ? image::DecodeFormat::linear_rgba16 : image::DecodeFormat::rgba8;
        auto decoded = image::decode_image(source, format);
        if (!decoded)
            return decoded.error();
        if (Extent2D{decoded.value().width, decoded.value().height} != description.extent)
            return Error{ErrorCode::gpu_texture_upload_failed, "Restored texture extent changed"};
        pixels = std::move(decoded.value().pixels);
    }
    description.pixels = pixels;
    return {};
}

} // namespace

Renderer::TextureColorSpace Renderer::texture_color_space(std::size_t slot) noexcept
{
    return slot == 0 || slot == 4 || slot == 6 ? TextureColorSpace::srgb
                                               : TextureColorSpace::linear;
}
Result<TextureWorkStep> Renderer::CacheState::TextureVariant::prepare_step(
    graphics::Device& device, graphics::Texture2DDescription description,
    std::span<const std::byte> deferred_source, const TextureWorkBudget& budget)
{
    TextureWorkStep ready;
    ready.ready = static_cast<bool>(texture);
    if (ready.ready)
        return ready;
    if (!preparation)
        preparation = std::make_unique<TextureImagePreparation>();
    if (const auto restored = restore_texture_pixels(description, deferred_source, *preparation);
        !restored)
        return restored.error();
    const auto storage = graphics::describe_texture_storage(description);
    if (!storage)
        return storage.error();
    auto step =
        advance_texture_image(device, storage.value(), description.pixels, *preparation, budget);
    if (!step)
        return step.error();
    accounted_bytes += step.value().allocated_bytes;
    if (!step.value().ready)
        return step;
    if (lightmap)
        lightmap_reference = lightmap_percentile(description);
    texture = std::move(preparation->texture);
    preparation.reset();
    accounted_bytes = resident_bytes;
    step.value().completed_textures = 1;
    return step;
}
Result<TextureWorkStep> Renderer::prepare_texture_step(SceneId scene_id,
                                                       const scene::RuntimeTextureView& texture,
                                                       TextureColorSpace color_space,
                                                       const TextureWorkBudget& budget)
{
    if (texture.image_identity >
        static_cast<std::uint64_t>(std::numeric_limits<std::size_t>::max() - 1U)) {
        return Error{ErrorCode::resource_limit_exceeded,
                     "The texture cache identity exceeds addressable storage"};
    }
    CacheState::SceneEntry& scene_cache = cache_->scene(scene_id);
    auto& images = texture.document_image ? scene_cache.document_images : scene_cache.images;
    const std::size_t image_index = static_cast<std::size_t>(texture.image_identity);
    auto& image = images[image_index];
    const auto existing =
        std::find_if(image.variants.begin(), image.variants.end(),
                     [color_space, &texture](const CacheState::TextureVariant& variant) noexcept {
                         return variant.matches(color_space, texture);
                     });
    const auto description = texture_description(texture, color_space == TextureColorSpace::srgb);
    const Result<std::uint64_t> resident_bytes =
        estimated_texture_resident_bytes(description.extent, description.min_filter,
                                         graphics::texture_pixel_bytes(description.format).value());
    if (!resident_bytes) {
        return resident_bytes.error();
    }
    const auto index = static_cast<std::size_t>(existing - image.variants.begin());
    if (existing == image.variants.end()) {
        CacheState::TextureVariant variant;
        variant.color_space = color_space;
        variant.sampler = texture.sampler;
        variant.resident_bytes = resident_bytes.value();
        variant.extent = description.extent;
        variant.lightmap = texture.lightmap;
        image.variants.push_back(std::move(variant));
        ++scene_cache.texture_entries;
    }
    auto& variant = image.variants[index];
    if (!variant.texture && !retirement_status().empty())
        return TextureWorkStep{};
    const auto accounted_before = variant.accounted_bytes;
    auto step = variant.prepare_step(*device_, description, texture.deferred_source, budget);
    if (!step) {
        ELF3D_ASSERT(variant.preparation);
        cache_->preparation_attempt = variant.preparation->attempt;
        return step.error();
    }
    scene_cache.estimated_texture_bytes += variant.accounted_bytes - accounted_before;
    step.value().texture_index = index;
    step.value().lightmap_reference = variant.lightmap_reference;
    if (step.value().completed_textures == 0)
        return step;
    scene_cache.resident_texture_bytes += variant.resident_bytes;
    cache_->resident_texture_bytes += variant.resident_bytes;
    ++scene_cache.texture_count;
    ++cache_->texture_count;
    return step;
}
Result<std::size_t> Renderer::cached_texture(SceneId scene_id,
                                             const scene::RuntimeTextureView& texture,
                                             TextureColorSpace color_space,
                                             std::uint64_t& upload_count)
{
    for (;;) {
        const auto step = prepare_texture_step(scene_id, texture, color_space, {});
        if (!step)
            return step.error();
        upload_count += step.value().completed_textures;
        if (step.value().ready)
            return step.value().texture_index;
        if (!retirement_status().empty()) {
            if (const auto retired = complete_retirement(); !retired)
                return retired.error();
            continue;
        }
        if (!step.value().progressed)
            return Error{ErrorCode::invalid_argument,
                         "Synchronous texture preparation could not advance"};
    }
}

graphics::Texture2D& Renderer::texture(SceneId scene_id, bool document_image,
                                       std::size_t image_index,
                                       std::size_t variant_index) const noexcept
{
    const CacheState::SceneEntry& scene_cache = cache_->scene(scene_id);
    const auto& images = document_image ? scene_cache.document_images : scene_cache.images;
    const auto found = images.find(image_index);
    ELF3D_ASSERT(found != images.end() && variant_index < found->second.variants.size());
    return *found->second.variants[variant_index].texture;
}

} // namespace elf3d::renderer
