#include "gltf_import_test_support.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>

namespace {
using namespace elf3d::gltf::import_tests;

[[nodiscard]] bool write_repeated_images(const TemporaryDirectory& temporary)
{
    const std::string jpeg = "data:image/jpeg;base64," + std::string{jpeg_base64};
    const std::string json =
        R"({"asset":{"version":"2.0"},"nodes":[{}],"scenes":[{"nodes":[0]}],"scene":0,
        "images":[{"uri":"repeat-a.png","extras":{"image":1}},
                  {"uri":"repeat-b.png","extras":{"image":2}},
                  {"uri":")" +
        jpeg + R"("},{"uri":")" + jpeg + R"("}]})";
    return write_text(temporary.path() / "repeated-images.gltf", json) &&
           write_bytes(temporary.path() / "repeat-a.png",
                       std::as_bytes(std::span{asymmetric_png})) &&
           write_bytes(temporary.path() / "repeat-b.png", std::as_bytes(std::span{asymmetric_png}));
}

[[nodiscard]] bool same_pixels(elf3d::ImageView first, elf3d::ImageView second)
{
    return first.id != second.id && first.width == second.width && first.height == second.height &&
           std::ranges::equal(first.pixels, second.pixels);
}

[[nodiscard]] bool independent_images(elf3d::Document& document)
{
    const auto first = document.image_at(0).value();
    const auto second = document.image_at(1).value();
    const auto third = document.image_at(2).value();
    const auto fourth = document.image_at(3).value();
    if (!same_pixels(first, second) || !same_pixels(third, fourth) ||
        first.metadata.extras_json == second.metadata.extras_json)
        return false;
    const std::vector<std::byte> preserved(second.pixels.begin(), second.pixels.end());
    constexpr std::array changed{std::byte{0}, std::byte{1}, std::byte{2}, std::byte{255}};
    if (!document.replace_image(first.id, {1, 1, elf3d::PixelFormat::rgba8_unorm, changed}))
        return false;
    return std::ranges::equal(document.image(second.id).value().pixels, preserved);
}

[[nodiscard]] bool valid_compact_copy(elf3d::ImageView image, elf3d::ImageView original,
                                      elf3d::ImageView copy)
{
    return image.pixels.empty() && image.deferred_opaque.has_value() && !original.pixels.empty() &&
           !original.deferred_opaque && image.source_bytes.data() == original.source_bytes.data() &&
           image.metadata.extras_json == original.metadata.extras_json &&
           copy.source_bytes.data() != image.source_bytes.data() &&
           std::ranges::equal(copy.source_bytes, image.source_bytes) && copy.pixels.empty();
}

[[nodiscard]] bool check_compaction(elf3d::Document& document)
{
    const auto revision = document.revision();
    const auto logical = document.statistics().decoded_image_bytes;
    const auto retained = elf3d::snapshot_document(document.view());
    if (!retained || !logical)
        return false;
    document.release_decoded_image_pixels();
    document.release_decoded_image_pixels();
    if (document.revision() != revision || document.statistics().decoded_image_bytes != logical ||
        document.preserved_metadata_stale() ||
        elf3d::validate_document(document.view()).has_errors())
        return false;
    const auto clone = elf3d::clone_document(document.view());
    if (!clone)
        return false;
    for (std::size_t i = 0; i < document.image_count(); ++i) {
        const auto image = document.image_at(i).value();
        const auto original = retained.value().image_at(i).value();
        const auto copy = clone.value().image_at(i).value();
        if (!valid_compact_copy(image, original, copy))
            return false;
    }
    return true;
}

[[nodiscard]] bool check_replacement(elf3d::Document& document)
{
    const auto image = document.image_at(0).value();
    constexpr std::array changed{std::byte{1}, std::byte{2}, std::byte{3}, std::byte{255}};
    // A valid source signature alone cannot establish that these pixels match.
    if (!document.replace_image(image.id, {1, 1, elf3d::PixelFormat::rgba8_unorm, changed,
                                           image.source_mime_type, image.source_bytes}))
        return false;
    const auto raw = document.create_image({1, 1, elf3d::PixelFormat::rgba8_unorm, changed});
    if (!raw)
        return false;
    document.release_decoded_image_pixels();
    return std::ranges::equal(document.image(image.id).value().pixels, changed) &&
           std::ranges::equal(document.image(raw.value()).value().pixels, changed) &&
           document.image_at(1).value().pixels.empty();
}

[[nodiscard]] int verify_compact_save(const TemporaryDirectory& temporary,
                                      const elf3d::ModelLoadOptions& options,
                                      elf3d::Document& compact)
{
    const auto output = (temporary.path() / "compact.glb").string();
    if (!elf3d::save_document(output, compact.view()))
        return 805;
    const auto reopened = elf3d::load_document(output, options);
    if (!reopened || reopened.value().document.image_count() != 5)
        return 806;
    for (std::size_t i = 0; i < 5; ++i) {
        const auto image = reopened.value().document.image_at(i).value();
        const auto expected = compact.image_at(i).value();
        if (image.pixels.empty() ||
            (expected.deferred_opaque
                 ? !std::ranges::equal(image.source_bytes, expected.source_bytes)
                 : !std::ranges::equal(image.pixels, expected.pixels)))
            return 807;
    }
    return 0;
}

[[nodiscard]] int test_image_reuse(const TemporaryDirectory& temporary)
{
    if (!write_repeated_images(temporary))
        return 801;
    elf3d::ModelLoadOptions options;
    options.allow_empty_geometry = true;
    options.preserve_unreferenced_data = true;
    auto loaded =
        elf3d::load_document((temporary.path() / "repeated-images.gltf").string(), options);
    if (!loaded || loaded.value().document.image_count() != 4)
        return 802;
    auto& document = loaded.value().document;
    auto compact = elf3d::snapshot_document(document.view());
    if (!independent_images(document) || !compact)
        return 803;
    if (!check_compaction(compact.value()) || !check_replacement(compact.value()))
        return 804;
    return verify_compact_save(temporary, options, compact.value());
}

[[nodiscard]] bool write_large_png(const std::filesystem::path& path)
{
    // Insert a private ancillary chunk between IHDR and IDAT. Its 64 MiB
    // zero-filled payload makes the stream large while keeping the same pixels.
    constexpr std::size_t after_ihdr = 33;
    constexpr std::array<char, 8> chunk_header{4, 0, 0, 0, 'p', 'a', 'D', 'd'};
    constexpr std::array<std::uint8_t, 4> chunk_crc{0x3d, 0x49, 0x58, 0x21};
    constexpr std::array<char, 64 * 1024> zeros{};
    const auto png = reinterpret_cast<const char*>(asymmetric_png.data());
    std::ofstream output{path, std::ios::binary};
    output.write(png, after_ihdr);
    output.write(chunk_header.data(), chunk_header.size());
    for (std::size_t block = 0; block < 1024; ++block) {
        output.write(zeros.data(), zeros.size());
    }
    output.write(reinterpret_cast<const char*>(chunk_crc.data()), chunk_crc.size());
    output.write(png + after_ihdr, asymmetric_png.size() - after_ihdr);
    output.close();
    return static_cast<bool>(output);
}

[[nodiscard]] int test_encoded_image_limit(const TemporaryDirectory& temporary)
{
    const auto png = temporary.path() / "large.png";
    const auto gltf = temporary.path() / "large-image.gltf";
    if (!write_large_png(png) ||
        !write_text(gltf, R"({"asset":{"version":"2.0"},"images":[{"uri":"large.png"}],
                             "scenes":[{}],"scene":0})")) {
        return 1;
    }
    constexpr elf3d::ModelLoadOptions options{.preserve_unreferenced_data = true,
                                              .allow_empty_geometry = true};
    const auto loaded = elf3d::load_document(gltf.string(), options);
    if (!loaded)
        return 2;
    const auto image = loaded.value().document.image_at(0);
    if (!image || image.value().width != 2 || image.value().height != 2 ||
        image.value().source_bytes.size() != std::filesystem::file_size(png)) {
        return 3;
    }

    std::filesystem::resize_file(png, 128ULL * 1024ULL * 1024ULL + 1);
    const auto oversized = elf3d::load_document(gltf.string(), options);
    return !oversized && oversized.error().code() == elf3d::ErrorCode::image_resource_limit_exceeded
               ? 0
               : 4;
}

} // namespace

int elf3d_gltf_imported_images_test()
{
    const TemporaryDirectory temporary;
    if (const int result = test_image_reuse(temporary); result != 0) {
        return result;
    }
    if (const int result = test_encoded_image_limit(temporary); result != 0) {
        return 900 + result;
    }
    return 0;
}
