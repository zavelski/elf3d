#pragma once

#include <elf3d/core/result.h>

#include <cstddef>
#include <cstdint>
#include <elf3d/core/diagnostics.h>
#include <span>
#include <vector>

namespace elf3d::image {

inline constexpr std::size_t maximum_encoded_bytes = 128ULL * 1024ULL * 1024ULL;
inline constexpr std::uint32_t maximum_dimension = 16384;
inline constexpr std::size_t maximum_decoded_bytes = 256ULL * 1024ULL * 1024ULL;

struct DecodedImage {
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::vector<std::byte> pixels;
};

[[nodiscard]] bool has_tiff_signature(std::span<const std::byte> encoded) noexcept;
// RGB16 PNG lightmaps retain their linear codes, with opaque native-endian alpha.
enum class DecodeFormat { rgba8, linear_rgba16 };
[[nodiscard]] bool is_rgb16_png(std::span<const std::byte> encoded) noexcept;
[[nodiscard]] Result<DecodedImage> decode_image(std::span<const std::byte> encoded,
                                                DecodeFormat format = DecodeFormat::rgba8) noexcept;

} // namespace elf3d::image
