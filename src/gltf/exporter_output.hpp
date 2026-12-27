#pragma once

#include <elf3d/core/result.h>

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace elf3d::gltf::exporter_output {
inline constexpr std::size_t transfer_chunk_size = 2 * 1024 * 1024;

struct OutputTarget {
    std::filesystem::path path;
    bool exists = false;
    std::uintmax_t size = 0;
    std::filesystem::file_time_type modified{};
    bool operator==(const OutputTarget&) const = default;
};

struct OutputArtifact {
    std::filesystem::path final_path;
    std::filesystem::path staged_path;
    std::filesystem::path backup_path;
    bool has_existing_file = false;
    bool reused = false;
    bool backed_up = false;
    bool published = false;
};

// Owns staged output paths and recovery state, never complete file buffers.
// Normal exits explicitly discard remaining staging. Recovery backups survive
// a failed rollback; neither discard nor destruction removes those backups.
class OutputFiles final {
  public:
    OutputFiles() = default;
    ~OutputFiles() noexcept;
    OutputFiles(const OutputFiles&) = delete;
    OutputFiles& operator=(const OutputFiles&) = delete;
    [[nodiscard]] Result<std::filesystem::path> stage(const std::filesystem::path& final_path);
    void adopt(std::filesystem::path final_path, std::filesystem::path staged_path);
    [[nodiscard]] Result<void> stage_bytes(const std::filesystem::path& final_path,
                                           std::span<const std::byte> bytes);
    [[nodiscard]] Result<std::span<const std::string_view>>
    plan_replacements(const std::filesystem::path& primary, std::string* buffer_uri,
                      std::span<std::string> image_uris);
    [[nodiscard]] bool planned() const noexcept
    {
        return !targets_.empty();
    }
    [[nodiscard]] Result<void> publish();
    [[nodiscard]] Result<void> discard() noexcept;

  private:
    [[nodiscard]] Result<void> plan_resources(const OutputTarget& model, std::string* buffer_uri,
                                              std::span<std::string> image_uris);
    std::vector<OutputArtifact> artifacts_;
    std::vector<OutputTarget> targets_;
    std::string replacement_;
    std::string_view replacement_path_;
};

[[nodiscard]] Result<std::filesystem::path>
available_sibling_path(const std::filesystem::path& final_path, std::string_view purpose);
[[nodiscard]] Result<void> write_bytes(std::ofstream& stream, std::span<const std::byte> bytes);
[[nodiscard]] Result<void> close_file(std::ofstream& stream);
} // namespace elf3d::gltf::exporter_output
