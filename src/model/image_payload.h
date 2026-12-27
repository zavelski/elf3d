#ifndef ELF3D_MODEL_DETAIL_IMAGE_PAYLOAD_H
#define ELF3D_MODEL_DETAIL_IMAGE_PAYLOAD_H

#include <cstddef>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace elf3d::model::detail {

// Private CPU resource lifetime boundary: independently destroyed Documents may
// retain the same immutable bytes. There are no owner/back references or GPU
// resources or mutable aliases.
class ImagePayload final {
  public:
    ImagePayload() noexcept = default;

    [[nodiscard]] static ImagePayload copy(std::span<const std::byte> bytes)
    {
        return adopt({bytes.begin(), bytes.end()});
    }

    [[nodiscard]] static ImagePayload adopt(std::vector<std::byte>&& bytes)
    {
        ImagePayload result;
        if (!bytes.empty())
            result.bytes_ = std::make_shared<const Bytes>(std::move(bytes));
        return result;
    }

    [[nodiscard]] std::span<const std::byte> bytes() const noexcept
    {
        return bytes_ ? std::span<const std::byte>{*bytes_} : std::span<const std::byte>{};
    }

  private:
    using Bytes = std::vector<std::byte>;
    std::shared_ptr<const Bytes> bytes_;
};

enum class ImageCopyPolicy { independent, share_immutable };

} // namespace elf3d::model::detail

#endif
