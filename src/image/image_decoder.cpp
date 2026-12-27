#include <image/image.h>

#include "tiff_decoder.h"

#include <elf3d/core/assert.h>
#include <elf3d/core/error.h>

#include <jpeglib.h>
#include <png.h>
#include <setjmp.h>

#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <utility>
#include <vector>
namespace elf3d::image {
namespace {

[[noreturn]] void fatal_image_allocation_failure() noexcept
{
    fatal_error("Elf3D image decoder memory allocation failed");
}

[[noreturn]] void fatal_unexpected_image_boundary_exception() noexcept
{
    fatal_error("Elf3D image decoder encountered an unexpected exception");
}

[[nodiscard]] Result<std::size_t> rgba8_size(std::uint32_t width, std::uint32_t height)
{
    if (width == 0 || height == 0) {
        return Error{ErrorCode::zero_image_dimensions,
                     "Decoded images require positive width and height"};
    }
    if (width > maximum_dimension || height > maximum_dimension) {
        return Error{ErrorCode::excessive_image_dimensions,
                     "Image dimensions exceed the 16384 pixel decoder limit"};
    }

    const std::size_t width_value = static_cast<std::size_t>(width);
    const std::size_t height_value = static_cast<std::size_t>(height);

    if (width_value > maximum_decoded_bytes / 4 ||
        height_value > maximum_decoded_bytes / (width_value * 4)) {
        return Error{ErrorCode::decoded_image_size_overflow,
                     "Decoded RGBA8 image size exceeds the 256 MiB limit"};
    }
    return width_value * height_value * 4;
}

[[nodiscard]] bool has_png_signature(std::span<const std::byte> encoded) noexcept
{
    constexpr std::uint8_t signature[] = {0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a};
    if (encoded.size() < std::size(signature)) {
        return false;
    }
    for (std::size_t index = 0; index < std::size(signature); ++index) {
        if (std::to_integer<std::uint8_t>(encoded[index]) != signature[index]) {
            return false;
        }
    }
    return true;
}

[[nodiscard]] bool has_jpeg_signature(std::span<const std::byte> encoded) noexcept
{
    return encoded.size() >= 3 && std::to_integer<std::uint8_t>(encoded[0]) == 0xffU &&
           std::to_integer<std::uint8_t>(encoded[1]) == 0xd8U &&
           std::to_integer<std::uint8_t>(encoded[2]) == 0xffU;
}

class PngImage final {
  public:
    PngImage() noexcept
    {
        value_.version = PNG_IMAGE_VERSION;
    }

    ~PngImage()
    {
        png_image_free(&value_);
    }

    PngImage(const PngImage&) = delete;
    PngImage& operator=(const PngImage&) = delete;
    PngImage(PngImage&&) = delete;
    PngImage& operator=(PngImage&&) = delete;

    [[nodiscard]] png_image& value() noexcept
    {
        return value_;
    }

  private:
    png_image value_{};
};

[[nodiscard]] Error png_decode_error(std::string_view prefix, const char* raw_message)
{
    const std::string_view message =
        raw_message != nullptr && raw_message[0] != '\0' ? raw_message : "unknown error";
    return Error{ErrorCode::image_decode_failed, std::string{prefix} + ": " + std::string{message}};
}

[[nodiscard]] Result<DecodedImage> decode_png(std::span<const std::byte> encoded,
                                              DecodeFormat format)
{
    PngImage owner;
    png_image& image = owner.value();
    if (png_image_begin_read_from_memory(&image, encoded.data(), encoded.size()) == 0) {
        return png_decode_error("PNG header decoding failed", image.message);
    }

    const Result<std::size_t> decoded_size = rgba8_size(image.width, image.height);

    if (!decoded_size) {
        return decoded_size.error();
    }

    DecodedImage result;
    result.width = image.width;

    result.height = image.height;
    if (format == DecodeFormat::linear_rgba16) {
        if (decoded_size.value() > maximum_decoded_bytes / 2)
            return Error{ErrorCode::decoded_image_size_overflow,
                         "Decoded RGBA16 image size exceeds the 256 MiB limit"};
        result.pixels.resize(decoded_size.value() * 2);
        image.format = PNG_FORMAT_LINEAR_RGB_ALPHA;
    } else {
        result.pixels.resize(decoded_size.value());
        image.format = PNG_FORMAT_RGBA;
    }
    if (png_image_finish_read(&image, nullptr, result.pixels.data(), 0, nullptr) == 0) {
        return png_decode_error("PNG pixel decoding failed", image.message);
    }
    return result;
}

struct JpegJumpState final {
    jmp_buf jump{};
    char message[JMSG_LENGTH_MAX]{};
};

struct JpegErrorManager final {
    jpeg_error_mgr base{};
    JpegJumpState* jump_state = nullptr;
};

extern "C" void jpeg_fail(j_common_ptr decoder)
{
    auto* error = reinterpret_cast<JpegErrorManager*>(decoder->err);
    decoder->err->format_message(decoder, error->jump_state->message);
    longjmp(error->jump_state->jump, 1);
}

extern "C" void jpeg_discard_message(j_common_ptr)
{
}

struct JpegContext final {
    JpegJumpState jump_state{};
    jpeg_decompress_struct decoder{};
    JpegErrorManager error{};
    DecodedImage image;
    std::vector<JSAMPLE> scanline;
    bool decoder_created = false;
    bool cmyk = false;

    ~JpegContext()
    {
        if (decoder_created) {
            jpeg_destroy_decompress(&decoder);
        }
    }
};

#if defined(_MSC_VER)
// IJG reports fatal decode failures through longjmp. The decoder and all
// non-trivial mutable state are heap-owned before setjmp so no C++ object
// lifetime is skipped when control returns here.
#pragma warning(push)
#pragma warning(disable : 4611)
#endif
void copy_jpeg_scanline(JpegContext& context, std::size_t row_index)
{
    const std::size_t destination_row =
        row_index * static_cast<std::size_t>(context.image.width) * 4;

    for (std::size_t column = 0; column < context.image.width; ++column) {
        const std::size_t source = column * 3;
        const std::size_t destination = destination_row + column * 4;
        context.image.pixels[destination] = static_cast<std::byte>(context.scanline[source]);
        context.image.pixels[destination + 1] =
            static_cast<std::byte>(context.scanline[source + 1]);
        context.image.pixels[destination + 2] =
            static_cast<std::byte>(context.scanline[source + 2]);
        context.image.pixels[destination + 3] = static_cast<std::byte>(0xffU);
    }
}

[[nodiscard]] std::byte cmyk_channel(JSAMPLE component, JSAMPLE black, bool inverted) noexcept
{
    const unsigned color = inverted ? component : 255U - component;
    const unsigned key = inverted ? black : 255U - black;
    // Both factors are bytes, so their product plus rounding fits unsigned.
    return static_cast<std::byte>((color * key + 127U) / 255U);
}

void copy_cmyk_scanline(JpegContext& context, std::size_t row_index)
{
    const std::size_t destination_row =
        row_index * static_cast<std::size_t>(context.image.width) * 4U;
    const bool inverted = context.decoder.saw_Adobe_marker != 0;
    for (std::size_t column = 0; column < context.image.width; ++column) {
        const std::size_t source = column * 4U;
        const std::size_t destination = destination_row + column * 4U;
        const auto black = context.scanline[source + 3U];
        context.image.pixels[destination] = cmyk_channel(context.scanline[source], black, inverted);
        context.image.pixels[destination + 1U] =
            cmyk_channel(context.scanline[source + 1U], black, inverted);
        context.image.pixels[destination + 2U] =
            cmyk_channel(context.scanline[source + 2U], black, inverted);
        context.image.pixels[destination + 3U] = std::byte{0xff};
    }
}

[[nodiscard]] Result<void> decode_jpeg_scanlines(JpegContext& context)
{
    while (context.decoder.output_scanline < context.decoder.output_height) {
        JSAMPROW row = context.scanline.data();
        if (jpeg_read_scanlines(&context.decoder, &row, 1) != 1) {
            return Error{ErrorCode::image_decode_failed, "JPEG scanline decoding did not complete"};
        }
        const auto row_index = static_cast<std::size_t>(context.decoder.output_scanline - 1U);
        if (context.cmyk) {
            copy_cmyk_scanline(context, row_index);
        } else {
            copy_jpeg_scanline(context, row_index);
        }
    }
    return {};
}

[[nodiscard]] Result<void> read_jpeg_header(JpegContext& context,
                                            std::span<const std::byte> encoded)
{
    context.decoder_created = true;
    jpeg_create_decompress(&context.decoder);
    context.decoder.mem->max_memory_to_use = static_cast<long>(maximum_decoded_bytes);
    jpeg_mem_src(&context.decoder, reinterpret_cast<const unsigned char*>(encoded.data()),
                 encoded.size());
    if (jpeg_read_header(&context.decoder, TRUE) != JPEG_HEADER_OK) {
        return Error{ErrorCode::image_decode_failed, "JPEG header decoding did not complete"};
    }
    return {};
}

[[nodiscard]] Result<void> allocate_jpeg_output(JpegContext& context)
{
    const Result<std::size_t> decoded_size =
        rgba8_size(context.decoder.image_width, context.decoder.image_height);
    if (!decoded_size) {
        return decoded_size.error();
    }

    context.cmyk = context.decoder.jpeg_color_space == JCS_CMYK ||
                   context.decoder.jpeg_color_space == JCS_YCCK;
    context.decoder.out_color_space = context.cmyk ? JCS_CMYK : JCS_RGB;
    context.image.width = context.decoder.image_width;
    context.image.height = context.decoder.image_height;
    context.image.pixels.resize(decoded_size.value());
    context.scanline.resize(static_cast<std::size_t>(context.image.width) *
                            (context.cmyk ? 4U : 3U));
    return {};
}

[[nodiscard]] Result<void> start_jpeg_rgb_output(JpegContext& context)
{
    if (jpeg_start_decompress(&context.decoder) == FALSE ||
        context.decoder.output_width != context.image.width ||
        context.decoder.output_height != context.image.height ||
        context.decoder.output_components != (context.cmyk ? 4 : 3)) {
        return Error{ErrorCode::image_decode_failed,
                     "JPEG decoder did not produce the requested RGB or CMYK output"};
    }
    return {};
}

[[nodiscard]] Result<DecodedImage> decode_jpeg(std::span<const std::byte> encoded)
{
    auto context = std::make_unique<JpegContext>();
    context->decoder.err = jpeg_std_error(&context->error.base);
    context->error.base.error_exit = jpeg_fail;
    context->error.base.output_message = jpeg_discard_message;
    context->error.jump_state = &context->jump_state;

    if (setjmp(context->jump_state.jump) != 0) {
        const std::string_view message =
            context->jump_state.message[0] != '\0' ? context->jump_state.message : "unknown error";
        return Error{ErrorCode::image_decode_failed,
                     "JPEG decoding failed: " + std::string{message}};
    }

    const Result<void> header = read_jpeg_header(*context, encoded);
    if (!header) {
        return header.error();
    }

    const Result<void> output = allocate_jpeg_output(*context);
    if (!output) {
        return output.error();
    }

    const Result<void> start = start_jpeg_rgb_output(*context);
    if (!start) {
        return start.error();
    }

    const Result<void> scanlines = decode_jpeg_scanlines(*context);

    if (!scanlines) {
        return scanlines.error();
    }

    if (jpeg_finish_decompress(&context->decoder) == FALSE) {
        return Error{ErrorCode::image_decode_failed, "JPEG pixel decoding did not complete"};
    }

    jpeg_destroy_decompress(&context->decoder);
    context->decoder_created = false;
    return std::move(context->image);
}
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

} // namespace

bool is_rgb16_png(std::span<const std::byte> encoded) noexcept
{
    // Bit depth and colour type in IHDR. The decoder still validates the stream.
    return encoded.size() >= 26 && has_png_signature(encoded) && encoded[24] == std::byte{16} &&
           encoded[25] == std::byte{PNG_COLOR_TYPE_RGB};
}

Result<DecodedImage> decode_image(std::span<const std::byte> encoded, DecodeFormat format) noexcept
{
    if (encoded.empty()) {
        return Error{ErrorCode::image_decode_failed, "Image decoding requires encoded bytes"};
    }
    if (encoded.size() > maximum_encoded_bytes) {
        return Error{ErrorCode::image_resource_limit_exceeded,
                     "Encoded image exceeds the 128 MiB decoder limit"};
    }

    try {
        if (format == DecodeFormat::linear_rgba16 && !is_rgb16_png(encoded))
            return Error{ErrorCode::image_decode_failed, "Linear RGBA16 requires an RGB16 PNG"};
        if (has_png_signature(encoded)) {
            return decode_png(encoded, format);
        }
        if (has_jpeg_signature(encoded)) {
            return decode_jpeg(encoded);
        }
        if (has_tiff_signature(encoded)) {
            return decode_tiff(encoded);
        }
        return Error{ErrorCode::image_decode_failed,
                     "Encoded image is not a supported PNG, JPEG, or TIFF stream"};
    } catch (const std::bad_alloc&) {
        fatal_image_allocation_failure();
    } catch (...) {
        fatal_unexpected_image_boundary_exception();
    }
}

} // namespace elf3d::image
